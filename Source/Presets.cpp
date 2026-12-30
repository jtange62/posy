#include "Presets.h"

#include "ParamIds.h"
#include "Synth.h"

#include <BinaryData.h>

namespace posy
{
namespace
{
    enum class Kind { number, toggle, integer, choice, sound };

    /** How one setting is stored in a preset file. */
    struct Field
    {
        const char* key;   // name in the file
        const char* id;    // plugin parameter id
        Kind kind;
        float low, high, fallback;       // as parameter values
        int fileOffset = 0;              // integer: the file holds the parameter value plus this
        juce::StringArray names = {};    // choice: the name in the file for each index
    };

    const std::vector<Field>& fields()
    {
        static const std::vector<Field> all {
            { "sound",        ids::sound,       Kind::sound,   0.0f, (float) soundPresets.size() - 1.0f, 0.0f },
            { "quality",      ids::quality,     Kind::choice,  0.0f, 4.0f, 0.0f, 0, { "Auto", "Major", "Minor", "Sus", "Dim" } },
            { "ext_6",        ids::ext6,        Kind::toggle,  0.0f, 1.0f, 0.0f },
            { "ext_min7",     ids::extMin7,     Kind::toggle,  0.0f, 1.0f, 0.0f },
            { "ext_maj7",     ids::extMaj7,     Kind::toggle,  0.0f, 1.0f, 0.0f },
            { "ext_9",        ids::ext9,        Kind::toggle,  0.0f, 1.0f, 0.0f },
            { "voicing",      ids::voicing,     Kind::number,  0.0f, 1.0f, 0.5f },
            { "voicing_mode", ids::voicingMode, Kind::choice,  0.0f, 1.0f, 0.0f, 0, { "VoiceLead", "FollowKey" } },
            { "spread",       ids::spread,      Kind::choice,  0.0f, 2.0f, 0.0f, 0, { "Close", "Open", "Wide" } },
            { "bass",         ids::bass,        Kind::toggle,  0.0f, 1.0f, 1.0f },
            { "key_lock",     ids::keyLock,     Kind::toggle,  0.0f, 1.0f, 0.0f },
            { "key_root",     ids::keyRoot,     Kind::integer, 0.0f, 11.0f, 0.0f },
            { "scale",        ids::scale,       Kind::choice,  0.0f, 6.0f, 0.0f, 0,
              { "Major", "Minor", "Dorian", "Mixolydian", "Lydian", "Phrygian", "HarmonicMinor" } },
            { "mode",         ids::mode,        Kind::choice,  0.0f, 2.0f, 0.0f, 0, { "Chord", "Strum", "Arp" } },
            { "strum_ms",     ids::strum,       Kind::number,  5.0f, 150.0f, 35.0f },
            { "arp_pattern",  ids::arpPattern,  Kind::choice,  0.0f, 3.0f, 0.0f, 0, { "Up", "Down", "UpDown", "Random" } },
            { "arp_rate",     ids::arpRate,     Kind::choice,  0.0f, 5.0f, 3.0f, 0,
              { "Quarter", "Eighth", "EighthTriplet", "Sixteenth", "SixteenthTriplet", "ThirtySecond" } },
            { "arp_octaves",  ids::arpOctaves,  Kind::integer, 0.0f, 2.0f, 0.0f, 1 },
            { "keyswitches",  ids::keyswitches, Kind::toggle,  0.0f, 1.0f, 1.0f },
            { "tone",         ids::tone,        Kind::number, -1.0f, 1.0f, 0.0f },
            { "attack",       ids::attack,      Kind::number, -1.0f, 1.0f, 0.0f },
            { "release",      ids::release,     Kind::number, -1.0f, 1.0f, 0.0f },
            { "chorus",       ids::chorus,      Kind::number,  0.0f, 1.0f, 0.25f },
            { "delay",        ids::delay,       Kind::number,  0.0f, 1.0f, 0.0f },
            { "reverb",       ids::reverb,      Kind::number,  0.0f, 1.0f, 0.3f },
            { "volume_db",    ids::volume,      Kind::number, -36.0f, 6.0f, -6.0f },
        };
        return all;
    }

    /** A number with up to four decimal places and always at least one, such as 0.25 or 35.0. */
    juce::String numberText (float value)
    {
        auto text = juce::String ((double) value, 4);
        while (text.endsWithChar ('0'))
            text = text.dropLastCharacters (1);
        if (text.endsWithChar ('.'))
            text << '0';
        return text == "-0.0" ? juce::String ("0.0") : text;
    }

    juce::String quoted (const juce::String& text)
    {
        return juce::JSON::toString (juce::var (text), true);
    }

    /** The parameter value for what a file holds, or nothing if it is the wrong sort of thing. */
    std::optional<float> readField (const Field& field, const juce::var& stored)
    {
        const auto isNumber = stored.isInt() || stored.isInt64() || stored.isDouble();

        switch (field.kind)
        {
            case Kind::number:
                return isNumber ? std::optional<float> ((float) (double) stored) : std::nullopt;

            case Kind::integer:
                return isNumber ? std::optional<float> ((float) ((int) stored - field.fileOffset)) : std::nullopt;

            case Kind::toggle:
                return stored.isBool() ? std::optional<float> ((bool) stored ? 1.0f : 0.0f) : std::nullopt;

            case Kind::choice:
            {
                const int index = stored.isString() ? field.names.indexOf (stored.toString()) : -1;
                return index >= 0 ? std::optional<float> ((float) index) : std::nullopt;
            }

            case Kind::sound:
            {
                if (! stored.isString())
                    return std::nullopt;

                // A sound this version does not have falls back to the first one.
                for (size_t i = 0; i < soundPresets.size(); ++i)
                    if (stored.toString() == soundPresets[i].name)
                        return (float) i;
                return 0.0f;
            }
        }

        return std::nullopt;
    }

    juce::String writeField (const Field& field, float value)
    {
        const int index = juce::roundToInt (value);

        switch (field.kind)
        {
            case Kind::number:  return numberText (value);
            case Kind::integer: return juce::String (index + field.fileOffset);
            case Kind::toggle:  return value > 0.5f ? "true" : "false";
            case Kind::choice:  return quoted (field.names[juce::jlimit (0, field.names.size() - 1, index)]);
            case Kind::sound:   return quoted (soundPresets[(size_t) juce::jlimit (0, (int) soundPresets.size() - 1, index)].name);
        }

        return {};
    }

    std::optional<Preset> presetFromVar (const juce::var& root)
    {
        const auto& name = root["name"];
        const auto& params = root["params"];

        if (! name.isString() || params.getDynamicObject() == nullptr)
            return std::nullopt;

        Preset preset { name.toString(), {} };

        for (const auto& field : fields())
        {
            float value = field.fallback;

            if (params.hasProperty (field.key))
            {
                const auto read = readField (field, params[field.key]);
                if (! read.has_value())
                    return std::nullopt;
                value = *read;
            }

            const bool whole = field.kind != Kind::number;
            preset.values[field.id] = juce::jlimit (field.low, field.high, whole ? std::round (value) : value);
        }

        return preset;
    }
}

PresetValues defaultPresetValues()
{
    PresetValues values;
    for (const auto& field : fields())
        values[field.id] = field.fallback;
    return values;
}

const std::vector<Preset>& factoryPresets()
{
    static const auto presets = []
    {
        std::vector<Preset> list;
        const auto parsed = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::factory_json, BinaryData::factory_jsonSize));

        if (const auto* items = parsed.getArray())
            for (const auto& item : *items)
                if (auto preset = presetFromVar (item))
                    list.push_back (std::move (*preset));

        return list;
    }();

    return presets;
}

juce::File userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Posy").getChildFile ("Presets");
}

juce::File userMidiFolder()
{
    return userPresetFolder().getSiblingFile ("MIDI");
}

juce::File userMidiMapFile()
{
    // Tests point this somewhere else, so they neither read nor change your own mappings.
    if (const auto elsewhere = juce::SystemStats::getEnvironmentVariable ("POSY_MIDI_MAP_FILE", {}); elsewhere.isNotEmpty())
        return juce::File (elsewhere);

    return userPresetFolder().getSiblingFile ("midi-map.json");
}

juce::String presetFileStem (const juce::String& name)
{
    juce::String cleaned;

    for (auto c : name.trim())
    {
        const bool keep = juce::CharacterFunctions::isLetterOrDigit (c) || juce::String (" -_.()'").containsChar (c);
        cleaned << (keep ? c : (juce::juce_wchar) '_');
    }

    cleaned = cleaned.trimCharactersAtStart (". ").trimCharactersAtEnd (". ");
    return cleaned.isEmpty() ? juce::String ("Preset") : cleaned;
}

juce::String presetToJson (const Preset& preset)
{
    juce::String json;
    json << "{\n  \"name\": " << quoted (preset.name) << ",\n  \"params\": {\n";

    const auto& all = fields();
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto found = preset.values.find (all[i].id);
        const float value = found != preset.values.end() ? found->second : all[i].fallback;
        json << "    \"" << all[i].key << "\": " << writeField (all[i], value) << (i + 1 < all.size() ? ",\n" : "\n");
    }

    json << "  }\n}";
    return json;
}

std::optional<Preset> presetFromJson (const juce::String& json)
{
    juce::var parsed;
    if (juce::JSON::parse (json, parsed).failed())
        return std::nullopt;

    return presetFromVar (parsed);
}

std::vector<Preset> loadPresetFolder (const juce::File& folder)
{
    std::vector<Preset> presets;

    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.json"))
    {
        if (auto preset = presetFromJson (file.loadFileAsString()))
        {
            if (preset->name.trim().isEmpty())
                preset->name = file.getFileNameWithoutExtension();
            presets.push_back (std::move (*preset));
        }
    }

    std::sort (presets.begin(), presets.end(), [] (const Preset& a, const Preset& b)
    {
        return a.name.toLowerCase() < b.name.toLowerCase();
    });
    presets.erase (std::unique (presets.begin(), presets.end(), [] (const Preset& a, const Preset& b)
                   {
                       return a.name.equalsIgnoreCase (b.name);
                   }),
                   presets.end());
    return presets;
}

juce::Result savePreset (const juce::File& folder, const Preset& preset, juce::File* writtenTo)
{
    if (const auto made = folder.createDirectory(); made.failed())
        return made;

    const auto file = folder.getChildFile (presetFileStem (preset.name) + ".json");
    if (! file.replaceWithText (presetToJson (preset), false, false, "\n"))
        return juce::Result::fail ("could not write " + file.getFullPathName());

    if (writtenTo != nullptr)
        *writtenTo = file;
    return juce::Result::ok();
}

bool deletePreset (const juce::File& folder, const juce::String& name)
{
    return folder.getChildFile (presetFileStem (name) + ".json").deleteFile();
}

} // namespace posy
