#include "KeyTools.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace posy
{
namespace
{
    int mod12 (int value) { return ((value % 12) + 12) % 12; }

    const char* const degreeSign = "\xC2\xB0";     // °
    const char* const dash = " \xE2\x80\x93 ";     // en dash with spaces

    uint32_t triadIntervals (Triad triad)
    {
        switch (triad)
        {
            case Triad::Major: return 1u | 1u << 4 | 1u << 7;
            case Triad::Minor: return 1u | 1u << 3 | 1u << 7;
            case Triad::Dim:   return 1u | 1u << 3 | 1u << 6;
            case Triad::Aug:   return 1u | 1u << 4 | 1u << 8;
        }

        return 1u;
    }

    // The genres, in the order they are listed.
    const char* const classic = "Classic";
    const char* const hipHop  = "Hip hop";
    const char* const trap    = "Trap";
    const char* const house   = "House";
    const char* const rnb     = "R&B";
    const char* const lofi    = "Lo-fi";
}

std::optional<Triad> triadFromIntervals (uint32_t mask)
{
    const auto has = [mask] (int semitones) { return (mask & (1u << semitones)) != 0; };

    if (has (4) && has (7)) return Triad::Major;
    if (has (3) && has (7)) return Triad::Minor;
    if (has (3) && has (6)) return Triad::Dim;
    if (has (4) && has (8)) return Triad::Aug;
    return std::nullopt;
}

std::string triadName (int root, Triad triad)
{
    std::string name = pitchClassName (mod12 (root));

    switch (triad)
    {
        case Triad::Major: break;
        case Triad::Minor: name += "m"; break;
        case Triad::Dim:   name += degreeSign; break;
        case Triad::Aug:   name += "+"; break;
    }

    return name;
}

std::string KeyChord::name() const
{
    return extensions == 0 ? triadName (root, triad) : chordName (root, intervals);
}

std::string KeyChord::numeral() const
{
    static const char* const upper[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const char* const lower[] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
    const auto d = (size_t) std::clamp (degree, 0, 6);

    switch (triad)
    {
        case Triad::Major: return upper[d];
        case Triad::Minor: return lower[d];
        case Triad::Dim:   return std::string (lower[d]) + degreeSign;
        case Triad::Aug:   return std::string (upper[d]) + "+";
    }

    return {};
}

std::array<KeyChord, 7> chordsInKey (int keyRoot, Scale scale)
{
    const auto steps = scaleIntervals (scale);
    keyRoot = mod12 (keyRoot);
    // The tonic sits between F#3 and F4, so the chords stay clear of the keyswitches.
    const int tonic = keyRoot <= 5 ? 60 + keyRoot : 48 + keyRoot;

    std::array<KeyChord, 7> chords;

    for (int degree = 0; degree < 7; ++degree)
    {
        const auto above = [&] (int count)
        {
            const int target = degree + count;
            return steps[(size_t) (target % 7)] + 12 * (target / 7) - steps[(size_t) degree];
        };

        const int third = above (2), fifth = above (4);
        const auto triad = third == 4 && fifth == 7 ? Triad::Major
                         : third == 3 && fifth == 6 ? Triad::Dim
                         : third == 4 && fifth == 8 ? Triad::Aug
                                                    : Triad::Minor;

        chords[(size_t) degree] = { degree, mod12 (keyRoot + steps[(size_t) degree]), triad, tonic + steps[(size_t) degree], 0u, triadIntervals (triad) };
    }

    return chords;
}

bool isMinorScale (Scale scale)
{
    return chordsInKey (0, scale)[0].triad == Triad::Minor;
}

//==============================================================================
int circleRoot (Ring ring, int position)
{
    const int major = mod12 (position * 7);

    switch (ring)
    {
        case Ring::Major: return major;
        case Ring::Minor: return (major + 9) % 12;
        case Ring::Dim:   return (major + 4) % 12;
    }

    return major;
}

std::optional<CirclePlace> circlePlace (int root, Triad triad)
{
    // Seven is its own inverse in mod-12 arithmetic, so this undoes circleRoot.
    const auto position = [] (int majorRoot) { return mod12 (majorRoot) * 7 % 12; };

    switch (triad)
    {
        case Triad::Major: return CirclePlace { Ring::Major, position (root) };
        case Triad::Minor: return CirclePlace { Ring::Minor, position (root - 9) };
        case Triad::Dim:   return CirclePlace { Ring::Dim, position (root - 4) };
        case Triad::Aug:   break;
    }

    return std::nullopt;
}

//==============================================================================
const std::vector<Progression>& progressions()
{
    // Keep in step with PROGRESSIONS in posy-rs/src/key.rs.
    static const std::vector<Progression> all {
        { "pop",            "Pop",                classic, false,  4, { 0, 4, 5, 3 }, "" },
        { "fifties",        "Fifties",            classic, false,  4, { 0, 5, 3, 4 }, "" },
        { "rock",           "Three chord",        classic, false,  4, { 0, 3, 4, 3 }, "" },
        { "ballad",         "Ballad",             classic, false,  4, { 5, 3, 0, 4 }, "" },
        { "jazz",           "Jazz",               classic, false,  4, { 1, 4, 0, 0 }, "" },
        { "turnaround",     "Turnaround",         classic, false,  4, { 0, 5, 1, 4 }, "" },
        { "rising",         "Rising",             classic, false,  4, { 3, 4, 2, 5 }, "" },
        { "canon",          "Canon",              classic, false,  8, { 0, 4, 5, 2, 3, 0, 3, 4 }, "" },
        { "blues",          "12-bar blues",       classic, false, 12, { 0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4 }, "" },
        { "epic",           "Epic",               classic, true,   4, { 0, 5, 2, 6 }, "" },
        { "descent",        "Descent",            classic, true,   4, { 0, 6, 5, 4 }, "" },
        { "minor-three",    "Three chord",        classic, true,   4, { 0, 3, 4, 0 }, "" },
        { "minor-jazz",     "Jazz",               classic, true,   4, { 1, 4, 0, 0 }, "" },
        { "drive",          "Drive",              classic, true,   4, { 0, 6, 5, 6 }, "" },
        { "lift",           "Lift",               classic, true,   4, { 0, 3, 6, 2 }, "" },
        { "lament",         "Lament",             classic, true,   4, { 0, 5, 3, 4 }, "" },
        { "minor-blues",    "12-bar minor blues", classic, true,  12, { 0, 0, 0, 0, 3, 3, 0, 0, 5, 4, 0, 0 }, "" },

        { "hiphop-soul",    "Soul sample",        hipHop,  false,  4, { 3, 2, 1, 0 }, "7777" },
        { "hiphop-nod",     "Head nod",           hipHop,  false,  2, { 0, 3 },       "77" },
        { "hiphop-boombap", "Boom bap",           hipHop,  true,   2, { 0, 3 },       "77" },
        { "hiphop-night",   "Night ride",         hipHop,  true,   4, { 0, 5, 2, 4 }, "9777" },
        { "hiphop-dusty",   "Dusty",              hipHop,  true,   4, { 5, 4, 0, 0 }, "7799" },

        { "trap-dark",      "Dark",               trap,    true,   2, { 0, 5 },       "" },
        { "trap-step",      "Half step",          trap,    true,   2, { 0, 1 },       "" },
        { "trap-sad",       "Sad",                trap,    true,   4, { 5, 6, 0, 0 }, "" },
        { "trap-menace",    "Menace",             trap,    true,   4, { 0, 0, 5, 4 }, "" },
        { "trap-cold",      "Cold",               trap,    true,   4, { 0, 2, 5, 4 }, "" },

        { "house-deep",     "Deep",               house,   true,   4, { 0, 3, 5, 4 }, "9977" },
        { "house-piano",    "Piano",              house,   true,   4, { 0, 2, 6, 3 }, "" },
        { "house-late",     "Late night",         house,   true,   4, { 3, 4, 0, 0 }, "7799" },
        { "house-anthem",   "Anthem",             house,   false,  4, { 3, 0, 4, 5 }, "" },
        { "house-disco",    "Disco",              house,   false,  4, { 1, 4, 0, 5 }, "7777" },

        { "rnb-neo",        "Neo soul",           rnb,     false,  4, { 1, 4, 0, 3 }, "9797" },
        { "rnb-slow",       "Slow jam",           rnb,     false,  4, { 0, 2, 3, 4 }, "7777" },
        { "rnb-velvet",     "Velvet",             rnb,     true,   4, { 3, 6, 2, 5 }, "7777" },
        { "rnb-after",      "After hours",        rnb,     true,   4, { 0, 4, 3, 4 }, "9777" },

        { "lofi-study",     "Study",              lofi,    false,  4, { 0, 3, 2, 5 }, "7777" },
        { "lofi-rain",      "Rainy",              lofi,    false,  4, { 1, 4, 2, 5 }, "7777" },
        { "lofi-dusk",      "Dusk",               lofi,    true,   4, { 3, 0, 5, 4 }, "9977" },
    };
    return all;
}

const std::vector<const char*>& progressionGenres()
{
    static const std::vector<const char*> genres { classic, hipHop, trap, house, rnb, lofi };
    return genres;
}

unsigned progressionExtensions (const Progression& progression, int step)
{
    if (progression.colours == nullptr || step < 0 || step >= (int) std::strlen (progression.colours))
        return 0;

    switch (progression.colours[step])
    {
        case '7': return extMin7;            // with key lock on this is the key's own seventh
        case '9': return extMin7 | ext9;
        default:  return 0;
    }
}

int progressionSteps (const Progression& progression, int keyRoot, Scale scale, ProgressionStep* steps)
{
    const auto inKey = chordsInKey (keyRoot, scale);
    const int count = std::min (progression.numDegrees, Progression::maxSteps);

    for (int i = 0; i < count; ++i)
        steps[i] = { inKey[(size_t) (progression.degrees[i] % 7)].note, progressionExtensions (progression, i) };

    return count;
}

int progressionIndex (const std::string& id)
{
    const auto& all = progressions();
    for (size_t i = 0; i < all.size(); ++i)
        if (id == all[i].id)
            return (int) i;
    return -1;
}

std::vector<KeyChord> progressionChords (const Progression& progression, int keyRoot, Scale scale)
{
    const auto inKey = chordsInKey (keyRoot, scale);
    std::vector<KeyChord> chords;

    for (int i = 0; i < progression.numDegrees; ++i)
    {
        auto chord = inKey[(size_t) (progression.degrees[i] % 7)];
        chord.extensions = progressionExtensions (progression, i);

        if (chord.extensions != 0)
        {
            ChordSpec spec;
            spec.root = chord.note;
            spec.keyLock = true;
            spec.keyRoot = mod12 (keyRoot);
            spec.scale = scale;
            spec.extensions = chord.extensions;
            chord.intervals = buildChord (spec).intervalMask;
        }

        chords.push_back (chord);
    }

    return chords;
}

std::string progressionLabel (const Progression& progression, Scale scale)
{
    std::string label = progression.name;
    if (progression.numDegrees > 4)
        return label;

    label += "   ";
    const auto chords = progressionChords (progression, 0, scale);
    for (size_t i = 0; i < chords.size(); ++i)
        label += (i == 0 ? "" : dash) + chords[i].numeral();

    return label;
}

//==============================================================================
int ProgressionPlayer::process (const ProgressionStep* steps, int numSteps, int numSamples, double sampleRate, double bpm, Event* events)
{
    int count = 0;
    syncedBar = noBar;

    if (numSteps <= 0)
    {
        if (held >= 0)
            events[count++] = { 0, held, false, 0u };

        held = -1;
        heldExtensions = 0;
        currentStep = 0;
        position = 0.0;
        return count;
    }

    const double stepLength = std::max (1.0, beatsPerStep * 60.0 / std::max (1.0, bpm) * sampleRate);

    // Starting, or the key or progression changed under the step being played.
    if (held < 0)
    {
        currentStep = 0;
        position = 0.0;
    }

    currentStep %= numSteps;
    if (held != steps[currentStep].note || heldExtensions != steps[currentStep].extensions)
        press (steps[currentStep], 0, events, count);

    double time = 0.0;

    for (;;)
    {
        const double toNext = stepLength - position;

        if (time + toNext >= (double) numSamples)
        {
            position += (double) numSamples - time;
            break;
        }

        time += toNext;
        position = 0.0;
        currentStep = (currentStep + 1) % numSteps;
        // Every bar is struck afresh, also when the chord repeats.
        press (steps[currentStep], (int) time, events, count);
    }

    return count;
}

int ProgressionPlayer::processSynced (const ProgressionStep* steps, int numSteps, int numSamples, double sampleRate, double bpm,
                                      long long barIndex, double beatsIntoBar, double beatsPerBar, Event* events)
{
    if (numSteps <= 0)
        return process (steps, 0, numSamples, sampleRate, bpm, events);

    int count = 0;
    beatsPerBar = std::max (0.25, beatsPerBar);
    beatsIntoBar = std::max (0.0, beatsIntoBar);
    const double samplesPerBar = std::max (1.0, beatsPerBar * 60.0 / std::max (1.0, bpm) * sampleRate);

    // A host works its position out afresh for every block, so a block can start
    // a hair short of a bar line this player has already crossed (more than a
    // hair while the tempo is changing). That is the new bar, not the old one again.
    const double toBarLine = beatsPerBar - beatsIntoBar;
    if (toBarLine < 1.0e-6 || (syncedBar != noBar && syncedBar == barIndex + 1 && toBarLine < 0.05))
    {
        ++barIndex;
        beatsIntoBar = 0.0;
    }

    const auto stepOf = [numSteps] (long long bar) { return (int) (((bar % numSteps) + numSteps) % numSteps); };

    // Starting, a jump or loop in the host, or the key or progression changed under the bar being played.
    currentStep = stepOf (barIndex);
    if (held < 0 || syncedBar != barIndex || held != steps[currentStep].note || heldExtensions != steps[currentStep].extensions)
        press (steps[currentStep], 0, events, count);
    syncedBar = barIndex;

    double time = (1.0 - beatsIntoBar / beatsPerBar) * samplesPerBar;

    for (;;)
    {
        // To the nearest sample: a bar line that rounds up to the end of this
        // block is left for the start of the next one.
        const auto at = std::lround (time);
        if (at >= (long) numSamples)
            break;

        // Every bar is struck afresh, also when the chord repeats.
        currentStep = stepOf (++barIndex);
        press (steps[currentStep], (int) at, events, count);
        syncedBar = barIndex;
        time += samplesPerBar;
    }

    // Where counting would carry on from, should the host stop being followed.
    position = samplesPerBar - (time - (double) numSamples);
    return count;
}

void ProgressionPlayer::press (const ProgressionStep& step, int time, Event* events, int& count)
{
    // (At an absurd tempo a block could hold more bars than there is room for; the extra ones are skipped.)
    if (count + 2 > maxEvents)
        return;

    if (held >= 0)
        events[count++] = { time, held, false, 0u };

    events[count++] = { time, step.note, true, step.extensions };
    held = step.note;
    heldExtensions = step.extensions;
}

//==============================================================================
const char* scaleName (Scale scale)
{
    switch (scale)
    {
        case Scale::Major:         return "major";
        case Scale::Minor:         return "minor";
        case Scale::Dorian:        return "dorian";
        case Scale::Mixolydian:    return "mixolydian";
        case Scale::Lydian:        return "lydian";
        case Scale::Phrygian:      return "phrygian";
        case Scale::HarmonicMinor: return "harmonic minor";
    }

    return "";
}

std::string progressionClipName (const Progression& progression, int keyRoot, Scale scale)
{
    return std::string (progression.name) + " in " + pitchClassName (mod12 (keyRoot)) + " " + scaleName (scale);
}

std::vector<ClipNote> progressionClip (const Progression& progression, const ChordSpec& settings)
{
    ProgressionStep steps[Progression::maxSteps];
    const int count = progressionSteps (progression, settings.keyRoot, settings.scale, steps);
    std::vector<ClipNote> notes;

    for (int i = 0; i < count; ++i)
    {
        auto spec = settings;
        spec.root = steps[i].note;
        spec.keyLock = true;             // a progression is its key's own chords
        spec.extensions |= steps[i].extensions;
        const auto chord = buildChord (spec);

        for (int n = 0; n < chord.numNotes; ++n)
            notes.push_back ({ i * ProgressionPlayer::beatsPerStep, ProgressionPlayer::beatsPerStep, chord.notes[(size_t) n], 96 });
    }

    return notes;
}

std::vector<uint8_t> midiFileBytes (const std::vector<ClipNote>& notes, const std::string& trackName)
{
    constexpr long ticksPerBeat = 480, ticksPerBar = 4 * ticksPerBeat;

    struct Event
    {
        long tick;
        int on;                          // note-offs sort ahead of note-ons at the same tick
        int note, velocity;
    };

    std::vector<Event> events;
    long end = 0;

    for (const auto& n : notes)
    {
        const long on = std::max (0L, std::lround (n.start * (double) ticksPerBeat));
        const long off = std::max (on + 1, std::lround ((n.start + n.length) * (double) ticksPerBeat));
        const int note = std::clamp (n.note, 0, 127);
        events.push_back ({ on, 1, note, std::clamp (n.velocity, 1, 127) });
        events.push_back ({ off, 0, note, 0 });
        end = std::max (end, off);
    }

    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
    {
        return a.tick != b.tick ? a.tick < b.tick : a.on != b.on ? a.on < b.on : a.note < b.note;
    });

    std::vector<uint8_t> track;
    const auto byte = [&track] (long value) { track.push_back ((uint8_t) (value & 0xff)); };
    const auto variableLength = [&] (long value)
    {
        uint8_t bytes[5];
        int count = 0;
        bytes[count++] = (uint8_t) (value & 0x7f);
        while ((value >>= 7) > 0)
            bytes[count++] = (uint8_t) ((value & 0x7f) | 0x80);
        while (count > 0)
            track.push_back (bytes[--count]);
    };

    // Track name, then a 4/4 time signature.
    const auto nameLength = (long) std::min<size_t> (trackName.size(), 127);
    byte (0); byte (0xff); byte (0x03); byte (nameLength);
    for (long i = 0; i < nameLength; ++i)
        byte (trackName[(size_t) i]);
    byte (0); byte (0xff); byte (0x58); byte (4); byte (4); byte (2); byte (24); byte (8);

    long now = 0;
    for (const auto& e : events)
    {
        variableLength (e.tick - now);
        byte (e.on ? 0x90 : 0x80); byte (e.note); byte (e.velocity);
        now = e.tick;
    }

    // The track ends on a bar line, so the clip loops cleanly.
    end = (end + ticksPerBar - 1) / ticksPerBar * ticksPerBar;
    variableLength (end - now);
    byte (0xff); byte (0x2f); byte (0);

    std::vector<uint8_t> file { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1,
                                (uint8_t) (ticksPerBeat >> 8), (uint8_t) (ticksPerBeat & 0xff),
                                'M', 'T', 'r', 'k',
                                (uint8_t) (track.size() >> 24), (uint8_t) (track.size() >> 16),
                                (uint8_t) (track.size() >> 8), (uint8_t) track.size() };
    file.insert (file.end(), track.begin(), track.end());
    return file;
}

} // namespace posy
