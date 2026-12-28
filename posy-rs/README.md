# Posy (Rust standalone)

The same one-key chord instrument as the VST3 plugin in the parent folder, written
in Rust as a standalone app: same chord engine, same seventeen sounds and effects,
plus presets.

```powershell
cargo run --release
```

It plays through the default audio output and listens to every MIDI input it finds
at startup ("Rescan MIDI" picks up a controller plugged in later).

## Playing without a MIDI keyboard

| Keys | What they do |
| --- | --- |
| A S D F G H J K L, and W E T Y U O P | Notes, laid out like a piano from middle C |
| 1 2 3 4 | Hold Maj, Min, Sus, Dim |
| 5 6 7 8 | Hold 6, m7, M7, 9 |
| Z / X | Octave down / up |

You can also click the on-screen keyboard; lower on a key is louder.

## Presets

A preset stores every setting except tempo. The list has the built-in presets
first, then your own.

- **Save** writes over your own preset, or asks for a name if a built-in one is loaded.
- **Save as** always asks for a name.
- **Delete** removes one of your own presets (built-in ones can't be deleted).
- A `*` after the name means the settings have changed since the preset was loaded.

Your presets are plain JSON files in `Documents\Posy\Presets`, one per preset, so
they can be copied, shared or edited by hand. The VST3 plugin uses the same folder
and format, so presets saved in either show up in both. Posy also remembers its last settings
in `Documents\Posy\session.json` and restores them at the next start.

## Layout

| File | What it holds |
| --- | --- |
| `src/chord.rs` | One key + chord type + voicing settings -> the notes of a chord |
| `src/performer.rs` | Held keys and keyswitches -> block chord, strum or arp |
| `src/synth.rs` | The sounds and the polyphonic synth |
| `src/fx.rs` | Chorus, delay, reverb |
| `src/engine.rs` | Ties those together; `Params` is every setting |
| `src/presets.rs` | Built-in presets, saving and loading |
| `src/audio.rs`, `src/midi.rs` | Audio output (cpal) and MIDI input (midir) |
| `src/ui.rs` | The window (egui) |

## Tests

```powershell
cargo test --release
```

`posy --screenshot shot.png` opens the window, plays a chord, saves a picture and quits.
