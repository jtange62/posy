//! Posy: a one-key chord instrument. This is the standalone app.
//!
//! Run with `--screenshot <file.png>` to save a picture of the window and quit.

// No console window in release builds on Windows.
#![cfg_attr(all(windows, not(debug_assertions)), windows_subsystem = "windows")]

mod audio;
mod chord;
mod engine;
mod fx;
mod key;
mod midi;
mod performer;
mod presets;
mod synth;
mod ui;

use eframe::egui;
use std::path::PathBuf;

fn main() -> eframe::Result {
    let mut args = std::env::args().skip(1);
    let mut screenshot: Option<PathBuf> = None;
    let mut screenshot_dialog = false;
    let mut screenshot_idle = false;

    while let Some(arg) = args.next() {
        if arg == "--screenshot" {
            screenshot = args.next().map(PathBuf::from);
        } else if arg == "--show-save-dialog" {
            screenshot_dialog = true;
        } else if arg == "--show-idle" {
            screenshot_idle = true;
        }
    }

    // The window's own icon (title bar and taskbar); the executable's is added by build.rs.
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../../assets/posy-icon-256.png")).expect("the icon is a PNG");

    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_title("Posy")
            .with_icon(icon)
            .with_inner_size(ui::WINDOW_SIZE)
            .with_resizable(false),
        ..Default::default()
    };

    eframe::run_native("Posy", options, Box::new(move |cc| Ok(Box::new(ui::PosyApp::new(cc, screenshot, screenshot_dialog, screenshot_idle)))))
}
