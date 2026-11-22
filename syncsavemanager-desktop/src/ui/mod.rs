//! The desktop window (spec/SPEC-desktop-ui.md): runs the same services as `serve` and shows them.

pub mod i18n;
pub mod theme;
#[cfg(any(windows, target_os = "macos"))]
mod tray;

use crate::cloud::worker::Global;
use crate::save::{dolphin, hash};
use crate::server::Ctx;
use crate::sync::check::{Mode, mode};
use crate::sync::state::{Input, State, decide};
use crate::sync::store;
use eframe::egui::{self, Color32, RichText, TextureHandle, Theme};
use i18n::{tr, trf};
use std::collections::BTreeSet;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

/// One line of the game list.
pub struct Row {
    pub id: String,
    pub state: State,
    pub pc_hash: Option<String>,
    pub wii: Option<String>,
}

/// Recomputes the rows every few seconds off the UI thread (hashing every save isn't free).
fn spawn_rows(ctx: Arc<Ctx>, egui_ctx: egui::Context) -> Arc<Mutex<Vec<Row>>> {
    let rows = Arc::new(Mutex::new(Vec::new()));
    let out = rows.clone();
    std::thread::spawn(move || {
        loop {
            let computed = compute_rows(&ctx);
            *out.lock().unwrap_or_else(|e| e.into_inner()) = computed;
            egui_ctx.request_repaint();
            std::thread::sleep(Duration::from_secs(3));
        }
    });
    rows
}

fn compute_rows(ctx: &Ctx) -> Vec<Row> {
    let mut ids: BTreeSet<String> = ctx.cloud().saves.keys().cloned().collect();
    ids.extend(dolphin::saves(&ctx.dolphin).unwrap_or_default().into_iter().map(|s| s.id));
    let st = store::load(&ctx.app_data.join("state.txt")).unwrap_or_default();
    let wii = ctx.last_wii.lock().unwrap_or_else(|e| e.into_inner()).clone();
    ids.into_iter()
        .map(|id| {
            let pc = dolphin::find(&ctx.dolphin, &id).and_then(|s| hash::summarize(&s.data_dir).ok()).map(|s| s.hash);
            let cloud = ctx.cloud().view(&id);
            let base = st.get(&format!("base_cloud.{id}")).map(String::as_str);
            // The PC's own view: the Wii's state comes from its last CHECK.
            let state = decide(&Input { pc: pc.as_deref(), cloud: cloud.as_view(), base_cloud: base, ..Default::default() }).state;
            Row { wii: wii.get(&id).cloned(), id, state, pc_hash: pc }
        })
        .collect()
}

/// Label msgid and color for a state (spec/design-system.md, "Per-game state styling").
pub fn style(state: State, dark: bool) -> (&'static str, Color32) {
    let indigo = if dark { theme::INDIGO_LIGHT } else { theme::INDIGO };
    match state {
        State::UpToDate => ("Up to date", theme::TURQUOISE),
        State::PendingUpload => ("Pending upload", indigo),
        State::PendingDownload => ("Pending download", indigo),
        State::Conflict => ("Conflict", theme::CORAL),
        State::Unverified => ("Unverified", theme::MUTED),
        State::NoCloud => ("No cloud", theme::MUTED),
    }
}

fn state_from_wire(s: &str) -> Option<State> {
    [State::UpToDate, State::NoCloud, State::Unverified, State::PendingUpload, State::PendingDownload, State::Conflict]
        .into_iter()
        .find(|st| st.as_str() == s)
}

fn glyph_png(state: State, dark: bool) -> &'static [u8] {
    match (state, dark) {
        (State::UpToDate, _) => include_bytes!("../../assets/states/up-to-date.png"),
        (State::PendingUpload, true) => include_bytes!("../../assets/states/pending-upload.png"),
        (State::PendingUpload, false) => include_bytes!("../../assets/states/pending-upload-light.png"),
        (State::PendingDownload, true) => include_bytes!("../../assets/states/pending-download.png"),
        (State::PendingDownload, false) => include_bytes!("../../assets/states/pending-download-light.png"),
        (State::Conflict, _) => include_bytes!("../../assets/states/conflict.png"),
        (State::Unverified, _) => include_bytes!("../../assets/states/unverified.png"),
        (State::NoCloud, _) => include_bytes!("../../assets/states/no-cloud.png"),
    }
}

fn load_texture(ctx: &egui::Context, name: &str, png: &[u8]) -> TextureHandle {
    let img = image::load_from_memory_with_format(png, image::ImageFormat::Png).expect("bundled PNG").to_rgba8();
    let size = [img.width() as usize, img.height() as usize];
    ctx.load_texture(name, egui::ColorImage::from_rgba_unmultiplied(size, &img), Default::default())
}

fn visuals(dark: bool) -> egui::Visuals {
    let mut v = if dark { egui::Visuals::dark() } else { egui::Visuals::light() };
    let (bg, fg, accent) = if dark { (theme::NAVY, theme::SURFACE, theme::TURQUOISE) } else { (theme::SURFACE, theme::NAVY, theme::INDIGO) };
    v.panel_fill = bg;
    v.window_fill = bg;
    v.extreme_bg_color = if dark { theme::NAVY } else { theme::BASE_TILE };
    v.override_text_color = Some(fg);
    v.hyperlink_color = accent;
    v.selection.bg_fill = theme::INDIGO;
    v.widgets.hovered.bg_stroke.color = accent;
    v
}

fn fonts() -> egui::FontDefinitions {
    let mut f = egui::FontDefinitions::default();
    f.font_data.insert(
        "space-grotesk".into(),
        Arc::new(egui::FontData::from_static(include_bytes!("../../../assets/brand/fonts/SpaceGrotesk-Regular.ttf"))),
    );
    // Space Grotesk first; egui's defaults stay as fallback for symbols.
    f.families.entry(egui::FontFamily::Proportional).or_default().insert(0, "space-grotesk".into());
    f
}

enum Screen {
    Running { ctx: Arc<Ctx>, rows: Arc<Mutex<Vec<Row>>> },
    Failed(String),
}

struct Gui {
    screen: Screen,
    glyphs: Vec<((State, bool), TextureHandle)>,
    mark: TextureHandle,
    hide_on_close: bool,
    frames: u32,
}

impl Gui {
    /// `SSM_SCREENSHOT=<file.png>`: save the window after it settles, then exit (for checking the UI).
    fn debug_screenshot(&mut self, ectx: &egui::Context) {
        let Ok(path) = std::env::var("SSM_SCREENSHOT") else { return };
        self.frames += 1;
        ectx.request_repaint_after(Duration::from_millis(100));
        if self.frames == 40 {
            ectx.send_viewport_cmd(egui::ViewportCommand::Screenshot(egui::ScreenshotCallback::new(move |img| {
                let rgba: Vec<u8> = img.pixels().iter().flat_map(|p| p.to_array()).collect();
                let r = image::save_buffer(&path, &rgba, img.resolution()[0] as u32, img.resolution()[1] as u32, image::ColorType::Rgba8);
                std::process::exit(if r.is_ok() { 0 } else { 1 });
            })));
        }
    }

    fn glyph(&self, state: State, dark: bool) -> &TextureHandle {
        &self.glyphs.iter().find(|(k, _)| *k == (state, dark)).expect("all glyphs loaded").1
    }
}

fn cloud_label(g: Global) -> &'static str {
    match g {
        Global::Active => "Active",
        Global::Disabled => "Off",
        Global::NoSession => "Signed out",
        Global::Offline => "Offline",
        Global::Error => "Error",
    }
}

pub fn mode_label(m: Mode) -> &'static str {
    match m {
        Mode::Automatic => "Automatic",
        Mode::Ask => "Ask first",
        Mode::BackupOnly => "Backup only",
    }
}

fn now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs())
}

impl eframe::App for Gui {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ectx = ui.ctx().clone();
        #[cfg(any(windows, target_os = "macos"))]
        let quitting = tray::QUIT.load(std::sync::atomic::Ordering::SeqCst);
        #[cfg(not(any(windows, target_os = "macos")))]
        let quitting = false;
        if self.hide_on_close && !quitting && ectx.input(|i| i.viewport().close_requested()) {
            ectx.send_viewport_cmd(egui::ViewportCommand::CancelClose);
            ectx.send_viewport_cmd(egui::ViewportCommand::Visible(false));
        }
        ectx.request_repaint_after(Duration::from_secs(1));
        self.debug_screenshot(&ectx);
        let dark = ectx.theme() == Theme::Dark;
        let muted = theme::MUTED;

        egui::Panel::top("status").show(ui, |ui| {
            ui.add_space(8.0);
            ui.horizontal(|ui| {
                ui.add(egui::Image::new(&self.mark).fit_to_exact_size(egui::vec2(32.0, 32.0)));
                ui.label(RichText::new("SyncSaveManager").size(22.0).strong());
                ui.label(RichText::new(env!("CARGO_PKG_VERSION")).color(muted));
            });
            if let Screen::Running { ctx, .. } = &self.screen {
                let (global, last, account) = {
                    let c = ctx.cloud();
                    (c.global, c.last_sync.clone(), c.account.clone())
                };
                let last = last.and_then(|t| i18n::parse_timestamp(&t)).map_or(tr("never").to_string(), |t| i18n::ago(now(), t));
                let m = mode(&ctx.app_data).unwrap_or(Mode::Automatic);
                let mut line = format!(
                    "{}: {}  ·  {}: {}  ·  {}: {}",
                    tr("Cloud"),
                    tr(cloud_label(global)),
                    tr("Last sync"),
                    last,
                    tr("Mode"),
                    tr(mode_label(m))
                );
                if let Some(a) = account {
                    line += &format!("  ·  {a}");
                }
                ui.label(RichText::new(line).color(muted));
            }
            ui.add_space(6.0);
        });

        egui::CentralPanel::default().show(ui, |ui| match &self.screen {
            Screen::Failed(msg) => {
                ui.label(RichText::new(msg).size(16.0));
            }
            Screen::Running { rows, .. } => {
                let rows = rows.lock().unwrap_or_else(|e| e.into_inner());
                if rows.is_empty() {
                    ui.label(RichText::new(tr("No saves yet in Dolphin or Google Drive.")).color(muted));
                    return;
                }
                egui::ScrollArea::vertical().show(ui, |ui| {
                    egui::Grid::new("games").num_columns(4).spacing([24.0, 10.0]).striped(false).show(ui, |ui| {
                        ui.label(RichText::new(tr("State")).color(muted));
                        ui.label(RichText::new(tr("Game")).color(muted));
                        ui.label(RichText::new("SHA-256").color(muted));
                        ui.label(RichText::new(tr("Wii (last check)")).color(muted));
                        ui.end_row();
                        for r in rows.iter() {
                            let (label, color) = style(r.state, dark);
                            ui.horizontal(|ui| {
                                ui.add(egui::Image::new(self.glyph(r.state, dark)).fit_to_exact_size(egui::vec2(20.0, 20.0)));
                                // On light backgrounds the accents aren't readable as text: navy text, colored icon.
                                let text = RichText::new(tr(label));
                                ui.label(if dark { text.color(color) } else { text });
                            });
                            ui.label(RichText::new(&r.id).monospace());
                            ui.label(RichText::new(r.pc_hash.as_deref().map_or("—", |h| &h[..8])).monospace().color(muted));
                            match r.wii.as_deref().and_then(state_from_wire) {
                                Some(w) => {
                                    ui.horizontal(|ui| {
                                        ui.add(egui::Image::new(self.glyph(w, dark)).fit_to_exact_size(egui::vec2(16.0, 16.0)));
                                        ui.label(tr(style(w, dark).0));
                                    });
                                }
                                None => {
                                    ui.label(RichText::new("—").color(muted));
                                }
                            }
                            ui.end_row();
                        }
                    });
                });
            }
        });
    }
}

/// Opens the window. `dolphin` is the detected (or given) Dolphin folder.
pub fn run(dolphin: std::io::Result<PathBuf>) -> std::io::Result<()> {
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../../assets/icons/icon-256.png")).ok();
    let mut viewport = egui::ViewportBuilder::default().with_title("SyncSaveManager").with_inner_size([760.0, 520.0]);
    if let Some(i) = icon {
        viewport = viewport.with_icon(Arc::new(i));
    }
    let options = eframe::NativeOptions { viewport, ..Default::default() };
    eframe::run_native(
        "SyncSaveManager",
        options,
        Box::new(move |cc| {
            let e = &cc.egui_ctx;
            e.set_fonts(fonts());
            e.set_visuals_of(Theme::Dark, visuals(true));
            e.set_visuals_of(Theme::Light, visuals(false));
            e.options_mut(|o| o.theme_preference = egui::ThemePreference::System);
            let screen = match dolphin.and_then(crate::start_services) {
                Ok(ctx) => Screen::Running { rows: spawn_rows(ctx.clone(), e.clone()), ctx },
                Err(err) if err.kind() == std::io::ErrorKind::NotFound => Screen::Failed(format!(
                    "{}\n{}",
                    tr("Dolphin's save folder was not found."),
                    tr("Start SyncSaveManager with --dolphin-dir <folder>.")
                )),
                Err(err) => Screen::Failed(trf("Could not start: %s", err)),
            };
            let mut glyphs = Vec::new();
            for st in [State::UpToDate, State::PendingUpload, State::PendingDownload, State::Conflict, State::Unverified, State::NoCloud] {
                for dark in [true, false] {
                    glyphs.push(((st, dark), load_texture(e, st.as_str(), glyph_png(st, dark))));
                }
            }
            let mark = load_texture(e, "mark", include_bytes!("../../assets/icons/icon-64.png"));
            #[cfg(any(windows, target_os = "macos"))]
            let hide_on_close = tray::install(e.clone());
            #[cfg(not(any(windows, target_os = "macos")))]
            let hide_on_close = false;
            Ok(Box::new(Gui { screen, glyphs, mark, hide_on_close, frames: 0 }))
        }),
    )
    .map_err(|e| std::io::Error::other(e.to_string()))
}
