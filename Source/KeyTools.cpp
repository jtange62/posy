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
    const char* const classic   = "Classic";
    const char* const pop       = "Pop";
    const char* const rock      = "Rock";
    const char* const hipHop    = "Hip hop";
    const char* const trap      = "Trap";
    const char* const drill     = "Drill";
    const char* const house     = "House";
    const char* const edm       = "EDM";
    const char* const synth     = "Synthwave";
    const char* const rnb       = "R&B";
    const char* const lofi      = "Lo-fi";
    const char* const afro      = "Afrobeats";
    const char* const latin     = "Latin";
    const char* const gospel    = "Gospel";
    const char* const jazz      = "Jazz";
    const char* const cinematic = "Cinematic";

    // The rhythms are listed in groups: this one, then the genres above.
    const char* const simpleRhythms = "Simple";

    // What plays when no rhythm is given: the chord lasts the whole bar.
    const Rhythm heldRhythm { "held", "Held", simpleRhythms, 1, { { 0.0f, 16.0f } } };

    /** When a hit ends, in beats from the start of its bar. */
    double hitEnd (const RhythmHit& hit, double beatsPerBar)
    {
        const double end = (double) hit.start + (double) hit.length;
        return end >= 16.0 - 1.0e-6 ? beatsPerBar : std::min (end * 0.25, beatsPerBar);
    }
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
        { "pop",                "Pop",                classic,   false,  4, { 0, 4, 5, 3 }, "" },
        { "fifties",            "Fifties",            classic,   false,  4, { 0, 5, 3, 4 }, "" },
        { "rock",               "Three chord",        classic,   false,  4, { 0, 3, 4, 3 }, "" },
        { "ballad",             "Ballad",             classic,   false,  4, { 5, 3, 0, 4 }, "" },
        { "jazz",               "Jazz",               classic,   false,  4, { 1, 4, 0, 0 }, "" },
        { "turnaround",         "Turnaround",         classic,   false,  4, { 0, 5, 1, 4 }, "" },
        { "rising",             "Rising",             classic,   false,  4, { 3, 4, 2, 5 }, "" },
        { "country",            "Country",            classic,   false,  4, { 0, 3, 0, 4 }, "" },
        { "step-up",            "Step up",            classic,   false,  4, { 0, 1, 2, 3 }, "" },
        { "heartland",          "Heartland",          classic,   false,  4, { 0, 4, 1, 3 }, "" },
        { "canon",              "Canon",              classic,   false,  8, { 0, 4, 5, 2, 3, 0, 3, 4 }, "" },
        { "circle",             "Circle of fifths",   classic,   false,  8, { 0, 3, 6, 2, 5, 1, 4, 0 }, "" },
        { "blues",              "12-bar blues",       classic,   false, 12, { 0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4 }, "" },
        { "sway",               "Sway",               classic,   false,  2, { 0, 3 }, "" },
        { "folk",               "Folk",               classic,   false,  8, { 0, 0, 3, 0, 4, 4, 0, 0 }, "" },
        { "epic",               "Epic",               classic,   true,   4, { 0, 5, 2, 6 }, "" },
        { "descent",            "Descent",            classic,   true,   4, { 0, 6, 5, 4 }, "" },
        { "minor-three",        "Three chord",        classic,   true,   4, { 0, 3, 4, 0 }, "" },
        { "minor-jazz",         "Jazz",               classic,   true,   4, { 1, 4, 0, 0 }, "" },
        { "drive",              "Drive",              classic,   true,   4, { 0, 6, 5, 6 }, "" },
        { "lift",               "Lift",               classic,   true,   4, { 0, 3, 6, 2 }, "" },
        { "lament",             "Lament",             classic,   true,   4, { 0, 5, 3, 4 }, "" },
        { "storm",              "Storm",              classic,   true,   4, { 0, 2, 6, 5 }, "" },
        { "chase",              "Chase",              classic,   true,   4, { 0, 5, 6, 4 }, "" },
        { "minor-circle",       "Circle of fifths",   classic,   true,   8, { 0, 3, 6, 2, 5, 1, 4, 0 }, "" },
        { "minor-blues",        "12-bar minor blues", classic,   true,  12, { 0, 0, 0, 0, 3, 3, 0, 0, 5, 4, 0, 0 }, "" },

        { "pop-radio",          "Radio",              pop,       false,  4, { 3, 0, 5, 4 }, "" },
        { "pop-chorus",         "Chorus",             pop,       false,  4, { 5, 3, 4, 0 }, "" },
        { "pop-bright",         "Bright",             pop,       false,  4, { 0, 2, 3, 4 }, "" },
        { "pop-skyline",        "Skyline",            pop,       false,  4, { 3, 4, 5, 0 }, "" },
        { "pop-heartbreak",     "Heartbreak",         pop,       true,   4, { 5, 2, 6, 0 }, "" },
        { "pop-glow",           "Glow",               pop,       true,   4, { 0, 6, 2, 5 }, "" },
        { "pop-longing",        "Longing",            pop,       true,   4, { 3, 5, 2, 6 }, "" },

        { "rock-road",          "Open road",          rock,      false,  4, { 0, 4, 3, 4 }, "" },
        { "rock-stadium",       "Stadium",            rock,      false,  4, { 5, 3, 0, 0 }, "" },
        { "rock-riff",          "Riff",               rock,      false,  4, { 0, 0, 3, 4 }, "" },
        { "rock-grunge",        "Grunge",             rock,      true,   4, { 0, 2, 3, 5 }, "" },
        { "rock-heavy",         "Heavy",              rock,      true,   4, { 0, 5, 6, 0 }, "" },
        { "rock-outlaw",        "Outlaw",             rock,      true,   4, { 0, 6, 3, 5 }, "" },

        { "hiphop-soul",        "Soul sample",        hipHop,    false,  4, { 3, 2, 1, 0 }, "7777" },
        { "hiphop-nod",         "Head nod",           hipHop,    false,  2, { 0, 3 }, "77" },
        { "hiphop-golden",      "Golden era",         hipHop,    false,  4, { 0, 2, 5, 1 }, "7777" },
        { "hiphop-sunny",       "Sunny",              hipHop,    false,  4, { 3, 0, 1, 5 }, "7777" },
        { "hiphop-boombap",     "Boom bap",           hipHop,    true,   2, { 0, 3 }, "77" },
        { "hiphop-night",       "Night ride",         hipHop,    true,   4, { 0, 5, 2, 4 }, "9777" },
        { "hiphop-dusty",       "Dusty",              hipHop,    true,   4, { 5, 4, 0, 0 }, "7799" },
        { "hiphop-jazzy",       "Jazzy",              hipHop,    true,   4, { 0, 3, 6, 2 }, "7777" },
        { "hiphop-cruise",      "Cruise",             hipHop,    true,   4, { 0, 6, 5, 4 }, "7777" },
        { "hiphop-lowrider",    "Lowrider",           hipHop,    true,   4, { 0, 3, 4, 3 }, "7777" },

        { "trap-dark",          "Dark",               trap,      true,   2, { 0, 5 }, "" },
        { "trap-step",          "Half step",          trap,      true,   2, { 0, 1 }, "" },
        { "trap-ice",           "Ice",                trap,      true,   2, { 0, 6 }, "" },
        { "trap-drip",          "Drip",               trap,      true,   2, { 3, 0 }, "" },
        { "trap-sad",           "Sad",                trap,      true,   4, { 5, 6, 0, 0 }, "" },
        { "trap-menace",        "Menace",             trap,      true,   4, { 0, 0, 5, 4 }, "" },
        { "trap-cold",          "Cold",               trap,      true,   4, { 0, 2, 5, 4 }, "" },
        { "trap-haunt",         "Haunt",              trap,      true,   4, { 0, 2, 0, 6 }, "" },
        { "trap-villain",       "Villain",            trap,      true,   4, { 0, 1, 0, 6 }, "" },
        { "trap-ghost",         "Ghost",              trap,      true,   4, { 0, 5, 0, 4 }, "" },
        { "trap-void",          "Void",               trap,      true,   2, { 0, 3 }, "" },
        { "trap-phantom",       "Phantom",            trap,      true,   4, { 5, 4, 0, 0 }, "" },

        { "drill-slide",        "Slide",              drill,     true,   4, { 0, 5, 4, 4 }, "" },
        { "drill-grim",         "Grim",               drill,     true,   4, { 0, 0, 5, 6 }, "" },
        { "drill-shift",        "Night shift",        drill,     true,   4, { 5, 4, 0, 6 }, "" },
        { "drill-fog",          "Fog",                drill,     true,   4, { 0, 4, 5, 4 }, "" },
        { "drill-concrete",     "Concrete",           drill,     true,   4, { 3, 5, 0, 0 }, "" },

        { "house-anthem",       "Anthem",             house,     false,  4, { 3, 0, 4, 5 }, "" },
        { "house-disco",        "Disco",              house,     false,  4, { 1, 4, 0, 5 }, "7777" },
        { "house-sunset",       "Sunset",             house,     false,  4, { 5, 3, 0, 4 }, "7777" },
        { "house-balearic",     "Balearic",           house,     false,  4, { 3, 5, 0, 4 }, "7777" },
        { "house-deep",         "Deep",               house,     true,   4, { 0, 3, 5, 4 }, "9977" },
        { "house-piano",        "Piano",              house,     true,   4, { 0, 2, 6, 3 }, "" },
        { "house-late",         "Late night",         house,     true,   4, { 3, 4, 0, 0 }, "7799" },
        { "house-garage",       "Garage",             house,     true,   4, { 0, 6, 3, 5 }, "7777" },
        { "house-classic",      "Classic house",      house,     true,   4, { 0, 3, 0, 4 }, "" },
        { "house-progressive",  "Progressive",        house,     true,   4, { 5, 6, 0, 2 }, "" },
        { "house-organ",        "Organ",              house,     true,   4, { 0, 6, 0, 3 }, "" },

        { "edm-festival",       "Festival",           edm,       false,  4, { 3, 5, 4, 0 }, "" },
        { "edm-drop",           "Drop",               edm,       false,  4, { 5, 0, 3, 4 }, "" },
        { "edm-handsup",        "Hands up",           edm,       false,  4, { 0, 4, 5, 2 }, "" },
        { "edm-trance",         "Trance",             edm,       true,   4, { 0, 5, 6, 6 }, "" },
        { "edm-uplift",         "Uplift",             edm,       true,   4, { 3, 5, 0, 6 }, "" },
        { "edm-bigroom",        "Big room",           edm,       true,   4, { 0, 0, 6, 5 }, "" },
        { "edm-afterglow",      "Afterglow",          edm,       true,   4, { 0, 6, 5, 2 }, "" },

        { "synth-arcade",       "Arcade",             synth,     false,  4, { 3, 4, 5, 5 }, "" },
        { "synth-coastline",    "Coastline",          synth,     false,  4, { 0, 5, 3, 3 }, "" },
        { "synth-neon",         "Neon",               synth,     true,   4, { 5, 6, 4, 0 }, "" },
        { "synth-chrome",       "Chrome",             synth,     true,   4, { 0, 3, 5, 6 }, "" },
        { "synth-outrun",       "Outrun",             synth,     true,   4, { 0, 6, 3, 3 }, "" },

        { "rnb-neo",            "Neo soul",           rnb,       false,  4, { 1, 4, 0, 3 }, "9797" },
        { "rnb-slow",           "Slow jam",           rnb,       false,  4, { 0, 2, 3, 4 }, "7777" },
        { "rnb-silk",           "Silk",               rnb,       false,  4, { 3, 2, 1, 4 }, "9779" },
        { "rnb-sunday",         "Sunday",             rnb,       false,  4, { 3, 4, 5, 2 }, "7777" },
        { "rnb-honey",          "Honey",              rnb,       false,  4, { 1, 2, 3, 4 }, "7777" },
        { "rnb-velvet",         "Velvet",             rnb,       true,   4, { 3, 6, 2, 5 }, "7777" },
        { "rnb-after",          "After hours",        rnb,       true,   4, { 0, 4, 3, 4 }, "9777" },
        { "rnb-midnight",       "Midnight",           rnb,       true,   4, { 5, 4, 3, 0 }, "7779" },
        { "rnb-tender",         "Tender",             rnb,       true,   4, { 3, 2, 5, 4 }, "9777" },
        { "rnb-smoke",          "Smoke",              rnb,       true,   4, { 0, 2, 3, 4 }, "9777" },

        { "lofi-study",         "Study",              lofi,      false,  4, { 0, 3, 2, 5 }, "7777" },
        { "lofi-rain",          "Rainy",              lofi,      false,  4, { 1, 4, 2, 5 }, "7777" },
        { "lofi-coffee",        "Coffee",             lofi,      false,  4, { 0, 5, 3, 4 }, "7777" },
        { "lofi-window",        "Window seat",        lofi,      false,  4, { 3, 4, 2, 5 }, "9777" },
        { "lofi-attic",         "Attic",              lofi,      false,  4, { 3, 0, 1, 4 }, "9777" },
        { "lofi-dusk",          "Dusk",               lofi,      true,   4, { 3, 0, 5, 4 }, "9977" },
        { "lofi-moon",          "Moonlit",            lofi,      true,   4, { 0, 5, 2, 6 }, "9777" },
        { "lofi-tape",          "Tape",               lofi,      true,   4, { 3, 6, 0, 0 }, "7799" },
        { "lofi-snow",          "Snow",               lofi,      true,   4, { 0, 3, 2, 5 }, "7777" },

        { "afro-palm",          "Palm wine",          afro,      false,  4, { 0, 3, 5, 4 }, "" },
        { "afro-highlife",      "Highlife",           afro,      false,  4, { 0, 3, 4, 0 }, "" },
        { "afro-sunrise",       "Sunrise",            afro,      false,  4, { 3, 4, 0, 0 }, "" },
        { "afro-lagos",         "Lagos night",        afro,      true,   4, { 0, 5, 6, 3 }, "7777" },
        { "afro-logdrum",       "Log drum",           afro,      true,   4, { 3, 0, 4, 0 }, "7979" },
        { "afro-amapiano",      "Amapiano",           afro,      true,   4, { 3, 6, 0, 5 }, "7777" },

        { "latin-playa",        "Playa",              latin,     false,  4, { 3, 4, 0, 5 }, "" },
        { "latin-verano",       "Verano",             latin,     false,  4, { 0, 5, 4, 4 }, "" },
        { "latin-dembow",       "Dembow",             latin,     true,   4, { 0, 5, 3, 6 }, "" },
        { "latin-noche",        "Noche",              latin,     true,   4, { 0, 3, 6, 5 }, "" },
        { "latin-fuego",        "Fuego",              latin,     true,   4, { 0, 6, 5, 5 }, "" },

        { "gospel-amen",        "Amen",               gospel,    false,  2, { 3, 0 }, "77" },
        { "gospel-choir",       "Choir",              gospel,    false,  4, { 2, 5, 1, 4 }, "7777" },
        { "gospel-praise",      "Praise",             gospel,    false,  4, { 0, 3, 1, 4 }, "7777" },
        { "gospel-testify",     "Testify",            gospel,    true,   4, { 5, 3, 4, 0 }, "7777" },
        { "gospel-mercy",       "Mercy",              gospel,    true,   4, { 1, 4, 0, 5 }, "7777" },

        { "jazz-251",           "Two five one",       jazz,      false,  4, { 1, 4, 0, 0 }, "7777" },
        { "jazz-swing",         "Swing",              jazz,      false,  4, { 0, 5, 1, 4 }, "7777" },
        { "jazz-bossa",         "Bossa",              jazz,      false,  4, { 0, 0, 1, 4 }, "9977" },
        { "jazz-rhythm",        "Rhythm changes",     jazz,      false,  8, { 0, 5, 1, 4, 2, 5, 1, 4 }, "77777777" },
        { "jazz-minor251",      "Minor two five",     jazz,      true,   4, { 1, 4, 0, 0 }, "7777" },
        { "jazz-leaves",        "Falling leaves",     jazz,      true,   8, { 3, 6, 2, 5, 1, 4, 0, 0 }, "77777777" },
        { "jazz-blue",          "Blue hour",          jazz,      true,   4, { 0, 3, 1, 4 }, "7777" },

        { "cine-hero",          "Hero",               cinematic, false,  4, { 0, 2, 5, 3 }, "" },
        { "cine-horizon",       "Horizon",            cinematic, false,  4, { 5, 3, 0, 2 }, "" },
        { "cine-tension",       "Tension",            cinematic, true,   4, { 0, 5, 0, 6 }, "" },
        { "cine-triumph",       "Triumph",            cinematic, true,   4, { 5, 2, 0, 6 }, "" },
        { "cine-requiem",       "Requiem",            cinematic, true,   4, { 0, 3, 5, 4 }, "" },
        { "cine-saga",          "Saga",               cinematic, true,   8, { 0, 5, 2, 6, 0, 5, 3, 4 }, "" },
    };
    return all;
}

const std::vector<const char*>& progressionGenres()
{
    static const std::vector<const char*> genres { classic, pop, rock, hipHop, trap, drill, house, edm, synth, rnb, lofi, afro, latin, gospel, jazz, cinematic };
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
const std::vector<Rhythm>& rhythms()
{
    // Keep in step with RHYTHMS in posy-rs/src/key.rs.
    static const std::vector<Rhythm> all {
        heldRhythm,
        { "halves",      "Halves",       simpleRhythms,  2, { { 0, 8 }, { 8, 8 } } },
        { "quarters",    "Quarters",     simpleRhythms,  4, { { 0, 3 }, { 4, 3 }, { 8, 3 }, { 12, 3 } } },
        { "eighths",     "Eighths",      simpleRhythms,  8, { { 0, 1.5f }, { 2, 1.5f }, { 4, 1.5f }, { 6, 1.5f }, { 8, 1.5f }, { 10, 1.5f }, { 12, 1.5f }, { 14, 1.5f } } },
        { "sixteenths",  "Sixteenths",   simpleRhythms, 16, { { 0, 0.75f }, { 1, 0.75f }, { 2, 0.75f }, { 3, 0.75f }, { 4, 0.75f }, { 5, 0.75f }, { 6, 0.75f }, { 7, 0.75f }, { 8, 0.75f }, { 9, 0.75f }, { 10, 0.75f }, { 11, 0.75f }, { 12, 0.75f }, { 13, 0.75f }, { 14, 0.75f }, { 15, 0.75f } } },
        { "twofour",     "Two and four", simpleRhythms,  2, { { 4, 3 }, { 12, 3 } } },
        { "longshort",   "Long short",   simpleRhythms,  2, { { 0, 12 }, { 12, 4 } } },

        { "pulse",       "Pulse",        pop,            6, { { 0, 2 }, { 2, 2 }, { 4, 4 }, { 8, 2 }, { 10, 2 }, { 12, 4 } } },
        { "ballad",      "Ballad",       pop,            3, { { 0, 6 }, { 6, 2 }, { 8, 8 } } },

        { "gallop",      "Gallop",       rock,          12, { { 0, 2 }, { 2, 1 }, { 3, 1 }, { 4, 2 }, { 6, 1 }, { 7, 1 }, { 8, 2 }, { 10, 1 }, { 11, 1 }, { 12, 2 }, { 14, 1 }, { 15, 1 } } },
        { "power",       "Power",        rock,           4, { { 0, 6 }, { 6, 2 }, { 8, 6 }, { 14, 2 } } },
        { "stomp",       "Stomp",        rock,           5, { { 0, 3 }, { 4, 3 }, { 8, 2 }, { 10, 2 }, { 12, 3 } } },

        { "boombap",     "Boom bap",     hipHop,         3, { { 0, 6 }, { 7, 1 }, { 10, 6 } } },
        { "push",        "Push",         hipHop,         2, { { 0, 6 }, { 6, 10 } } },
        { "laidback",    "Laid back",    hipHop,         3, { { 0, 7 }, { 8, 2 }, { 11, 5 } } },
        { "chop",        "Chop",         hipHop,         6, { { 0, 1 }, { 2, 1 }, { 5, 2 }, { 8, 1 }, { 10, 1 }, { 13, 2 } } },

        { "dotted",      "Dotted",       trap,           3, { { 0, 3 }, { 3, 3 }, { 6, 10 } } },
        { "sparse",      "Sparse",       trap,           3, { { 0, 6 }, { 11, 1 }, { 14, 2 } } },
        { "stutter",     "Stutter",      trap,           6, { { 0, 4 }, { 4, 1 }, { 5, 1 }, { 6, 1 }, { 7, 1 }, { 8, 8 } } },
        { "dropout",     "Drop out",     trap,           3, { { 0, 10 }, { 14, 1 }, { 15, 1 } } },

        { "stagger",     "Stagger",      drill,          4, { { 0, 3 }, { 3, 5 }, { 10, 3 }, { 13, 3 } } },
        { "glide",       "Glide",        drill,          3, { { 0, 6 }, { 6, 3 }, { 9, 7 } } },

        { "offbeats",    "Offbeats",     house,          4, { { 2, 1.5f }, { 6, 1.5f }, { 10, 1.5f }, { 14, 1.5f } } },
        { "piano",       "Piano",        house,          6, { { 0, 2.5f }, { 3, 2.5f }, { 6, 2 }, { 8, 2.5f }, { 11, 2.5f }, { 14, 2 } } },
        { "bounce",      "Bounce",       house,          5, { { 0, 2 }, { 3, 2 }, { 8, 2 }, { 11, 2 }, { 14, 2 } } },
        { "stabs",       "Stabs",        house,          5, { { 0, 1 }, { 3, 1 }, { 7, 1 }, { 10, 1 }, { 14, 1 } } },
        { "pump",        "Pump",         house,          4, { { 1, 3 }, { 5, 3 }, { 9, 3 }, { 13, 3 } } },

        { "anthem",      "Anthem",       edm,            6, { { 0, 3 }, { 3, 3 }, { 6, 3 }, { 9, 3 }, { 12, 2 }, { 14, 2 } } },
        { "build",       "Build",        edm,            8, { { 0, 4 }, { 4, 4 }, { 8, 2 }, { 10, 2 }, { 12, 1 }, { 13, 1 }, { 14, 1 }, { 15, 1 } } },

        { "gated",       "Gated",        synth,         12, { { 0, 1 }, { 1, 1 }, { 2, 2 }, { 4, 1 }, { 5, 1 }, { 6, 2 }, { 8, 1 }, { 9, 1 }, { 10, 2 }, { 12, 1 }, { 13, 1 }, { 14, 2 } } },
        { "swell",       "Swell",        synth,          3, { { 0, 12 }, { 12, 2 }, { 14, 2 } } },

        { "slowjam",     "Slow jam",     rnb,            3, { { 0, 10 }, { 10, 2 }, { 12, 4 } } },
        { "twostep",     "Two step",     rnb,            4, { { 0, 3 }, { 6, 2 }, { 10, 3 }, { 14, 2 } } },

        { "lazy",        "Lazy",         lofi,           3, { { 0, 6 }, { 7, 4 }, { 12, 4 } } },
        { "dusty",       "Dusty",        lofi,           3, { { 2, 4 }, { 8, 2 }, { 10, 6 } } },

        { "groove",      "Groove",       afro,           5, { { 0, 2 }, { 4, 2 }, { 7, 1 }, { 10, 2 }, { 12, 2 } } },
        { "shuffle",     "Shuffle",      afro,           6, { { 0, 2 }, { 3, 2 }, { 7, 1 }, { 8, 2 }, { 11, 2 }, { 14, 2 } } },

        { "dembow",      "Dembow",       latin,          8, { { 0, 3 }, { 3, 1 }, { 4, 2 }, { 6, 2 }, { 8, 3 }, { 11, 1 }, { 12, 2 }, { 14, 2 } } },
        { "clave",       "Clave",        latin,          5, { { 0, 3 }, { 3, 3 }, { 6, 4 }, { 10, 2 }, { 12, 4 } } },

        { "choir",       "Choir",        gospel,         3, { { 0, 8 }, { 8, 4 }, { 12, 4 } } },
        { "shout",       "Shout",        gospel,         8, { { 0, 3 }, { 3, 1 }, { 4, 3 }, { 7, 1 }, { 8, 3 }, { 11, 1 }, { 12, 3 }, { 15, 1 } } },

        { "charleston",  "Charleston",   jazz,           2, { { 0, 3 }, { 6, 4 } } },
        { "comp",        "Comp",         jazz,           4, { { 0, 2 }, { 6, 2 }, { 11, 2 }, { 14, 2 } } },
        { "bossa",       "Bossa",        jazz,           5, { { 0, 3 }, { 3, 3 }, { 6, 4 }, { 10, 3 }, { 13, 3 } } },

        { "march",       "March",        cinematic,      6, { { 0, 4 }, { 4, 2 }, { 6, 2 }, { 8, 4 }, { 12, 2 }, { 14, 2 } } },
        { "heartbeat",   "Heartbeat",    cinematic,      4, { { 0, 2 }, { 3, 5 }, { 8, 2 }, { 11, 5 } } },
    };
    return all;
}

const std::vector<const char*>& rhythmGroups()
{
    static const std::vector<const char*> groups { simpleRhythms, pop, rock, hipHop, trap, drill, house, edm, synth, rnb, lofi, afro, latin, gospel, jazz, cinematic };
    return groups;
}

int rhythmIndex (const std::string& id)
{
    const auto& all = rhythms();
    for (size_t i = 0; i < all.size(); ++i)
        if (id == all[i].id)
            return (int) i;
    return -1;
}

//==============================================================================
int ProgressionPlayer::stop (Event* events)
{
    int count = 0;

    if (held >= 0)
        events[count++] = { 0, held, false, 0u };

    active = false;
    held = -1;
    heldExtensions = 0;
    currentStep = 0;
    soundingHit = -1;
    soundingRhythm = nullptr;
    haveEdge = false;
    return count;
}

int ProgressionPlayer::process (const ProgressionStep* steps, int numSteps, int numSamples, double sampleRate, double bpm,
                                Event* events, const Rhythm* rhythm)
{
    if (numSteps <= 0)
        return stop (events);

    if (! active)
    {
        ownBar = 0;
        ownBeats = 0.0;
    }

    const double samplesPerBeat = std::max (1.0e-3, 60.0 / std::max (1.0, bpm) * sampleRate);
    const int count = run (steps, numSteps, numSamples, samplesPerBeat, ownBar, ownBeats, beatsPerStep,
                           rhythm != nullptr ? *rhythm : heldRhythm, false, events);

    ownBeats += (double) numSamples / samplesPerBeat;
    while (ownBeats >= beatsPerStep)
    {
        ownBeats -= beatsPerStep;
        ++ownBar;
    }

    return count;
}

int ProgressionPlayer::processSynced (const ProgressionStep* steps, int numSteps, int numSamples, double sampleRate, double bpm,
                                      long long barIndex, double beatsIntoBar, double beatsPerBar,
                                      Event* events, const Rhythm* rhythm)
{
    if (numSteps <= 0)
        return stop (events);

    beatsPerBar = std::max (0.25, beatsPerBar);
    beatsIntoBar = std::clamp (beatsIntoBar, 0.0, beatsPerBar);
    const double samplesPerBeat = std::max (1.0e-3, 60.0 / std::max (1.0, bpm) * sampleRate);
    const int count = run (steps, numSteps, numSamples, samplesPerBeat, barIndex, beatsIntoBar, beatsPerBar,
                           rhythm != nullptr ? *rhythm : heldRhythm, true, events);

    // Where counting would carry on from, should the host stop being followed.
    ownBar = barIndex;
    ownBeats = beatsIntoBar + (double) numSamples / samplesPerBeat;
    while (ownBeats >= beatsPerStep)
    {
        ownBeats -= beatsPerStep;
        ++ownBar;
    }

    return count;
}

/** One block: the bar's key goes down at the start of each hit of the rhythm and
    comes up at its end. The block starts `beatsIntoBar` into bar `bar`. */
int ProgressionPlayer::run (const ProgressionStep* steps, int numSteps, int numSamples, double samplesPerBeat,
                            long long bar, double beatsIntoBar, double beatsPerBar, const Rhythm& rhythm, bool synced, Event* events)
{
    constexpr double tiny = 1.0e-6;
    int count = 0;

    // A host works its position out afresh for every block, so a block can start
    // a hair short of a point this player has already acted on (more than a hair
    // while the tempo is changing). Carry on from that point, not from before it.
    if (haveEdge)
    {
        const double shortBy = (double) (edgeBar - bar) * beatsPerBar + (edgeBeat - beatsIntoBar);

        if (shortBy > 0.0 && shortBy < 0.05)
        {
            bar = edgeBar;
            beatsIntoBar = edgeBeat;
        }
    }

    if (beatsPerBar - beatsIntoBar < tiny)
    {
        ++bar;
        beatsIntoBar = 0.0;
    }

    const auto stepOf = [numSteps] (long long b) { return (int) (((b % numSteps) + numSteps) % numSteps); };

    // Hits that would start after the end of a short bar are left out.
    int numHits = 0;
    while (numHits < rhythm.numHits && (double) rhythm.hits[numHits].start * 0.25 < beatsPerBar - tiny)
        ++numHits;

    const auto release = [&] (int time)
    {
        if (held >= 0 && count < maxEvents)
        {
            events[count++] = { time, held, false, 0u };
            held = -1;
        }
    };

    const auto strike = [&] (const ProgressionStep& step, int time)
    {
        if (count < maxEvents)
        {
            events[count++] = { time, step.note, true, step.extensions };
            held = step.note;
            heldExtensions = step.extensions;
        }
    };

    const auto mark = [&] (long long edgeInBar, double beat)
    {
        haveEdge = true;
        edgeBar = beat >= beatsPerBar - tiny ? edgeInBar + 1 : edgeInBar;
        edgeBeat = beat >= beatsPerBar - tiny ? 0.0 : beat;
    };

    // 1. What should be sounding as the block starts. This is where starting, a
    //    jump or loop in the host, and a change of key, progression or rhythm show up.
    int wanted = -1;
    for (int h = 0; h < numHits; ++h)
        if (beatsIntoBar >= (double) rhythm.hits[h].start * 0.25 - tiny && beatsIntoBar < hitEnd (rhythm.hits[h], beatsPerBar) - tiny)
            wanted = h;

    const auto& first = steps[stepOf (bar)];
    const bool asWanted = active && soundingBar == bar && soundingHit == wanted && soundingRhythm == &rhythm && soundingSynced == synced
                          && (held < 0 || (held == first.note && heldExtensions == first.extensions));

    if (! asWanted)
    {
        release (0);
        if (wanted >= 0)
            strike (first, 0);
    }

    active = true;
    soundingBar = bar;
    soundingHit = held >= 0 ? wanted : -1;
    soundingRhythm = &rhythm;
    soundingSynced = synced;
    currentStep = stepOf (bar);

    // 2. The hits that start or end within the block, a bar at a time.
    double barStart = -beatsIntoBar * samplesPerBeat;   // in samples from the start of the block

    for (long long b = bar;; ++b)
    {
        const auto& step = steps[stepOf (b)];
        const bool firstBar = b == bar;

        for (int h = 0; h < numHits; ++h)
        {
            const double on = (double) rhythm.hits[h].start * 0.25;
            const double off = hitEnd (rhythm.hits[h], beatsPerBar);

            if (! firstBar || beatsIntoBar < on - tiny)
            {
                // To the nearest sample: a point that rounds up to the end of this
                // block is left for the start of the next one.
                const auto at = std::lround (barStart + on * samplesPerBeat);
                if (at >= (long) numSamples || count + 2 > maxEvents)
                    return count;

                release ((int) std::max (0L, at));
                strike (step, (int) std::max (0L, at));
                soundingBar = b;
                soundingHit = h;
                currentStep = stepOf (b);
                mark (b, on);
            }

            if (! firstBar || beatsIntoBar < off - tiny)
            {
                const auto at = std::lround (barStart + off * samplesPerBeat);
                if (at >= (long) numSamples || count + 2 > maxEvents)
                    return count;

                if (soundingBar == b && soundingHit == h)
                {
                    release ((int) std::max (0L, at));
                    soundingHit = -1;
                }

                mark (b, off);
            }
        }

        // On to the next bar, if its bar line is inside the block.
        barStart += beatsPerBar * samplesPerBeat;
        if (std::lround (barStart) >= (long) numSamples)
            return count;

        soundingBar = b + 1;
        soundingHit = held >= 0 ? soundingHit : -1;
        currentStep = stepOf (b + 1);
    }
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

std::string progressionClipName (const Progression& progression, int keyRoot, Scale scale, const Rhythm* rhythm)
{
    auto name = std::string (progression.name) + " in " + pitchClassName (mod12 (keyRoot)) + " " + scaleName (scale);

    if (rhythm != nullptr && std::string (rhythm->id) != heldRhythm.id)
        name += std::string (" (") + rhythm->name + ")";

    return name;
}

std::vector<ClipNote> progressionClip (const Progression& progression, const ChordSpec& settings, const Rhythm* rhythm)
{
    const auto& pattern = rhythm != nullptr ? *rhythm : heldRhythm;
    const double barLength = ProgressionPlayer::beatsPerStep;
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

        for (int h = 0; h < pattern.numHits; ++h)
        {
            const double start = (double) pattern.hits[h].start * 0.25;
            const double length = hitEnd (pattern.hits[h], barLength) - start;

            if (start < barLength && length > 0.0)
                for (int n = 0; n < chord.numNotes; ++n)
                    notes.push_back ({ i * barLength + start, length, chord.notes[(size_t) n], 96 });
        }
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
