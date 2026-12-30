// Posy tests. Run with no arguments for the chord engine and key-handling tests;
// pass the path to Posy.vst3 to also load the plugin the way a host would.

#include "../Source/ChordEngine.h"
#include "../Source/KeyTools.h"
#include "../Source/MidiMap.h"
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

// The size and FNV-1a hash of the MIDI file for "Pop" in C major with default settings.
constexpr size_t CLIP_SIZE = 184;
constexpr uint32_t CLIP_HASH = 4154231313u;
// The same for "Deep" with default settings in the "Piano" rhythm.
constexpr size_t RHYTHM_CLIP_SIZE = 1141;
constexpr uint32_t RHYTHM_CLIP_HASH = 973933692u;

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
    check (all.size() == 137, "137 progressions, got " + std::to_string (all.size()));
    bool wellFormed = true;
    std::set<std::string> ids;
    for (size_t i = 0; i < all.size(); ++i)
    {
        ids.insert (all[i].id);
        wellFormed = wellFormed && all[i].numDegrees > 0 && all[i].numDegrees <= Progression::maxSteps && progressionIndex (all[i].id) == (int) i;
        wellFormed = wellFormed && (std::string (all[i].colours).empty() || (int) std::string (all[i].colours).size() == all[i].numDegrees);
        for (int d = 0; d < all[i].numDegrees; ++d)
            wellFormed = wellFormed && all[i].degrees[d] >= 0 && all[i].degrees[d] < 7;
    }
    check (wellFormed && ids.size() == all.size(), "Progressions are well formed, with different ids");

    // No two in the same list are the same chords, and none shares its name with another of its genre and tonality.
    bool distinct = true;
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j)
        {
            const bool sameChords = all[i].minor == all[j].minor && all[i].numDegrees == all[j].numDegrees
                                    && std::equal (all[i].degrees, all[i].degrees + all[i].numDegrees, all[j].degrees)
                                    && std::string (all[i].colours) == all[j].colours;
            const bool sameName = all[i].minor == all[j].minor && std::string (all[i].genre) == all[j].genre && std::string (all[i].name) == all[j].name;
            distinct = distinct && ! sameChords && ! sameName;
        }
    check (distinct, "No progression is listed twice");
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

    // Genres, and the sevenths and ninths some progressions add.
    {
        const auto& genres = progressionGenres();
        std::string listed;
        for (const char* genre : genres)
            listed += std::string (genre) + ", ";
        check (listed == "Classic, Pop, Rock, Hip hop, Trap, Drill, House, EDM, Synthwave, R&B, Lo-fi, Afrobeats, Latin, Gospel, Jazz, Cinematic, ", "The genres: " + listed);

        check (chordNames ("gospel-choir", 0, Scale::Major) == "Em7 Am7 Dm7 G7 ", "Choir in C: " + chordNames ("gospel-choir", 0, Scale::Major));
        check (chordNames ("edm-festival", 0, Scale::Major) == "F Am G C ", "Festival in C: " + chordNames ("edm-festival", 0, Scale::Major));
        check (chordNames ("synth-neon", 9, Scale::Minor) == "F G Em Am ", "Neon in A minor: " + chordNames ("synth-neon", 9, Scale::Minor));
        check (chordNames ("cine-saga", 9, Scale::Minor) == "Am F C G Am F Dm Em ", "Saga in A minor: " + chordNames ("cine-saga", 9, Scale::Minor));

        check (chordNames ("circle", 0, Scale::Major) == "C F B\xC2\xB0 Em Am Dm G C ", "Circle of fifths in C: " + chordNames ("circle", 0, Scale::Major));
        check (chordNames ("jazz-251", 0, Scale::Major) == "Dm7 G7 Cmaj7 Cmaj7 ", "Two five one in C: " + chordNames ("jazz-251", 0, Scale::Major));
        check (chordNames ("rnb-silk", 0, Scale::Major) == "Fmaj9 Em7 Dm7 G9 ", "Silk in C: " + chordNames ("rnb-silk", 0, Scale::Major));
        check (chordNames ("drill-slide", 9, Scale::Minor) == "Am F Em Em ", "Slide in A minor: " + chordNames ("drill-slide", 9, Scale::Minor));
        check (chordNames ("afro-logdrum", 9, Scale::Minor) == "Dm7 Am9 Em7 Am9 ", "Log drum in A minor: " + chordNames ("afro-logdrum", 9, Scale::Minor));
        check (chordNames ("jazz-leaves", 9, Scale::Minor) == "Dm7 G7 Cmaj7 Fmaj7 Bm7b5 Em7 Am7 Am7 ", "Falling leaves in A minor: " + chordNames ("jazz-leaves", 9, Scale::Minor));

        bool known = true;
        for (const auto& p : all)
            known = known && std::find_if (genres.begin(), genres.end(), [&] (const char* g) { return std::string (g) == p.genre; }) != genres.end();
        check (known, "Every progression belongs to a listed genre");

        const auto count = [&] (const char* genre, bool minor)
        {
            return (int) std::count_if (all.begin(), all.end(), [&] (const Progression& p) { return std::string (p.genre) == genre && p.minor == minor; });
        };
        check (count ("Hip hop", false) + count ("Hip hop", true) == 10 && count ("Trap", true) == 12 && count ("House", false) + count ("House", true) == 11,
               "Hip hop, trap and house have the progressions expected");
        check (count ("Classic", false) == 15 && count ("Classic", true) == 11, "The classics: 15 major, 11 minor");
        check (count ("Trap", false) == 0 && count ("Drill", false) == 0 && count ("Drill", true) == 5, "Trap and drill are for minor keys");
        check (count ("Afrobeats", false) == 3 && count ("Afrobeats", true) == 3 && count ("Jazz", false) == 4 && count ("Jazz", true) == 3,
               "Afrobeats and jazz have progressions for both major and minor keys");

        check (chordNames ("hiphop-soul", 0, Scale::Major) == "Fmaj7 Em7 Dm7 Cmaj7 ", "Soul sample in C: " + chordNames ("hiphop-soul", 0, Scale::Major));
        check (chordNames ("house-deep", 9, Scale::Minor) == "Am9 Dm9 Fmaj7 Em7 ", "Deep in A minor: " + chordNames ("house-deep", 9, Scale::Minor));
        check (chordNames ("rnb-neo", 0, Scale::Major) == "Dm9 G7 Cmaj9 Fmaj7 ", "Neo soul in C: " + chordNames ("rnb-neo", 0, Scale::Major));
        check (chordNames ("rnb-velvet", 9, Scale::Minor) == "Dm7 G7 Cmaj7 Fmaj7 ", "Velvet in A minor: " + chordNames ("rnb-velvet", 9, Scale::Minor));
        check (chordNames ("trap-step", 4, Scale::Phrygian) == "Em F ", "Half step in E phrygian: " + chordNames ("trap-step", 4, Scale::Phrygian));
        check (chordNames ("trap-sad", 9, Scale::Minor) == "F G Am Am ", "Sad in A minor: " + chordNames ("trap-sad", 9, Scale::Minor));
        check (progressionLabel (all[(size_t) progressionIndex ("hiphop-boombap")], Scale::Minor) == "Boom bap   i \xE2\x80\x93 iv", "Labels keep to plain numerals");

        ProgressionStep steps[Progression::maxSteps];
        const int numSteps = progressionSteps (all[(size_t) progressionIndex ("rnb-neo")], 0, Scale::Major, steps);
        check (numSteps == 4 && steps[0].note == 62 && steps[1].note == 67 && steps[2].note == 60 && steps[3].note == 65, "Neo soul presses D, G, C, F");
        check (steps[0].extensions == (extMin7 | ext9) && steps[1].extensions == extMin7 && steps[2].extensions == (extMin7 | ext9) && steps[3].extensions == extMin7,
               "and asks for ninths and sevenths");
        check (progressionSteps (all[0], 0, Scale::Major, steps) == 4 && steps[0].extensions == 0, "The classics stay triads");
    }

    // The MIDI clip of a progression.
    {
        const auto pitchClasses = [] (const std::vector<ClipNote>& notes, double start)
        {
            std::set<int> classes;
            for (const auto& n : notes)
                if (n.start == start)
                    classes.insert (n.note % 12);
            return classes;
        };

        ChordSpec settings;      // C major, voice-led, close, with a bass note
        const auto pop = progressionClip (all[(size_t) progressionIndex ("pop")], settings);
        check (pop.size() == 16, "Pop is four chords of three notes and a bass note, got " + std::to_string (pop.size()));
        check (pitchClasses (pop, 0.0) == std::set<int> ({ 0, 4, 7 }) && pitchClasses (pop, 4.0) == std::set<int> ({ 7, 11, 2 })
                   && pitchClasses (pop, 8.0) == std::set<int> ({ 9, 0, 4 }) && pitchClasses (pop, 12.0) == std::set<int> ({ 5, 9, 0 }),
               "The clip holds C, G, Am and F, a bar each");
        check (std::all_of (pop.begin(), pop.end(), [] (const ClipNote& n) { return n.length == 4.0 && n.velocity == 96; }), "Every note lasts its bar");

        settings.keyRoot = 9;
        settings.scale = Scale::Minor;
        settings.bass = false;
        settings.spread = Spread::Open;
        const auto deep = progressionClip (all[(size_t) progressionIndex ("house-deep")], settings);
        check (deep.size() == 5 + 5 + 4 + 4, "Deep in A minor is two ninths and two sevenths, got " + std::to_string (deep.size()));
        check (pitchClasses (deep, 0.0) == std::set<int> ({ 9, 0, 4, 7, 11 }) && pitchClasses (deep, 8.0) == std::set<int> ({ 5, 9, 0, 4 }), "Am9 then, in bar three, Fmaj7");

        {
            ChordSpec expected = settings;
            expected.root = 69;
            expected.keyLock = true;
            expected.extensions = extMin7 | ext9;
            const auto chord = buildChord (expected);
            bool same = true;
            for (int i = 0; i < chord.numNotes; ++i)
                same = same && deep[(size_t) i].note == chord.notes[(size_t) i];
            check (same, "The clip is voiced the way the chord engine voices it");
        }

        settings.extensions = ext6;
        check (progressionClip (all[(size_t) progressionIndex ("pop")], settings).size() == 16, "Pads that are on are part of the clip");
        check (progressionClipName (all[(size_t) progressionIndex ("pop")], 7, Scale::Major) == "Pop in G major"
                   && progressionClipName (all[(size_t) progressionIndex ("trap-step")], 4, Scale::Phrygian) == "Half step in E phrygian", "Clips are named after the progression and key");

        // The file itself, read back with JUCE's own MIDI file reader.
        const auto bytes = midiFileBytes (pop, "Pop in C major");
        juce::MemoryInputStream stream (bytes.data(), bytes.size(), false);
        juce::MidiFile file;
        const bool readable = file.readFrom (stream);
        check (readable && file.getNumTracks() == 1 && file.getTimeFormat() == 480, "The MIDI file is one track at 480 ticks to the beat");

        if (readable && file.getNumTracks() == 1)
        {
            const auto& track = *file.getTrack (0);
            std::string ons;
            int numOns = 0, numOffs = 0;
            bool lengthsRight = true, offsFirst = true;
            juce::String trackName;
            double lastOffAtBarLine = -1.0;

            for (int i = 0; i < track.getNumEvents(); ++i)
            {
                const auto& m = track.getEventPointer (i)->message;

                if (m.isTrackNameEvent())
                    trackName = m.getTextFromTextMetaEvent();

                if (m.isNoteOn())
                {
                    ++numOns;
                    if (m.getTimeStamp() == 1920.0)
                        ons += std::to_string (m.getNoteNumber()) + " ";
                    offsFirst = offsFirst && lastOffAtBarLine != m.getTimeStamp() - 1.0;
                }
                else if (m.isNoteOff())
                {
                    ++numOffs;
                    lengthsRight = lengthsRight && std::fmod (m.getTimeStamp(), 1920.0) == 0.0 && m.getTimeStamp() > 0.0;
                }
            }

            check (numOns == 16 && numOffs == 16 && lengthsRight, "Sixteen notes, each ending on a bar line");
            check (ons == "43 55 59 62 ", "Bar two is G with its bass note: " + ons);
            check (trackName == "Pop in C major", "The track carries the clip's name");
            check (file.getLastTimestamp() == 7680.0, "The file is four bars long, got " + std::to_string (file.getLastTimestamp()));

            // Where a chord repeats, each note ends before it starts again.
            const auto blues = midiFileBytes (progressionClip (all[(size_t) progressionIndex ("blues")], ChordSpec {}), "Blues");
            juce::MemoryInputStream bluesStream (blues.data(), blues.size(), false);
            juce::MidiFile bluesFile;
            bool ordered = bluesFile.readFrom (bluesStream) && bluesFile.getNumTracks() == 1;
            if (ordered)
            {
                std::set<int> sounding;
                const auto& bluesTrack = *bluesFile.getTrack (0);
                for (int i = 0; i < bluesTrack.getNumEvents(); ++i)
                {
                    const auto& m = bluesTrack.getEventPointer (i)->message;
                    if (m.isNoteOn())        ordered = ordered && sounding.insert (m.getNoteNumber()).second;
                    else if (m.isNoteOff())  ordered = ordered && sounding.erase (m.getNoteNumber()) == 1;
                }
                ordered = ordered && sounding.empty() && bluesFile.getLastTimestamp() == 12.0 * 1920.0;
            }
            check (ordered, "A repeated chord's notes end before they start again, over twelve bars");
            juce::ignoreUnused (offsFirst);
        }

        // The same bytes as the Rust app writes (posy-rs/src/key.rs has the same number).
        uint32_t hash = 2166136261u;
        for (const auto b : bytes)
            hash = (hash ^ b) * 16777619u;
        check (bytes.size() == CLIP_SIZE && hash == CLIP_HASH, "The MIDI file matches the Rust app's: " + std::to_string (bytes.size()) + " bytes, hash " + std::to_string (hash));
    }

    // The player presses one key per bar.
    {
        ProgressionPlayer player;
        ProgressionPlayer::Event events[ProgressionPlayer::maxEvents];
        const ProgressionStep inC[] = { { 60, 0 }, { 67, 0 }, { 69, 0 }, { 65, 0 } };
        const ProgressionStep inG[] = { { 55, 0 }, { 62, 0 }, { 64, 0 }, { 60, 0 } };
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
        const ProgressionStep same[] = { { 60, 0 }, { 60, 0 }, { 60, 0 } };
        count = blues.process (same, 3, 1000, 1000.0, 600.0, events);
        std::string pattern;
        for (int i = 0; i < count; ++i)
            pattern += std::to_string (events[i].time) + (events[i].down ? "d " : "u ");
        check (pattern == "0d 400u 400d 800u 800d ", "A repeated chord is struck again: " + pattern);

        // Following a host: bar n of the host plays step n, changing on its bar lines.
        {
            ProgressionPlayer synced;
            std::string syncedDowns;
            int syncedUps = 0;
            const double samplesPerBeat = 24000.0;

            // Joined a beat and a half into the host's third bar, then on for six bars.
            const int startSample = (int) (9.5 * samplesPerBeat);
            for (int sample = startSample; sample < startSample + 6 * bar; sample += block)
            {
                const double beats = sample / samplesPerBeat;
                const auto hostBar = (long long) std::floor (beats / 4.0);
                const int n = synced.processSynced (inC, 4, block, 48000.0, 120.0, hostBar, beats - 4.0 * (double) hostBar, 4.0, events);
                for (int i = 0; i < n; ++i)
                {
                    if (events[i].down)
                        syncedDowns += std::to_string (sample + events[i].time) + ":" + std::to_string (events[i].note) + " ";
                    else
                        ++syncedUps;
                }
            }

            check (syncedDowns == "228000:69 288000:65 384000:60 480000:67 576000:69 672000:65 768000:60 ",
                   "It joins in the host's third bar and changes on its bar lines: " + syncedDowns);
            check (syncedUps == 6 && synced.step() == 0, "with one chord held at a time");

            // The host jumps (a loop, or the user clicking in the timeline).
            int n = synced.processSynced (inC, 4, block, 48000.0, 120.0, 13, 2.0, 4.0, events);
            check (n == 2 && ! events[0].down && events[1].down && events[1].note == 67 && events[1].time == 0 && synced.step() == 1,
                   "A jump to bar fourteen plays the second chord at once");
            n = synced.processSynced (inC, 4, block, 48000.0, 120.0, 13, 2.02, 4.0, events);
            check (n == 0, "and then holds it");

            // A block that starts a hair short of a bar line already crossed is the new bar, not the old one again.
            n = synced.processSynced (inC, 4, 48000, 48000.0, 120.0, 13, 3.0, 4.0, events);
            check (n == 2 && events[1].time == 24000 && events[1].note == 69, "The bar line falls mid-block");
            n = synced.processSynced (inC, 4, block, 48000.0, 120.0, 13, 3.999, 4.0, events);
            check (n == 0 && synced.step() == 2, "A block that starts just short of a bar line already crossed changes nothing");
            n = synced.processSynced (inC, 4, block, 48000.0, 120.0, 14, 0.019, 4.0, events);
            check (n == 0 && synced.step() == 2, "nor does the next one");

            // Before the start of the timeline (a count-in), and other time signatures.
            ProgressionPlayer early;
            n = early.processSynced (inC, 4, block, 48000.0, 120.0, -1, 3.0, 4.0, events);
            check (n == 1 && events[0].note == 65 && early.step() == 3, "The bar before bar one plays the last chord");

            ProgressionPlayer waltz;
            n = waltz.processSynced (inC, 4, 96000, 48000.0, 120.0, 0, 0.0, 3.0, events);
            check (n == 3 && events[0].time == 0 && events[2].down && events[2].time == 72000 && events[2].note == 67, "In 3/4 a bar is three beats");

            // Repeated chords are struck again on each bar line, and stopping lets go.
            ProgressionPlayer again;
            n = again.processSynced (same, 3, 1000, 1000.0, 600.0, 0, 0.0, 4.0, events);
            std::string struck;
            for (int i = 0; i < n; ++i)
                struck += std::to_string (events[i].time) + (events[i].down ? "d " : "u ");
            check (struck == "0d 400u 400d 800u 800d ", "A repeated chord is struck again on the bar line: " + struck);
            n = again.processSynced (same, 0, 1000, 1000.0, 600.0, 3, 0.0, 4.0, events);
            check (n == 1 && ! events[0].down && again.step() == -1, "Stopping lets go when following a host too");

            // Handing over between counting and following keeps the chord that is held.
            ProgressionPlayer handover;
            handover.process (inC, 4, block, 48000.0, 120.0, events);
            n = handover.processSynced (inC, 4, block, 48000.0, 120.0, 0, 1.0, 4.0, events);
            check (n == 2 && events[1].note == 60, "When the host starts, the chord is struck with it");
            n = handover.process (inC, 4, block, 48000.0, 120.0, events);
            check (n == 2 && events[1].note == 60 && handover.step() == 0, "Going back to counting carries on from the same bar");
            n = handover.process (inC, 4, block, 48000.0, 120.0, events);
            check (n == 0, "and then holds the chord");
        }

        // Rhythms: the bar's key goes down on each hit and comes up at its end.
        {
            const auto& allRhythms = rhythms();
            const auto rhythm = [&] (const char* id) { return &allRhythms[(size_t) rhythmIndex (id)]; };

            check (allRhythms.size() == 46 && std::string (allRhythms[0].id) == "held" && rhythmIndex ("held") == 0 && rhythmIndex ("nothing") == -1,
                   "46 rhythms, the first of them the held one");

            bool tidy = true;
            std::set<std::string> rhythmIds;
            for (const auto& r : allRhythms)
            {
                rhythmIds.insert (r.id);
                tidy = tidy && r.numHits >= 1 && r.numHits <= Rhythm::maxHits;
                tidy = tidy && std::find_if (rhythmGroups().begin(), rhythmGroups().end(), [&] (const char* g) { return std::string (g) == r.group; }) != rhythmGroups().end();

                for (int h = 0; h < r.numHits; ++h)
                {
                    tidy = tidy && r.hits[h].start >= 0.0f && r.hits[h].length > 0.0f && r.hits[h].start + r.hits[h].length <= 16.0f;
                    tidy = tidy && (h == 0 || r.hits[h].start >= r.hits[h - 1].start + r.hits[h - 1].length);
                }
            }
            check (tidy && rhythmIds.size() == allRhythms.size(), "Rhythms are well formed: hits in order, inside the bar, not overlapping");

            // Every edge of a rhythm over some bars, as "time:note" for a key going down and "time:u" for one coming up.
            const auto play = [&] (const Rhythm* r, int bars, int blockSize)
            {
                ProgressionPlayer p;
                std::string log;
                for (int sample = 0; sample < bars * bar; sample += blockSize)
                {
                    const int n = p.process (inC, 4, blockSize, 48000.0, 120.0, events, r);
                    for (int i = 0; i < n; ++i)
                        log += std::to_string (sample + events[i].time) + ":" + (events[i].down ? std::to_string (events[i].note) : std::string ("u")) + " ";
                }
                return log;
            };

            const std::string offbeats = "12000:60 21000:u 36000:60 45000:u 60000:60 69000:u 84000:60 93000:u "
                                         "108000:67 117000:u 132000:67 141000:u 156000:67 165000:u 180000:67 189000:u ";
            check (play (rhythm ("offbeats"), 2, block) == offbeats, "Offbeats strikes on the 'and' of each beat: " + play (rhythm ("offbeats"), 2, block));
            check (play (rhythm ("offbeats"), 2, 512) == offbeats && play (rhythm ("offbeats"), 2, 7919) .substr (0, offbeats.size()) == offbeats,
                   "The block size makes no difference to where the hits land");
            check (play (rhythm ("halves"), 1, block) == "0:60 48000:u 48000:60 ", "Halves strikes twice a bar: " + play (rhythm ("halves"), 1, block));
            check (play (rhythm ("dotted"), 1, block) == "0:60 18000:u 18000:60 36000:u 36000:60 ", "Dotted: " + play (rhythm ("dotted"), 1, block));
            check (play (rhythm ("twofour"), 1, block) == "24000:60 42000:u 72000:60 90000:u ", "Two and four: " + play (rhythm ("twofour"), 1, block));
            check (play (rhythm ("clave"), 1, block) == "0:60 18000:u 18000:60 36000:u 36000:60 60000:u 60000:60 72000:u 72000:60 ", "Clave: " + play (rhythm ("clave"), 1, block));
            {
                const auto sixteenths = play (rhythm ("sixteenths"), 1, block);
                int strikes = 0;
                for (size_t at = sixteenths.find (":60 "); at != std::string::npos; at = sixteenths.find (":60 ", at + 1))
                    ++strikes;
                check (strikes == 16, "Sixteenths strikes sixteen times a bar, got " + std::to_string (strikes));
            }

            // Every group has rhythms, and they are listed group by group.
            {
                bool grouped = true;
                size_t place = 0;
                std::set<std::string> used;
                for (const auto& r : allRhythms)
                {
                    while (place < rhythmGroups().size() && std::string (rhythmGroups()[place]) != r.group)
                        ++place;
                    grouped = grouped && place < rhythmGroups().size();
                    used.insert (r.group);
                }
                check (grouped && used.size() == rhythmGroups().size() && rhythmGroups().size() == 16, "The rhythms come in 16 groups, none of them empty");
            }
            check (play (rhythm ("held"), 2, block) == play (nullptr, 2, block) && play (nullptr, 2, block) == "0:60 96000:u 96000:67 ", "Held is the whole bar, as with no rhythm");

            // Following a host: a hit is joined part-way through; a gap stays silent until the next hit.
            ProgressionPlayer p;
            int n = p.processSynced (inC, 4, block, 48000.0, 120.0, 2, 0.25, 4.0, events, rhythm ("offbeats"));
            check (n == 0 && p.step() == 2, "Joining between hits plays nothing yet, but the bar is known");
            n = p.processSynced (inC, 4, block, 48000.0, 120.0, 2, 0.49, 4.0, events, rhythm ("offbeats"));
            check (n == 1 && events[0].down && events[0].note == 69 && events[0].time == 240, "The next hit lands on its sixteenth");
            n = p.processSynced (inC, 4, block, 48000.0, 120.0, 5, 1.6, 4.0, events, rhythm ("offbeats"));
            check (n == 2 && ! events[0].down && events[1].down && events[1].note == 67 && events[1].time == 0, "A jump into the middle of a hit strikes it at once");

            // Changing the rhythm under a held chord.
            n = p.processSynced (inC, 4, block, 48000.0, 120.0, 5, 1.62, 4.0, events, rhythm ("halves"));
            check (n == 2 && events[1].down && events[1].note == 67, "A change of rhythm strikes the chord afresh where the new rhythm has a hit");
            n = p.processSynced (inC, 4, block, 48000.0, 120.0, 5, 1.64, 4.0, events, rhythm ("offbeats"));
            n += p.processSynced (inC, 4, block, 48000.0, 120.0, 5, 1.95, 4.0, events, rhythm ("offbeats"));
            check (p.step() == 1, "and the bar stays lit between hits");

            // In 3/4 the hits that would fall after the bar line are left out.
            ProgressionPlayer waltzQuarters;
            std::string threeFour;
            n = waltzQuarters.processSynced (inC, 4, 72000, 48000.0, 120.0, 0, 0.0, 3.0, events, rhythm ("quarters"));
            for (int i = 0; i < n; ++i)
                threeFour += std::to_string (events[i].time) + (events[i].down ? "d " : "u ");
            check (threeFour == "0d 18000u 24000d 42000u 48000d 66000u ", "Quarters in 3/4 is three hits: " + threeFour);

            // Stopping between hits sends nothing, and the bar is no longer lit.
            ProgressionPlayer quiet;
            quiet.process (inC, 4, block, 48000.0, 120.0, events, rhythm ("offbeats"));
            check (quiet.step() == 0 && quiet.process (inC, 0, block, 48000.0, 120.0, events) == 0 && quiet.step() == -1, "Stopping between hits has nothing to let go");

            // The clip follows the rhythm.
            const auto clip = progressionClip (all[(size_t) progressionIndex ("pop")], ChordSpec {}, rhythm ("offbeats"));
            bool placed = clip.size() == 64;
            for (size_t i = 0; placed && i < clip.size(); ++i)
            {
                const auto hit = i / 4;      // four notes to a chord
                placed = clip[i].start == (double) (hit / 4) * 4.0 + 0.5 + (double) (hit % 4) && clip[i].length == 0.375;
            }
            check (placed, "The clip of Pop in offbeats is sixteen short chords on the 'and' of each beat");
            check (progressionClip (all[(size_t) progressionIndex ("pop")], ChordSpec {}, rhythm ("held")).size() == 16, "Held leaves the clip as it was");
            check (progressionClipName (all[(size_t) progressionIndex ("pop")], 0, Scale::Major, rhythm ("offbeats")) == "Pop in C major (Offbeats)"
                       && progressionClipName (all[(size_t) progressionIndex ("pop")], 0, Scale::Major, rhythm ("held")) == "Pop in C major",
                   "A clip in a rhythm is named for it");

            // The same bytes as the Rust app writes for a clip in a rhythm.
            const auto pianoBytes = midiFileBytes (progressionClip (all[(size_t) progressionIndex ("house-deep")], ChordSpec {}, rhythm ("piano")), "Deep in C major (Piano)");
            uint32_t pianoHash = 2166136261u;
            for (const auto b : pianoBytes)
                pianoHash = (pianoHash ^ b) * 16777619u;
            check (pianoBytes.size() == RHYTHM_CLIP_SIZE && pianoHash == RHYTHM_CLIP_HASH,
                   "The MIDI file of a clip in a rhythm matches the Rust app's: " + std::to_string (pianoBytes.size()) + " bytes, hash " + std::to_string (pianoHash));
        }

        // What a bar adds to its chord travels with the key press.
        ProgressionPlayer coloured;
        const ProgressionStep sevenths[] = { { 62, extMin7 }, { 67, extMin7 | ext9 } };
        count = coloured.process (sevenths, 2, 1000, 1000.0, 600.0, events);
        check (count == 5 && events[0].down && events[0].extensions == extMin7 && events[2].down && events[2].time == 400
                   && events[2].extensions == (extMin7 | ext9) && events[1].extensions == 0, "Key presses carry their sevenths and ninths");

        const ProgressionStep plain[] = { { 62, 0 }, { 67, 0 } };
        count = coloured.process (plain, 2, 10, 1000.0, 600.0, events);
        check (count == 2 && ! events[0].down && events[1].down && events[1].note == 62 && events[1].extensions == 0,
               "A change of colour alone strikes the chord again");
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
        // A key held by hand and by the plugin at once (a chord pill of the same note) sounds until both let go.
        Harness h;
        const auto own = [] (bool down)
        {
            return down ? juce::MidiMessage::noteOn (Performer::ownChannel, 60, (juce::uint8) 96) : juce::MidiMessage::noteOff (Performer::ownChannel, 60);
        };
        h.press (60);           h.run (480);
        h.send (own (true));    h.run (480);
        h.send (own (false));   h.run (480);
        check (! h.soundingNotes().empty(), "A key held by hand keeps sounding when the plugin lets go of the same key");
        h.release (60);         h.run (480);
        check (h.soundingNotes().empty(), "and stops when the hand lets go too");

        // The other way round.
        h.send (own (true));    h.run (480);
        h.press (60);           h.run (480);
        h.release (60);         h.run (480);
        check (! h.soundingNotes().empty(), "The plugin's key keeps sounding when the hand lets go of the same key");
        h.send (own (false));   h.run (480);
        check (h.soundingNotes().empty() && ! h.doubleOn && ! h.offWithoutOn, "and stops with the plugin, with no doubled or stray notes");

        // Twice by hand is still one hold, and a stray release does nothing.
        h.press (60);  h.run (480);  h.press (60);  h.run (480);  h.release (60);  h.run (480);
        check (h.soundingNotes().empty(), "A key pressed twice by hand lets go with one release");
        h.release (60);  h.send (own (false));  h.run (480);  h.press (60);  h.run (480);  h.release (60);  h.run (480);
        check (h.soundingNotes().empty() && ! h.offWithoutOn, "Releases with nothing held are ignored");
    }

    {
        // A playing progression adds to the chords from a point in the block on.
        Harness h;
        h.settings.spec.keyLock = true;
        h.settings.spec.bass = false;
        const Performer::ExtensionChange toSeventh[] = { { 100, extMin7 } };
        juce::MidiBuffer in, out;
        in.addEvent (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 96), 100);
        h.performer.process (in, out, 512, 48000.0, 120.0, h.settings, toSeventh, 1);
        check ((h.performer.displayChord.load() & 0xffffffu) == (1u | 1u << 3 | 1u << 7 | 1u << 10), "A progression's seventh makes D in C major Dm7");

        // Changing it leaves the held chord alone; the next key press picks it up.
        const Performer::ExtensionChange toPlain[] = { { 0, 0u } };
        in.clear();
        out.clear();
        h.performer.process (in, out, 512, 48000.0, 120.0, h.settings, toPlain, 1);
        check (out.isEmpty(), "Taking the seventh away does not touch the chord that is held");

        in.addEvent (juce::MidiMessage::noteOff (1, 62), 0);
        in.addEvent (juce::MidiMessage::noteOn (1, 67, (juce::uint8) 96), 0);
        h.performer.process (in, out, 512, 48000.0, 120.0, h.settings);
        check ((h.performer.displayChord.load() & 0xffffffu) == (1u | 1u << 4 | 1u << 7), "The next chord is a plain G");
    }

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

void testMidiMap()
{
    std::cout << "Mappings\n";
    namespace target = posy::maptarget;

    std::set<std::string> ids;
    bool roundTrip = true;
    for (int i = 0; i < target::count; ++i)
    {
        ids.insert (mapTargetId (i));
        roundTrip = roundTrip && ! mapTargetId (i).empty() && mapTargetFromId (mapTargetId (i)) == i;
    }
    check (target::count == 46 && (int) ids.size() == target::count && roundTrip, "Every control that can be mapped has its own name");
    check (mapTargetId (target::hold) == "hold" && mapTargetId (target::firstStep + 2) == "step3" && mapTargetId (target::firstKnob + 6) == "reverb",
           "The names are the ones the saved file uses");
    check (mapTargetFromId ("nonsense") == -1 && mapTargetId (target::count).empty(), "An unknown name is no control");
    check (target::numSteps == posy::Progression::maxSteps, "There is a control for every chord a progression can have");

    check (mapKeyCode ("Q") == 'Q' && mapKeyCode ("q") == 'Q' && mapKeyCode ("7") == '7' && mapKeyName ('Q') == "Q", "Letters and digits are keys");
    check (mapKeyCode ("F5") == mapKeyF1 + 4 && mapKeyCode ("F12") == mapKeyF1 + 11 && mapKeyName (mapKeyF1 + 11) == "F12", "So are the function keys");
    check (mapKeyCode (" ") == 0 && mapKeyCode ("Space") == 0 && mapKeyCode ("F13") == 0 && mapKeyCode ("F0") == 0 && mapKeyCode ("") == 0 && mapKeyName (' ').empty(),
           "Space is not a key that can be mapped");

    MidiMap map;
    check (! map.hasMidi() && map.targetForNote (40) == -1 && map.targetForController (21) == -1 && map.targetForKey ('Q') == -1, "A new map is empty");

    map.set (target::hold, { MapSource::note, 40 });
    map.set (target::hold, { MapSource::key, 'Q' });
    check (map.hasMidi() && map.targetForNote (40) == target::hold && map.targetForKey ('Q') == target::hold, "A control can have a pad and a typing key");
    check (map.targetForController (40) == -1, "A note is not a controller of the same number");

    map.set (target::hold, { MapSource::cc, 20 });
    check (map.targetForNote (40) == -1 && map.targetForController (20) == target::hold && map.targetForKey ('Q') == target::hold,
           "A new pad replaces the old one and leaves the key");

    map.set (target::play, { MapSource::cc, 20 });
    map.set (target::play, { MapSource::key, 'Q' });
    check (map.midi (target::hold).kind == MapSource::none && map.key (target::hold).kind == MapSource::none
               && map.targetForController (20) == target::play && map.targetForKey ('Q') == target::play,
           "No pad or key works two controls");

    map.set (target::firstKnob, { MapSource::note, 60 });
    map.set (target::firstKnob, { MapSource::key, 'K' });
    check (map.midi (target::firstKnob).kind == MapSource::none && map.targetForNote (60) == -1 && map.targetForKey ('K') == -1, "A knob only follows a controller");
    map.set (target::firstKnob, { MapSource::cc, 64 });
    map.set (target::firstKnob + 1, { MapSource::cc, 123 });
    map.set (target::firstKnob + 2, { MapSource::cc, 200 });
    map.set (target::play, { MapSource::key, ' ' });
    check (map.targetForController (64) == -1 && map.targetForController (123) == -1 && map.targetForKey (' ') == -1 && map.targetForKey ('Q') == target::play,
           "The sustain pedal, all-notes-off and Space cannot be mapped");
    map.set (target::firstKnob, { MapSource::cc, 21 });
    check (map.targetForController (21) == target::firstKnob, "A knob follows a controller");

    map.clear (target::play);
    check (map.targetForController (20) == -1 && map.targetForKey ('Q') == -1 && map.targetForController (21) == target::firstKnob, "Clearing one control leaves the rest");
    map.clearAll();
    check (! map.hasMidi() && map.targetForController (21) == -1, "Clearing everything empties it");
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

    // A mapped pad works its control instead of playing. The plugin reads its mappings as it loads.
    {
        const auto mapFile = posy::userMidiMapFile();
        mapFile.replaceWithText (R"({ "version": 1, "mappings": [ { "target": "chord4", "source": "note", "number": 40 },
                                                                  { "target": "reverb", "source": "cc", "number": 21 } ] })");
        auto mapped = format.createInstanceFromDescription (description, sampleRate, blockSize, error);
        mapFile.deleteFile();
        check (mapped != nullptr, "It loads with mappings: " + error.toStdString());

        if (mapped != nullptr)
        {
            mapped->prepareToPlay (sampleRate, blockSize);

            const auto notesFrom = [&] (juce::AudioPluginInstance& instance, const juce::MidiMessage& message)
            {
                std::set<int> pitchClasses;

                for (int i = 0; i < 4; ++i)
                {
                    juce::MidiBuffer midi;
                    if (i == 0)
                        midi.addEvent (message, 0);

                    buffer.clear();
                    instance.processBlock (buffer, midi);

                    for (const auto metadata : midi)
                        if (metadata.getMessage().isNoteOn())
                            pitchClasses.insert (metadata.getMessage().getNoteNumber() % 12);
                }

                return pitchClasses;
            };

            plugin->prepareToPlay (sampleRate, blockSize);
            check (notesFrom (*plugin, juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100)).empty(), "Unmapped, note 40 is a keyswitch and plays nothing");
            notesFrom (*plugin, juce::MidiMessage::noteOff (1, 40));
            plugin->releaseResources();

            check (notesFrom (*mapped, juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100)) == std::set<int> ({ 0, 5, 9 }),
                   "Mapped to the IV chord, note 40 plays F major");
            notesFrom (*mapped, juce::MidiMessage::noteOff (1, 40));

            const auto reverbOf = [] (juce::AudioPluginInstance& instance) -> juce::AudioProcessorParameter*
            {
                for (auto* parameter : instance.getParameters())
                    if (parameter->getName (32) == "Reverb")
                        return parameter;
                return nullptr;
            };

            if (auto* reverb = reverbOf (*mapped))
            {
                notesFrom (*mapped, juce::MidiMessage::controllerEvent (1, 21, 127));
                // The plugin changes settings on the message thread, so let that run for a moment.
                juce::Timer::callAfterDelay (250, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
                juce::MessageManager::getInstance()->runDispatchLoop();
                check (reverb->getValue() > 0.99f, "A mapped knob turns Reverb up (" + std::to_string (reverb->getValue()) + ")");
            }

            mapped->releaseResources();
        }
    }
}
}

//==============================================================================
int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    // The plugin reads and writes its mappings in a file of the test's own, not yours.
    const auto mapFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("posy-test-midi-map.json");
    mapFile.deleteFile();
    _putenv_s ("POSY_MIDI_MAP_FILE", mapFile.getFullPathName().toRawUTF8());

    testChordEngine();
    testPerformer();
    testPresets();
    testKey();
    testMidiMap();

    if (argc > 1)
        testPlugin (juce::String (argv[1]));

    std::cout << (checks - failures) << " of " << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
