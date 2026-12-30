//! Presets: the built-in set, plus the user's own saved as JSON files.

use crate::chord::{Quality, Scale, Spread, VoicingMode};
use crate::engine::{ArpRate, Params};
use crate::performer::{ArpPattern, PlayMode};
use crate::synth::sound_index;
use serde::{Deserialize, Serialize};
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Preset {
    pub name: String,
    #[serde(default)]
    pub params: Params,
}

fn preset(name: &str, sound: &str, edit: impl FnOnce(&mut Params)) -> Preset {
    let mut params = Params { sound: sound_index(sound).unwrap_or(0), ..Params::default() };
    edit(&mut params);
    Preset { name: name.into(), params: params.sanitised() }
}

/// The presets that ship with Posy.
pub fn factory() -> Vec<Preset> {
    vec![
        preset("Init", "Felt Keys", |_| {}),
        preset("Felt Ballad", "Felt Keys", |p| {
            p.reverb = 0.45;
            p.chorus = 0.15;
            p.tone = -0.15;
            p.release = 0.3;
        }),
        preset("Neo Soul Keys", "Tine Piano", |p| {
            p.ext_min7 = true;
            p.ext_9 = true;
            p.spread = Spread::Open;
            p.chorus = 0.4;
            p.reverb = 0.25;
        }),
        preset("Dream Pad", "Warm Pad", |p| {
            p.ext_maj7 = true;
            p.spread = Spread::Wide;
            p.attack = 0.3;
            p.release = 0.4;
            p.chorus = 0.45;
            p.delay = 0.2;
            p.reverb = 0.65;
        }),
        preset("Glass Arp", "Glass", |p| {
            p.mode = PlayMode::Arp;
            p.arp_pattern = ArpPattern::UpDown;
            p.arp_rate = ArpRate::Sixteenth;
            p.arp_octaves = 2;
            p.ext_9 = true;
            p.delay = 0.35;
            p.reverb = 0.4;
        }),
        preset("Lo-Fi Strum", "Lo-Fi Keys", |p| {
            p.mode = PlayMode::Strum;
            p.strum_ms = 48.0;
            p.ext_min7 = true;
            p.tone = -0.2;
            p.reverb = 0.35;
        }),
        preset("Bell Cascade", "FM Bells", |p| {
            p.mode = PlayMode::Arp;
            p.arp_pattern = ArpPattern::Random;
            p.arp_rate = ArpRate::EighthTriplet;
            p.arp_octaves = 3;
            p.voicing = 0.7;
            p.delay = 0.3;
            p.reverb = 0.55;
        }),
        preset("House Stab", "Poly Stab", |p| {
            p.quality = Quality::Minor;
            p.ext_min7 = true;
            p.voicing = 0.65;
            p.bass = false;
            p.delay = 0.28;
            p.reverb = 0.2;
            p.chorus = 0.1;
        }),
        preset("Cinema Strings", "Strings", |p| {
            p.spread = Spread::Wide;
            p.attack = 0.35;
            p.release = 0.35;
            p.reverb = 0.55;
            p.chorus = 0.3;
        }),
        preset("Sunday Organ", "Drawbars", |p| {
            p.voicing_mode = VoicingMode::FollowKey;
            p.chorus = 0.55;
            p.reverb = 0.35;
        }),
        preset("Brass Section", "Brass", |p| {
            p.spread = Spread::Open;
            p.voicing = 0.4;
            p.reverb = 0.25;
            p.chorus = 0.1;
        }),
        preset("Music Box Lullaby", "Music Box", |p| {
            p.mode = PlayMode::Strum;
            p.strum_ms = 70.0;
            p.voicing = 0.85;
            p.bass = false;
            p.key_lock = true;
            p.scale = Scale::Major;
            p.reverb = 0.5;
            p.delay = 0.15;
        }),
        preset("PWM Drift", "PWM Pad", |p| {
            p.ext_maj7 = true;
            p.ext_9 = true;
            p.spread = Spread::Open;
            p.chorus = 0.5;
            p.reverb = 0.5;
        }),
        preset("Pluck Sequence", "Pluck", |p| {
            p.mode = PlayMode::Arp;
            p.arp_pattern = ArpPattern::Up;
            p.arp_rate = ArpRate::Sixteenth;
            p.arp_octaves = 2;
            p.tone = 0.25;
            p.delay = 0.32;
            p.reverb = 0.25;
        }),
        preset("Breathy Sus", "Breath", |p| {
            p.quality = Quality::Sus;
            p.voicing = 0.7;
            p.reverb = 0.5;
            p.delay = 0.12;
        }),
        preset("Hollow Minor Nine", "Hollow Pad", |p| {
            p.quality = Quality::Minor;
            p.ext_min7 = true;
            p.ext_9 = true;
            p.spread = Spread::Wide;
            p.reverb = 0.6;
            p.chorus = 0.35;
        }),
        preset("Dorian Keys", "Reed Organ", |p| {
            p.key_lock = true;
            p.key_root = 2;
            p.scale = Scale::Dorian;
            p.ext_min7 = true;
            p.chorus = 0.45;
            p.reverb = 0.3;
        }),
        preset("Soft Saw Chords", "Soft Saw", |p| {
            p.ext_6 = true;
            p.spread = Spread::Open;
            p.tone = -0.1;
            p.chorus = 0.35;
            p.reverb = 0.35;
        }),
    ]
}

/// Where the user's presets live: Documents/Posy/Presets.
pub fn user_dir() -> Option<PathBuf> {
    dirs::document_dir().or_else(dirs::home_dir).map(|dir| dir.join("Posy").join("Presets"))
}

/// A file name that is safe on every system, made from a preset name.
fn file_stem(name: &str) -> String {
    let cleaned: String = name
        .trim()
        .chars()
        .map(|c| if c.is_alphanumeric() || matches!(c, ' ' | '-' | '_' | '.' | '(' | ')' | '\'') { c } else { '_' })
        .collect();
    let cleaned = cleaned.trim_matches(|c: char| c == '.' || c == ' ').to_string();
    if cleaned.is_empty() {
        "Preset".into()
    } else {
        cleaned
    }
}

/// Documents / Posy / MIDI: where progressions dragged out as MIDI are written.
pub fn midi_dir() -> Option<PathBuf> {
    Some(user_dir()?.parent()?.join("MIDI"))
}

fn path_for(dir: &Path, name: &str) -> PathBuf {
    dir.join(format!("{}.json", file_stem(name)))
}

/// Every readable preset in a folder, sorted by name. Files that do not parse are skipped.
pub fn load_dir(dir: &Path) -> Vec<Preset> {
    let Ok(entries) = fs::read_dir(dir) else { return Vec::new() };

    let mut presets: Vec<Preset> = entries
        .flatten()
        .map(|entry| entry.path())
        .filter(|path| path.extension().is_some_and(|ext| ext.eq_ignore_ascii_case("json")))
        .filter_map(|path| {
            let text = fs::read_to_string(&path).ok()?;
            let mut preset: Preset = serde_json::from_str(&text).ok()?;
            if preset.name.trim().is_empty() {
                preset.name = path.file_stem()?.to_string_lossy().into_owned();
            }
            preset.params = preset.params.sanitised();
            Some(preset)
        })
        .collect();

    presets.sort_by_key(|p| p.name.to_lowercase());
    presets.dedup_by(|a, b| a.name.eq_ignore_ascii_case(&b.name));
    presets
}

/// Writes a preset into a folder, replacing one of the same name.
pub fn save(dir: &Path, preset: &Preset) -> io::Result<PathBuf> {
    fs::create_dir_all(dir)?;
    let path = path_for(dir, &preset.name);
    let json = serde_json::to_string_pretty(preset).map_err(io::Error::other)?;
    fs::write(&path, json)?;
    Ok(path)
}

/// Removes a preset's file from a folder.
pub fn delete(dir: &Path, name: &str) -> io::Result<()> {
    fs::remove_file(path_for(dir, name))
}

/// What Posy was doing when it was last closed.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Session {
    pub params: Params,
    #[serde(default)]
    pub preset: Option<String>,
    #[serde(default)]
    pub preset_is_user: bool,
    #[serde(default = "default_tempo")]
    pub tempo: f64,
    /// The id of the chosen progression.
    #[serde(default)]
    pub progression: Option<String>,
    /// The id of the rhythm the progression is played in.
    #[serde(default)]
    pub rhythm: Option<String>,
    /// The window's size when it was last open.
    #[serde(default)]
    pub window: Option<[f32; 2]>,
}

fn default_tempo() -> f64 {
    120.0
}

fn session_path() -> Option<PathBuf> {
    user_dir().and_then(|dir| dir.parent().map(|posy| posy.join("session.json")))
}

pub fn load_session() -> Option<Session> {
    load_session_from(&session_path()?)
}

fn load_session_from(path: &Path) -> Option<Session> {
    let text = fs::read_to_string(path).ok()?;
    let mut session: Session = serde_json::from_str(&text).ok()?;
    session.params = session.params.sanitised();
    session.tempo = session.tempo.clamp(40.0, 240.0);
    Some(session)
}

pub fn save_session(session: &Session) -> io::Result<()> {
    save_session_to(&session_path().ok_or_else(|| io::Error::other("no documents folder"))?, session)
}

fn save_session_to(path: &Path, session: &Session) -> io::Result<()> {
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent)?;
    }
    fs::write(path, serde_json::to_string_pretty(session).map_err(io::Error::other)?)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::synth::SOUNDS;

    fn temp_dir(tag: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("posy-preset-test-{}-{tag}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        dir
    }

    #[test]
    fn factory_presets_are_sound() {
        let presets = factory();
        assert!(presets.len() >= 16);
        assert_eq!(presets[0].name, "Init");
        assert_eq!(presets[0].params, Params::default());

        let mut names: Vec<_> = presets.iter().map(|p| p.name.to_lowercase()).collect();
        names.sort();
        names.dedup();
        assert_eq!(names.len(), presets.len(), "names are unique");

        for p in &presets {
            assert_eq!(p.params, p.params.sanitised(), "{} is in range", p.name);
        }

        // Every sound is used by at least one preset.
        for (index, sound) in SOUNDS.iter().enumerate() {
            assert!(presets.iter().any(|p| p.params.sound == index), "{} has no preset", sound.name);
        }
    }

    #[test]
    fn save_load_overwrite_delete() {
        let dir = temp_dir("roundtrip");
        assert!(load_dir(&dir).is_empty());

        let mut mine = factory()[3].clone();
        mine.name = "My Pad / v2?".into();
        let path = save(&dir, &mine).unwrap();
        assert_eq!(path.file_name().unwrap().to_string_lossy(), "My Pad _ v2_.json");
        save(&dir, &Preset { name: "alpha".into(), params: Params::default() }).unwrap();

        let loaded = load_dir(&dir);
        assert_eq!(loaded.len(), 2);
        assert_eq!(loaded[0].name, "alpha");
        assert_eq!(loaded[1], mine, "the name and every setting survive");

        mine.params.reverb = 0.1;
        save(&dir, &mine).unwrap();
        assert_eq!(load_dir(&dir)[1].params.reverb, 0.1, "saving again replaces the file");

        delete(&dir, &mine.name).unwrap();
        assert_eq!(load_dir(&dir).len(), 1);
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn session_round_trip() {
        let dir = temp_dir("session");
        let path = dir.join("Posy").join("session.json");
        assert!(load_session_from(&path).is_none());

        let session = Session { params: factory()[4].params, preset: Some("Glass Arp".into()), preset_is_user: false, tempo: 96.0, progression: Some("pop".into()), rhythm: Some("offbeats".into()), window: Some([1500.0, 745.0]) };
        save_session_to(&path, &session).unwrap();
        assert_eq!(load_session_from(&path), Some(session));
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn bad_files_are_skipped_and_values_clamped() {
        let dir = temp_dir("bad");
        fs::create_dir_all(&dir).unwrap();
        fs::write(dir.join("broken.json"), "{ not json").unwrap();
        fs::write(dir.join("notes.txt"), "hello").unwrap();
        fs::write(dir.join("Loud.json"), r#"{ "name": "", "params": { "volume_db": 99, "sound": "Glass" } }"#).unwrap();

        let loaded = load_dir(&dir);
        assert_eq!(loaded.len(), 1);
        assert_eq!(loaded[0].name, "Loud", "an empty name falls back to the file name");
        assert_eq!(loaded[0].params.volume_db, 6.0);
        assert_eq!(SOUNDS[loaded[0].params.sound].name, "Glass");
        let _ = fs::remove_dir_all(&dir);
    }
}

/// The built-in presets also live in `presets/factory.json`, which the VST3 plugin is built from.
#[cfg(test)]
mod shared_with_plugin {
    use super::*;

    #[test]
    fn factory_file_is_up_to_date() {
        let file: Vec<Preset> = serde_json::from_str(include_str!("../../presets/factory.json")).unwrap();
        assert_eq!(file, factory(), "run the write_factory_file test to refresh presets/factory.json");
    }

    /// Rewrites the shared file: `cargo test --release write_factory_file -- --ignored`.
    #[test]
    #[ignore]
    fn write_factory_file() {
        let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("../presets/factory.json");
        fs::write(path, serde_json::to_string_pretty(&factory()).unwrap() + "\n").unwrap();
    }

    /// Reads a preset the plugin's tests saved (POSY_PRESET_DIR), to check the two agree on the file format.
    #[test]
    #[ignore]
    fn reads_a_preset_saved_by_the_plugin() {
        let dir = std::env::var("POSY_PRESET_DIR").expect("set POSY_PRESET_DIR");
        let presets = load_dir(Path::new(&dir));
        let mine = presets.iter().find(|p| p.name == "Mine").expect("no preset called Mine");

        let mut expected = Params { sound: sound_index("Music Box").unwrap(), ..Params::default() };
        expected.quality = Quality::Minor;
        expected.ext_9 = true;
        expected.scale = Scale::HarmonicMinor;
        expected.arp_rate = ArpRate::SixteenthTriplet;
        expected.arp_octaves = 3;
        expected.key_root = 10;
        expected.tone = -0.35;
        expected.volume_db = -7.5;
        expected.reverb = 0.8;
        assert_eq!(mine.params, expected);
    }
}
