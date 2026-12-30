//! The window: chord pads, play controls, knobs, keyboard and the preset bar.

use crate::audio::{self, AudioOutput};
use crate::chord::{chord_name, note_name, pitch_class_name, Quality, Scale, Spread, VoicingMode};
use crate::engine::{ArpRate, Msg, Params};
use crate::key::{
    chords_in_key, circle_place, circle_root, is_minor, midi_file, progression_index, rhythm_index, triad_name, Ring, Steps, Triad, GENRES, PROGRESSIONS, RHYTHMS,
    RHYTHM_GROUPS,
};
use crate::midi::{self, MidiInputs};
use crate::midimap::{self, MapEvent, MidiMap, Router, Source};
use crate::performer::{keyswitch_index, ArpPattern, Display, KeyEvent, PlayMode, KEYSWITCH_HIGH, KEYSWITCH_LOW};
use crate::presets::{self, Preset, Session};
use crate::synth::SOUNDS;
use eframe::egui::{
    self, pos2, vec2, Align2, Color32, FontFamily, FontId, Key, Pos2, Rect, Rounding, Sense, Shape, Stroke, Vec2,
};
use std::collections::HashMap;
use std::f32::consts::TAU;
use std::path::{Path, PathBuf};
use std::sync::mpsc::{channel, Receiver, Sender};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

pub const WINDOW_SIZE: [f32; 2] = [1256.0, 624.0];

/// The key section is a column down the right-hand side.
const KEY_COLUMN_LEFT: f32 = 936.0;
const KEY_COLUMN_WIDTH: f32 = 304.0;

/// The rings of the circle of fifths: which chords, inner radius, outer radius.
const RINGS: [(Ring, f32, f32); 3] = [(Ring::Major, 82.0, 116.0), (Ring::Minor, 52.0, 80.0), (Ring::Dim, 32.0, 50.0)];

const BACKGROUND: Color32 = Color32::from_rgb(0x15, 0x17, 0x1d);
const PANEL: Color32 = Color32::from_rgb(0x1e, 0x21, 0x29);
const EDGE: Color32 = Color32::from_rgb(0x2c, 0x30, 0x3b);
const PAD: Color32 = Color32::from_rgb(0x2a, 0x2e, 0x39);
const TEXT: Color32 = Color32::from_rgb(0xef, 0xe6, 0xd5);
const MUTED: Color32 = Color32::from_rgb(0x8b, 0x90, 0xa0);
/// Chord type.
const CORAL: Color32 = Color32::from_rgb(0xff, 0x7a, 0x59);
/// Extensions.
const TEAL: Color32 = Color32::from_rgb(0x4f, 0xd1, 0xb5);
/// Sounding notes.
const GOLD: Color32 = Color32::from_rgb(0xff, 0xc8, 0x57);

const PAD_LABELS: [&str; 8] = ["Maj", "Min", "Sus", "Dim", "6", "m7", "M7", "9"];
const PAD_KEY_HINTS: [&str; 8] = ["C2", "D2", "E2", "F2", "G2", "A2", "B2", "C3"];
const PAD_QUALITIES: [Quality; 4] = [Quality::Major, Quality::Minor, Quality::Sus, Quality::Dim];

const FIRST_KEY: u8 = 36;
const LAST_KEY: u8 = 96;

fn regular(size: f32) -> FontId {
    FontId::new(size, FontFamily::Proportional)
}

fn bold(size: f32) -> FontId {
    FontId::new(size, FontFamily::Name("bold".into()))
}

fn mix(a: Color32, b: Color32, t: f32) -> Color32 {
    let lerp = |x: u8, y: u8| (x as f32 + (y as f32 - x as f32) * t).round() as u8;
    Color32::from_rgb(lerp(a.r(), b.r()), lerp(a.g(), b.g()), lerp(a.b(), b.b()))
}

fn brighter(c: Color32, amount: f32) -> Color32 {
    mix(c, Color32::WHITE, amount)
}

fn darker(c: Color32, amount: f32) -> Color32 {
    mix(c, Color32::BLACK, amount)
}

/// A line style. (`Stroke::new` takes `impl Into<f32>`, which makes bare float literals ambiguous.)
fn stroke(width: f32, colour: Color32) -> Stroke {
    Stroke { width, color: colour }
}

fn is_black_key(note: u8) -> bool {
    matches!(note % 12, 1 | 3 | 6 | 8 | 10)
}

/// Which preset is loaded.
#[derive(Clone, Debug, PartialEq)]
struct Current {
    name: String,
    user: bool,
}

enum Dialog {
    None,
    SaveAs { name: String, focus: bool },
    ConfirmDelete,
}

pub struct PosyApp {
    messages: Sender<Msg>,
    display: Arc<Mutex<Display>>,
    audio: Result<AudioOutput, String>,
    midi: MidiInputs,

    params: Params,
    sent_params: Option<Params>,
    tempo: f64,
    sent_tempo: f64,

    factory: Vec<Preset>,
    user: Vec<Preset>,
    current: Option<Current>,
    /// The settings of the loaded preset, to tell whether it has been changed.
    loaded: Params,
    dialog: Dialog,
    status: Option<(String, Instant)>,

    /// The chosen progression, as a place in the list.
    progression: Option<usize>,
    playing: bool,
    sent_progression: Option<Steps>,
    /// The rhythm the progression is played in, as a place in the list.
    rhythm: usize,
    sent_rhythm: usize,
    /// Whether the hold-to-play button is down.
    hold_down: bool,
    /// Space: a tap starts or stops the progression, holding it plays only while it is down.
    space: SpaceKey,
    /// The window's size, kept for the next time the app opens.
    window_size: Option<[f32; 2]>,
    /// The chord held by pressing one of the progression's chords: its place, its key and what it adds.
    audition: Option<(usize, u8, u32)>,
    /// The key held by pressing one of the chords-in-key buttons.
    chord_button_note: Option<u8>,
    /// What the MIDI handle was asked to do this frame.
    midi_action: Option<MidiAction>,

    /// Which pad, knob or typing key works which control.
    map: MidiMap,
    /// What the MIDI threads need of it, and what they send back.
    mapped: midi::Mapped,
    map_events: Receiver<MapEvent>,
    /// MAP mode: click a marked control, then press the pad, turn the knob or type the key for it.
    map_mode: bool,
    map_chosen: Option<usize>,
    /// Where each mappable control was drawn this frame.
    map_rects: [Option<Rect>; midimap::COUNT],
    /// Typing keys being held, and the control each works.
    mapped_keys: HashMap<Key, usize>,
    /// Held through a mapping: HOLD, one of the progression's chords, and chords of the key (by the key each pressed).
    mapped_hold: bool,
    mapped_step: Option<usize>,
    mapped_chords: [Option<u8>; midimap::CHORDS],

    mouse_note: Option<u8>,
    key_notes: HashMap<Key, u8>,
    key_pads: [bool; 8],
    octave: i32,

    screenshot: Option<PathBuf>,
    /// With `--screenshot`: also open the save dialog, to check how it looks.
    screenshot_dialog: bool,
    /// Take the picture of the window as it opens, with nothing playing.
    screenshot_idle: bool,
    /// With `--screenshot`: show MAP mode, with a few controls mapped.
    screenshot_map: bool,
    frame: u64,
}

impl PosyApp {
    pub fn new(cc: &eframe::CreationContext<'_>, screenshot: Option<PathBuf>, screenshot_dialog: bool, screenshot_idle: bool, screenshot_map: bool) -> Self {
        set_up_style(&cc.egui_ctx);

        let (messages, receiver) = channel();
        let display = Arc::new(Mutex::new(Display::default()));
        let audio = audio::start(receiver, display.clone());

        // Mapped pads and knobs come to the window, which is woken to act on them at once.
        // Screenshot runs start with nothing mapped and leave your mappings alone.
        let map = match (&screenshot, midimap::file_path()) {
            (None, Some(path)) => MidiMap::load(&path),
            _ => MidiMap::default(),
        };
        let mut router = Router::default();
        router.set_map(&map);
        let (map_sender, map_events) = channel();
        let ctx = cc.egui_ctx.clone();
        let mapped = midi::Mapped { router: Arc::new(Mutex::new(router)), events: map_sender, wake: Arc::new(move || ctx.request_repaint()) };
        let midi = midi::connect_all(&messages, &mapped);

        let factory = presets::factory();
        let user = presets::user_dir().map(|dir| presets::load_dir(&dir)).unwrap_or_default();

        let mut app = Self {
            messages,
            display,
            audio,
            midi,
            params: Params::default(),
            sent_params: None,
            tempo: 120.0,
            sent_tempo: 0.0,
            loaded: factory[0].params,
            current: Some(Current { name: factory[0].name.clone(), user: false }),
            factory,
            user,
            dialog: Dialog::None,
            status: None,
            progression: None,
            playing: false,
            sent_progression: None,
            rhythm: 0,
            sent_rhythm: 0,
            hold_down: false,
            space: SpaceKey::default(),
            window_size: None,
            audition: None,
            chord_button_note: None,
            midi_action: None,
            map,
            mapped,
            map_events,
            map_mode: false,
            map_chosen: None,
            map_rects: [None; midimap::COUNT],
            mapped_keys: HashMap::new(),
            mapped_hold: false,
            mapped_step: None,
            mapped_chords: [None; midimap::CHORDS],
            mouse_note: None,
            key_notes: HashMap::new(),
            key_pads: [false; 8],
            octave: 0,
            screenshot,
            screenshot_dialog,
            screenshot_idle,
            screenshot_map,
            frame: 0,
        };

        // Pick up where the last session left off. Screenshot runs always start clean.
        if app.screenshot.is_none() {
            if let Some(session) = presets::load_session() {
                app.params = session.params;
                app.tempo = session.tempo;
                app.progression = session.progression.as_deref().and_then(progression_index);
                app.rhythm = session.rhythm.as_deref().and_then(rhythm_index).unwrap_or(0);
                app.current = session.preset.map(|name| Current { name, user: session.preset_is_user });
                app.loaded = app.current_preset().map(|p| p.params).unwrap_or(session.params);
                if app.current_preset().is_none() {
                    app.current = None;
                }
            }
        }

        app
    }

    fn send(&self, msg: Msg) {
        let _ = self.messages.send(msg);
    }

    /// Sends the settings to the engine if they have changed.
    fn send_params(&mut self) {
        if self.sent_params != Some(self.params) {
            self.params = self.params.sanitised();
            self.send(Msg::Params(self.params));
            self.sent_params = Some(self.params);
        }
    }

    fn say(&mut self, text: impl Into<String>) {
        self.status = Some((text.into(), Instant::now()));
    }

    // ---------------------------------------------------------------- presets

    fn current_preset(&self) -> Option<&Preset> {
        let current = self.current.as_ref()?;
        let list = if current.user { &self.user } else { &self.factory };
        list.iter().find(|p| p.name == current.name)
    }

    fn is_modified(&self) -> bool {
        self.current.is_some() && self.params != self.loaded
    }

    fn apply(&mut self, preset: Preset, user: bool) {
        self.params = preset.params;
        self.loaded = preset.params;
        self.current = Some(Current { name: preset.name, user });
    }

    /// Steps through factory presets, then the user's, wrapping round.
    fn step_preset(&mut self, direction: i32) {
        let all: Vec<(bool, &Preset)> =
            self.factory.iter().map(|p| (false, p)).chain(self.user.iter().map(|p| (true, p))).collect();
        if all.is_empty() {
            return;
        }

        let position = self
            .current
            .as_ref()
            .and_then(|current| all.iter().position(|(user, p)| *user == current.user && p.name == current.name));
        let next = match position {
            Some(i) => (i as i32 + direction).rem_euclid(all.len() as i32) as usize,
            None => 0,
        };
        let (user, preset) = (all[next].0, all[next].1.clone());
        self.apply(preset, user);
    }

    fn reload_user_presets(&mut self) {
        self.user = presets::user_dir().map(|dir| presets::load_dir(&dir)).unwrap_or_default();
    }

    fn save_as(&mut self, name: &str) {
        let name = name.trim();
        if name.is_empty() {
            return;
        }
        let Some(dir) = presets::user_dir() else {
            self.say("Could not find a folder to save presets in");
            return;
        };

        // Saving over an existing preset keeps that preset's exact name.
        let name = self.user.iter().find(|p| p.name.eq_ignore_ascii_case(name)).map_or(name, |p| p.name.as_str());
        let preset = Preset { name: name.to_string(), params: self.params };

        match presets::save(&dir, &preset) {
            Ok(path) => {
                self.reload_user_presets();
                self.loaded = preset.params;
                self.current = Some(Current { name: preset.name, user: true });
                self.say(format!("Saved to {}", path.display()));
            }
            Err(e) => self.say(format!("Could not save the preset: {e}")),
        }
    }

    fn delete_current(&mut self) {
        let Some(current) = self.current.clone().filter(|c| c.user) else { return };
        let Some(dir) = presets::user_dir() else { return };

        match presets::delete(&dir, &current.name) {
            Ok(()) => {
                self.reload_user_presets();
                self.current = None;
                self.say(format!("Deleted \"{}\"", current.name));
            }
            Err(e) => self.say(format!("Could not delete the preset: {e}")),
        }
    }

    // ---------------------------------------------------------------- mapping

    /// After a change to the mappings: tell the MIDI threads and save the file.
    fn map_changed(&mut self) {
        if let Ok(mut router) = self.mapped.router.lock() {
            router.set_map(&self.map);
        }
        if self.screenshot.is_some() {
            return;
        }
        let saved = midimap::file_path().ok_or_else(|| "no documents folder".to_string()).and_then(|path| self.map.save(&path).map_err(|e| e.to_string()));
        if let Err(error) = saved {
            self.say(format!("Could not save the mappings: {error}"));
        }
    }

    /// Chooses the control to map; the next pad, knob or key is its mapping. `None` for none.
    fn choose_map_target(&mut self, target: Option<usize>) {
        self.map_chosen = target.filter(|_| self.map_mode);
        if let Ok(mut router) = self.mapped.router.lock() {
            router.learning = self.map_chosen.map(midimap::is_knob);
        }
    }

    fn set_map_mode(&mut self, on: bool) {
        self.map_mode = on;
        self.choose_map_target(None);
        self.release_mapped();
    }

    /// Lets go of what mapped typing keys hold. Pads are left alone: they work
    /// whether or not the window has the keyboard.
    fn release_mapped_keys(&mut self) {
        let targets: Vec<usize> = self.mapped_keys.drain().map(|(_, target)| target).collect();
        for target in targets {
            self.trigger_mapped(target, false, 0);
        }
    }

    /// Lets go of everything held through a mapping.
    fn release_mapped(&mut self) {
        self.release_mapped_keys();
        self.mapped_hold = false;
        self.mapped_step = None;
        for index in 0..midimap::CHORDS {
            if let Some(note) = self.mapped_chords[index].take() {
                self.send(Msg::Key(KeyEvent::Up { note }));
            }
        }
    }

    /// A mapped control pressed or let go: it does what clicking the control does.
    fn trigger_mapped(&mut self, target: usize, down: bool, velocity: u8) {
        use midimap::*;

        match target {
            PLAY => {
                if down {
                    self.toggle_playing();
                }
            }
            // The HOLD button and the progression's chords are held as the mouse holds them.
            HOLD => self.mapped_hold = down,
            t if (FIRST_STEP..FIRST_STEP + STEPS).contains(&t) => {
                let index = t - FIRST_STEP;
                if down {
                    self.mapped_step = Some(index);
                } else if self.mapped_step == Some(index) {
                    self.mapped_step = None; // only the one pressed last is let go
                }
            }
            t if (FIRST_CHORD..FIRST_CHORD + CHORDS).contains(&t) => {
                let index = t - FIRST_CHORD;
                if let Some(note) = self.mapped_chords[index].take() {
                    self.send(Msg::Key(KeyEvent::Up { note }));
                }
                if down {
                    // The key's chords need key lock, and need it before the key goes down.
                    self.params.key_lock = true;
                    self.send_params();
                    let note = chords_in_key(self.params.key_root, self.params.scale)[index].note;
                    self.mapped_chords[index] = Some(note);
                    self.send(Msg::Key(KeyEvent::Down { note, velocity: velocity.clamp(1, 127) }));
                }
            }
            t if (FIRST_PAD..FIRST_PAD + PADS).contains(&t) && down => {
                let index = t - FIRST_PAD;
                if index < 4 {
                    // The lit chord type again returns to Auto.
                    let lit = self.params.quality == PAD_QUALITIES[index];
                    self.params.quality = if lit { Quality::Auto } else { PAD_QUALITIES[index] };
                } else {
                    let extension = self.extension_mut(index);
                    *extension = !*extension;
                }
            }
            t if (FIRST_MODE..FIRST_MODE + MODES).contains(&t) && down => self.params.mode = PlayMode::ALL[t - FIRST_MODE],
            PRESET_PREVIOUS if down => self.step_preset(-1),
            PRESET_NEXT if down => self.step_preset(1),
            _ => {}
        }
    }

    /// A mapped knob turned to somewhere from 0 to 1.
    fn turn_mapped(&mut self, target: usize, value: f32) {
        let value = value.clamp(0.0, 1.0);
        let bipolar = value * 2.0 - 1.0;
        let p = &mut self.params;

        match target.wrapping_sub(midimap::FIRST_KNOB) {
            0 => p.voicing = value,
            1 => p.tone = bipolar,
            2 => p.attack = bipolar,
            3 => p.release = bipolar,
            4 => p.chorus = value,
            5 => p.delay = value,
            6 => p.reverb = value,
            7 => p.volume_db = -36.0 + value * 42.0,
            _ => {}
        }
    }

    /// What the mapped pads and knobs have sent since the last frame.
    fn handle_map_events(&mut self) {
        while let Ok(event) = self.map_events.try_recv() {
            match event {
                MapEvent::Learned(source) => {
                    if let Some(target) = self.map_chosen {
                        if self.map.midi(target) != Some(source) && self.map.set(target, source) {
                            self.map_changed();
                        }
                    }
                }
                MapEvent::Press { target, down, velocity } => self.trigger_mapped(target, down, velocity),
                MapEvent::Turn { target, value } => self.turn_mapped(target, value),
            }
        }
    }

    /// MAP mode: marks every control that can be mapped, shows what each is mapped
    /// to, and takes the clicks meant for them. Drawn last, so it lies on top.
    fn map_overlay(&mut self, ui: &mut egui::Ui) {
        let painter = ui.painter().clone();
        let mut clicked = None;
        let mut cleared = None;

        for target in 0..midimap::COUNT {
            let Some(rect) = self.map_rects[target] else { continue };
            let response = ui.interact(rect, ui.id().with(("map", target)), Sense::click_and_drag());
            if response.secondary_clicked() {
                cleared = Some(target);
            } else if response.clicked() || response.drag_started() {
                clicked = Some(target);
            }

            let chosen = self.map_chosen == Some(target);
            let colour = if chosen { CORAL } else { TEAL };
            painter.rect_filled(rect, Rounding::same(6.0), colour.gamma_multiply(if chosen { 0.4 } else { 0.22 }));
            painter.rect_stroke(rect.shrink(0.75), Rounding::same(6.0), stroke(if chosen { 2.0 } else { 1.5 }, colour.gamma_multiply(if chosen { 1.0 } else { 0.75 })));
        }

        // What each is mapped to, on a tag across its top edge.
        let window = Rect::from_min_size(Pos2::ZERO, Vec2::from(WINDOW_SIZE)).shrink(2.0);
        for target in 0..midimap::COUNT {
            let Some(rect) = self.map_rects[target] else { continue };
            let chosen = self.map_chosen == Some(target);
            let mut text = self.map.text(target);
            if text.is_empty() {
                if !chosen {
                    continue;
                }
                text = "?".into();
            }

            let (fill, edge, ink) = if chosen { (CORAL, CORAL, BACKGROUND) } else { (BACKGROUND, TEAL, TEAL) };
            let galley = painter.layout_no_wrap(text, bold(10.5), ink);
            let size = vec2(galley.size().x + 10.0, 16.0);
            let centre = pos2(
                rect.center().x.clamp(window.left() + size.x * 0.5, window.right() - size.x * 0.5),
                (rect.top() + 2.0).clamp(window.top() + 8.0, window.bottom() - 8.0),
            );
            let tag = Rect::from_center_size(centre, size);
            painter.rect_filled(tag, Rounding::same(4.0), fill);
            painter.rect_stroke(tag.shrink(0.5), Rounding::same(4.0), stroke(1.0, edge));
            painter.galley(tag.center() - galley.size() * 0.5, galley, ink);
        }

        if let Some(target) = cleared {
            self.map.clear(target);
            self.map_changed();
        } else if let Some(target) = clicked {
            // Clicking the chosen one again lets it go.
            self.choose_map_target((self.map_chosen != Some(target)).then_some(target));
        }
    }

    // ------------------------------------------------------------------ input

    fn release_computer_keys(&mut self) {
        self.release_mapped_keys();
        let notes: Vec<u8> = self.key_notes.drain().map(|(_, note)| note).collect();
        for note in notes {
            self.send(Msg::Key(KeyEvent::Up { note }));
        }
        for index in 0..8 {
            if std::mem::take(&mut self.key_pads[index]) {
                self.send(Msg::Key(KeyEvent::Pad { index, down: false }));
            }
        }
        // Space held when the window lost the keyboard: its release will not arrive.
        if self.space.let_go(self.hold_down) {
            self.playing = false;
        }
    }

    /// Computer keyboard: A to L and the row above play notes, 1 to 8 hold the pads, Z and X shift octave.
    fn handle_computer_keys(&mut self, ctx: &egui::Context) {
        if !ctx.input(|i| i.focused) {
            self.release_computer_keys();
            return;
        }

        let typing = ctx.wants_keyboard_input();
        let events = ctx.input(|i| i.events.clone());

        for event in events {
            let egui::Event::Key { key, pressed, repeat, modifiers, .. } = event else { continue };
            if repeat {
                continue;
            }

            if !pressed {
                if let Some(target) = self.mapped_keys.remove(&key) {
                    self.trigger_mapped(target, false, 0);
                    continue;
                }
                if let Some(note) = self.key_notes.remove(&key) {
                    self.send(Msg::Key(KeyEvent::Up { note }));
                }
                if let Some(index) = pad_for_key(key) {
                    if std::mem::take(&mut self.key_pads[index]) {
                        self.send(Msg::Key(KeyEvent::Pad { index, down: false }));
                    }
                }
                if key == Key::Space && self.space.release(Instant::now(), self.hold_down) {
                    self.playing = false;
                }
                continue;
            }

            if typing || modifiers.any() {
                continue;
            }

            // MAP mode: a key typed while a control is chosen is its mapping. Nothing plays meanwhile.
            let code = midimap::key_code(key.name());
            if self.map_mode {
                match (key, self.map_chosen, code) {
                    (Key::Escape, _, _) => self.set_map_mode(false),
                    (Key::Delete | Key::Backspace, Some(target), _) => {
                        self.map.clear(target);
                        self.map_changed();
                    }
                    (_, Some(target), Some(code)) if self.map.set(target, Source::Key(code)) => self.map_changed(),
                    _ => {}
                }
                continue;
            }

            // A mapped key works its control in place of what it usually does.
            if let Some(target) = code.and_then(|code| self.map.target_for_key(code)) {
                self.mapped_keys.insert(key, target);
                self.trigger_mapped(target, true, 96);
                continue;
            }

            if let Some(semitone) = semitone_for_key(key) {
                let note = (60 + 12 * self.octave + semitone).clamp(0, 127) as u8;
                self.key_notes.insert(key, note);
                self.send(Msg::Key(KeyEvent::Down { note, velocity: 100 }));
            } else if let Some(index) = pad_for_key(key) {
                self.key_pads[index] = true;
                self.send(Msg::Key(KeyEvent::Pad { index, down: true }));
            } else if key == Key::Space {
                // The mouse comes first: Space does nothing while it holds HOLD or one of the chords.
                if !self.hold_down && self.audition.is_none() {
                    if self.space.press(self.playing, Instant::now()) {
                        self.toggle_playing();
                        if !self.playing {
                            self.space = SpaceKey::default(); // no progression to play
                        }
                    } else {
                        self.playing = false;
                    }
                }
            } else if key == Key::Z {
                self.octave = (self.octave - 1).max(-2);
            } else if key == Key::X {
                self.octave = (self.octave + 1).min(2);
            }
        }
    }

    // --------------------------------------------------------------- painting

    fn header(&mut self, ui: &mut egui::Ui) {
        let painter = ui.painter().clone();
        painter.text(pos2(20.0, 30.0), Align2::LEFT_CENTER, "posy", bold(28.0), TEXT);
        painter.circle_filled(pos2(89.5, 37.5), 3.5, CORAL);
        painter.text(pos2(104.0, 32.0), Align2::LEFT_CENTER, "one-key chords", regular(12.0), MUTED);

        let row = Rect::from_min_size(pos2(16.0, 16.0), vec2(WINDOW_SIZE[0] - 32.0, 28.0));
        let scale_rect = Rect::from_min_max(pos2(row.right() - 150.0, row.top()), row.right_bottom());
        let key_rect = Rect::from_min_size(pos2(scale_rect.left() - 72.0, row.top()), vec2(64.0, 28.0));
        let lock_rect = Rect::from_min_size(pos2(key_rect.left() - 100.0, row.top()), vec2(92.0, 28.0));
        let sound_rect = Rect::from_min_size(pos2(lock_rect.left() - 198.0, row.top()), vec2(170.0, 28.0));

        painter.text(sound_rect.left_center() - vec2(10.0, 0.0), Align2::RIGHT_CENTER, "SOUND", bold(11.0), MUTED);

        // MAP mode: map pads, knobs and typing keys to the controls.
        let map_rect = Rect::from_min_size(pos2(sound_rect.left() - 134.0, row.top() + 1.0), vec2(56.0, 26.0));
        if flat_button(ui, map_rect, "MAP", self.map_mode, true) {
            self.set_map_mode(!self.map_mode);
        }

        let sounds: Vec<(usize, &str)> = SOUNDS.iter().enumerate().map(|(i, s)| (i, s.name)).collect();
        combo(ui, sound_rect, "sound", &mut self.params.sound, &sounds);
        ui.put(lock_rect, egui::Checkbox::new(&mut self.params.key_lock, "Key lock"));
        let keys: Vec<(i32, &str)> = (0..12).map(|pc| (pc, pitch_class_name(pc))).collect();
        combo(ui, key_rect, "key", &mut self.params.key_root, &keys);
        let scales: Vec<(Scale, &str)> = Scale::ALL.iter().map(|&s| (s, s.label())).collect();
        combo(ui, scale_rect, "scale", &mut self.params.scale, &scales);
    }

    fn preset_bar(&mut self, ui: &mut egui::Ui) {
        let painter = ui.painter().clone();
        let top = 62.0;
        let cell = |x: f32, width: f32| Rect::from_min_size(pos2(x, top), vec2(width, 28.0));

        painter.text(pos2(20.0, top + 14.0), Align2::LEFT_CENTER, "PRESET", bold(11.0), MUTED);

        self.map_rects[midimap::PRESET_PREVIOUS] = Some(cell(74.0, 28.0));
        self.map_rects[midimap::PRESET_NEXT] = Some(cell(360.0, 28.0));
        if flat_button(ui, cell(74.0, 28.0), "<", false, true) {
            self.step_preset(-1);
        }

        // The preset list, factory first.
        let title = match &self.current {
            Some(current) if self.is_modified() => format!("{} *", current.name),
            Some(current) => current.name.clone(),
            None => "Unsaved settings".into(),
        };
        let mut chosen: Option<(Preset, bool)> = None;
        let list_rect = cell(106.0, 250.0);
        ui.allocate_new_ui(egui::UiBuilder::new().max_rect(list_rect), |ui| {
            egui::ComboBox::from_id_salt("preset").width(list_rect.width()).height(420.0).selected_text(title).show_ui(
                ui,
                |ui| {
                    ui.label(egui::RichText::new("FACTORY").font(bold(11.0)).color(MUTED));
                    for preset in &self.factory {
                        let selected = self.current.as_ref().is_some_and(|c| !c.user && c.name == preset.name);
                        if ui.selectable_label(selected, &preset.name).clicked() {
                            chosen = Some((preset.clone(), false));
                        }
                    }
                    ui.separator();
                    ui.label(egui::RichText::new("YOURS").font(bold(11.0)).color(MUTED));
                    if self.user.is_empty() {
                        ui.label(egui::RichText::new("None saved yet").color(MUTED));
                    }
                    for preset in &self.user {
                        let selected = self.current.as_ref().is_some_and(|c| c.user && c.name == preset.name);
                        if ui.selectable_label(selected, &preset.name).clicked() {
                            chosen = Some((preset.clone(), true));
                        }
                    }
                },
            );
        });
        if let Some((preset, user)) = chosen {
            self.apply(preset, user);
        }

        if flat_button(ui, cell(360.0, 28.0), ">", false, true) {
            self.step_preset(1);
        }

        let on_user_preset = self.current.as_ref().is_some_and(|c| c.user);

        if flat_button(ui, cell(400.0, 58.0), "Save", false, true) {
            match self.current.clone() {
                // Your own preset: save straight over it.
                Some(current) if current.user => self.save_as(&current.name),
                // A factory preset or nothing loaded: ask for a name.
                other => {
                    let name = other.map(|c| c.name).filter(|n| n != "Init").unwrap_or_default();
                    self.dialog = Dialog::SaveAs { name, focus: true };
                }
            }
        }
        if flat_button(ui, cell(464.0, 74.0), "Save as", false, true) {
            let name = self.current.as_ref().map(|c| c.name.clone()).filter(|n| n != "Init").unwrap_or_default();
            self.dialog = Dialog::SaveAs { name, focus: true };
        }
        if flat_button(ui, cell(544.0, 64.0), "Delete", false, on_user_preset) {
            self.dialog = Dialog::ConfirmDelete;
        }

        painter.text(pos2(836.0, top + 14.0), Align2::RIGHT_CENTER, "TEMPO", bold(11.0), MUTED);
        ui.put(
            cell(844.0, 80.0),
            egui::DragValue::new(&mut self.tempo).range(40.0..=240.0).speed(0.5).fixed_decimals(0).suffix(" bpm"),
        );
    }

    fn chord_panel(&self, ui: &mut egui::Ui, rect: Rect, display: &Display) {
        let painter = ui.painter().clone();
        panel(&painter, rect, Some("NOW PLAYING"));
        let centre_x = rect.center().x;

        if let Some((root, mask)) = display.chord {
            // Shrink long chord names to fit.
            let name = chord_name(root, mask);
            let mut size = 58.0;
            while size > 24.0
                && painter.layout_no_wrap(name.clone(), bold(size), TEXT).size().x > rect.width() - 28.0
            {
                size -= 2.0;
            }
            painter.text(pos2(centre_x, rect.top() + 93.0), Align2::CENTER_CENTER, name, bold(size), TEXT);

            let notes: Vec<String> =
                (0..128).filter(|note| display.sounding & (1u128 << note) != 0).map(note_name).collect();
            painter.text(
                pos2(centre_x, rect.top() + 170.0),
                Align2::CENTER_CENTER,
                notes.join("  "),
                regular(15.0),
                GOLD,
            );
        } else {
            painter.text(pos2(centre_x, rect.top() + 93.0), Align2::CENTER_CENTER, "Play a key", bold(22.0), MUTED);
            // Each line is centred on its own, and short enough for the panel.
            let second = if self.params.keyswitches { "Hold the coloured keys to change it." } else { "Pick the chord type on the pads." };
            painter.text(pos2(centre_x, rect.top() + 150.0), Align2::CENTER_CENTER, "One key plays a whole chord.", regular(13.0), MUTED);
            painter.text(pos2(centre_x, rect.top() + 168.0), Align2::CENTER_CENTER, second, regular(13.0), MUTED);

            let faint = darker(MUTED, 0.2);
            let keys = "Computer keys: A to L play, 1 to 8 hold pads";
            let octave = format!("Z and X change the octave ({:+})", self.octave);
            painter.text(pos2(centre_x, rect.bottom() - 33.0), Align2::CENTER_CENTER, keys, regular(11.0), faint);
            painter.text(pos2(centre_x, rect.bottom() - 18.0), Align2::CENTER_CENTER, octave, regular(11.0), faint);
        }
    }

    fn pad_panel(&mut self, ui: &mut egui::Ui, rect: Rect, display: &Display) {
        panel(ui.painter(), rect, Some("CHORD"));

        let grid = Rect::from_min_max(rect.min + vec2(14.0, 38.0), rect.max - vec2(14.0, 14.0));
        let gap = 10.0;
        let size = vec2((grid.width() - 3.0 * gap) / 4.0, (grid.height() - gap) / 2.0);

        for index in 0..8 {
            let (column, row) = ((index % 4) as f32, (index / 4) as f32);
            let pad_rect =
                Rect::from_min_size(grid.min + vec2(column * (size.x + gap), row * (size.y + gap)), size);
            let held = display.held_pads & (1 << index) != 0;
            let accent = if index < 4 { CORAL } else { TEAL };

            let lit = if index < 4 {
                self.params.quality == PAD_QUALITIES[index]
            } else {
                *self.extension_mut(index)
            };
            let hint = self.params.keyswitches.then_some(PAD_KEY_HINTS[index]);
            self.map_rects[midimap::FIRST_PAD + index] = Some(pad_rect);

            if pad(ui, pad_rect, PAD_LABELS[index], hint, lit, held, accent) {
                if index < 4 {
                    // Clicking the lit chord type again returns to Auto.
                    self.params.quality = if lit { Quality::Auto } else { PAD_QUALITIES[index] };
                } else {
                    *self.extension_mut(index) = !lit;
                }
            }
        }
    }

    fn extension_mut(&mut self, pad_index: usize) -> &mut bool {
        match pad_index {
            4 => &mut self.params.ext_6,
            5 => &mut self.params.ext_min7,
            6 => &mut self.params.ext_maj7,
            _ => &mut self.params.ext_9,
        }
    }

    fn play_panel(&mut self, ui: &mut egui::Ui, rect: Rect) {
        let painter = ui.painter().clone();
        panel(&painter, rect, Some("PLAY"));

        let inner = Rect::from_min_max(rect.min + vec2(14.0, 38.0), rect.max - vec2(14.0, 14.0));
        let third = (inner.width() - 12.0) / 3.0;
        let in_thirds = |i: usize, y: f32, height: f32| {
            Rect::from_min_size(pos2(inner.left() + i as f32 * (third + 6.0), y), vec2(third, height))
        };

        for (i, mode) in PlayMode::ALL.into_iter().enumerate() {
            self.map_rects[midimap::FIRST_MODE + i] = Some(in_thirds(i, inner.top(), 30.0));
            if flat_button(ui, in_thirds(i, inner.top(), 30.0), mode.label(), self.params.mode == mode, true) {
                self.params.mode = mode;
            }
        }

        let y = inner.top() + 40.0;
        match self.params.mode {
            PlayMode::Chord => {
                painter.text(pos2(inner.left() + 4.0, y + 14.0), Align2::LEFT_CENTER, "Notes sound together", regular(12.0), MUTED);
            }
            PlayMode::Strum => {
                painter.text(pos2(inner.left() + 4.0, y + 14.0), Align2::LEFT_CENTER, "Strum time", regular(12.0), MUTED);
                let slider_rect = Rect::from_min_max(pos2(inner.left() + 76.0, y), pos2(inner.right(), y + 28.0));
                ui.allocate_new_ui(egui::UiBuilder::new().max_rect(slider_rect), |ui| {
                    ui.spacing_mut().slider_width = slider_rect.width() - 64.0;
                    ui.add(egui::Slider::new(&mut self.params.strum_ms, 5.0..=150.0).fixed_decimals(0).suffix(" ms"));
                });
            }
            PlayMode::Arp => {
                let patterns: Vec<(ArpPattern, &str)> = ArpPattern::ALL.iter().map(|&p| (p, p.label())).collect();
                combo(ui, in_thirds(0, y, 28.0), "arp-pattern", &mut self.params.arp_pattern, &patterns);
                let rates: Vec<(ArpRate, &str)> = ArpRate::ALL.iter().map(|&r| (r, r.label())).collect();
                combo(ui, in_thirds(1, y, 28.0), "arp-rate", &mut self.params.arp_rate, &rates);
                combo(ui, in_thirds(2, y, 28.0), "arp-oct", &mut self.params.arp_octaves, &[(1, "1 oct"), (2, "2 oct"), (3, "3 oct")]);
            }
        }

        let y = y + 40.0;
        painter.text(pos2(inner.left() + 4.0, y + 8.0), Align2::LEFT_CENTER, "VOICING", bold(11.0), MUTED);
        let half = (inner.width() - 6.0) / 2.0;
        let modes: Vec<(VoicingMode, &str)> = VoicingMode::ALL.iter().map(|&m| (m, m.label())).collect();
        combo(ui, Rect::from_min_size(pos2(inner.left(), y + 16.0), vec2(half, 28.0)), "voicing-mode", &mut self.params.voicing_mode, &modes);
        let spreads: Vec<(Spread, &str)> = Spread::ALL.iter().map(|&s| (s, s.label())).collect();
        combo(ui, Rect::from_min_size(pos2(inner.left() + half + 6.0, y + 16.0), vec2(half, 28.0)), "spread", &mut self.params.spread, &spreads);

        let y = y + 56.0;
        ui.put(Rect::from_min_size(pos2(inner.left(), y), vec2(half, 24.0)), egui::Checkbox::new(&mut self.params.bass, "Bass note"));
        ui.put(
            Rect::from_min_size(pos2(inner.left() + half + 6.0, y), vec2(half, 24.0)),
            egui::Checkbox::new(&mut self.params.keyswitches, "Keyswitches"),
        );
    }

    fn knob_panel(&mut self, ui: &mut egui::Ui, rect: Rect) {
        panel(ui.painter(), rect, None);

        let percent = |v: f32| format!("{:.0} %", v * 100.0);
        let trim = |v: f32| format!("{:+.0}", v * 100.0);
        let decibels = |v: f32| format!("{v:.1} dB");
        let defaults = Params::default();
        let row = rect.shrink2(vec2(10.0, 8.0));
        let width = row.width() / midimap::KNOBS as f32;
        for i in 0..midimap::KNOBS {
            let cell = Rect::from_min_size(pos2(row.left() + i as f32 * width, row.top()), vec2(width, row.height()));
            self.map_rects[midimap::FIRST_KNOB + i] = Some(cell.shrink2(vec2(6.0, 0.0)));
        }
        let p = &mut self.params;

        type Format = dyn Fn(f32) -> String;
        let knobs: [(&str, &mut f32, std::ops::RangeInclusive<f32>, f32, bool, &Format); 8] = [
            ("Voicing", &mut p.voicing, 0.0..=1.0, defaults.voicing, false, &percent),
            ("Tone", &mut p.tone, -1.0..=1.0, defaults.tone, true, &trim),
            ("Attack", &mut p.attack, -1.0..=1.0, defaults.attack, true, &trim),
            ("Release", &mut p.release, -1.0..=1.0, defaults.release, true, &trim),
            ("Chorus", &mut p.chorus, 0.0..=1.0, defaults.chorus, false, &percent),
            ("Delay", &mut p.delay, 0.0..=1.0, defaults.delay, false, &percent),
            ("Reverb", &mut p.reverb, 0.0..=1.0, defaults.reverb, false, &percent),
            ("Volume", &mut p.volume_db, -36.0..=6.0, defaults.volume_db, false, &decibels),
        ];

        for (i, (label, value, range, default, bipolar, format)) in knobs.into_iter().enumerate() {
            let cell = Rect::from_min_size(pos2(row.left() + i as f32 * width, row.top()), vec2(width, row.height()));
            knob(ui, cell.shrink2(vec2(6.0, 0.0)), label, value, range, default, bipolar, format);
        }
    }

    fn keyboard(&mut self, ui: &mut egui::Ui, rect: Rect, display: &Display) {
        let painter = ui.painter().with_clip_rect(rect);
        let white_count = (FIRST_KEY..=LAST_KEY).filter(|&n| !is_black_key(n)).count() as f32;
        let white_width = rect.width() / white_count;
        let black_size = vec2(white_width * 0.62, rect.height() * 0.62);

        // Where each key sits.
        let mut keys: Vec<(u8, Rect)> = Vec::with_capacity((LAST_KEY - FIRST_KEY + 1) as usize);
        let mut white_index = 0.0;
        for note in FIRST_KEY..=LAST_KEY {
            if is_black_key(note) {
                let centre = rect.left() + white_index * white_width;
                keys.push((note, Rect::from_min_size(pos2(centre - black_size.x / 2.0, rect.top()), black_size)));
            } else {
                let left = rect.left() + white_index * white_width;
                keys.push((note, Rect::from_min_size(pos2(left, rect.top()), vec2(white_width, rect.height()))));
                white_index += 1.0;
            }
        }

        // Mouse: press and drag across keys. Lower on the key is louder.
        let response = ui.interact(rect, ui.id().with("keyboard"), Sense::click_and_drag());
        let pointer = response.interact_pointer_pos().filter(|_| response.is_pointer_button_down_on());
        let under_pointer = pointer.and_then(|pos| {
            keys.iter()
                .filter(|(note, key_rect)| is_black_key(*note) && key_rect.contains(pos))
                .chain(keys.iter().filter(|(note, key_rect)| !is_black_key(*note) && key_rect.contains(pos)))
                .map(|(note, key_rect)| (*note, ((pos.y - key_rect.top()) / key_rect.height()).clamp(0.0, 1.0)))
                .next()
        });

        if under_pointer.map(|(note, _)| note) != self.mouse_note {
            if let Some(note) = self.mouse_note.take() {
                self.send(Msg::Key(KeyEvent::Up { note }));
            }
            if let Some((note, height)) = under_pointer {
                self.mouse_note = Some(note);
                self.send(Msg::Key(KeyEvent::Down { note, velocity: (50.0 + 77.0 * height) as u8 }));
            }
        }

        // With key lock on, a dot marks each key that belongs to the key; the tonic's is coral.
        let (key_lock, key_root, scale_steps) = (self.params.key_lock, self.params.key_root, self.params.scale.steps());
        let scale_dot = |note: u8| -> Option<Color32> {
            let above_tonic = (i32::from(note) - key_root).rem_euclid(12);
            (key_lock && scale_steps.contains(&above_tonic)).then_some(if above_tonic == 0 { CORAL } else { mix(TEAL, BACKGROUND, 0.15) })
        };

        let keyswitches = self.params.keyswitches;
        let sounding = |note: u8| display.sounding & (1u128 << note) != 0;
        let key_held = |note: u8| display.held_keys & (1u128 << note) != 0;

        for &(note, key_rect) in keys.iter().filter(|(note, _)| !is_black_key(*note)) {
            let switch = if keyswitches { keyswitch_index(note) } else { None };
            let fill = match switch {
                Some(index) => {
                    let accent = if index < 4 { CORAL } else { TEAL };
                    if display.held_pads & (1 << index) != 0 {
                        accent
                    } else {
                        mix(accent, TEXT, 0.6)
                    }
                }
                None if sounding(note) => GOLD,
                None if key_held(note) => darker(TEXT, 0.25),
                None => TEXT,
            };

            let shape = Rect::from_min_max(key_rect.min - vec2(0.0, 4.0), key_rect.max - vec2(1.0, 0.0));
            painter.rect_filled(shape, Rounding::same(3.0), fill);

            if switch.is_none() {
                if let Some(colour) = scale_dot(note) {
                    painter.circle_filled(pos2(key_rect.center().x - 0.5, key_rect.bottom() - 24.0), 2.5, colour);
                }
            }

            let label_pos = pos2(key_rect.center().x - 0.5, key_rect.bottom() - 9.0);
            if let Some(index) = switch {
                painter.text(label_pos, Align2::CENTER_CENTER, PAD_LABELS[index], bold(10.5), BACKGROUND);
            } else if note % 12 == 0 {
                painter.text(label_pos, Align2::CENTER_CENTER, note_name(note as i32), regular(10.0), mix(TEXT, BACKGROUND, 0.45));
            }
        }

        for &(note, key_rect) in keys.iter().filter(|(note, _)| is_black_key(*note)) {
            let unused = keyswitches && (KEYSWITCH_LOW..=KEYSWITCH_HIGH).contains(&note);
            let fill = if unused {
                Color32::from_rgb(0x4a, 0x4e, 0x5a)
            } else if sounding(note) {
                darker(GOLD, 0.25)
            } else if key_held(note) {
                MUTED
            } else {
                BACKGROUND
            };
            let shape = Rect::from_min_max(key_rect.min - vec2(0.0, 4.0), key_rect.max);
            painter.rect_filled(shape, Rounding::same(2.5), fill);
            if !unused {
                if let Some(colour) = scale_dot(note) {
                    painter.circle_filled(pos2(key_rect.center().x, key_rect.bottom() - 9.0), 2.5, colour);
                }
            }
        }
    }

    // ---------------------------------------------------------------- the key

    fn toggle_playing(&mut self) {
        self.playing = !self.playing && self.progression.is_some();
        if self.playing {
            // A progression is its key's own chords, so it plays with key lock on.
            self.params.key_lock = true;
        }
    }

    /// Holds one chord of the progression, or lets go. Holding one stops the progression.
    fn set_audition(&mut self, wanted: Option<(usize, u8, u32)>) {
        if wanted == self.audition {
            return;
        }
        if wanted.is_some() {
            self.playing = false;
            // A progression is its key's own chords.
            self.params.key_lock = true;
        }
        self.audition = wanted;
        self.send(Msg::Audition(wanted.map(|(_, note, extensions)| (note, extensions))));
    }

    /// Writes the chosen progression, in the current key and voicing, as a MIDI
    /// file in Documents / Posy / MIDI. A DAW names the clip after the file.
    fn write_progression_midi(&self) -> Option<PathBuf> {
        let progression = &PROGRESSIONS[self.progression?];
        let spec = self.params.perform_settings().spec;
        let rhythm = &RHYTHMS[self.rhythm];
        let name = progression.clip_name(spec.key_root, spec.scale, rhythm);
        let dir = crate::presets::midi_dir()?;
        std::fs::create_dir_all(&dir).ok()?;
        let path = dir.join(format!("{name}.mid"));
        std::fs::write(&path, midi_file(&progression.clip(&spec, rhythm), &name)).ok()?;
        Some(path)
    }

    /// Hands the progression's MIDI file to the system to drag into a DAW, or shows it in its folder.
    fn export_midi(&mut self, action: MidiAction, ctx: &egui::Context, frame: &eframe::Frame) {
        let Some(path) = self.write_progression_midi() else {
            self.say("Could not write the MIDI file");
            return;
        };
        let name = path.file_name().map(|name| name.to_string_lossy().into_owned()).unwrap_or_default();

        match action {
            MidiAction::Drag => {
                // The system takes the mouse over from here until the drop.
                ctx.stop_dragging();
                match drag_out(frame, &path) {
                    Ok(()) => self.say(format!("{name} is in Documents / Posy / MIDI")),
                    Err(error) => self.say(format!("Could not start the drag: {error}")),
                }
            }
            MidiAction::Reveal => {
                reveal(&path);
                self.say(format!("Saved {name}"));
            }
        }
    }

    /// Keeps the audio thread's copy of the progression in step with the key and the choice here.
    fn sync_progression(&mut self) {
        // Major keys and minor keys have their own progressions.
        if self.progression.is_some_and(|index| PROGRESSIONS[index].minor != is_minor(self.params.scale)) {
            self.progression = None;
        }
        if self.progression.is_none() {
            self.playing = false;
        }

        let wanted = match (self.playing, self.progression) {
            (true, Some(index)) => Some(PROGRESSIONS[index].steps(self.params.key_root, self.params.scale)),
            _ => None,
        };
        if self.rhythm != self.sent_rhythm {
            self.send(Msg::Rhythm(self.rhythm));
            self.sent_rhythm = self.rhythm;
        }
        if wanted != self.sent_progression {
            self.send(Msg::Progression(wanted));
            self.sent_progression = wanted;
        }
    }

    /// The circle of fifths. Click a major or minor chord to make it the key.
    fn key_panel(&mut self, ui: &mut egui::Ui, rect: Rect, display: &Display) {
        let painter = ui.painter().clone();
        panel(&painter, rect, Some("KEY"));

        let (key_root, scale) = (self.params.key_root, self.params.scale);
        let key_name = format!("{} {}", pitch_class_name(key_root), scale.label().to_lowercase());
        painter.text(rect.right_top() + vec2(-14.0, 18.0), Align2::RIGHT_CENTER, key_name, regular(12.0), TEXT);

        let outer_radius = RINGS[0].2;
        let centre = pos2(rect.center().x, rect.top() + 36.0 + outer_radius);

        // What lights up: the chords of the key, those in the chosen progression, the tonic, and what is sounding.
        let place = |chord: &crate::key::KeyChord| circle_place(chord.root, chord.triad);
        let in_key = chords_in_key(key_root, scale);
        let fits: Vec<(Ring, usize)> = in_key.iter().filter_map(place).collect();
        let tonic = place(&in_key[0]);
        let in_progression: Vec<(Ring, usize)> = self
            .progression
            .map(|index| PROGRESSIONS[index].chords(key_root, scale).iter().filter_map(place).collect())
            .unwrap_or_default();
        let sounding = display.chord.and_then(|(root, mask)| circle_place(root, Triad::from_intervals(mask)?));

        let place_at = |pos: Pos2| -> Option<(Ring, usize)> {
            let offset = pos - centre;
            let radius = offset.length();
            let ring = RINGS.iter().find(|(_, inner, outer)| (*inner..=*outer).contains(&radius))?.0;
            let turn = offset.x.atan2(-offset.y) / TAU; // clockwise from twelve o'clock
            Some((ring, ((turn * 12.0).round() as i32).rem_euclid(12) as usize))
        };

        let response = ui.interact(Rect::from_center_size(centre, Vec2::splat(outer_radius * 2.0)), ui.id().with("circle"), Sense::click());
        let hovered = response.hover_pos().and_then(place_at).filter(|(ring, _)| *ring != Ring::Dim);
        if hovered.is_some() {
            ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
        }
        if response.clicked() {
            if let Some((ring, position)) = hovered {
                self.params.key_root = circle_root(ring, position);
                self.params.scale = if ring == Ring::Major { Scale::Major } else { Scale::Minor };
                self.params.key_lock = true;
            }
        }

        for (ring, inner, outer) in RINGS {
            let middle = (inner + outer) / 2.0;
            let half_sweep = TAU / 24.0 - 1.0 / middle; // leaves a small gap between neighbours

            for position in 0..12 {
                let here = Some((ring, position));
                let lit = fits.contains(&(ring, position));
                let (fill, text) = if sounding == here {
                    (GOLD, BACKGROUND)
                } else if tonic == here {
                    (CORAL, BACKGROUND)
                } else if in_progression.contains(&(ring, position)) {
                    (TEAL, BACKGROUND)
                } else if lit {
                    (mix(PAD, TEAL, 0.38), TEXT)
                } else if ring == Ring::Dim {
                    (mix(PANEL, PAD, 0.55), MUTED)
                } else {
                    (PAD, MUTED)
                };
                let fill = if hovered == here { brighter(fill, 0.12) } else { fill };

                let angle = position as f32 * TAU / 12.0;
                painter.add(Shape::line(arc(centre, middle, angle - half_sweep, angle + half_sweep), stroke(outer - inner, fill)));

                let (triad, font) = match ring {
                    Ring::Major => (Triad::Major, bold(13.0)),
                    Ring::Minor => (Triad::Minor, bold(11.0)),
                    Ring::Dim => (Triad::Dim, regular(9.5)),
                };
                // The diminished ring is small, so it only names the chords that matter.
                if ring != Ring::Dim || lit || sounding == here {
                    let name = triad_name(circle_root(ring, position), triad);
                    painter.text(on_circle(centre, middle, angle), Align2::CENTER_CENTER, name, font, text);
                }
            }
        }
    }

    /// The seven chords of the key as buttons, and the progression list with its player.
    fn progression_panel(&mut self, ui: &mut egui::Ui, rect: Rect, display: &Display) {
        let painter = ui.painter().clone();
        panel(&painter, rect, Some("CHORDS IN KEY"));

        let inner = Rect::from_min_max(rect.min + vec2(14.0, 34.0), rect.max - vec2(14.0, 12.0));
        let (key_root, scale) = (self.params.key_root, self.params.scale);
        let in_key = chords_in_key(key_root, scale);
        let sounding = display.chord.and_then(|(root, mask)| Some((root, Triad::from_intervals(mask)?)));
        let chosen = self.progression.map(|index| &PROGRESSIONS[index]);
        let gap = 4.0;

        // One button per chord: hold it to hear the chord.
        let width = (inner.width() - 6.0 * gap) / 7.0;
        let mut pressed = None;
        for (index, chord) in in_key.iter().enumerate() {
            let cell = Rect::from_min_size(pos2(inner.left() + index as f32 * (width + gap), inner.top()), vec2(width, 42.0));
            self.map_rects[midimap::FIRST_CHORD + index] = Some(cell);
            let response = ui.interact(cell, ui.id().with(("in-key", index)), Sense::click_and_drag());
            if response.is_pointer_button_down_on() {
                pressed = Some(chord.note);
            }

            let lit = sounding == Some((chord.root, chord.triad));
            let fill = if lit {
                GOLD
            } else if response.hovered() {
                brighter(PAD, 0.1)
            } else {
                PAD
            };
            painter.rect_filled(cell, Rounding::same(7.0), fill);
            if !lit && chosen.is_some_and(|p| p.degrees.contains(&(index as u8))) {
                painter.rect_stroke(cell.shrink(0.75), Rounding::same(7.0), stroke(1.5, TEAL));
            }

            let x = cell.center().x;
            let numeral_colour = if lit { mix(BACKGROUND, GOLD, 0.3) } else { MUTED };
            painter.text(pos2(x, cell.top() + 12.0), Align2::CENTER_CENTER, chord.numeral(), regular(10.0), numeral_colour);
            painter.text(pos2(x, cell.top() + 28.0), Align2::CENTER_CENTER, chord.name(), bold(12.5), if lit { BACKGROUND } else { TEXT });
        }

        if pressed != self.chord_button_note {
            if let Some(note) = self.chord_button_note.take() {
                self.send(Msg::Key(KeyEvent::Up { note }));
            }
            if let Some(note) = pressed {
                self.params.key_lock = true;
                self.chord_button_note = Some(note);
                self.send(Msg::Key(KeyEvent::Down { note, velocity: 96 }));
            }
        }

        // The progression list, by genre, with its MIDI handle and play button.
        let top = inner.top() + 50.0;
        let list = Rect::from_min_size(pos2(inner.left(), top), vec2(inner.width() - 108.0, 28.0));
        let selected = self.progression.map_or("No progression".to_string(), |index| PROGRESSIONS[index].label(scale));
        let minor = is_minor(scale);
        ui.allocate_new_ui(egui::UiBuilder::new().max_rect(list), |ui| {
            egui::ComboBox::from_id_salt("progression").width(list.width()).height(430.0).truncate().selected_text(selected).show_ui(ui, |ui| {
                ui.selectable_value(&mut self.progression, None, "No progression");
                for genre in GENRES {
                    ui.add_space(5.0);
                    ui.label(egui::RichText::new(genre.to_uppercase()).font(bold(10.5)).color(MUTED));
                    let mut listed = false;
                    for (index, progression) in PROGRESSIONS.iter().enumerate().filter(|(_, p)| p.genre == genre && p.minor == minor) {
                        ui.selectable_value(&mut self.progression, Some(index), progression.label(scale));
                        listed = true;
                    }
                    if !listed {
                        // Say why a genre is empty rather than leave it out.
                        let note = if minor { "Major keys only" } else { "Minor keys only" };
                        ui.label(egui::RichText::new(note).color(darker(MUTED, 0.25)));
                    }
                }
            });
        });

        // Drag this into a DAW to drop the chords there as a MIDI clip; a click shows the file.
        let handle = Rect::from_min_size(pos2(inner.right() - 104.0, top), vec2(32.0, 28.0));
        let can_drag = self.progression.is_some();
        let response = ui.interact(handle, ui.id().with("midi"), if can_drag { Sense::click_and_drag() } else { Sense::hover() });
        let response = response.on_hover_text("Drag onto a track in your DAW to drop these chords there as a MIDI clip.\nClick to show the file.");
        let response = if can_drag { response.on_hover_cursor(egui::CursorIcon::Grab) } else { response };
        painter.rect_filled(handle, Rounding::same(7.0), if can_drag && response.hovered() { brighter(PAD, 0.1) } else { PAD });
        let faded = darker(MUTED, 0.35);
        for row in 0..2 {
            for column in -1..=1 {
                let dot = pos2(handle.center().x + column as f32 * 5.0, handle.top() + 7.0 + row as f32 * 4.5);
                painter.circle_filled(dot, 1.2, if can_drag { TEAL } else { faded });
            }
        }
        painter.text(pos2(handle.center().x, handle.top() + 20.5), Align2::CENTER_CENTER, "MIDI", bold(9.5), if can_drag { TEXT } else { faded });
        if can_drag && response.drag_started() {
            self.midi_action = Some(MidiAction::Drag);
        } else if can_drag && response.clicked() {
            self.midi_action = Some(MidiAction::Reveal);
        }

        // Hold to play: the progression plays from its first chord while this is down.
        let can_play = self.progression.is_some();
        let hold = Rect::from_min_size(pos2(inner.right() - 68.0, top), vec2(32.0, 28.0));
        let response = ui.interact(hold, ui.id().with("hold"), if can_play { Sense::click_and_drag() } else { Sense::hover() });
        let response = response.on_hover_text("Hold to play the progression. Let go to stop.\nHolding Space does the same; a tap of Space starts or stops it.");
        self.map_rects[midimap::HOLD] = Some(hold);
        // A pad or key mapped to it holds it as the mouse does.
        let down = can_play && (response.is_pointer_button_down_on() || self.mapped_hold);
        if down != self.hold_down {
            self.hold_down = down;
            if down && !self.playing {
                self.toggle_playing();
            } else if !down && self.space.mouse_release_stops() {
                self.playing = false;
            }
        }
        // Lit while it is held, by the mouse or by Space.
        let down = down || (self.playing && self.space.holding(Instant::now()));
        let fill = if down { CORAL } else { PAD };
        painter.rect_filled(hold, Rounding::same(7.0), if can_play && !down && response.hovered() { brighter(fill, 0.1) } else { fill });
        let faded = darker(MUTED, 0.35);
        let (glyph, label) = if down {
            (BACKGROUND, BACKGROUND)
        } else if can_play {
            (TEAL, TEXT)
        } else {
            (faded, faded)
        };
        let tip = pos2(hold.center().x, hold.top() + 9.5);
        let triangle = vec![tip + vec2(-3.0, -4.5), tip + vec2(-3.0, 4.5), tip + vec2(4.5, 0.0)];
        painter.add(Shape::convex_polygon(triangle, glyph, Stroke::NONE));
        painter.text(pos2(hold.center().x, hold.top() + 20.5), Align2::CENTER_CENTER, "HOLD", bold(9.5), label);

        let play = Rect::from_min_size(pos2(inner.right() - 32.0, top), vec2(32.0, 28.0));
        self.map_rects[midimap::PLAY] = Some(play);
        let response = ui.interact(play, ui.id().with("play"), if can_play { Sense::click() } else { Sense::hover() });
        let fill = if self.playing { CORAL } else { PAD };
        let fill = if can_play && response.hovered() { brighter(fill, 0.1) } else { fill };
        let icon = if self.playing {
            BACKGROUND
        } else if can_play {
            TEXT
        } else {
            darker(MUTED, 0.35)
        };
        painter.rect_filled(play, Rounding::same(7.0), fill);
        let middle = play.center();
        if self.playing {
            painter.rect_filled(Rect::from_center_size(middle, Vec2::splat(10.0)), Rounding::same(1.5), icon);
        } else {
            let triangle = vec![middle + vec2(-4.0, -6.5), middle + vec2(-4.0, 6.5), middle + vec2(7.0, 0.0)];
            painter.add(Shape::convex_polygon(triangle, icon, Stroke::NONE));
        }
        if can_play && response.clicked() {
            self.toggle_playing();
        }

        // The rhythm the progression is played in, by group, and its hits across one bar of sixteen steps.
        let top = top + 34.0;
        let list = Rect::from_min_size(pos2(inner.left(), top), vec2(118.0, 28.0));
        ui.allocate_new_ui(egui::UiBuilder::new().max_rect(list), |ui| {
            egui::ComboBox::from_id_salt("rhythm").width(list.width()).height(430.0).truncate().selected_text(RHYTHMS[self.rhythm].name).show_ui(ui, |ui| {
                for group in RHYTHM_GROUPS {
                    ui.add_space(5.0);
                    ui.label(egui::RichText::new(group.to_uppercase()).font(bold(10.5)).color(MUTED));
                    for (index, rhythm) in RHYTHMS.iter().enumerate().filter(|(_, r)| r.group == group) {
                        ui.selectable_value(&mut self.rhythm, index, rhythm.name);
                    }
                }
            });
        });
        let lane = Rect::from_min_max(pos2(list.right() + 8.0, top + 7.0), pos2(inner.right(), top + 21.0));
        painter.rect_filled(lane, Rounding::same(4.0), PAD);
        for beat in 1..4 {
            let x = lane.left() + lane.width() * beat as f32 / 4.0;
            painter.rect_filled(Rect::from_min_max(pos2(x - 0.5, lane.top() + 3.0), pos2(x + 0.5, lane.bottom() - 3.0)), Rounding::ZERO, darker(MUTED, 0.5));
        }
        for &(start, length) in RHYTHMS[self.rhythm].hits {
            let (from, to) = (start / 16.0, ((start + length) / 16.0).min(1.0));
            let left = lane.left() + from * lane.width() + 1.0;
            let width = ((to - from) * lane.width() - 2.0).max(3.0);
            painter.rect_filled(Rect::from_min_size(pos2(left, lane.top() + 2.0), vec2(width, lane.height() - 4.0)), Rounding::same(3.0), TEAL);
        }

        // The chords of the progression in this key; the one sounding is lit.
        let top = top + 34.0;
        let room = inner.bottom() - top;
        let Some(progression) = self.progression.map(|index| &PROGRESSIONS[index]) else {
            let middle = pos2(inner.center().x, top + room * 0.5);
            painter.text(middle - vec2(0.0, 8.0), Align2::CENTER_CENTER, "Pick a progression to hear it in this key,", regular(12.0), MUTED);
            painter.text(middle + vec2(0.0, 8.0), Align2::CENTER_CENTER, "one chord to a bar. Space starts and stops it.", regular(12.0), MUTED);
            self.set_audition(None);
            return;
        };

        let chords = progression.chords(key_root, scale);
        let per_row = if chords.len() <= 6 { chords.len() } else { chords.len().div_ceil(2) };
        let width = (inner.width() - (per_row - 1) as f32 * gap) / per_row as f32;
        // One row of full-height chips, or two shorter rows for the long progressions.
        let two_rows = chords.len() > per_row;
        let height = if two_rows { 18.0 } else { 30.0 };
        let top = if two_rows { top } else { top + (room - height) * 0.5 };
        // Hold one to hear it, with its seventh or ninth.
        let steps = progression.steps(key_root, scale);
        let mut pressed = None;
        for (index, chord) in chords.iter().enumerate() {
            let (row, column) = ((index / per_row) as f32, (index % per_row) as f32);
            let cell = Rect::from_min_size(pos2(inner.left() + column * (width + gap), top + row * (height + 4.0)), vec2(width, height));
            if index < midimap::STEPS {
                self.map_rects[midimap::FIRST_STEP + index] = Some(cell);
            }
            let response = ui.interact(cell, ui.id().with(("step", index)), Sense::click_and_drag()).on_hover_cursor(egui::CursorIcon::PointingHand);
            // Held by the mouse, or by a pad or key mapped to it.
            if response.is_pointer_button_down_on() || (pressed.is_none() && self.mapped_step == Some(index)) {
                let (note, extensions) = steps.get(index);
                pressed = Some((index, note, extensions));
            }
            let current = pressed.is_some_and(|(held, ..)| held == index) || (pressed.is_none() && self.playing && display.progression_step == Some(index));
            let fill = if current {
                GOLD
            } else if response.hovered() {
                brighter(mix(PAD, TEAL, 0.38), 0.12)
            } else {
                mix(PAD, TEAL, 0.38)
            };
            painter.rect_filled(cell, Rounding::same(if two_rows { 5.0 } else { 7.0 }), fill);
            let size = if two_rows { 11.5 } else { 12.5 };
            painter.text(cell.center(), Align2::CENTER_CENTER, chord.name(), bold(size), if current { BACKGROUND } else { TEXT });
        }
        self.set_audition(pressed);
    }

    fn footer(&mut self, ui: &mut egui::Ui) {
        let painter = ui.painter().clone();
        let y = 610.0;

        let audio = match &self.audio {
            Ok(output) => format!("Audio: {} at {} kHz", output.device_name, output.sample_rate as f32 / 1000.0),
            Err(error) => format!("No sound: {error}"),
        };
        let midi = match (self.midi.names.len(), &self.midi.error) {
            (0, Some(error)) => error.clone(),
            (0, None) => "MIDI: no inputs found".into(),
            (count, _) if count > 3 => format!("MIDI: {count} inputs ({}, ...)", self.midi.names[..2].join(", ")),
            (_, _) => format!("MIDI: {}", self.midi.names.join(", ")),
        };

        // A recent message (a save, an error) takes the place of the device line for a few seconds.
        let recent = self.status.as_ref().filter(|(_, at)| at.elapsed() < Duration::from_secs(6)).map(|(text, _)| text.clone());
        let (text, colour) = match (recent, self.map_mode, self.map_chosen) {
            (Some(text), ..) => (text, TEXT),
            // MAP mode says what to do next.
            (None, true, None) => ("MAP: click a marked control, then press the pad, turn the knob or type the key that should work it.  Right-click clears one.  Esc when done.".into(), CORAL),
            (None, true, Some(target)) if midimap::is_knob(target) => ("MAP: turn a knob on your controller.  Delete clears it.  Esc when done.".into(), CORAL),
            (None, true, Some(_)) => ("MAP: press a pad or type a key.  Delete clears it.  Esc when done.".into(), CORAL),
            (None, false, _) => (format!("{audio}   ·   {midi}"), if self.audio.is_ok() { MUTED } else { CORAL }),
        };

        let galley = painter.layout_no_wrap(text, regular(11.0), colour);
        let clip = Rect::from_min_max(pos2(16.0, y - 10.0), pos2(WINDOW_SIZE[0] - 120.0, y + 10.0));
        painter.with_clip_rect(clip).galley(pos2(20.0, y - galley.size().y / 2.0), galley, colour);

        if flat_button(ui, Rect::from_min_size(pos2(WINDOW_SIZE[0] - 108.0, y - 10.0), vec2(92.0, 20.0)), "Rescan MIDI", false, true) {
            self.midi = MidiInputs::default();
            self.midi = midi::connect_all(&self.messages, &self.mapped);
            let count = self.midi.names.len();
            self.say(format!("Found {count} MIDI input{}", if count == 1 { "" } else { "s" }));
        }
    }

    fn dialogs(&mut self, ctx: &egui::Context) {
        let mut close = false;
        let mut save_name: Option<String> = None;
        let mut delete = false;

        match &mut self.dialog {
            Dialog::None => {}
            Dialog::SaveAs { name, focus } => {
                let replaces = self.user.iter().any(|p| p.name.eq_ignore_ascii_case(name.trim()));
                dialog_window(ctx, "Save preset", |ui| {
                    ui.label("Name");
                    let edit = ui.add(egui::TextEdit::singleline(name).desired_width(280.0));
                    if std::mem::take(focus) {
                        edit.request_focus();
                    }
                    let entered = edit.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter));

                    ui.add_space(2.0);
                    let note = if replaces { "Replaces your preset of the same name." } else { "Saved in Documents / Posy / Presets." };
                    ui.label(egui::RichText::new(note).size(11.0).color(MUTED));
                    ui.add_space(8.0);

                    ui.horizontal(|ui| {
                        let can_save = !name.trim().is_empty();
                        if ui.add_enabled(can_save, egui::Button::new("Save")).clicked() || (entered && can_save) {
                            save_name = Some(name.clone());
                        }
                        if ui.button("Cancel").clicked() {
                            close = true;
                        }
                    });
                });
            }
            Dialog::ConfirmDelete => {
                let name = self.current.as_ref().map(|c| c.name.clone()).unwrap_or_default();
                dialog_window(ctx, "Delete preset", |ui| {
                    ui.label(format!("Delete \"{name}\"? This removes its file."));
                    ui.add_space(8.0);
                    ui.horizontal(|ui| {
                        if ui.button("Delete").clicked() {
                            delete = true;
                        }
                        if ui.button("Cancel").clicked() {
                            close = true;
                        }
                    });
                });
            }
        }

        if ctx.input(|i| i.key_pressed(Key::Escape)) {
            close = true;
        }
        if let Some(name) = save_name {
            self.save_as(&name);
            close = true;
        }
        if delete {
            self.delete_current();
            close = true;
        }
        if close {
            self.dialog = Dialog::None;
        }
    }

    // ------------------------------------------------------------- screenshot

    /// For `--screenshot`: plays a chord, saves a picture of the window, and quits.
    /// Everything is laid out at the natural size. This scales it to fit the window and puts it
    /// in the middle, so the window can be any size.
    fn fit_to_window(&mut self, ctx: &egui::Context) {
        let native = ctx.native_pixels_per_point().unwrap_or(1.0).max(0.1);
        let window = ctx.screen_rect().size() * ctx.pixels_per_point() / native;
        if window.x < 50.0 || window.y < 50.0 {
            return; // minimised
        }

        let zoom = (window.x / WINDOW_SIZE[0]).min(window.y / WINDOW_SIZE[1]).clamp(0.25, 4.0);
        if (ctx.zoom_factor() - zoom).abs() > 0.0005 {
            ctx.set_zoom_factor(zoom);
            ctx.request_repaint();
        }

        // What is left over goes equally on both sides, on whole pixels.
        let pixels = native * zoom;
        let spare = ((window / zoom - Vec2::from(WINDOW_SIZE)) * 0.5).max(Vec2::ZERO);
        let offset = vec2((spare.x * pixels).round() / pixels, (spare.y * pixels).round() / pixels);
        ctx.set_transform_layer(egui::LayerId::background(), egui::emath::TSTransform::from_translation(offset));

        let (maximised, minimised) = ctx.input(|i| (i.viewport().maximized.unwrap_or(false), i.viewport().minimized.unwrap_or(false)));
        if !maximised && !minimised && self.screenshot.is_none() {
            self.window_size = Some([window.x.round(), window.y.round()]);
        }
    }

    fn run_screenshot(&mut self, ctx: &egui::Context) {
        let Some(path) = self.screenshot.clone() else { return };
        ctx.request_repaint();

        if self.frame == 3 && !self.screenshot_idle {
            // The "Deep" house progression playing in A minor.
            self.params.key_root = 9;
            self.params.scale = crate::chord::Scale::Minor;
            self.progression = progression_index("house-deep");
            self.rhythm = rhythm_index("piano").unwrap_or(0);
            self.toggle_playing();
            if self.screenshot_map {
                // MAP mode with a few controls mapped and one chosen.
                self.map.set(midimap::HOLD, Source::Note(40));
                self.map.set(midimap::FIRST_KNOB + 6, Source::Cc(21));
                self.map.set(midimap::FIRST_STEP + 2, Source::Note(37));
                self.map.set(midimap::FIRST_STEP + 2, Source::Key(b'Q' as u16));
                self.map.set(midimap::FIRST_PAD + 1, Source::Key(midimap::KEY_F1 + 4));
                self.playing = false;
                self.set_map_mode(true);
                self.choose_map_target(Some(midimap::FIRST_CHORD + 3));
            }
            if self.screenshot_dialog {
                self.params.reverb = 0.6;
                self.dialog = Dialog::SaveAs { name: "My Felt Keys".into(), focus: true };
            }
        }
        if self.frame == 30 {
            ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot);
        }

        let image = ctx.input(|i| {
            i.events.iter().find_map(|event| match event {
                egui::Event::Screenshot { image, .. } => Some(image.clone()),
                _ => None,
            })
        });

        if let Some(image) = image {
            let [width, height] = image.size;
            let saved = image::RgbaImage::from_raw(width as u32, height as u32, image.as_raw().to_vec())
                .ok_or_else(|| "bad image size".to_string())
                .and_then(|rgba| rgba.save(&path).map_err(|e| e.to_string()));
            if let Err(error) = &saved {
                eprintln!("Could not save the screenshot: {error}");
            }
            self.send(Msg::Key(KeyEvent::AllOff));
            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
            if saved.is_err() {
                std::process::exit(1);
            }
        } else if self.frame > 1200 {
            eprintln!("No screenshot arrived");
            std::process::exit(1);
        }
    }
}

impl eframe::App for PosyApp {
    fn update(&mut self, ctx: &egui::Context, frame: &mut eframe::Frame) {
        self.frame += 1;
        self.fit_to_window(ctx);
        self.handle_map_events();
        self.handle_computer_keys(ctx);
        self.map_rects = [None; midimap::COUNT];

        let display = match self.display.lock() {
            Ok(guard) => *guard,
            Err(poisoned) => *poisoned.into_inner(),
        };

        egui::CentralPanel::default().frame(egui::Frame::none().fill(BACKGROUND)).show(ctx, |ui| {
            self.header(ui);
            self.preset_bar(ui);

            let top = 100.0;
            let chord_rect = Rect::from_min_size(pos2(16.0, top), vec2(270.0, 236.0));
            let pad_rect = Rect::from_min_size(pos2(298.0, top), vec2(352.0, 236.0));
            let play_rect = Rect::from_min_size(pos2(662.0, top), vec2(262.0, 236.0));
            self.chord_panel(ui, chord_rect, &display);
            self.pad_panel(ui, pad_rect, &display);
            self.play_panel(ui, play_rect);

            let column = |y: f32, height: f32| Rect::from_min_size(pos2(KEY_COLUMN_LEFT, y), vec2(KEY_COLUMN_WIDTH, height));
            self.key_panel(ui, column(top, 280.0), &display);
            self.progression_panel(ui, column(top + 292.0, 204.0), &display);

            self.knob_panel(ui, Rect::from_min_size(pos2(16.0, 348.0), vec2(908.0, 118.0)));
            self.keyboard(ui, Rect::from_min_size(pos2(16.0, 478.0), vec2(908.0, 118.0)), &display);
            self.footer(ui);
            if self.map_mode {
                self.map_overlay(ui);
            }
        });

        self.dialogs(ctx);
        self.sync_progression();

        if let Some(action) = self.midi_action.take() {
            self.export_midi(action, ctx, frame);
        }

        self.send_params();
        if self.sent_tempo != self.tempo {
            self.send(Msg::Tempo(self.tempo));
            self.sent_tempo = self.tempo;
        }

        self.run_screenshot(ctx);

        // The chord readout and keyboard follow the audio thread, so keep drawing.
        ctx.request_repaint_after(Duration::from_millis(33));
    }

    fn clear_color(&self, _visuals: &egui::Visuals) -> [f32; 4] {
        // Seen around the layout when the window is not quite its shape.
        BACKGROUND.to_normalized_gamma_f32()
    }

    fn on_exit(&mut self, _gl: Option<&eframe::glow::Context>) {
        if self.screenshot.is_some() {
            return;
        }
        let session = Session {
            params: self.params,
            preset: self.current.as_ref().map(|c| c.name.clone()),
            preset_is_user: self.current.as_ref().is_some_and(|c| c.user),
            tempo: self.tempo,
            progression: self.progression.map(|index| PROGRESSIONS[index].id.to_string()),
            rhythm: Some(RHYTHMS[self.rhythm].id.to_string()),
            window: self.window_size,
        };
        if let Err(error) = presets::save_session(&session) {
            eprintln!("Could not save the session: {error}");
        }
    }
}

// -------------------------------------------------------------------- helpers

/// What the MIDI handle can do with the progression's file.
#[derive(Clone, Copy)]
enum MidiAction {
    Drag,
    Reveal,
}

/// Starts a system drag of a file out of the window, as if it were dragged from
/// a folder. Returns once it has been dropped or the drag was called off.
#[cfg(windows)]
fn drag_out(frame: &eframe::Frame, path: &Path) -> Result<(), String> {
    use raw_window_handle::{HasWindowHandle, RawWindowHandle};

    #[link(name = "user32")]
    extern "system" {
        fn PostMessageW(window: isize, message: u32, wparam: usize, lparam: isize) -> i32;
    }
    const WM_LBUTTONUP: u32 = 0x0202;

    let item = drag::DragItem::Files(vec![path.to_path_buf()]);
    let result = drag::start_drag(frame, item, drag::Image::Raw(Vec::new()), |_, _| {}, drag::Options::default());

    // The system swallowed the mouse button coming back up, so the window
    // would go on thinking it is held. Tell it otherwise.
    if let Ok(RawWindowHandle::Win32(window)) = frame.window_handle().map(|handle| handle.as_raw()) {
        // SAFETY: posts a plain message to this app's own window.
        unsafe { PostMessageW(window.hwnd.get(), WM_LBUTTONUP, 0, 0) };
    }

    result.map_err(|error| error.to_string())
}

#[cfg(not(windows))]
fn drag_out(_frame: &eframe::Frame, _path: &Path) -> Result<(), String> {
    Err("dragging out of the window is only available on Windows".into())
}

/// Shows a file in its folder.
fn reveal(path: &Path) {
    #[cfg(windows)]
    let _ = std::process::Command::new("explorer").arg("/select,").arg(path).spawn();
    #[cfg(not(windows))]
    let _ = path;
}

fn semitone_for_key(key: Key) -> Option<i32> {
    Some(match key {
        Key::A => 0,
        Key::W => 1,
        Key::S => 2,
        Key::E => 3,
        Key::D => 4,
        Key::F => 5,
        Key::T => 6,
        Key::G => 7,
        Key::Y => 8,
        Key::H => 9,
        Key::U => 10,
        Key::J => 11,
        Key::K => 12,
        Key::O => 13,
        Key::L => 14,
        Key::P => 15,
        _ => return None,
    })
}

fn pad_for_key(key: Key) -> Option<usize> {
    Some(match key {
        Key::Num1 => 0,
        Key::Num2 => 1,
        Key::Num3 => 2,
        Key::Num4 => 3,
        Key::Num5 => 4,
        Key::Num6 => 5,
        Key::Num7 => 6,
        Key::Num8 => 7,
        _ => return None,
    })
}

fn set_up_style(ctx: &egui::Context) {
    // The window sets the zoom from its own size, so Ctrl with + and - is left alone.
    ctx.options_mut(|options| options.zoom_with_keyboard = false);

    // Segoe UI where it exists (Windows); egui's own font everywhere else.
    let mut fonts = egui::FontDefinitions::default();
    let mut bold_family = fonts.families.get(&FontFamily::Proportional).cloned().unwrap_or_default();

    if let Ok(bytes) = std::fs::read("C:/Windows/Fonts/segoeui.ttf") {
        fonts.font_data.insert("segoe".into(), egui::FontData::from_owned(bytes));
        if let Some(family) = fonts.families.get_mut(&FontFamily::Proportional) {
            family.insert(0, "segoe".into());
        }
        bold_family.insert(0, "segoe".into());
    }
    if let Ok(bytes) = std::fs::read("C:/Windows/Fonts/segoeuib.ttf") {
        fonts.font_data.insert("segoe-bold".into(), egui::FontData::from_owned(bytes));
        bold_family.insert(0, "segoe-bold".into());
    }
    fonts.families.insert(FontFamily::Name("bold".into()), bold_family);
    ctx.set_fonts(fonts);

    let mut style = (*ctx.style()).clone();
    style.visuals = egui::Visuals::dark();
    let visuals = &mut style.visuals;
    visuals.panel_fill = BACKGROUND;
    visuals.window_fill = PANEL;
    visuals.window_stroke = stroke(1.0, EDGE);
    visuals.window_rounding = Rounding::same(12.0);
    visuals.menu_rounding = Rounding::same(8.0);
    visuals.extreme_bg_color = BACKGROUND;
    visuals.selection.bg_fill = CORAL;
    visuals.selection.stroke = stroke(1.0, BACKGROUND);
    visuals.slider_trailing_fill = true;

    let rounding = Rounding::same(5.0);
    for (widget, fill) in [
        (&mut visuals.widgets.noninteractive, PANEL),
        (&mut visuals.widgets.inactive, PAD),
        (&mut visuals.widgets.hovered, brighter(PAD, 0.1)),
        (&mut visuals.widgets.active, brighter(PAD, 0.16)),
        (&mut visuals.widgets.open, brighter(PAD, 0.06)),
    ] {
        widget.bg_fill = fill;
        widget.weak_bg_fill = fill;
        widget.bg_stroke = stroke(1.0, EDGE);
        widget.fg_stroke = stroke(1.5, TEXT);
        widget.rounding = rounding;
        widget.expansion = 0.0;
    }
    // Unchecked boxes and closed lists get a visible outline.
    visuals.widgets.inactive.bg_stroke = stroke(1.0, brighter(EDGE, 0.12));

    style.spacing.interact_size = vec2(40.0, 28.0);
    style.spacing.button_padding = vec2(10.0, 5.0);
    style.spacing.item_spacing = vec2(8.0, 6.0);
    style.spacing.window_margin = egui::Margin::same(16.0);

    use egui::TextStyle;
    style.text_styles = [
        (TextStyle::Small, regular(11.0)),
        (TextStyle::Body, regular(13.0)),
        (TextStyle::Button, regular(13.0)),
        (TextStyle::Heading, bold(16.0)),
        (TextStyle::Monospace, FontId::new(12.0, FontFamily::Monospace)),
    ]
    .into();

    ctx.set_style(style);
}

fn panel(painter: &egui::Painter, rect: Rect, title: Option<&str>) {
    painter.rect_filled(rect, Rounding::same(12.0), PANEL);
    painter.rect_stroke(rect.shrink(0.5), Rounding::same(12.0), stroke(1.0, EDGE));
    if let Some(title) = title {
        painter.text(rect.min + vec2(14.0, 18.0), Align2::LEFT_CENTER, title, bold(11.0), MUTED);
    }
}

/// How long Space must stay down to count as holding it, not tapping it.
const SPACE_HOLD: Duration = Duration::from_millis(300);

/// What Space does to the progression. A tap starts it, or stops it if it is playing, as the play
/// button does. Kept down for longer than a tap, it plays only while it is down, as HOLD does.
#[derive(Default)]
struct SpaceKey {
    /// When the press that started the progression went down.
    started: Option<Instant>,
}

impl SpaceKey {
    /// Space went down. Returns whether the progression should now play.
    fn press(&mut self, playing: bool, now: Instant) -> bool {
        self.started = (!playing).then_some(now);
        !playing
    }

    /// Space came up. Returns whether that stops the progression: it does when this press
    /// started it and was held, not tapped, unless the mouse has since taken hold of HOLD.
    fn release(&mut self, now: Instant, mouse_holds: bool) -> bool {
        self.started.take().is_some_and(|start| now.duration_since(start) >= SPACE_HOLD) && !mouse_holds
    }

    /// The mouse let go of HOLD. Returns whether that stops the progression: it does unless
    /// Space, having started it, is still down. Then Space's own release decides.
    fn mouse_release_stops(&self) -> bool {
        self.started.is_none()
    }

    /// Whether Space is being held, having started the progression.
    fn holding(&self, now: Instant) -> bool {
        self.started.is_some_and(|start| now.duration_since(start) >= SPACE_HOLD)
    }

    /// Forgets a press whose release will not arrive. Returns whether that stops the progression:
    /// not while the mouse holds HOLD.
    fn let_go(&mut self, mouse_holds: bool) -> bool {
        self.started.take().is_some() && !mouse_holds
    }
}

/// A small modal-style window in the middle of the screen.
fn dialog_window(ctx: &egui::Context, title: &str, contents: impl FnOnce(&mut egui::Ui)) {
    egui::Window::new(title)
        .collapsible(false)
        .resizable(false)
        .anchor(Align2::CENTER_CENTER, Vec2::ZERO)
        .show(ctx, contents);
}

/// A drop-down list placed at an exact position.
fn combo<T: Copy + PartialEq>(ui: &mut egui::Ui, rect: Rect, salt: &str, value: &mut T, options: &[(T, &str)]) {
    let label = options.iter().find(|(option, _)| option == value).map_or("", |(_, label)| *label);
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(rect), |ui| {
        egui::ComboBox::from_id_salt(salt).width(rect.width()).selected_text(label).show_ui(ui, |ui| {
            for (option, label) in options {
                ui.selectable_value(value, *option, *label);
            }
        });
    });
}

/// A flat, rounded button; `selected` fills it with the accent colour.
fn flat_button(ui: &mut egui::Ui, rect: Rect, label: &str, selected: bool, enabled: bool) -> bool {
    let sense = if enabled { Sense::click() } else { Sense::hover() };
    let response = ui.interact(rect, ui.id().with(("button", label)), sense);

    let mut fill = if selected { CORAL } else { PAD };
    if enabled && response.is_pointer_button_down_on() {
        fill = darker(fill, 0.12);
    } else if enabled && response.hovered() {
        fill = brighter(fill, 0.1);
    }

    let text = if !enabled {
        darker(MUTED, 0.35)
    } else if selected {
        BACKGROUND
    } else {
        TEXT
    };
    let font = if selected || rect.height() >= 30.0 { bold(13.0) } else { regular(if rect.height() < 24.0 { 11.0 } else { 13.0 }) };

    ui.painter().rect_filled(rect, Rounding::same(7.0), fill);
    ui.painter().text(rect.center(), Align2::CENTER_CENTER, label, font, text);
    enabled && response.clicked()
}

/// One of the eight chord pads. Returns true when clicked.
fn pad(ui: &mut egui::Ui, rect: Rect, label: &str, hint: Option<&str>, lit: bool, held: bool, accent: Color32) -> bool {
    let response = ui.interact(rect, ui.id().with(("pad", label)), Sense::click());
    let area = rect.shrink(1.5);

    let mut fill = if lit {
        accent
    } else if held {
        mix(PAD, accent, 0.4)
    } else {
        PAD
    };
    if response.is_pointer_button_down_on() {
        fill = darker(fill, 0.12);
    } else if response.hovered() && !lit {
        fill = brighter(fill, 0.1);
    }

    let painter = ui.painter();
    painter.rect_filled(area, Rounding::same(10.0), fill);
    painter.rect_stroke(area, Rounding::same(10.0), stroke(1.5, if lit || held { accent } else { EDGE }));

    let mut label_centre = rect.center();
    if let Some(hint) = hint {
        let colour = if lit { mix(BACKGROUND, accent, 0.3) } else { MUTED };
        painter.text(pos2(rect.center().x, rect.bottom() - 16.0), Align2::CENTER_CENTER, hint, regular(11.0), colour);
        label_centre.y -= 6.0;
    }
    painter.text(label_centre, Align2::CENTER_CENTER, label, bold(24.0), if lit { BACKGROUND } else { TEXT });

    response.clicked()
}

/// Point on a circle; the angle runs clockwise from twelve o'clock.
fn on_circle(centre: Pos2, radius: f32, angle: f32) -> Pos2 {
    centre + radius * vec2(angle.sin(), -angle.cos())
}

fn arc(centre: Pos2, radius: f32, from: f32, to: f32) -> Vec<Pos2> {
    let steps = (((to - from).abs() * radius / 3.0).ceil() as usize).max(2);
    (0..=steps).map(|i| on_circle(centre, radius, from + (to - from) * i as f32 / steps as f32)).collect()
}

/// Rotary control with a caption underneath; drag up or right to raise, double-click to reset.
#[allow(clippy::too_many_arguments)]
fn knob(
    ui: &mut egui::Ui,
    rect: Rect,
    label: &str,
    value: &mut f32,
    range: std::ops::RangeInclusive<f32>,
    default: f32,
    bipolar: bool,
    format: &dyn Fn(f32) -> String,
) {
    let (low, high) = (*range.start(), *range.end());
    let dial = Rect::from_min_max(rect.min, rect.max - vec2(0.0, 18.0));
    let response = ui.interact(dial, ui.id().with(("knob", label)), Sense::click_and_drag());

    if response.double_clicked() {
        *value = default;
    } else if response.dragged() {
        let delta = response.drag_delta();
        let fine = if ui.input(|i| i.modifiers.shift) { 0.25 } else { 1.0 };
        *value = (*value + (delta.x - delta.y) * (high - low) / 200.0 * fine).clamp(low, high);
    }

    let active = response.hovered() || response.dragged();
    let painter = ui.painter();
    let centre = dial.center();
    let radius = dial.width().min(dial.height()) / 2.0 - 4.0;
    let (start, end) = (1.2 * std::f32::consts::PI, 2.8 * std::f32::consts::PI);
    let position = (*value - low) / (high - low);
    let angle = start + position * (end - start);
    let arc_radius = radius - 2.0;

    painter.add(Shape::line(arc(centre, arc_radius, start, end), stroke(4.0, EDGE)));

    // Controls that trim around a centre value fill from the middle rather than the start.
    let from = if bipolar { (start + end) / 2.0 } else { start };
    if (angle - from).abs() > 0.01 {
        painter.add(Shape::line(arc(centre, arc_radius, from.min(angle), from.max(angle)), stroke(4.0, TEAL)));
        // Round the ends of the value arc.
        painter.circle_filled(on_circle(centre, arc_radius, from.min(angle)), 2.0, TEAL);
        painter.circle_filled(on_circle(centre, arc_radius, from.max(angle)), 2.0, TEAL);
    }

    let body = radius - 9.0;
    painter.circle_filled(centre, body, if active { brighter(PAD, 0.12) } else { PAD });
    painter.line_segment(
        [on_circle(centre, body * 0.45, angle), on_circle(centre, body - 4.0, angle)],
        stroke(3.0, TEXT),
    );

    // The caption turns into the value while the knob is being used.
    let caption_pos = pos2(rect.center().x, rect.bottom() - 9.0);
    if active {
        painter.text(caption_pos, Align2::CENTER_CENTER, format(*value), regular(12.0), TEXT);
    } else {
        painter.text(caption_pos, Align2::CENTER_CENTER, label, regular(12.0), MUTED);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// MAP mode relies on this: its marks are drawn after the controls, over them,
    /// and must take the clicks that would otherwise press the control beneath.
    #[test]
    fn what_is_drawn_last_takes_the_click_from_what_lies_beneath() {
        use std::cell::Cell;

        let ctx = egui::Context::default();
        let rect = Rect::from_min_size(pos2(10.0, 10.0), vec2(50.0, 50.0));
        let at = pos2(30.0, 30.0);
        let (beneath, on_top) = (Cell::new(0), Cell::new(0));

        let frame = |events: Vec<egui::Event>| {
            let input = egui::RawInput { screen_rect: Some(Rect::from_min_size(Pos2::ZERO, vec2(200.0, 200.0))), events, ..Default::default() };
            let _ = ctx.run(input, |ctx| {
                egui::CentralPanel::default().show(ctx, |ui| {
                    // As a chord button senses the mouse, then the mark over it.
                    let control = ui.interact(rect, ui.id().with("control"), Sense::click_and_drag());
                    let mark = ui.interact(rect, ui.id().with("mark"), Sense::click_and_drag());
                    if control.is_pointer_button_down_on() || control.clicked() {
                        beneath.set(beneath.get() + 1);
                    }
                    if mark.clicked() {
                        on_top.set(on_top.get() + 1);
                    }
                });
            });
        };
        let button = |pressed| egui::Event::PointerButton { pos: at, button: egui::PointerButton::Primary, pressed, modifiers: Default::default() };

        frame(vec![]);
        frame(vec![egui::Event::PointerMoved(at)]);
        frame(vec![button(true)]);
        frame(vec![]);
        frame(vec![button(false)]);
        frame(vec![]);
        assert_eq!((beneath.get(), on_top.get()), (0, 1));
    }

    #[test]
    fn a_tap_of_space_starts_and_stops() {
        let mut space = SpaceKey::default();
        let start = Instant::now();
        assert!(space.press(false, start), "a press starts the progression");
        assert!(!space.holding(start + Duration::from_millis(100)));
        assert!(!space.release(start + Duration::from_millis(100), false), "a tap leaves it playing");

        let again = start + Duration::from_secs(2);
        assert!(!space.press(true, again), "a press while it plays stops it");
        assert!(!space.release(again + Duration::from_secs(1), false), "and letting go changes nothing, however long");
    }

    #[test]
    fn holding_space_plays_only_while_it_is_down() {
        let mut space = SpaceKey::default();
        let start = Instant::now();
        assert!(space.press(false, start));
        assert!(space.holding(start + SPACE_HOLD));
        assert!(space.release(start + Duration::from_secs(3), false), "letting go after a hold stops it");
        assert!(!space.holding(start + Duration::from_secs(4)));
        assert!(!space.release(start + Duration::from_secs(4), false), "a second release does nothing");
    }

    #[test]
    fn space_and_the_mouse_can_hold_together() {
        let start = Instant::now();
        let later = start + Duration::from_secs(2);

        // Space starts it, the mouse takes HOLD, Space comes up: the mouse still holds it.
        let mut space = SpaceKey::default();
        assert!(space.press(false, start));
        assert!(!space.release(later, true), "Space coming up does not stop what the mouse holds");
        assert!(space.mouse_release_stops(), "the mouse letting go then stops it");

        // Space starts it, the mouse presses and lets go of HOLD, Space is still down.
        let mut space = SpaceKey::default();
        assert!(space.press(false, start));
        assert!(!space.mouse_release_stops(), "the mouse letting go does not stop what Space holds");
        assert!(space.release(later, false), "Space coming up then stops it");

        // The same with a tap still down: its release leaves the loop running, as a tap does.
        let mut space = SpaceKey::default();
        assert!(space.press(false, start));
        assert!(!space.mouse_release_stops());
        assert!(!space.release(start + Duration::from_millis(100), false));

        // With Space not involved, the mouse letting go stops it as before.
        assert!(SpaceKey::default().mouse_release_stops());

        // Losing the window while the mouse holds HOLD leaves it playing.
        let mut space = SpaceKey::default();
        space.press(false, start);
        assert!(!space.let_go(true));
        assert!(space.mouse_release_stops());
    }

    #[test]
    fn space_lost_with_the_window_stops_what_it_started() {
        let mut space = SpaceKey::default();
        assert!(!space.let_go(false), "nothing to stop when Space is not down");
        space.press(false, Instant::now());
        assert!(space.let_go(false), "a press that started it is stopped, tap or not");
        space.press(true, Instant::now());
        assert!(!space.let_go(false), "a press that stopped it has nothing left to stop");
    }
}
