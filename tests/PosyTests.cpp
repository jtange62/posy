// Posy tests. Run with no arguments for the chord engine and key-handling tests;
// pass the path to Posy.vst3 to also load the plugin the way a host would.

#include "../Source/ChordEngine.h"
#include "../Source/KeyTools.h"
#include "../Source/Performer.h"
#include "../Source/Presets.h"

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <vector>

using namespace posy;

namespace
{
int failures = 0;
int checks = 0;

void check (bool condition, const std::string& what);

void testKey()
{
    using namespace posy;
    const std::string deg = "\xC2\xB0";  // the degree sign, as UTF-8

    const auto names = [] (int keyRoot, Scale scale)
    {
        std::string all;
        for (const auto& chord : chordsInKey (keyRoot, scale))
            all += chord.name() + " ";
        return all;
    };
    const auto numerals = [] (Scale scale)
    {
        std::string all;
        for (const auto& chord : chordsInKey (0, scale))
            all += chord.numeral() + " ";
        return all;
    };

    // The chords that fit a key.
    check (names (0, Scale::Major) == "C Dm Em F G Am B" + deg + " ", "C major: " + names (0, Scale::Major));
    check (numerals (Scale::Major) == "I ii iii IV V vi vii" + deg + " ", "Major numerals: " + numerals (Scale::Major));
    check (names (9, Scale::Minor) == "Am B" + deg + " C Dm Em F G ", "A minor: " + names (9, Scale::Minor));
    check (numerals (Scale::Minor) == "i ii" + deg + " III iv v VI VII ", "Minor numerals: " + numerals (Scale::Minor));
    check (names (9, Scale::HarmonicMinor) == "Am B" + deg + " C+ Dm E F Ab" + deg + " ", "A harmonic minor: " + names (9, Scale::HarmonicMinor));
    check (names (2, Scale::Dorian) == "Dm Em F G Am B" + deg + " C ", "D dorian: " + names (2, Scale::Dorian));
    check (names (7, Scale::Major) == "G Am Bm C D Em F#" + deg + " ", "G major: " + names (7, Scale::Major));
    check (! isMinorScale (Scale::Major) && ! isMinorScale (Scale::Mixolydian) && ! isMinorScale (Scale::Lydian), "Major-type scales");
    check (isMinorScale (Scale::Minor) && isMinorScale (Scale::Dorian) && isMinorScale (Scale::Phrygian) && isMinorScale (Scale::HarmonicMinor), "Minor-type scales");

    bool keysClear = true, keysMatch = true;
    for (int scale = 0; scale < 7; ++scale)
        for (int keyRoot = 0; keyRoot < 12; ++keyRoot)
            for (const auto& chord : chordsInKey (keyRoot, (Scale) scale))
            {
                keysClear = keysClear && chord.note >= 54 && chord.note <= 76;
                keysMatch = keysMatch && chord.note % 12 == chord.root;
            }
    check (keysClear, "The keys for a key's chords stay clear of the keyswitches");
    check (keysMatch, "Each chord's key is its root");

    // The circle of fifths.
    const auto ring = [] (Ring r, Triad triad)
    {
        std::string all;
        for (int i = 0; i < 12; ++i)
            all += triadName (circleRoot (r, i), triad) + " ";
        return all;
    };
    check (ring (Ring::Major, Triad::Major) == "C G D A E B F# C# Ab Eb Bb F ", "Outer ring: " + ring (Ring::Major, Triad::Major));
    check (ring (Ring::Minor, Triad::Minor) == "Am Em Bm F#m C#m Abm Ebm Bbm Fm Cm Gm Dm ", "Minor ring: " + ring (Ring::Minor, Triad::Minor));
    check (triadName (circleRoot (Ring::Dim, 1), Triad::Dim) == "B" + deg, "B diminished sits under G");

    bool roundTrip = true;
    const std::pair<Ring, Triad> rings[] = { { Ring::Major, Triad::Major }, { Ring::Minor, Triad::Minor }, { Ring::Dim, Triad::Dim } };
    for (const auto& [r, triad] : rings)
        for (int position = 0; position < 12; ++position)
            roundTrip = roundTrip && circlePlace (circleRoot (r, position), triad) == CirclePlace { r, position };
    check (roundTrip, "Every place on the circle maps back to itself");
    check (! circlePlace (0, Triad::Aug).has_value(), "Augmented chords have no place on the circle");

    std::string places;
    for (const auto& chord : chordsInKey (0, Scale::Major))
        if (const auto place = circlePlace (chord.root, chord.triad))
            places += std::to_string ((int) place->ring) + ":" + std::to_string (place->position) + " ";
    check (places == "0:0 1:11 1:1 0:11 0:1 1:0 2:1 ", "C major's chords sit together on the circle: " + places);

    check (triadFromIntervals (0b10010001u) == Triad::Major && triadFromIntervals (0b10001001u | 1u << 10 | 1u << 14) == Triad::Minor
               && triadFromIntervals (0b01001001u) == Triad::Dim && ! triadFromIntervals (0b10100001u).has_value(),
           "Triads are read from a chord's intervals; sus chords have none");

    // Progressions.
    const auto& all = progressions();
    check (all.size() == 17, "Seventeen progressions, got " + std::to_string (all.size()));
    bool wellFormed = true;
    std::set<std::string> ids;
    for (size_t i = 0; i < all.size(); ++i)
    {
        ids.insert (all[i].id);
        wellFormed = wellFormed && all[i].numDegrees > 0 && all[i].numDegrees <= Progression::maxSteps && progressionIndex (all[i].id) == (int) i;
        for (int d = 0; d < all[i].numDegrees; ++d)
            wellFormed = wellFormed && all[i].degrees[d] >= 0 && all[i].degrees[d] < 7;
    }
    check (wellFormed && ids.size() == all.size(), "Progressions are well formed, with different ids");
    check (progressionIndex ("no such thing") == -1, "An unknown progression id gives -1");

    const auto chordNames = [&] (const char* id, int keyRoot, Scale scale)
    {
        std::string text;
        for (const auto& chord : progressionChords (all[(size_t) progressionIndex (id)], keyRoot, scale))
            text += chord.name() + " ";
        return text;
    };
    check (chordNames ("pop", 0, Scale::Major) == "C G Am F ", "Pop in C: " + chordNames ("pop", 0, Scale::Major));
    check (chordNames ("epic", 9, Scale::Minor) == "Am F C G ", "Epic in A minor: " + chordNames ("epic", 9, Scale::Minor));
    check (progressionLabel (all[(size_t) progressionIndex ("pop")], Scale::Major) == "Pop   I \xE2\x80\x93 V \xE2\x80\x93 vi \xE2\x80\x93 IV",
           "Pop is labelled with its numerals");
    check (progressionLabel (all[(size_t) progressionIndex ("blues")], Scale::Major) == "12-bar blues", "Long progressions show their name alone");

    // The player presses one key per bar.
    {
        ProgressionPlayer player;
        ProgressionPlayer::Event events[ProgressionPlayer::maxEvents];
        const int inC[] = { 60, 67, 69, 65 };
        const int inG[] = { 55, 62, 64, 60 };
        const int block = 480, bar = 96000;
        std::string downs;
        int ups = 0;

        for (int index = 0; index < 9 * bar / block; ++index)
        {
            const int count = player.process (inC, 4, block, 48000.0, 120.0, events);
            for (int i = 0; i < count; ++i)
            {
                if (events[i].down)
                    downs += std::to_string (index * block + events[i].time) + ":" + std::to_string (events[i].note) + " ";
                else
                    ++ups;
            }
        }

        check (downs == "0:60 96000:67 192000:69 288000:65 384000:60 480000:67 576000:69 672000:65 768000:60 ", "One key per bar, in order, looping: " + downs);
        check (ups == 8 && player.step() == 0, "Each key is let go as the next is pressed");

        for (int i = 0; i < 100; ++i)
            player.process (inC, 4, block, 48000.0, 120.0, events);
        check (player.step() == 1, "Half a bar on, the second bar is playing");

        int count = player.process (inG, 4, block, 48000.0, 120.0, events);
        check (count == 2 && ! events[0].down && events[0].note == 67 && events[1].down && events[1].note == 62 && player.step() == 1,
               "A key change moves the held chord at once and keeps the place");

        count = player.process (nullptr, 0, block, 48000.0, 120.0, events);
        check (count == 1 && ! events[0].down && events[0].note == 62 && player.step() == -1, "Stopping lets go");
        check (player.process (nullptr, 0, block, 48000.0, 120.0, events) == 0, "Nothing more happens once stopped");

        // Repeated chords are struck again each bar.
        ProgressionPlayer blues;
        const int same[] = { 60, 60, 60 };
        count = blues.process (same, 3, 1000, 1000.0, 600.0, events);
        std::string pattern;
        for (int i = 0; i < count; ++i)
            pattern += std::to_string (events[i].time) + (events[i].down ? "d " : "u ");
        check (pattern == "0d 400u 400d 800u 800d ", "A repeated chord is struck again: " + pattern);
    }
}

void testPresets()
{
    using namespace posy;
    const auto& factory = factoryPresets();
    const auto defaults = defaultPresetValues();

    check (factory.size() == 18, "Eighteen built-in presets, got " + std::to_string (factory.size()));
    check (defaults.size() == 26, "A preset holds all 26 settings");

    if (! factory.empty())
        check (factory.front().name == "Init" && factory.front().values == defaults, "The first preset is Init, with every setting at its default");

    std::set<juce::String> names;
    std::set<int> sounds;
    bool complete = true;
    for (const auto& preset : factory)
    {
        names.insert (preset.name.toLowerCase());
        complete = complete && preset.values.size() == defaults.size();
        if (const auto sound = preset.values.find ("sound"); sound != preset.values.end())
            sounds.insert ((int) sound->second);
    }
    check (names.size() == factory.size(), "Built-in preset names are all different");
    check (complete, "Every built-in preset holds every setting");
    check (sounds.size() == 17, "The built-in presets cover all seventeen sounds, got " + std::to_string (sounds.size()));

    // Writing and reading back gives the same preset, in the file format the Rust app uses.
    Preset mine { "Mine", defaults };
    mine.values["sound"] = 9.0f;
    mine.values["quality"] = 2.0f;
    mine.values["ext9"] = 1.0f;
    mine.values["scale"] = 6.0f;
    mine.values["arpRate"] = 4.0f;
    mine.values["arpOctaves"] = 2.0f;
    mine.values["keyRoot"] = 10.0f;
    mine.values["tone"] = -0.35f;
    mine.values["volume"] = -7.5f;

    const auto text = presetToJson (mine);
    for (const char* expected : { "\"name\": \"Mine\"", "\"sound\": \"Music Box\"", "\"quality\": \"Minor\"", "\"ext_9\": true",
                                  "\"ext_6\": false", "\"scale\": \"HarmonicMinor\"", "\"arp_rate\": \"SixteenthTriplet\"",
                                  "\"arp_octaves\": 3", "\"key_root\": 10", "\"tone\": -0.35", "\"volume_db\": -7.5",
                                  "\"strum_ms\": 35.0" })
        check (text.contains (expected), std::string ("A saved preset contains ") + expected);

    const auto back = presetFromJson (text);
    check (back.has_value() && back->name == "Mine" && back->values == mine.values, "A preset reads back as it was written");

    // Missing settings take their defaults; out-of-range ones are pulled into range; broken files are refused.
    const auto sparse = presetFromJson (R"({"name":"Sparse","params":{"reverb":7.0,"key_root":40,"sound":"No Such Sound"}})");
    check (sparse.has_value() && sparse->values.size() == 26, "Missing settings are filled in");
    if (sparse.has_value())
    {
        check (sparse->values.at ("reverb") == 1.0f && sparse->values.at ("keyRoot") == 11.0f, "Out-of-range values are pulled into range");
        check (sparse->values.at ("sound") == 0.0f && sparse->values.at ("chorus") == 0.25f, "An unknown sound falls back to the first");
    }
    check (! presetFromJson ("not json").has_value(), "A file that is not JSON is refused");
    check (! presetFromJson (R"({"name":"X"})").has_value(), "A file with no settings is refused");
    check (! presetFromJson (R"({"name":"X","params":{"quality":"Loud"}})").has_value(), "A file with an unknown chord type is refused");

    check (presetFileStem ("  A/B: C?  ") == "A_B_ C_", "File names are made safe, got " + presetFileStem ("  A/B: C?  ").toStdString());
    check (presetFileStem ("...") == "Preset", "An unusable name becomes Preset");

    // Save, list, overwrite and delete in a folder.
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("posy-preset-test-" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));
    check (loadPresetFolder (folder).empty(), "A folder that does not exist has no presets");

    juce::File written;
    check (savePreset (folder, mine, &written).wasOk() && written.getFileName() == "Mine.json", "Saving creates the folder and the file");
    check (savePreset (folder, { "alpha", defaults }).wasOk(), "A second preset saves");
    folder.getChildFile ("broken.json").replaceWithText ("{ nope");
    folder.getChildFile ("notes.txt").replaceWithText ("not a preset");

    auto listed = loadPresetFolder (folder);
    check (listed.size() == 2 && listed[0].name == "alpha" && listed[1].name == "Mine", "Presets are listed by name; bad files are skipped");

    mine.values["reverb"] = 0.8f;
    check (savePreset (folder, mine).wasOk(), "Saving again replaces the file");
    listed = loadPresetFolder (folder);
    check (listed.size() == 2 && std::abs (listed[1].values.at ("reverb") - 0.8f) < 1.0e-6f, "The replaced preset holds the new value");

    check (deletePreset (folder, "Mine") && loadPresetFolder (folder).size() == 1, "Deleting removes the preset");

    // Leaves a preset behind for the Rust app's tests to read, when asked to.
    if (const auto out = juce::SystemStats::getEnvironmentVariable ("POSY_PRESET_OUT", {}); out.isNotEmpty())
        check (savePreset (juce::File (out), mine).wasOk(), "Wrote a preset for the Rust app to read");
    folder.deleteRecursively();
}

void check (bool condition, const std::string& what)
{
    ++checks;
    if (! condition)
    {
        ++failures;
        std::cout << "  FAIL: " << what << "\n";
    }
}

std::string describe (const Chord& chord)
{
    std::string s;
    for (int i = 0; i < chord.numNotes; ++i)
        s += (i ? " " : "") + std::to_string (chord.notes[(size_t) i]);
    return s;
}

void checkNotes (const Chord& chord, const std::vector<int>& expected, const std::string& what)
{
    std::vector<int> actual (chord.notes.begin(), chord.notes.begin() + chord.numNotes);
    check (actual == expected, what + " (got " + describe (chord) + ")");
}

std::string nameOf (const Chord& chord) { return chordName (chord.rootPitchClass, chord.intervalMask); }

//==============================================================================
void testChordEngine()
{
    std::cout << "Chord engine\n";

    ChordSpec spec;
    spec.root = 60;
    spec.quality = Quality::Major;
    checkNotes (buildChord (spec), { 36, 55, 60, 64 }, "C major, voice-led, with bass");
    check (nameOf (buildChord (spec)) == "C", "C major is named C");

    spec.bass = false;
    checkNotes (buildChord (spec), { 55, 60, 64 }, "C major without bass");

    spec.spread = Spread::Open;
    checkNotes (buildChord (spec), { 48, 55, 64 }, "C major, open spread");
    spec.spread = Spread::Close;

    spec.root = 57;
    spec.quality = Quality::Minor;
    spec.extensions = extMin7 | ext9;
    spec.bass = true;
    checkNotes (buildChord (spec), { 45, 55, 57, 59, 60, 64 }, "A minor 9");
    check (nameOf (buildChord (spec)) == "Am9", "A minor 9 is named Am9, got " + nameOf (buildChord (spec)));

    // Root position that follows the played key, then first inversion.
    spec = ChordSpec {};
    spec.root = 60;
    spec.quality = Quality::Major;
    spec.extensions = extMaj7;
    spec.voicingMode = VoicingMode::FollowKey;
    spec.bass = false;
    checkNotes (buildChord (spec), { 60, 64, 67, 71 }, "Cmaj7 root position");
    spec.voicing = 0.5f + 1.0f / 6.0f;
    checkNotes (buildChord (spec), { 64, 67, 71, 72 }, "Cmaj7 first inversion");
    spec.voicing = 0.5f - 1.0f / 6.0f;
    checkNotes (buildChord (spec), { 59, 60, 64, 67 }, "Cmaj7 with the seventh dropped below");

    // Names
    const auto named = [] (Quality q, unsigned ext)
    {
        ChordSpec s;
        s.root = 60;
        s.quality = q;
        s.extensions = ext;
        return nameOf (buildChord (s));
    };

    check (named (Quality::Auto, 0) == "C", "Auto without key lock is major");
    check (named (Quality::Major, ext6) == "C6", "C6");
    check (named (Quality::Major, extMin7) == "C7", "C7");
    check (named (Quality::Major, extMaj7 | ext9) == "Cmaj9", "Cmaj9");
    check (named (Quality::Major, ext6 | ext9) == "C6/9", "C6/9");
    check (named (Quality::Major, ext9) == "Cadd9", "Cadd9");
    check (named (Quality::Minor, 0) == "Cm", "Cm");
    check (named (Quality::Minor, extMaj7) == "Cm(maj7)", "Cm(maj7)");
    check (named (Quality::Minor, ext9) == "Cm(add9)", "Cm(add9)");
    check (named (Quality::Sus, 0) == "Csus4", "Csus4");
    check (named (Quality::Sus, extMin7) == "C7sus4", "C7sus4");
    check (named (Quality::Dim, 0) == "Cdim", "Cdim");
    check (named (Quality::Dim, ext6) == "Cdim7", "Cdim7");
    check (named (Quality::Dim, extMin7) == "Cm7b5", "Cm7b5");

    // Key lock: chords follow the scale.
    const auto inKey = [] (int root, unsigned ext, Scale scale = Scale::Major)
    {
        ChordSpec s;
        s.root = root;
        s.extensions = ext;
        s.keyLock = true;
        s.keyRoot = 0;
        s.scale = scale;
        return nameOf (buildChord (s));
    };

    const char* triads[] = { "C", "Dm", "Em", "F", "G", "Am", "Bdim" };
    const char* sevenths[] = { "Cmaj7", "Dm7", "Em7", "Fmaj7", "G7", "Am7", "Bm7b5" };
    const int whiteKeys[] = { 60, 62, 64, 65, 67, 69, 71 };

    for (int i = 0; i < 7; ++i)
    {
        check (inKey (whiteKeys[i], 0) == triads[i], std::string ("C major key: ") + triads[i] + ", got " + inKey (whiteKeys[i], 0));
        check (inKey (whiteKeys[i], extMin7) == sevenths[i], std::string ("C major key: ") + sevenths[i] + ", got " + inKey (whiteKeys[i], extMin7));
    }

    check (inKey (66, 0) == "F#", "Out-of-key root falls back to major");
    check (inKey (67, 0, Scale::Minor) == "Gm", "C minor key: v is Gm");
    check (inKey (67, 0, Scale::HarmonicMinor) == "G", "C harmonic minor key: V is G");
    check (inKey (63, 0, Scale::HarmonicMinor) == "Ebaug", "C harmonic minor key: III is augmented");

    {
        ChordSpec s;
        s.root = 62;
        s.keyLock = true;
        s.quality = Quality::Major;
        check (nameOf (buildChord (s)) == "D", "A held chord type overrides key lock");
    }

    // Every combination gives a playable chord.
    bool ordered = true, inRange = true, bassLowest = true, hasRoot = true;

    for (int root = 0; root < 128; ++root)
        for (int q = 0; q < 5; ++q)
            for (unsigned ext = 0; ext < 16; ++ext)
                for (int mode = 0; mode < 2; ++mode)
                    for (int spread = 0; spread < 3; ++spread)
                        for (int v = 0; v <= 6; ++v)
                        {
                            ChordSpec s;
                            s.root = root;
                            s.quality = (Quality) q;
                            s.extensions = ext;
                            s.voicingMode = (VoicingMode) mode;
                            s.spread = (Spread) spread;
                            s.voicing = (float) v / 6.0f;
                            const auto chord = buildChord (s);

                            for (int i = 0; i < chord.numNotes; ++i)
                            {
                                const int note = chord.notes[(size_t) i];
                                inRange = inRange && note >= 0 && note <= 127;
                                ordered = ordered && (i == 0 || note > chord.notes[(size_t) (i - 1)]);
                            }

                            bassLowest = bassLowest && (chord.bassNote < 0 || chord.notes[0] == chord.bassNote);
                            hasRoot = hasRoot && (chord.intervalMask & 1u) != 0;
                        }

    check (ordered, "Notes are always strictly ascending");
    check (inRange, "Notes are always valid MIDI notes");
    check (bassLowest, "The bass note is always the lowest note");
    check (hasRoot, "Every chord contains its root");
}

//==============================================================================
struct Event { int time; bool on; int note; };

struct Harness
{
    Performer performer;
    PerformSettings settings;
    juce::MidiBuffer pendingInput;
    std::vector<Event> events;
    std::array<bool, 128> sounding {};
    int clock = 0;
    bool doubleOn = false, offWithoutOn = false, passedThroughController = false;

    void send (const juce::MidiMessage& m, int offset = 0) { pendingInput.addEvent (m, offset); }
    void press (int note, int offset = 0)   { send (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), offset); }
    void release (int note, int offset = 0) { send (juce::MidiMessage::noteOff (1, note), offset); }

    void run (int numSamples, double sampleRate = 48000.0, double bpm = 120.0)
    {
        juce::MidiBuffer out;
        performer.process (pendingInput, out, numSamples, sampleRate, bpm, settings);
        pendingInput.clear();

        for (const auto metadata : out)
        {
            const auto m = metadata.getMessage();

            if (m.isNoteOn())
            {
                doubleOn = doubleOn || sounding[(size_t) m.getNoteNumber()];
                sounding[(size_t) m.getNoteNumber()] = true;
                events.push_back ({ clock + metadata.samplePosition, true, m.getNoteNumber() });
            }
            else if (m.isNoteOff())
            {
                offWithoutOn = offWithoutOn || ! sounding[(size_t) m.getNoteNumber()];
                sounding[(size_t) m.getNoteNumber()] = false;
                events.push_back ({ clock + metadata.samplePosition, false, m.getNoteNumber() });
            }
            else if (m.isController())
            {
                passedThroughController = true;
            }
        }

        clock += numSamples;
    }

    std::vector<int> soundingNotes() const
    {
        std::vector<int> notes;
        for (int i = 0; i < 128; ++i)
            if (sounding[(size_t) i])
                notes.push_back (i);
        return notes;
    }

    std::vector<Event> noteOns() const
    {
        std::vector<Event> ons;
        for (const auto& e : events)
            if (e.on)
                ons.push_back (e);
        return ons;
    }
};

void testPerformer()
{
    std::cout << "Key handling\n";

    {
        Harness h;
        h.press (60);
        h.run (512);
        check (h.soundingNotes() == std::vector<int> ({ 36, 55, 60, 64 }), "One key plays a C major chord with bass");
        check ((h.performer.displayChord.load() & 0x80000000u) != 0, "The chord readout is live while a key is held");

        h.send (juce::MidiMessage::controllerEvent (1, 1, 64));
        h.run (512);
        check (h.passedThroughController, "Controllers pass through");

        h.release (60);
        h.run (512);
        check (h.soundingNotes().empty(), "Releasing the key stops the chord");
        check (h.performer.displayChord.load() == 0, "The chord readout clears");
    }

    {
        Harness h;
        h.press (38);  // Min keyswitch
        h.run (256);
        check (h.soundingNotes().empty(), "A keyswitch makes no sound by itself");

        h.press (60);
        h.run (256);
        check (h.soundingNotes() == std::vector<int> ({ 36, 55, 60, 63 }), "Min keyswitch + C plays C minor");

        const auto before = h.events.size();
        h.release (38);
        h.run (256);
        check (h.soundingNotes() == std::vector<int> ({ 36, 55, 60, 64 }), "Releasing the keyswitch returns to C major");
        check (h.events.size() - before == 2, "Only the changed note is re-played");

        h.press (45);  // m7
        h.press (48);  // 9
        h.run (256);
        check (h.soundingNotes() == std::vector<int> ({ 36, 55, 58, 60, 62, 64 }), "m7 + 9 keyswitches make C9");

        h.release (45);
        h.release (48);
        h.release (60);
        h.run (256);
        check (h.soundingNotes().empty(), "All released");
    }

    {
        Harness h;
        h.settings.keyswitches = false;
        h.press (38);
        h.run (256);
        check (! h.soundingNotes().empty(), "With keyswitches off the low keys play chords");
        h.release (38);
        h.run (256);
        check (h.soundingNotes().empty(), "and stop again");
    }

    {
        // Two keys: the newest wins, and releasing it falls back to the older one.
        Harness h;
        h.settings.spec.bass = false;
        h.press (60);
        h.run (256);
        h.press (65);
        h.run (256);
        check (h.soundingNotes() == std::vector<int> ({ 57, 60, 65 }), "Second key takes over with F major");
        h.release (65);
        h.run (256);
        check (h.soundingNotes() == std::vector<int> ({ 55, 60, 64 }), "Releasing it falls back to C major");
        h.release (60);
        h.run (256);
        check (h.soundingNotes().empty(), "All released");
    }

    {
        Harness h;
        h.settings.mode = PerformMode::Strum;
        h.settings.strumMs = 10.0f;  // 480 samples at 48 kHz
        h.press (60);
        for (int i = 0; i < 8; ++i)
            h.run (256);

        const auto ons = h.noteOns();
        const bool timing = ons.size() == 4
                            && ons[0].time == 0 && ons[1].time == 480 && ons[2].time == 960 && ons[3].time == 1440
                            && ons[0].note == 36 && ons[1].note == 55 && ons[2].note == 60 && ons[3].note == 64;
        check (timing, "Strum plays the notes low to high, 10 ms apart");

        h.press (62);
        h.run (100);
        h.release (62);
        h.release (60);
        h.run (2048);
        check (h.soundingNotes().empty(), "Releasing mid-strum leaves nothing sounding");
    }

    {
        Harness h;
        h.settings.mode = PerformMode::Arp;
        h.settings.arpStepBeats = 0.25;  // 6000 samples at 120 bpm, 48 kHz
        h.settings.spec.bass = false;
        h.press (60);
        for (int i = 0; i < 96; ++i)
            h.run (500);

        const auto ons = h.noteOns();
        bool timing = ons.size() == 8;
        const int expected[] = { 55, 60, 64 };
        for (size_t i = 0; timing && i < ons.size(); ++i)
            timing = ons[i].time == (int) i * 6000 && ons[i].note == expected[i % 3];
        check (timing, "Arp steps in sixteenths, up through the chord (" + std::to_string (ons.size()) + " notes)");
        check (h.soundingNotes().size() <= 1, "Arp plays one note at a time");

        h.release (60);
        h.run (500);
        check (h.soundingNotes().empty(), "Releasing the key stops the arp");

        h.settings.spec.bass = true;
        h.press (60);
        h.run (500);
        check (h.sounding[36], "In arp mode the bass note holds underneath");
        h.release (60);
        h.run (500);
        check (h.soundingNotes().empty(), "and stops with the key");
    }

    {
        // Random playing with settings changing underneath: nothing may hang.
        Harness h;
        juce::Random random (1234);
        std::array<bool, 128> held {};

        for (int block = 0; block < 4000; ++block)
        {
            if (random.nextInt (4) == 0)
            {
                const int note = 36 + random.nextInt (48);
                held[(size_t) note] = ! held[(size_t) note];
                if (held[(size_t) note]) h.press (note, random.nextInt (128));
                else                     h.release (note, random.nextInt (128));
            }

            if (random.nextInt (25) == 0)
            {
                h.settings.mode = (PerformMode) random.nextInt (3);
                h.settings.spec.quality = (Quality) random.nextInt (5);
                h.settings.spec.extensions = (unsigned) random.nextInt (16);
                h.settings.spec.voicing = random.nextFloat();
                h.settings.spec.voicingMode = (VoicingMode) random.nextInt (2);
                h.settings.spec.spread = (Spread) random.nextInt (3);
                h.settings.spec.bass = random.nextBool();
                h.settings.spec.keyLock = random.nextBool();
                h.settings.arpPattern = (ArpPattern) random.nextInt (4);
                h.settings.arpOctaves = 1 + random.nextInt (3);
                h.settings.keyswitches = random.nextInt (6) != 0;
            }

            h.run (128);
        }

        for (int note = 0; note < 128; ++note)
            if (held[(size_t) note])
                h.release (note);

        h.run (128);
        h.run (48000);
        check (h.soundingNotes().empty(), "No hanging notes after random playing");
        check (! h.doubleOn, "A note is never started twice without being stopped");
        check (! h.offWithoutOn, "A note is never stopped without having been started");
    }
}

//==============================================================================
float peakOf (const juce::AudioBuffer<float>& buffer)
{
    return buffer.getMagnitude (0, buffer.getNumSamples());
}

void testPlugin (const juce::String& path)
{
    std::cout << "Plugin in a host: " << path << "\n";

    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    format.findAllTypesForFile (descriptions, path);
    check (descriptions.size() == 1, "The VST3 file contains one plugin");
    if (descriptions.isEmpty())
        return;

    const auto& description = *descriptions[0];
    check (description.name == "Posy", "It is named Posy, got " + description.name.toStdString());
    check (description.isInstrument, "It is an instrument");

    const double sampleRate = 48000.0;
    const int blockSize = 512;
    juce::String error;
    auto plugin = format.createInstanceFromDescription (description, sampleRate, blockSize, error);
    check (plugin != nullptr, "It loads: " + error.toStdString());
    if (plugin == nullptr)
        return;

    check (plugin->acceptsMidi(), "It accepts MIDI");
    check (plugin->producesMidi(), "It sends MIDI");
    check (plugin->getTotalNumOutputChannels() == 2, "It has a stereo output");
    check (plugin->getParameters().size() >= 26, "It exposes its parameters (" + std::to_string (plugin->getParameters().size()) + ")");

    plugin->prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), blockSize);
    std::vector<int> notesOut;
    bool finite = true;
    double sumSquares = 0.0;   // of the last runBlocks call, left channel
    double sumSquaresRight = 0.0;
    int samplesMeasured = 0;

    const auto runBlocks = [&] (int numBlocks, const juce::MidiBuffer& firstBlockMidi)
    {
        float peak = 0.0f;
        sumSquares = sumSquaresRight = 0.0;
        samplesMeasured = numBlocks * blockSize;

        for (int i = 0; i < numBlocks; ++i)
        {
            juce::MidiBuffer midi;
            if (i == 0)
                midi = firstBlockMidi;

            buffer.clear();
            plugin->processBlock (buffer, midi);

            for (const auto metadata : midi)
                if (metadata.getMessage().isNoteOn())
                    notesOut.push_back (metadata.getMessage().getNoteNumber());

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int s = 0; s < blockSize; ++s)
                    finite = finite && std::isfinite (buffer.getSample (ch, s));

            for (int s = 0; s < blockSize; ++s)
            {
                sumSquares += buffer.getSample (0, s) * buffer.getSample (0, s);
                sumSquaresRight += buffer.getSample (1, s) * buffer.getSample (1, s);
            }

            peak = juce::jmax (peak, peakOf (buffer));
        }

        return peak;
    };

    check (runBlocks (20, {}) < 1.0e-6f, "It is silent before any key is played");

    juce::MidiBuffer keyDown;
    keyDown.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0);   // Min keyswitch
    keyDown.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 16);
    const float playingPeak = runBlocks (60, keyDown);
    check (playingPeak > 0.02f, "One key makes sound (peak " + std::to_string (playingPeak) + ")");
    check (playingPeak <= 1.0f, "The output stays within full scale");
    check (notesOut == std::vector<int> ({ 36, 55, 60, 63 }), "It sends the C minor chord as MIDI");

    juce::MidiBuffer keyUp;
    keyUp.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    keyUp.addEvent (juce::MidiMessage::noteOff (1, 38), 0);
    runBlocks (750, keyUp);  // 8 seconds for the release and reverb to die away
    const float tailPeak = runBlocks (20, {});
    check (tailPeak < 1.0e-3f, "It falls silent after the key is released (peak " + std::to_string (tailPeak) + ")");
    check (finite, "The output never contains NaN or infinity");

    // Every sound makes sound.
    if (auto* sound = plugin->getParameters()[0])
    {
        bool allSound = true, balanced = true;
        const int numSounds = sound->getNumSteps();

        for (int i = 0; i < numSounds; ++i)
        {
            sound->setValueNotifyingHost ((float) i / (float) juce::jmax (1, numSounds - 1));
            juce::MidiBuffer down, up;
            down.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);
            up.addEvent (juce::MidiMessage::noteOff (1, 64), 0);
            const float peak = runBlocks (60, down);
            const double rmsLeft = std::sqrt (sumSquares / samplesMeasured);
            const double rmsRight = std::sqrt (sumSquaresRight / samplesMeasured);
            runBlocks (200, up);
            allSound = allSound && peak > 0.02f && peak <= 1.0f;
            balanced = balanced && rmsLeft < rmsRight * 1.5 && rmsRight < rmsLeft * 1.5;
            std::cout << "    " << sound->getCurrentValueAsText().paddedRight (' ', 12) << " peak " << juce::String (peak, 3)
                      << "  rms L " << juce::String (rmsLeft, 3) << " R " << juce::String (rmsRight, 3) << "\n";
        }

        check (numSounds == 17, "There are seventeen sounds");
        check (balanced, "Left and right are balanced on every sound");
        check (allSound, "Every sound plays at a sensible level");
    }

    // A sound with no sustain still rings out when the key is let go early.
    {
        const auto named = [&] (const char* name) -> juce::AudioProcessorParameter*
        {
            for (auto* parameter : plugin->getParameters())
                if (parameter->getName (32) == name)
                    return parameter;
            return nullptr;
        };

        auto* sound = named ("Sound");
        auto* reverb = named ("Reverb");
        auto* chorus = named ("Chorus");
        check (sound != nullptr && reverb != nullptr && chorus != nullptr, "Sound, Reverb and Chorus parameters exist");

        if (sound != nullptr && reverb != nullptr && chorus != nullptr)
        {
            const float oldReverb = reverb->getValue(), oldChorus = chorus->getValue();
            sound->setValueNotifyingHost (2.0f / 16.0f);  // Glass
            reverb->setValueNotifyingHost (0.0f);
            chorus->setValueNotifyingHost (0.0f);
            check (sound->getCurrentValueAsText() == "Glass", "Sound 2 is Glass");

            juce::MidiBuffer down, up;
            down.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
            up.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            runBlocks (9, down);   // about 0.1 s
            runBlocks (9, up);
            const float ringing = runBlocks (19, {});  // 0.1 to 0.3 s after release
            check (ringing > 0.01f, "A decaying sound rings out after release (peak " + std::to_string (ringing) + ")");
            runBlocks (300, {});

            reverb->setValueNotifyingHost (oldReverb);
            chorus->setValueNotifyingHost (oldChorus);
        }
    }

    // Settings survive a save and reload.
    auto* voicing = plugin->getParameters()[6];
    check (voicing->getName (32) == "Voicing", "Parameter 6 is Voicing");
    voicing->setValueNotifyingHost (0.8f);
    juce::MemoryBlock state;
    plugin->getStateInformation (state);
    voicing->setValueNotifyingHost (0.1f);
    plugin->setStateInformation (state.getData(), (int) state.getSize());
    runBlocks (4, {});
    check (std::abs (voicing->getValue() - 0.8f) < 0.01f, "Saved settings come back (" + std::to_string (voicing->getValue()) + ")");

    plugin->releaseResources();
}
}

//==============================================================================
int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    testChordEngine();
    testPerformer();
    testPresets();
    testKey();

    if (argc > 1)
        testPlugin (juce::String (argv[1]));

    std::cout << (checks - failures) << " of " << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
