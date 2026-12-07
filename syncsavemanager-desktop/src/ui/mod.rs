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
    pub game: crate::games::GameInfo,
}

/// GameTDB genre keys ("sports,party,baseball") as "Sports, Party": the first two, capitalized.
fn genres_text(genres: &str) -> String {
    let cap = |g: &str| g.chars().next().map(|c| c.to_uppercase().collect::<String>() + &g[c.len_utf8()..]).unwrap_or_default();
    let out: Vec<String> = genres.split(',').map(str::trim).filter(|g| !g.is_empty()).take(2).map(cap).collect();
    if out.is_empty() { "—".into() } else { out.join(", ") }
}

const COLUMN_GAP: f32 = 16.0;

/// Table column widths: each column's minimum plus the spare width split by share, so a maximized window is
/// filled; below the minimums the table scrolls sideways. The last (conflict buttons) column only when needed.
fn column_widths(available: f32, with_actions: bool) -> [f32; 9] {
    const MIN: [f32; 9] = [110.0, 170.0, 90.0, 40.0, 120.0, 90.0, 72.0, 150.0, 190.0];
    const SHARE: [f32; 9] = [0.08, 0.30, 0.14, 0.04, 0.16, 0.08, 0.05, 0.10, 0.05];
    let n = if with_actions { 9 } else { 8 };
    let used: f32 = MIN[..n].iter().sum::<f32>() + COLUMN_GAP * (n - 1) as f32;
    let share: f32 = SHARE[..n].iter().sum();
    let spare = (available - used).max(0.0);
    let mut w = [0.0; 9];
    for i in 0..n {
        w[i] = MIN[i] + spare * SHARE[i] / share;
    }
    w
}

/// One table cell of exactly `w` × `h` points, content vertically centered (labels truncate past `w`).
fn cell(ui: &mut egui::Ui, w: f32, h: f32, add: impl FnOnce(&mut egui::Ui)) {
    ui.allocate_ui_with_layout(egui::vec2(w, h), egui::Layout::left_to_right(egui::Align::Center), |ui| {
        ui.set_width(w);
        ui.set_height(h);
        add(ui);
    });
}

const HEAD_H: f32 = 22.0;
const ROW_H: f32 = 38.0;

/// "4", "4 · 12 online", or "—" when GameTDB doesn't say.
fn players_text(g: &crate::games::GameInfo) -> String {
    match (g.players, g.online_players) {
        (0, 0) => "—".into(),
        (p, 0) => p.to_string(),
        (p, o) => format!("{p} · {}", trf("%s online", o)),
    }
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
            let game = crate::games::info(&id, &dolphin::titles_dir(&ctx.dolphin));
            Row { wii: wii.get(&id).cloned(), id, state, pc_hash: pc, game }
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
    // Secondary buttons (design system): outlined, no gray fills.
    let outline = if dark { theme::INDIGO_LIGHT } else { theme::INDIGO };
    for (w, stroke) in [
        (&mut v.widgets.inactive, outline),
        (&mut v.widgets.hovered, accent),
        (&mut v.widgets.active, accent),
        (&mut v.widgets.open, accent),
    ] {
        w.bg_fill = bg;
        w.weak_bg_fill = bg;
        w.bg_stroke = egui::Stroke::new(1.0, stroke);
        w.fg_stroke.color = fg;
    }
    v.widgets.noninteractive.bg_stroke.color = outline.gamma_multiply(0.5);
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
    /// Asking "minimize to tray or exit?" after the window's close button.
    close_prompt: bool,
    /// This PC's LAN address, for entering it on the Wii by hand.
    pc_ip: Option<std::net::IpAddr>,
    frames: u32,
    /// Result of the last background action, shown at the bottom.
    notice: Arc<Mutex<String>>,
    busy: Arc<std::sync::atomic::AtomicBool>,
}

impl Gui {
    /// Runs a slow action (browser sign-in, transfers) off the UI thread; its message goes to the notice line.
    fn spawn(&self, ectx: &egui::Context, f: impl FnOnce() -> String + Send + 'static) {
        use std::sync::atomic::Ordering;
        if self.busy.swap(true, Ordering::SeqCst) {
            return;
        }
        let (notice, busy, ectx) = (self.notice.clone(), self.busy.clone(), ectx.clone());
        std::thread::spawn(move || {
            let msg = f();
            *notice.lock().unwrap_or_else(|e| e.into_inner()) = msg;
            busy.store(false, Ordering::SeqCst);
            ectx.request_repaint();
        });
    }

    fn set_notice(&self, msg: impl Into<String>) {
        *self.notice.lock().unwrap_or_else(|e| e.into_inner()) = msg.into();
    }

    /// Allow new console, Google Drive, mode (§16.2, §16.7).
    fn actions(&self, ui: &mut egui::Ui, ctx: &Arc<Ctx>) {
        let busy = self.busy.load(std::sync::atomic::Ordering::SeqCst);
        ui.horizontal(|ui| {
            let left = ctx.pairing().remaining();
            if let Some(left) = left {
                ui.add_enabled(false, egui::Button::new(format!("{} ({})", tr("Allow new console"), mm_ss(left))));
                ui.label(RichText::new(tr("Waiting for a Wii: click Pair on it.")).color(theme::TURQUOISE));
            } else if ui.button(tr("Allow new console")).clicked() {
                ctx.pairing().open();
            }
            let global = ctx.cloud().global;
            if crate::cloud::oauth_client().is_some() {
                if global == Global::Disabled || global == Global::NoSession {
                    if ui.add_enabled(!busy, egui::Button::new(tr("Connect Google Drive"))).clicked() {
                        self.set_notice(tr("Finish signing in in your browser..."));
                        let (c, window) = (ctx.clone(), ui.ctx().clone());
                        self.spawn(ui.ctx(), move || {
                            let r = crate::cloud::auth::connect(&c.app_data, c.use_keyring).and_then(|s| crate::cloud::drive::Drive::new(s).root());
                            if r.is_ok() {
                                c.cloud().global = Global::Active; // the worker fills in the rest on its next pass
                            }
                            show(&window); // the browser is usually in front by now
                            c.cloud_kick.store(true, std::sync::atomic::Ordering::SeqCst);
                            match r {
                                Ok(_) => tr("Connected to Google Drive.").to_string(),
                                Err(e) => format!("Google Drive: {e}"),
                            }
                        });
                    }
                } else if ui.add_enabled(!busy, egui::Button::new(tr("Disconnect Google Drive"))).clicked() {
                    let r = crate::cloud::auth::disconnect(&ctx.app_data, ctx.use_keyring);
                    ctx.cloud().account = None;
                    ctx.cloud_kick.store(true, std::sync::atomic::Ordering::SeqCst);
                    self.set_notice(match r {
                        Ok(()) => tr("Disconnected from Google Drive.").to_string(),
                        Err(e) => e.to_string(),
                    });
                }
            }
            let current = mode(&ctx.app_data).unwrap_or(Mode::Automatic);
            let mut chosen = current;
            egui::ComboBox::from_id_salt("mode").selected_text(tr(mode_label(current))).show_ui(ui, |ui| {
                for m in [Mode::Automatic, Mode::Ask, Mode::BackupOnly] {
                    ui.selectable_value(&mut chosen, m, tr(mode_label(m)));
                }
            });
            if chosen != current
                && let Err(e) = crate::sync::check::set_mode(&ctx.app_data, chosen)
            {
                self.set_notice(e.to_string());
            }
        });
    }

    /// Close button: keep running in the tray (the Wii can still sync) or quit.
    #[cfg(any(windows, target_os = "macos"))]
    fn close_dialog(&mut self, ectx: &egui::Context) {
        let mut choice = None;
        let r = egui::Modal::new(egui::Id::unique("close")).show(ectx, |ui| {
            ui.set_max_width(380.0);
            ui.label(RichText::new(tr("Close SyncSaveManager?")).size(18.0).strong());
            ui.add_space(4.0);
            ui.label(tr("In the tray it keeps running, so your Wii and Google Drive can still sync."));
            ui.add_space(8.0);
            ui.horizontal(|ui| {
                if ui.button(RichText::new(tr("Minimize to tray")).strong()).clicked() {
                    choice = Some(true);
                }
                if ui.button(tr("Exit")).clicked() {
                    choice = Some(false);
                }
                if ui.button(tr("Cancel")).clicked() {
                    self.close_prompt = false;
                }
            });
        });
        if r.should_close() {
            self.close_prompt = false;
        }
        match choice {
            Some(true) => {
                self.close_prompt = false;
                ectx.send_viewport_cmd(egui::ViewportCommand::Visible(false));
            }
            Some(false) => {
                tray::QUIT.store(true, std::sync::atomic::Ordering::SeqCst);
                ectx.send_viewport_cmd(egui::ViewportCommand::Close);
            }
            None => {}
        }
    }

    /// The comparison-code dialog while a Wii waits for approval (§16.3).
    fn pair_dialog(&self, ectx: &egui::Context, ctx: &Arc<Ctx>) {
        let Some((id, code)) = ctx.pairing().pending_code() else { return };
        egui::Window::new(tr("Pair this Wii?"))
            .collapsible(false)
            .resizable(false)
            .anchor(egui::Align2::CENTER_CENTER, [0.0, 0.0])
            .show(ectx, |ui| {
                ui.label(crate::pair::console_name(&id));
                ui.label(tr("Check that the Wii shows the same code:"));
                ui.label(RichText::new(&code).size(40.0).strong().monospace());
                ui.horizontal(|ui| {
                    let approve = ui.button(RichText::new(tr("Approve")).strong()).clicked();
                    let reject = ui.button(tr("Reject")).clicked();
                    if approve || reject {
                        self.set_notice(match ctx.decide_pairing(approve) {
                            Ok(Some(name)) => trf("%s paired.", name),
                            Ok(None) => tr("Rejected.").to_string(),
                            Err(e) => e.to_string(),
                        });
                    }
                });
            });
    }

    /// Paired consoles with Revoke.
    fn consoles(&self, ui: &mut egui::Ui, ctx: &Arc<Ctx>) {
        let list = crate::pair::store::consoles(&ctx.app_data).unwrap_or_default();
        egui::CollapsingHeader::new(trf("Consoles (%d)", list.len())).show(ui, |ui| {
            for (id, name) in list {
                ui.horizontal(|ui| {
                    ui.label(format!("{name}  ({id})"));
                    if ui.button(tr("Revoke")).clicked() {
                        let r = crate::pair::store::revoke(&ctx.app_data, ctx.use_keyring, &id);
                        self.set_notice(match r {
                            Ok(_) => trf("%s can no longer sync.", name),
                            Err(e) => e.to_string(),
                        });
                    }
                });
            }
        });
    }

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

/// The address other devices on the LAN reach this PC at. Connecting a UDP socket sends nothing;
/// it only asks the OS which interface would carry traffic to the internet.
fn local_ip() -> Option<std::net::IpAddr> {
    let s = std::net::UdpSocket::bind(("0.0.0.0", 0)).ok()?;
    s.connect(("8.8.8.8", 80)).ok()?;
    Some(s.local_addr().ok()?.ip()).filter(|ip| !ip.is_loopback() && !ip.is_unspecified())
}

/// "2:05" for the pairing countdown.
fn mm_ss(d: Duration) -> String {
    let s = d.as_secs_f32().ceil() as u64;
    format!("{}:{:02}", s / 60, s % 60)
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
            self.close_prompt = true;
        }
        #[cfg(any(windows, target_os = "macos"))]
        if self.close_prompt {
            self.close_dialog(&ectx);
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
                let (global, last, account, activity, error) = {
                    let c = ctx.cloud();
                    (c.global, c.last_sync.clone(), c.account.clone(), c.activity.clone(), c.last_error.clone())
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
                let seen = *ctx.wii_seen.lock().unwrap_or_else(|e| e.into_inner());
                ui.horizontal(|ui| {
                    if let Some(ip) = self.pc_ip {
                        ui.label(RichText::new(format!("{}: {ip}", tr("This PC"))).strong()).on_hover_text(tr("Enter this address on the Wii if it can't find the PC."));
                        ui.label(RichText::new("·").color(muted));
                    }
                    match seen {
                        Some((ip, at)) => {
                            let when = i18n::ago(now(), now().saturating_sub(at.elapsed().as_secs()));
                            ui.label(RichText::new(format!("{}: {ip} ({when})", tr("Last Wii contact"))).color(muted));
                        }
                        None => {
                            ui.label(RichText::new(tr("No Wii has contacted this PC yet")).color(theme::CORAL));
                        }
                    }
                });
                if seen.is_none() {
                    ui.label(
                        RichText::new(tr("If the Wii keeps looking for the PC: check both are on the same network, allow SyncSaveManager in the firewall for private networks (UDP 48200, TCP 48201), or enter this PC's address on the Wii."))
                            .color(muted),
                    );
                }
                if let Some((msg, id)) = activity {
                    ui.horizontal(|ui| {
                        ui.spinner();
                        ui.label(trf(msg, id));
                    });
                } else if let (Global::Error, Some(e)) = (global, error) {
                    ui.label(RichText::new(format!("Google Drive: {e}")).color(theme::CORAL));
                }
                ui.add_space(4.0);
                self.actions(ui, ctx);
            }
            ui.add_space(6.0);
        });

        if let Screen::Running { ctx, .. } = &self.screen {
            self.pair_dialog(&ectx, ctx);
            egui::Panel::bottom("notice").show(ui, |ui| {
                ui.add_space(4.0);
                self.consoles(ui, ctx);
                egui::CollapsingHeader::new(tr("About")).show(ui, |ui| {
                    ui.label(format!("SyncSaveManager {}", env!("CARGO_PKG_VERSION")));
                    ui.label(tr("Not affiliated with Nintendo or the Dolphin project."));
                    ui.label(RichText::new(tr("Font: Space Grotesk (SIL Open Font License).")).color(muted));
                    let date = crate::games::db_date()
                        .and_then(|d| d.duration_since(std::time::UNIX_EPOCH).ok())
                        .map(|d| crate::save::backup::timestamp(d.as_secs())[..10].to_string());
                    ui.label(RichText::new(match date {
                        Some(d) => trf("Game data: GameTDB (%s)", d),
                        None => tr("Game data: GameTDB (not downloaded yet)").to_string(),
                    }).color(muted));
                });
                let n = self.notice.lock().unwrap_or_else(|e| e.into_inner()).clone();
                if !n.is_empty() {
                    ui.label(RichText::new(n).color(muted));
                }
                ui.add_space(4.0);
            });
        }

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
                // Fixed column widths shared by the header and the rows, so the header can stay put while
                // the rows scroll: each column's minimum, plus the window's spare width split by share.
                let any_conflict = rows.iter().any(|r| r.state == State::Conflict);
                let widths = column_widths(ui.available_width(), any_conflict);
                let truncated = |ui: &mut egui::Ui, t: RichText| {
                    ui.add(egui::Label::new(t).wrap_mode(egui::TextWrapMode::Truncate));
                };
                egui::ScrollArea::horizontal().show(ui, |ui| {
                    ui.spacing_mut().item_spacing.x = COLUMN_GAP;
                    ui.horizontal(|ui| {
                        let heads = [tr("State"), tr("Game"), tr("Publisher"), tr("Year"), tr("Genre"), tr("Players"), "SHA-256", tr("Wii (last check)"), ""];
                        for (head, w) in heads.into_iter().zip(widths) {
                            cell(ui, w, HEAD_H, |ui| truncated(ui, RichText::new(head).color(muted)));
                        }
                    });
                    ui.separator();
                    egui::ScrollArea::vertical().show(ui, |ui| {
                        for r in rows.iter() {
                            let (label, color) = style(r.state, dark);
                            ui.horizontal(|ui| {
                                cell(ui, widths[0], ROW_H, |ui| {
                                    ui.add(egui::Image::new(self.glyph(r.state, dark)).fit_to_exact_size(egui::vec2(20.0, 20.0)));
                                    // On light backgrounds the accents aren't readable as text: navy text, colored icon.
                                    let text = RichText::new(tr(label));
                                    truncated(ui, if dark { text.color(color) } else { text });
                                });
                                cell(ui, widths[1], ROW_H, |ui| {
                                    ui.vertical(|ui| {
                                        truncated(ui, RichText::new(&r.game.title).strong());
                                        let sub = if r.game.region.is_empty() { r.id.clone() } else { format!("{} · {}", r.id, r.game.region) };
                                        truncated(ui, RichText::new(sub).monospace().small().color(muted));
                                    });
                                });
                                let or_dash = |s: &str| if s.is_empty() { "—".to_string() } else { s.to_string() };
                                cell(ui, widths[2], ROW_H, |ui| truncated(ui, RichText::new(or_dash(&r.game.publisher))));
                                cell(ui, widths[3], ROW_H, |ui| truncated(ui, RichText::new(or_dash(&r.game.year))));
                                cell(ui, widths[4], ROW_H, |ui| truncated(ui, RichText::new(genres_text(&r.game.genres))));
                                cell(ui, widths[5], ROW_H, |ui| truncated(ui, RichText::new(players_text(&r.game))));
                                cell(ui, widths[6], ROW_H, |ui| truncated(ui, RichText::new(r.pc_hash.as_deref().map_or("—", |h| &h[..8])).monospace().color(muted)));
                                cell(ui, widths[7], ROW_H, |ui| match r.wii.as_deref().and_then(state_from_wire) {
                                    Some(w) => {
                                        ui.add(egui::Image::new(self.glyph(w, dark)).fit_to_exact_size(egui::vec2(16.0, 16.0)));
                                        truncated(ui, RichText::new(tr(style(w, dark).0)));
                                    }
                                    None => truncated(ui, RichText::new("—").color(muted)),
                                });
                                if r.state == State::Conflict {
                                    let busy = self.busy.load(std::sync::atomic::Ordering::SeqCst);
                                    cell(ui, widths[8], ROW_H, |ui| {
                                        ui.spacing_mut().item_spacing.x = 8.0;
                                        // Destructive (overwrites one side): coral, per the design system.
                                        let keep_pc = ui.add_enabled(!busy, egui::Button::new(RichText::new(tr("Keep PC")).color(theme::CORAL))).clicked();
                                        let keep_cloud = ui.add_enabled(!busy, egui::Button::new(RichText::new(tr("Keep cloud")).color(theme::CORAL))).clicked();
                                        if (keep_pc || keep_cloud) && let Screen::Running { ctx, .. } = &self.screen {
                                            let (c, id) = (ctx.clone(), r.id.clone());
                                            self.spawn(ui.ctx(), move || match crate::cloud::worker::resolve(&c, &id, keep_pc) {
                                                Ok(()) => trf("%s resolved; the replaced copy was backed up.", id),
                                                Err(e) => format!("{id}: {e}"),
                                            });
                                        }
                                    });
                                }
                            });
                            ui.add_space(2.0);
                        }
                    });
                });
            }
        });
    }
}

/// Local-only port that makes the app single-instance: a second launch asks the first to show itself.
const INSTANCE_PORT: u16 = 48202;

/// Brings the window back from the tray (or from behind other windows).
pub fn show(ctx: &egui::Context) {
    ctx.send_viewport_cmd(egui::ViewportCommand::Visible(true));
    ctx.send_viewport_cmd(egui::ViewportCommand::Minimized(false));
    ctx.send_viewport_cmd(egui::ViewportCommand::Focus);
    ctx.request_repaint();
}

/// Each connection to the instance port shows the window.
fn serve_instance(listener: std::net::TcpListener, ctx: egui::Context) {
    std::thread::spawn(move || {
        for _ in listener.incoming().flatten() {
            show(&ctx);
        }
    });
}

/// Opens the window. `dolphin` is the detected (or given) Dolphin folder.
pub fn run(dolphin: std::io::Result<PathBuf>) -> std::io::Result<()> {
    let instance = match std::net::TcpListener::bind(("127.0.0.1", INSTANCE_PORT)) {
        Ok(l) => l,
        // Already running: show that window instead of starting a second copy.
        Err(_) if std::net::TcpStream::connect(("127.0.0.1", INSTANCE_PORT)).is_ok() => return Ok(()),
        Err(e) => return Err(e),
    };
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../../assets/icons/icon-256.png")).ok();
    let mut viewport = egui::ViewportBuilder::default().with_title("SyncSaveManager").with_inner_size([1040.0, 560.0]);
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
            serve_instance(instance, e.clone());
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
            Ok(Box::new(Gui { screen, glyphs, mark, hide_on_close, close_prompt: false, pc_ip: local_ip(), frames: 0, notice: Default::default(), busy: Default::default() }))
        }),
    )
    .map_err(|e| std::io::Error::other(e.to_string()))
}

#[cfg(test)]
mod tests {
    #[test]
    fn game_detail_columns() {
        use crate::games::GameInfo;
        assert_eq!(super::genres_text("sports,party,baseball"), "Sports, Party");
        assert_eq!(super::genres_text(""), "—");
        assert_eq!(super::players_text(&GameInfo { players: 4, ..Default::default() }), "4");
        assert!(super::players_text(&GameInfo { players: 4, online_players: 12, ..Default::default() }).starts_with("4 · 12 "));
        assert_eq!(super::players_text(&GameInfo::default()), "—");
    }

    #[test]
    fn columns_fill_the_window_and_keep_their_minimums() {
        let gaps = super::COLUMN_GAP * 7.0;
        let w = super::column_widths(1700.0, false);
        assert!((w.iter().sum::<f32>() + gaps - 1700.0).abs() < 0.5);
        assert_eq!(w[8], 0.0);
        let narrow = super::column_widths(300.0, true);
        assert_eq!((narrow[1], narrow[8]), (170.0, 190.0)); // below the minimums: scroll, don't squash
    }

    #[test]
    fn countdown_rounds_up() {
        use std::time::Duration;
        assert_eq!(super::mm_ss(Duration::from_secs(120)), "2:00");
        assert_eq!(super::mm_ss(Duration::from_millis(64_200)), "1:05");
        assert_eq!(super::mm_ss(Duration::from_millis(300)), "0:01");
    }
}
