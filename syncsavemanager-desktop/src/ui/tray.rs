//! Tray icon (Windows, macOS): the simplified mark with Open and Quit; closing the window hides it.

use super::i18n::tr;
use eframe::egui;
use std::sync::atomic::{AtomicBool, Ordering};
use tray_icon::menu::{Menu, MenuEvent, MenuItem};
use tray_icon::{Icon, MouseButton, TrayIconBuilder, TrayIconEvent};

/// Set by the tray's Quit so the next close request really closes.
pub static QUIT: AtomicBool = AtomicBool::new(false);

fn show(ctx: &egui::Context) {
    ctx.send_viewport_cmd(egui::ViewportCommand::Visible(true));
    ctx.send_viewport_cmd(egui::ViewportCommand::Focus);
    ctx.request_repaint();
}

/// Creates the tray icon; returns false (closing quits) if the platform refused it.
pub fn install(ctx: egui::Context) -> bool {
    let img = image::load_from_memory_with_format(include_bytes!("../../assets/icons/icon-32.png"), image::ImageFormat::Png)
        .expect("bundled PNG")
        .to_rgba8();
    let (w, h) = img.dimensions();
    let Ok(icon) = Icon::from_rgba(img.into_raw(), w, h) else { return false };
    let menu = Menu::new();
    let open = MenuItem::new(tr("Open"), true, None);
    let quit = MenuItem::new(tr("Quit"), true, None);
    if menu.append_items(&[&open, &quit]).is_err() {
        return false;
    }
    let Ok(tray) = TrayIconBuilder::new().with_menu(Box::new(menu)).with_tooltip("SyncSaveManager").with_icon(icon).build() else {
        return false;
    };
    Box::leak(Box::new(tray)); // lives as long as the app
    let (open_id, quit_id) = (open.id().clone(), quit.id().clone());
    let c = ctx.clone();
    MenuEvent::set_event_handler(Some(std::sync::Arc::new(move |e: MenuEvent| {
        if e.id == open_id {
            show(&c);
        } else if e.id == quit_id {
            QUIT.store(true, Ordering::SeqCst);
            c.send_viewport_cmd(egui::ViewportCommand::Close);
            c.request_repaint();
        }
    })));
    TrayIconEvent::set_event_handler(Some(move |e: TrayIconEvent| {
        if let TrayIconEvent::DoubleClick { button: MouseButton::Left, .. } = e {
            show(&ctx);
        }
    }));
    true
}
