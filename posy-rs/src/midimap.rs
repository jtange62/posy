//! Mapping: which pad, knob or typing key works which control.
//!
//! Each control can have one MIDI source (a note or a controller) and one typing
//! key, and no source works two controls. The mappings are kept in
//! Documents / Posy / midi-map.json, which the plugin reads and writes too.

use crate::chord::note_name;
use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};
use std::{fs, io};

// The controls that can be mapped, by number. The plugin numbers them the same way.
/// Starts and stops the progression.
pub const PLAY: usize = 0;
/// Plays the progression while held.
pub const HOLD: usize = 1;
/// The chords of the chosen progression.
pub const FIRST_STEP: usize = 2;
pub const STEPS: usize = 16;
/// The chords of the key.
pub const FIRST_CHORD: usize = 18;
pub const CHORDS: usize = 7;
/// Maj, Min, Sus, Dim, 6, m7, M7, 9.
pub const FIRST_PAD: usize = 25;
pub const PADS: usize = 8;
/// Chord, Strum, Arp.
pub const FIRST_MODE: usize = 33;
pub const MODES: usize = 3;
pub const PRESET_PREVIOUS: usize = 36;
pub const PRESET_NEXT: usize = 37;
/// Voicing ... Volume.
pub const FIRST_KNOB: usize = 38;
pub const KNOBS: usize = 8;
pub const COUNT: usize = 46;

const KNOB_IDS: [&str; KNOBS] = ["voicing", "tone", "attack", "release", "chorus", "delay", "reverb", "volume"];

pub fn is_knob(target: usize) -> bool {
    (FIRST_KNOB..FIRST_KNOB + KNOBS).contains(&target)
}

/// The name a control is saved under.
pub fn target_id(target: usize) -> String {
    match target {
        PLAY => "play".into(),
        HOLD => "hold".into(),
        t if (FIRST_STEP..FIRST_STEP + STEPS).contains(&t) => format!("step{}", t - FIRST_STEP + 1),
        t if (FIRST_CHORD..FIRST_CHORD + CHORDS).contains(&t) => format!("chord{}", t - FIRST_CHORD + 1),
        t if (FIRST_PAD..FIRST_PAD + PADS).contains(&t) => format!("pad{}", t - FIRST_PAD + 1),
        t if (FIRST_MODE..FIRST_MODE + MODES).contains(&t) => format!("mode{}", t - FIRST_MODE + 1),
        PRESET_PREVIOUS => "presetPrevious".into(),
        PRESET_NEXT => "presetNext".into(),
        t if is_knob(t) => KNOB_IDS[t - FIRST_KNOB].into(),
        _ => String::new(),
    }
}

/// The control saved under a name.
pub fn target_from_id(id: &str) -> Option<usize> {
    (0..COUNT).find(|&target| target_id(target) == id)
}

/// What a control is mapped to.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Source {
    Note(u8),
    Cc(u8),
    /// A typing key, by its code: see `key_name`.
    Key(u16),
}

/// Typing keys that can be mapped: letters and digits by their character, and
/// the function keys from this code up. Space is never one.
pub const KEY_F1: u16 = 0x101;

fn is_map_key(code: u16) -> bool {
    (b'A' as u16..=b'Z' as u16).contains(&code) || (b'0' as u16..=b'9' as u16).contains(&code) || (KEY_F1..KEY_F1 + 12).contains(&code)
}

/// "Q", "7", "F5"; empty if the code is not a key that can be mapped.
pub fn key_name(code: u16) -> String {
    if !is_map_key(code) {
        String::new()
    } else if code >= KEY_F1 {
        format!("F{}", code - KEY_F1 + 1)
    } else {
        (code as u8 as char).to_string()
    }
}

/// The code of a key by its name.
pub fn key_code(name: &str) -> Option<u16> {
    let bytes = name.as_bytes();
    match bytes {
        [c] => Some(c.to_ascii_uppercase() as u16).filter(|&code| is_map_key(code)),
        [b'F' | b'f', digits @ ..] if (1..=2).contains(&digits.len()) && digits[0] != b'0' && digits.iter().all(u8::is_ascii_digit) => {
            let number: u16 = name[1..].parse().ok()?;
            (1..=12).contains(&number).then(|| KEY_F1 + number - 1)
        }
        _ => None,
    }
}

/// Controllers that keep their usual meaning and cannot be mapped: the sustain
/// pedal, and the channel-mode messages (all sound off, all notes off ...).
pub fn is_mappable_controller(number: u8) -> bool {
    number < 120 && number != 64
}

#[derive(Clone, PartialEq, Debug)]
pub struct MidiMap {
    midi: [Option<Source>; COUNT],
    keys: [Option<u16>; COUNT],
}

impl Default for MidiMap {
    fn default() -> Self {
        Self { midi: [None; COUNT], keys: [None; COUNT] }
    }
}

#[derive(Serialize, Deserialize)]
struct Entry {
    target: String,
    source: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    number: Option<i64>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    key: Option<String>,
}

#[derive(Serialize, Deserialize)]
struct Saved {
    #[serde(default)]
    version: u32,
    #[serde(default)]
    mappings: Vec<Entry>,
}

impl MidiMap {
    /// Maps a control. A note or controller replaces its MIDI source, a key its
    /// typing key; the source is taken away from any control that had it.
    /// False if that source cannot work that control.
    pub fn set(&mut self, target: usize, source: Source) -> bool {
        let allowed = target < COUNT
            && match source {
                Source::Note(note) => note < 128 && !is_knob(target),
                Source::Cc(number) => is_mappable_controller(number),
                Source::Key(code) => is_map_key(code) && !is_knob(target),
            };
        if !allowed {
            return false;
        }

        match source {
            Source::Key(code) => {
                self.keys.iter_mut().filter(|key| **key == Some(code)).for_each(|key| *key = None);
                self.keys[target] = Some(code);
            }
            _ => {
                self.midi.iter_mut().filter(|midi| **midi == Some(source)).for_each(|midi| *midi = None);
                self.midi[target] = Some(source);
            }
        }
        true
    }

    pub fn clear(&mut self, target: usize) {
        if target < COUNT {
            self.midi[target] = None;
            self.keys[target] = None;
        }
    }

    /// The note or controller a control is mapped to.
    pub fn midi(&self, target: usize) -> Option<Source> {
        self.midi.get(target).copied().flatten()
    }

    /// The typing key a control is mapped to.
    pub fn key(&self, target: usize) -> Option<u16> {
        self.keys.get(target).copied().flatten()
    }

    pub fn target_for_key(&self, code: u16) -> Option<usize> {
        self.keys.iter().position(|&key| key == Some(code))
    }

    fn target_for(&self, source: Source) -> Option<usize> {
        self.midi.iter().position(|&midi| midi == Some(source))
    }

    /// What a control is mapped to, as shown on it in MAP mode: "E2", "CC 21", "E2 / Q".
    pub fn text(&self, target: usize) -> String {
        let midi = self.midi(target).map(|source| match source {
            Source::Note(note) => note_name(note as i32),
            Source::Cc(number) => format!("CC {number}"),
            Source::Key(code) => key_name(code),
        });
        let key = self.key(target).map(key_name);
        midi.into_iter().chain(key).collect::<Vec<_>>().join(" / ")
    }

    pub fn to_json(&self) -> String {
        let mut mappings = Vec::new();
        for target in 0..COUNT {
            match self.midi[target] {
                Some(Source::Note(note)) => mappings.push(Entry { target: target_id(target), source: "note".into(), number: Some(note as i64), key: None }),
                Some(Source::Cc(number)) => mappings.push(Entry { target: target_id(target), source: "cc".into(), number: Some(number as i64), key: None }),
                _ => {}
            }
            if let Some(code) = self.keys[target] {
                mappings.push(Entry { target: target_id(target), source: "key".into(), number: None, key: Some(key_name(code)) });
            }
        }
        serde_json::to_string_pretty(&Saved { version: 1, mappings }).unwrap_or_default()
    }

    /// Reads what it can; anything it does not understand is left out.
    pub fn from_json(text: &str) -> Self {
        let mut map = Self::default();
        let Ok(saved) = serde_json::from_str::<Saved>(text) else { return map };

        for entry in saved.mappings {
            let Some(target) = target_from_id(&entry.target) else { continue };
            let number = entry.number.and_then(|n| u8::try_from(n).ok());
            let source = match (entry.source.as_str(), number, entry.key.as_deref().and_then(key_code)) {
                ("note", Some(note), _) => Source::Note(note),
                ("cc", Some(number), _) => Source::Cc(number),
                ("key", _, Some(code)) => Source::Key(code),
                _ => continue,
            };
            map.set(target, source);
        }
        map
    }

    pub fn load(path: &Path) -> Self {
        fs::read_to_string(path).map(|text| Self::from_json(&text)).unwrap_or_default()
    }

    pub fn save(&self, path: &Path) -> io::Result<()> {
        if let Some(parent) = path.parent() {
            fs::create_dir_all(parent)?;
        }
        fs::write(path, self.to_json())
    }
}

/// Documents / Posy / midi-map.json, unless a test points it somewhere else.
pub fn file_path() -> Option<PathBuf> {
    if let Some(elsewhere) = std::env::var_os("POSY_MIDI_MAP_FILE").filter(|path| !path.is_empty()) {
        return Some(PathBuf::from(elsewhere));
    }
    dirs::document_dir().or_else(dirs::home_dir).map(|dir| dir.join("Posy").join("midi-map.json"))
}

// ----------------------------------------------------------------- MIDI input

/// What a mapped pad or knob asks of the window.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum MapEvent {
    /// Arrived while a control was being learnt.
    Learned(Source),
    Press { target: usize, down: bool, velocity: u8 },
    /// A knob turned, to somewhere from 0 to 1.
    Turn { target: usize, value: f32 },
}

/// What to do with one MIDI message.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Routed {
    /// Not mapped: it plays as usual.
    Pass,
    /// Mapped or being learnt, with nothing to do.
    Swallow,
    Event(MapEvent),
}

/// Sorts incoming MIDI into what plays and what works a mapped control.
/// The MIDI threads share one with the window.
pub struct Router {
    map: MidiMap,
    /// A control is being learnt: `Some(true)` if it is a knob.
    pub learning: Option<bool>,
    /// Whether a controller working a button is in its top half.
    controller_down: [bool; 128],
}

impl Default for Router {
    fn default() -> Self {
        Self { map: MidiMap::default(), learning: None, controller_down: [false; 128] }
    }
}

impl Router {
    pub fn set_map(&mut self, map: &MidiMap) {
        self.map = map.clone();
    }

    pub fn route(&mut self, bytes: &[u8]) -> Routed {
        let Some((&status, data)) = bytes.split_first() else { return Routed::Pass };
        let d1 = data.first().copied().unwrap_or(0) & 0x7f;
        let d2 = data.get(1).copied().unwrap_or(0) & 0x7f;

        match status & 0xf0 {
            0x90 if d2 > 0 => match (self.learning, self.map.target_for(Source::Note(d1))) {
                (Some(false), _) => Routed::Event(MapEvent::Learned(Source::Note(d1))),
                (Some(true), _) => Routed::Swallow, // a knob cannot be a note
                (None, Some(target)) => Routed::Event(MapEvent::Press { target, down: true, velocity: d2 }),
                (None, None) => Routed::Pass,
            },
            0x80 | 0x90 => match self.map.target_for(Source::Note(d1)) {
                Some(target) => Routed::Event(MapEvent::Press { target, down: false, velocity: 0 }),
                None => Routed::Pass,
            },
            0xb0 if is_mappable_controller(d1) => {
                if self.learning.is_some() {
                    return Routed::Event(MapEvent::Learned(Source::Cc(d1)));
                }
                let Some(target) = self.map.target_for(Source::Cc(d1)) else { return Routed::Pass };
                if is_knob(target) {
                    return Routed::Event(MapEvent::Turn { target, value: d2 as f32 / 127.0 });
                }
                // On a button it is down in its top half, up in its bottom half.
                let down = d2 >= 64;
                if std::mem::replace(&mut self.controller_down[d1 as usize], down) == down {
                    Routed::Swallow
                } else {
                    Routed::Event(MapEvent::Press { target, down, velocity: 96 })
                }
            }
            _ => Routed::Pass,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_control_has_its_own_name() {
        let ids: std::collections::HashSet<String> = (0..COUNT).map(target_id).collect();
        assert_eq!(ids.len(), COUNT);
        assert!((0..COUNT).all(|target| target_from_id(&target_id(target)) == Some(target)));
        assert_eq!(target_id(HOLD), "hold");
        assert_eq!(target_id(FIRST_STEP + 2), "step3");
        assert_eq!(target_id(FIRST_KNOB + 6), "reverb");
        assert_eq!(target_id(COUNT), "");
        assert_eq!(target_from_id("nonsense"), None);
        assert_eq!(STEPS, crate::key::MAX_STEPS);
    }

    #[test]
    fn letters_digits_and_function_keys_can_be_mapped_but_not_space() {
        assert_eq!(key_code("Q"), Some(b'Q' as u16));
        assert_eq!(key_code("q"), Some(b'Q' as u16));
        assert_eq!(key_code("7"), Some(b'7' as u16));
        assert_eq!(key_code("F5"), Some(KEY_F1 + 4));
        assert_eq!(key_code("F12"), Some(KEY_F1 + 11));
        assert_eq!(key_name(KEY_F1 + 11), "F12");
        assert_eq!(key_name(b'Q' as u16), "Q");
        for name in [" ", "Space", "F13", "F0", "F05", "", "Escape", "-"] {
            assert_eq!(key_code(name), None, "{name:?}");
        }
        assert_eq!(key_name(b' ' as u16), "");
    }

    #[test]
    fn a_control_has_one_pad_and_one_key_and_no_source_works_two() {
        let mut map = MidiMap::default();
        assert!(map.set(HOLD, Source::Note(40)));
        assert!(map.set(HOLD, Source::Key(b'Q' as u16)));
        assert_eq!(map.target_for(Source::Note(40)), Some(HOLD));
        assert_eq!(map.target_for(Source::Cc(40)), None);
        assert_eq!(map.target_for_key(b'Q' as u16), Some(HOLD));
        assert_eq!(map.text(HOLD), "E2 / Q");

        // A new pad replaces the old one and leaves the key.
        assert!(map.set(HOLD, Source::Cc(20)));
        assert_eq!(map.target_for(Source::Note(40)), None);
        assert_eq!(map.text(HOLD), "CC 20 / Q");

        // Mapped to another control, they leave the first.
        assert!(map.set(PLAY, Source::Cc(20)));
        assert!(map.set(PLAY, Source::Key(b'Q' as u16)));
        assert_eq!(map.midi(HOLD), None);
        assert_eq!(map.key(HOLD), None);
        assert_eq!(map.text(HOLD), "");

        map.clear(PLAY);
        assert_eq!(map, MidiMap::default());
    }

    #[test]
    fn a_knob_only_follows_a_controller() {
        let mut map = MidiMap::default();
        assert!(!map.set(FIRST_KNOB, Source::Note(60)));
        assert!(!map.set(FIRST_KNOB, Source::Key(b'K' as u16)));
        assert!(!map.set(FIRST_KNOB, Source::Cc(64)), "the sustain pedal stays a pedal");
        assert!(!map.set(FIRST_KNOB, Source::Cc(123)), "all-notes-off stays what it is");
        assert!(!map.set(PLAY, Source::Key(b' ' as u16)), "Space cannot be mapped");
        assert!(!map.set(COUNT, Source::Note(1)));
        assert_eq!(map, MidiMap::default());
        assert!(map.set(FIRST_KNOB, Source::Cc(21)));
        assert_eq!(map.text(FIRST_KNOB), "CC 21");
    }

    #[test]
    fn the_saved_file_reads_back_and_is_the_plugins_format() {
        let mut map = MidiMap::default();
        map.set(HOLD, Source::Note(40));
        map.set(FIRST_KNOB + 6, Source::Cc(21));
        map.set(FIRST_STEP + 2, Source::Key(b'Q' as u16));
        map.set(FIRST_STEP + 2, Source::Note(37));
        assert_eq!(MidiMap::from_json(&map.to_json()), map);

        // As the plugin writes it, with things this version does not know left out.
        let from_plugin = r#"{"version": 1, "mappings": [
            {"target": "hold", "source": "note", "number": 40},
            {"target": "reverb", "source": "cc", "number": 21},
            {"target": "step3", "source": "note", "number": 37},
            {"target": "step3", "source": "key", "key": "Q"},
            {"target": "someday", "source": "note", "number": 1},
            {"target": "play", "source": "note", "number": 900},
            {"target": "play", "source": "key", "key": "Space"},
            {"target": "tone", "source": "note", "number": 5}]}"#;
        assert_eq!(MidiMap::from_json(from_plugin), map);
        assert_eq!(MidiMap::from_json("not json"), MidiMap::default());
        assert_eq!(MidiMap::from_json("{}"), MidiMap::default());
    }

    #[test]
    fn it_saves_to_a_file_and_loads_from_it() {
        let path = std::env::temp_dir().join(format!("posy-map-test-{}", std::process::id())).join("midi-map.json");
        let mut map = MidiMap::default();
        map.set(PLAY, Source::Key(KEY_F1));
        map.save(&path).unwrap();
        assert_eq!(MidiMap::load(&path), map);
        let _ = fs::remove_dir_all(path.parent().unwrap());
        assert_eq!(MidiMap::load(&path), MidiMap::default());
    }

    #[test]
    fn mapped_midi_works_its_control_and_the_rest_plays() {
        let mut map = MidiMap::default();
        map.set(HOLD, Source::Note(40));
        map.set(FIRST_KNOB + 6, Source::Cc(21));
        map.set(FIRST_PAD + 1, Source::Cc(30));
        let mut router = Router::default();
        router.set_map(&map);

        assert_eq!(router.route(&[0x90, 60, 100]), Routed::Pass);
        assert_eq!(router.route(&[0x80, 60, 0]), Routed::Pass);
        assert_eq!(router.route(&[0xb0, 64, 127]), Routed::Pass, "the sustain pedal");
        assert_eq!(router.route(&[0xb0, 22, 127]), Routed::Pass, "a controller that is not mapped");
        assert_eq!(router.route(&[0xe0, 0, 64]), Routed::Pass);
        assert_eq!(router.route(&[]), Routed::Pass);

        // Any channel.
        assert_eq!(router.route(&[0x93, 40, 90]), Routed::Event(MapEvent::Press { target: HOLD, down: true, velocity: 90 }));
        assert_eq!(router.route(&[0x93, 40, 0]), Routed::Event(MapEvent::Press { target: HOLD, down: false, velocity: 0 }));
        assert_eq!(router.route(&[0x80, 40, 64]), Routed::Event(MapEvent::Press { target: HOLD, down: false, velocity: 0 }));

        assert_eq!(router.route(&[0xb0, 21, 127]), Routed::Event(MapEvent::Turn { target: FIRST_KNOB + 6, value: 1.0 }));
        assert_eq!(router.route(&[0xb0, 21, 0]), Routed::Event(MapEvent::Turn { target: FIRST_KNOB + 6, value: 0.0 }));

        // A controller on a button: pressed once as it crosses into its top half.
        assert_eq!(router.route(&[0xb0, 30, 20]), Routed::Swallow);
        assert_eq!(router.route(&[0xb0, 30, 100]), Routed::Event(MapEvent::Press { target: FIRST_PAD + 1, down: true, velocity: 96 }));
        assert_eq!(router.route(&[0xb0, 30, 127]), Routed::Swallow);
        assert_eq!(router.route(&[0xb0, 30, 0]), Routed::Event(MapEvent::Press { target: FIRST_PAD + 1, down: false, velocity: 96 }));
    }

    #[test]
    fn while_a_control_is_learnt_the_next_pad_or_knob_is_kept_for_it() {
        let mut map = MidiMap::default();
        map.set(HOLD, Source::Note(40));
        let mut router = Router::default();
        router.set_map(&map);

        router.learning = Some(false);
        assert_eq!(router.route(&[0x90, 40, 100]), Routed::Event(MapEvent::Learned(Source::Note(40))), "even one already mapped");
        assert_eq!(router.route(&[0x90, 61, 100]), Routed::Event(MapEvent::Learned(Source::Note(61))));
        assert_eq!(router.route(&[0x80, 61, 0]), Routed::Pass, "its release is harmless");
        assert_eq!(router.route(&[0xb0, 21, 5]), Routed::Event(MapEvent::Learned(Source::Cc(21))));
        assert_eq!(router.route(&[0xb0, 64, 127]), Routed::Pass, "the sustain pedal is never learnt");

        // A knob waits for a controller.
        router.learning = Some(true);
        assert_eq!(router.route(&[0x90, 61, 100]), Routed::Swallow);
        assert_eq!(router.route(&[0xb0, 21, 5]), Routed::Event(MapEvent::Learned(Source::Cc(21))));
    }
}
