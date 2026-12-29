#include "KeyTools.h"

#include <algorithm>

namespace posy
{
namespace
{
    int mod12 (int value) { return ((value % 12) + 12) % 12; }

    const char* const degreeSign = "\xC2\xB0";     // °
    const char* const dash = " \xE2\x80\x93 ";     // en dash with spaces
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

        chords[(size_t) degree] = { degree, mod12 (keyRoot + steps[(size_t) degree]), triad, tonic + steps[(size_t) degree] };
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
        { "pop",         "Pop",                false,  4, { 0, 4, 5, 3 } },
        { "fifties",     "Fifties",            false,  4, { 0, 5, 3, 4 } },
        { "rock",        "Three chord",        false,  4, { 0, 3, 4, 3 } },
        { "ballad",      "Ballad",             false,  4, { 5, 3, 0, 4 } },
        { "jazz",        "Jazz",               false,  4, { 1, 4, 0, 0 } },
        { "turnaround",  "Turnaround",         false,  4, { 0, 5, 1, 4 } },
        { "rising",      "Rising",             false,  4, { 3, 4, 2, 5 } },
        { "canon",       "Canon",              false,  8, { 0, 4, 5, 2, 3, 0, 3, 4 } },
        { "blues",       "12-bar blues",       false, 12, { 0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4 } },
        { "epic",        "Epic",               true,   4, { 0, 5, 2, 6 } },
        { "descent",     "Descent",            true,   4, { 0, 6, 5, 4 } },
        { "minor-three", "Three chord",        true,   4, { 0, 3, 4, 0 } },
        { "minor-jazz",  "Jazz",               true,   4, { 1, 4, 0, 0 } },
        { "drive",       "Drive",              true,   4, { 0, 6, 5, 6 } },
        { "lift",        "Lift",               true,   4, { 0, 3, 6, 2 } },
        { "lament",      "Lament",             true,   4, { 0, 5, 3, 4 } },
        { "minor-blues", "12-bar minor blues", true,  12, { 0, 0, 0, 0, 3, 3, 0, 0, 5, 4, 0, 0 } },
    };
    return all;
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
        chords.push_back (inKey[(size_t) (progression.degrees[i] % 7)]);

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
int ProgressionPlayer::process (const int* notes, int numNotes, int numSamples, double sampleRate, double bpm, Event* events)
{
    int count = 0;

    if (numNotes <= 0)
    {
        if (held >= 0)
            events[count++] = { 0, held, false };

        held = -1;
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

    currentStep %= numNotes;
    if (held != notes[currentStep])
        press (notes[currentStep], 0, events, count);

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
        currentStep = (currentStep + 1) % numNotes;
        // Every bar is struck afresh, also when the chord repeats.
        press (notes[currentStep], (int) time, events, count);
    }

    return count;
}

void ProgressionPlayer::press (int note, int time, Event* events, int& count)
{
    // (At an absurd tempo a block could hold more bars than there is room for; the extra ones are skipped.)
    if (count + 2 > maxEvents)
        return;

    if (held >= 0)
        events[count++] = { time, held, false };

    events[count++] = { time, note, true };
    held = note;
}

} // namespace posy
