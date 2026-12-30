# Posy

![The Posy plugin window](dist/posy-screenshot.png)

A one-key chord instrument, built as a VST3 plugin and a standalone app with JUCE.

Play a single key and Posy plays a whole chord. Pick the chord type and stack
extensions on the pads, or hold the keyswitch keys with your left hand while you
play roots with your right.

There is also a Rust version of the standalone app, with presets, in [posy-rs](posy-rs/README.md).

## Playing it

| Control | What it does |
| --- | --- |
| **Maj / Min / Sus / Dim** pads | Chord type. Click the lit pad again for Auto (major, or the in-key chord when Key lock is on). |
| **6 / m7 / M7 / 9** pads | Extensions. They stack: m7 + 9 gives a ninth chord. |
| Keyswitches (C2 to C3, white keys) | The same eight pads, held from the keyboard. Roots are played from C#3 up. Turn **Keyswitches** off to use every key as a root. |
| **Key lock**, key and scale | With the chord type on Auto, each key plays the chord that belongs to the scale, and extensions stay in the scale. |
| **Voicing** knob | Voice-lead mode: moves the register the chord sits in; chords invert on their own to stay there. Follow key mode: picks the inversion. |
| **Spread** | Close, Open (drop 2) or Wide. |
| **Bass note** | Adds the root underneath. |
| **Chord / Strum / Arp** | Play the notes together, strummed low to high, or arpeggiated in time with the host tempo. |
| **Sound**, Tone, Attack, Release | Seventeen built-in sounds and their trims. |
| Chorus, Delay, Reverb, Volume | Effects and output level. |

The chord notes are also sent out as MIDI, so Posy can drive another instrument.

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
  play button loops it, one chord to a bar, at the tempo; the bar being played is lit.
  Hold one of its chords under the list to hear it on its own, with its seventh or
  ninth; that stops the progression if it is playing.
  The HOLD button beside the play button plays the progression from its first chord
  for as long as it is held down, and stops when you let go.
  While the DAW plays, HOLD still starts on the first chord, and the chords change on the
  DAW's bar lines. A key you are holding yourself is not let go when a chord of the same
  note is pressed and released in the window.
  In a DAW it follows the transport: while the DAW plays, the chords change on its bar
  lines (bar one plays the first chord, and loops and jumps are followed), and when
  the DAW stops the progression goes quiet and waits, starting again with playback.
  With the DAW stopped, the play button previews the progression on its own.
  Major and minor keys each have their own list. The chords go through the same chord
  engine as the keys, so the pads (m7, 9 ...), Strum and Arp all apply to them.
- **Any size.** Drag the corner of the window (or the edge of the standalone app) to make it
  larger or smaller, from 60% to 200%. Everything scales with it, and the plugin opens at the
  size it had last, saved with your project.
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
  progression plays and in the MIDI you drag out, and in the plugin it stays on the DAW's sixteenths.
- **Keyboard dots.** With Key lock on, a dot marks each key that belongs to the key,
  coral for the home note.

## Mapping pads, knobs and keys (MAP)

Click **MAP** in the header and every control that can be mapped is marked. Click one,
then press the pad, turn the knob or type the key that should work it; its tag shows what
it is mapped to. Click MAP again, or press Esc, when you are done.

- **What can be mapped:** Play and HOLD, each chord of the chosen progression, the seven
  chords of the key, the eight chord pads, Chord / Strum / Arp, preset previous and next,
  and the eight knobs.
- **What it can be mapped to:** a MIDI note (a pad or a key of your controller), a MIDI
  controller (a knob, or a button that sends one: it is down in its top half), or a
  typing key: a letter, a digit or F1 to F12. A control can have one MIDI source and one
  typing key. A knob only follows a controller.
- **Clearing:** Delete or Backspace clears the chosen control; right-clicking a marked
  control clears it too.
- A mapped note or controller no longer plays: it works its control instead, on any MIDI
  channel. The sustain pedal and Space cannot be mapped. In the plugin Space always goes
  to the DAW, and typing keys only reach Posy while its window has the keyboard, so in a
  DAW a pad is the dependable choice.
- The mappings are kept in `Documents/Posy/midi-map.json`, shared by the plugin (every
  instance) and the Rust app. Each reads the file when it opens.

## Presets

The preset bar under the header works the same in the plugin and the Rust app.
The list has the built-in presets first, then your own.

- **Save** writes over your own preset, or asks for a name if a built-in one is loaded.
- **Save as** always asks for a name.
- **Delete** removes one of your own presets (built-in ones can't be deleted).
- A `*` after the name means the settings have changed since the preset was loaded.
- **<** and **>** step through the list.

Your presets are JSON files in `Documents\Posy\Presets`, one per preset. The plugin
and the Rust app share that folder and file format, so a preset saved in one appears
in the other. The plugin also stores which preset is loaded in the DAW project.

The built-in presets are defined in `posy-rs/src/presets.rs` and written out to
[presets/factory.json](presets/factory.json), which the plugin is built from. After
changing them, refresh the file (a Rust test fails if it is out of date):

```powershell
cargo test --release --manifest-path posy-rs/Cargo.toml write_factory_file -- --ignored
```

## Building

Needs CMake 3.22+ and Visual Studio 2022 (or the Build Tools) with the C++ workload.
JUCE 9.0.7 is downloaded during configure.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Posy_VST3 Posy_Standalone PosyTests
```

If the project sits in a deeply nested folder, put the build folder somewhere with
a short path (for example `-B C:\b\posy`): JUCE's file paths are long.

The plugin is built to `build\Posy_artefacts\Release\VST3\Posy.vst3`. Copy that
folder to `C:\Program Files\Common Files\VST3` and rescan plugins in your DAW.

### Icon

The icon in `assets/` (a PNG for the plugin's standalone app, a PNG and an `.ico` for the
Rust app) is drawn by a script, so it can be changed and redrawn:

```
node tools/make-icon.js
```

## Tests

```powershell
build\PosyTests_artefacts\Release\PosyTests.exe build\Posy_artefacts\Release\VST3\Posy.vst3
```

Without the argument it runs the chord and key-handling tests only. With it, it
also loads the VST3 the way a host does, plays it and checks the audio and MIDI output.

## Licence note

JUCE is dual-licensed (AGPLv3 or a commercial JUCE licence). That matters if you
distribute the plugin.
