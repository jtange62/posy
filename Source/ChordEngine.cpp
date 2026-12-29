#include "ChordEngine.h"

#include <algorithm>
#include <cmath>

namespace posy
{

namespace
{
    constexpr int scaleSteps[7][7] = {
        { 0, 2, 4, 5, 7, 9, 11 },  // Major
        { 0, 2, 3, 5, 7, 8, 10 },  // Minor (natural)
        { 0, 2, 3, 5, 7, 9, 10 },  // Dorian
        { 0, 2, 4, 5, 7, 9, 10 },  // Mixolydian
        { 0, 2, 4, 6, 7, 9, 11 },  // Lydian
        { 0, 1, 3, 5, 7, 8, 10 },  // Phrygian
        { 0, 2, 3, 5, 7, 8, 11 }   // Harmonic minor
    };

    constexpr const char* pitchNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

    int mod12 (int v) { return ((v % 12) + 12) % 12; }

    struct Intervals
    {
        std::array<int, 7> v {};
        int n = 0;
        void add (int interval) { if (n < (int) v.size()) v[(size_t) n++] = interval; }
    };

    /** Scale degree (0..6) of a pitch class in a key, or -1 if it is not in the scale. */
    int degreeInScale (int pitchClass, int keyRoot, Scale scale)
    {
        const int rel = mod12 (pitchClass - keyRoot);
        for (int d = 0; d < 7; ++d)
            if (scaleSteps[(int) scale][d] == rel)
                return d;
        return -1;
    }

    /** Semitones from scale degree d up to the note `steps` scale steps above it. */
    int diatonicInterval (int degree, int steps, Scale scale)
    {
        const int target = degree + steps;
        return scaleSteps[(int) scale][target % 7] + 12 * (target / 7) - scaleSteps[(int) scale][degree];
    }

    Intervals literalIntervals (Quality quality, unsigned extensions)
    {
        Intervals iv;
        iv.add (0);

        switch (quality)
        {
            case Quality::Minor: iv.add (3); iv.add (7); break;
            case Quality::Sus:   iv.add (5); iv.add (7); break;
            case Quality::Dim:   iv.add (3); iv.add (6); break;
            case Quality::Auto:
            case Quality::Major:
            default:             iv.add (4); iv.add (7); break;
        }

        if (extensions & ext6)    iv.add (9);
        if (extensions & extMin7) iv.add (10);
        if (extensions & extMaj7) iv.add (11);
        if (extensions & ext9)    iv.add (14);
        return iv;
    }

    Intervals diatonicIntervals (int degree, Scale scale, unsigned extensions)
    {
        Intervals iv;
        iv.add (0);
        iv.add (diatonicInterval (degree, 2, scale));
        iv.add (diatonicInterval (degree, 4, scale));

        if (extensions & ext6)                iv.add (diatonicInterval (degree, 5, scale));
        if (extensions & (extMin7 | extMaj7)) iv.add (diatonicInterval (degree, 6, scale));
        if (extensions & ext9)                iv.add (diatonicInterval (degree, 8, scale));
        return iv;
    }

    struct NoteList
    {
        std::array<int, Chord::maxNotes> v {};
        int n = 0;

        void add (int note)
        {
            for (int i = 0; i < n; ++i)
                if (v[(size_t) i] == note)
                    return;
            if (n < (int) v.size())
                v[(size_t) n++] = note;
        }

        void sort() { std::sort (v.begin(), v.begin() + n); }
    };
}

std::array<int, 7> scaleIntervals (Scale scale)
{
    std::array<int, 7> steps {};
    for (size_t i = 0; i < steps.size(); ++i)
        steps[i] = scaleSteps[(int) scale][i];
    return steps;
}

Chord buildChord (const ChordSpec& spec)
{
    Chord chord;
    const int rootPc = mod12 (spec.root);
    chord.rootPitchClass = rootPc;

    // 1. Which intervals make up the chord.
    Intervals iv;
    const int degree = spec.keyLock ? degreeInScale (rootPc, spec.keyRoot, spec.scale) : -1;

    if (spec.quality == Quality::Auto && degree >= 0)
        iv = diatonicIntervals (degree, spec.scale, spec.extensions);
    else
        iv = literalIntervals (spec.quality, spec.extensions);

    for (int i = 0; i < iv.n; ++i)
        chord.intervalMask |= (1u << iv.v[(size_t) i]);

    // 2. Place those intervals on the keyboard.
    NoteList notes;
    const float voicing = std::clamp (spec.voicing, 0.0f, 1.0f);

    if (spec.voicingMode == VoicingMode::VoiceLead)
    {
        // Every chord tone is folded into one fixed octave, so chords invert
        // automatically and moving between them keeps the voices close together.
        const int low = 43 + (int) std::lround (voicing * 24.0f);
        for (int i = 0; i < iv.n; ++i)
            notes.add (low + mod12 (spec.root + iv.v[(size_t) i] - low));
        notes.sort();
    }
    else
    {
        // Root position on the played key; the voicing control picks an inversion.
        for (int i = 0; i < iv.n; ++i)
            notes.add (spec.root + iv.v[(size_t) i]);
        notes.sort();

        const int inversion = (int) std::lround ((voicing - 0.5f) * 6.0f);
        for (int k = 0; k < inversion && notes.n > 1; ++k)
        {
            int note = notes.v[0];
            while (note <= notes.v[(size_t) (notes.n - 1)])
                note += 12;
            notes.v[0] = note;
            notes.sort();
        }
        for (int k = 0; k > inversion && notes.n > 1; --k)
        {
            int note = notes.v[(size_t) (notes.n - 1)];
            while (note >= notes.v[0])
                note -= 12;
            notes.v[(size_t) (notes.n - 1)] = note;
            notes.sort();
        }
    }

    // 3. Open the voicing up.
    if (spec.spread != Spread::Close && notes.n >= 3)
    {
        const int lastToDrop = spec.spread == Spread::Wide ? 0 : notes.n - 2;
        for (int i = notes.n - 2; i >= lastToDrop; i -= 2)
            notes.v[(size_t) i] -= 12;
        if (spec.spread == Spread::Wide)
            notes.v[(size_t) (notes.n - 1)] += 12;
        notes.sort();
    }

    // 4. Bass note under the chord.
    if (spec.bass && notes.n > 0)
    {
        int bass = 36 + rootPc;
        while (bass > notes.v[0] - 3)
            bass -= 12;
        if (bass >= 21)
            chord.bassNote = bass;
    }

    if (chord.bassNote >= 0)
        chord.notes[(size_t) chord.numNotes++] = chord.bassNote;

    for (int i = 0; i < notes.n && chord.numNotes < Chord::maxNotes; ++i)
    {
        const int note = notes.v[(size_t) i];
        if (note >= 0 && note <= 127 && ! chord.contains (note))
            chord.notes[(size_t) chord.numNotes++] = note;
    }

    return chord;
}

const char* pitchClassName (int pitchClass)
{
    return pitchNames[mod12 (pitchClass)];
}

std::string chordName (int rootPitchClass, uint32_t mask)
{
    const auto has = [mask] (int interval) { return (mask & (1u << interval)) != 0; };

    const std::string root = pitchClassName (rootPitchClass);
    std::string s = root;

    const bool minor = has (3);
    const bool major = has (4);
    const bool sus   = has (5) && ! minor && ! major;
    const bool dim5  = has (6) && ! has (7);
    const bool aug5  = has (8) && ! has (7) && ! has (6);
    const bool six   = has (9);
    const bool flat6 = has (8) && ! aug5;
    const bool min7  = has (10);
    const bool maj7  = has (11);
    const bool nine  = has (14);
    const bool flat9 = has (13);

    bool sixUsed = false, nineUsed = false, maj7Used = false;

    if (minor && dim5)
    {
        if (min7)      { s += nine ? "m9b5" : "m7b5"; nineUsed = nine; }
        else if (maj7) { s += "dim(maj7)"; maj7Used = true; }
        else if (six)  { s += "dim7"; sixUsed = true; }
        else           { s += "dim"; }
    }
    else
    {
        if (minor) s += "m";
        if (aug5)  s += "aug";

        if (min7)
        {
            s += nine ? "9" : "7";
            nineUsed = nine;
        }
        else if (maj7)
        {
            const std::string core = nine ? "maj9" : "maj7";
            s += minor ? "(" + core + ")" : core;
            nineUsed = nine;
            maj7Used = true;
        }
        else if (six)
        {
            s += nine ? "6/9" : "6";
            sixUsed = true;
            nineUsed = nine;
        }

        if (sus)           s += "sus4";
        if (major && dim5) s += "(b5)";
    }

    if (maj7 && ! maj7Used) s += "(maj7)";
    if (six && ! sixUsed)   s += "(13)";
    if (nine && ! nineUsed) s += (s == root ? "add9" : "(add9)");
    if (flat9)              s += "(b9)";
    if (flat6)              s += "(b6)";

    return s;
}

std::string noteName (int midiNote)
{
    return std::string (pitchClassName (midiNote)) + std::to_string (midiNote / 12 - 1);
}

} // namespace posy
