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
mod midimap;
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
    let mut screenshot_map = false;
    let mut size: Option<[f32; 2]> = None;

    while let Some(arg) = args.next() {
        if arg == "--screenshot" {
            screenshot = args.next().map(PathBuf::from);
        } else if arg == "--show-save-dialog" {
            screenshot_dialog = true;
        } else if arg == "--show-idle" {
            screenshot_idle = true;
        } else if arg == "--show-map" {
            screenshot_map = true;
        } else if arg == "--size" {
            // For screenshots at another window size, as WIDTHxHEIGHT.
            size = args.next().and_then(|text| {
                let (width, height) = text.split_once('x')?;
                Some([width.parse().ok()?, height.parse().ok()?])
            });
        }
    }

    // The window's own icon (title bar and taskbar); the executable's is added by build.rs.
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../../assets/posy-icon-256.png")).expect("the icon is a PNG");

    // The window opens at the size it had last; screenshots are taken at the natural size unless told.
    let sensible = |size: &[f32; 2]| size.iter().all(|side| side.is_finite()) && (600.0..=8000.0).contains(&size[0]) && (300.0..=5000.0).contains(&size[1]);
    let size = if screenshot.is_some() { size } else { presets::load_session().and_then(|session| session.window) };
    let size = size.filter(sensible).unwrap_or(ui::WINDOW_SIZE);

    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_title("Posy")
            .with_icon(icon)
            .with_inner_size(size)
            .with_min_inner_size([ui::WINDOW_SIZE[0] * 0.6, ui::WINDOW_SIZE[1] * 0.6])
            .with_resizable(true),
        ..Default::default()
    };

    eframe::run_native("Posy", options, Box::new(move |cc| Ok(Box::new(ui::PosyApp::new(cc, screenshot, screenshot_dialog, screenshot_idle, screenshot_map)))))
}
