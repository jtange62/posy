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
| Space | Tap to start or stop the progression; hold to play it only while held |

You can also click the on-screen keyboard; lower on a key is louder.

## Mapping pads, knobs and keys (MAP)

Click **MAP** in the header, click one of the marked controls, then press the pad, turn
the knob or type the key that should work it. Esc, or MAP again, when done; Delete clears
the chosen control and a right-click clears the one under the mouse. Play, HOLD, the
progression's chords, the chords of the key, the chord pads, Chord / Strum / Arp, preset
previous and next and the knobs can all be mapped, each to one MIDI note or controller
and one typing key (a letter, a digit or F1 to F12; not Space). A mapped typing key works
its control in place of what it does in the table above. The mappings are kept in
`Documents/Posy/midi-map.json`, which the plugin shares.

## Key, circle of fifths and progressions

The column on the right is about the key you are playing in.

- **Circle of fifths.** Click a chord on the outer ring to pick a major key, or on the
  middle ring for a minor key. This also turns Key lock on, so every key plays the
  chord that belongs to the key. The other scales are still chosen in the header.
- **What lights up.** The key's home chord is coral, the other chords that fit the key
  are teal, and the chord sounding right now is gold. The inner ring holds the
  diminished chords and names only the one in the key.
- **Chords in key.** The seven chords of the key with their Roman numerals. Hold a
  button to hear that chord.
- **Progressions.** Pick one from the list to see it in the current key; its chords
  turn a brighter teal on the circle and get an outline among the chord buttons. The
  play button loops it, one chord to a bar, at the tempo (a tap of Space starts and stops it); the bar being played is lit.
  Hold one of its chords under the list to hear it on its own, with its seventh or
  ninth; that stops the progression if it is playing.
  The HOLD button beside the play button plays the progression from its first chord
  for as long as it is held down, and stops when you let go. Holding Space does the same.
  Major and minor keys each have their own list. The chords go through the same chord
  engine as the keys, so the pads (m7, 9 ...), Strum and Arp all apply to them.
- **Any size.** Drag an edge or corner of the window to make it larger or smaller, or maximise
  it. Everything scales to fit, and the app opens at the size it had last.
- **Genres.** The 137 progressions are grouped: Classic, Pop, Rock, Hip hop, Trap, Drill, House,
  EDM, Synthwave, R&B, Lo-fi, Afrobeats, Latin, Gospel, Jazz and Cinematic. The
  genre progressions bring their own sevenths and ninths (Dm9, G7, Cmaj9 ...), taken
  from the key, so they sound right without holding a pad. Trap and Drill are listed
  for minor keys only; for the half-step sound pick the Phrygian scale in the header.
- **Drag out as MIDI.** Drag the MIDI handle next to the play button onto a track in
  your DAW to drop the progression there as a clip: one bar a chord, struck in the chosen rhythm, in the
  current key and voiced the way you hear them (voicing, spread, bass note and any pads
  that are on). Clicking the handle shows the file instead. The files are kept in
  `Documents/Posy/MIDI`, named after the progression, key and rhythm.
- **Rhythms.** The list under the progressions sets when in the bar the chords are
  struck. There are 46, grouped like the progressions: a Simple group (held for the whole
  bar, halves, quarters, eighths, sixteenths ...) and patterns for each genre, from Pop and
  Rock to Latin (dembow, clave), Jazz (Charleston, bossa) and Cinematic. Any rhythm works
  with any progression. The strip beside it shows the hits across one bar. The rhythm is used when the
  progression plays and in the MIDI you drag out.
- **Keyboard dots.** With Key lock on, a dot marks each key that belongs to the key,
  coral for the home note.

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
| `src/key.rs` | Chords that fit a key, the circle of fifths, progressions and their player |
| `src/performer.rs` | Held keys and keyswitches -> block chord, strum or arp |
| `src/synth.rs` | The sounds and the polyphonic synth |
| `src/fx.rs` | Chorus, delay, reverb |
| `src/engine.rs` | Ties those together; `Params` is every setting |
| `src/presets.rs` | Built-in presets, saving and loading |
| `src/audio.rs`, `src/midi.rs` | Audio output (cpal) and MIDI input (midir) |
| `src/midimap.rs` | Which pad, knob or key works which control, and the file that is kept in |
| `src/ui.rs` | The window (egui) |
| `build.rs` | Gives the Windows executable its icon (`../assets/posy.ico`) |

## Tests

```powershell
cargo test --release
```

`posy --screenshot shot.png` opens the window, plays a chord, saves a picture and quits. Add `--show-idle` for a picture of the window with nothing playing, or `--show-map` for MAP mode.
