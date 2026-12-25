// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: A station manifest read whole, then checked field by field, every fault by line.
// File Version: 0.7.0
// ======================================================================================
//
// A manifest with a fault is skipped whole rather than half-loaded: a station that loads with one
// field missing looks like a bug somewhere else, and the log line saying which line of which file
// is the whole of what a station author needs.

#pragma once

#include "Json.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace radioxl
{
// The level a station and each of its tracks get unless the manifest says otherwise. **A station's
// level belongs on its send, not in its samples**, and the framework's own routing bank puts it
// there, so the default leaves the audio alone. The correction for the game's own custom-radio
// object, whose send reaches a world device 3 to 7 dB hotter than any vanilla station, is applied
// in script and only on the path that uses that object.
constexpr float kDefaultGain = 1.0f;

// The most a manifest may ask for, station or track: +12 dB. The game's own radio files span 14 dB
// of loudness, and the quietest is 8 dB under the median, so nothing quieter than that is a radio
// track. The ceiling is not what keeps a raised track clean: AudioXL scales 16-bit samples and
// WRAPS past full scale, so a track's own peak times its gain must stay under 0 dBFS. That check
// belongs to the tool that can read the file (the station builder), not to a plugin that reads
// only headers.
constexpr float kMaxGain = 4.0f;

// A track is an audio FILE and a title. Nothing else is written by hand: the length is read from
// the file's own headers at load, and AudioXL registers the file and supplies the Wwise id. A
// manifest that carried a duration would be a second place for it to be wrong.
//
// A track can instead be a URL, a live MP3 stream AudioXL plays from the network. A stream has no
// length, so a station with one plays that stream and nothing else.
//
// A track's own `gain` levels it against the station's other tracks; it is multiplied with the
// station's `gain`, and the product is what script sets on the track's AudioXL row. The samples
// are the one stage before the sends a framework controls, so the level lives there and nowhere else.
struct Track
{
    std::string file;          // relative to the station's own manifest folder
    std::string url;           // an http or https stream, in place of file
    std::string title;         // the song title as it is shown, plain text, may be empty
    float duration = 0.0f;     // seconds, from the file's headers - what the station schedules against
    bool ident = false;        // a station ident: written to the station's blips, not its tracks
    float gain = kDefaultGain; // this track's own level, 0..kMaxGain, multiplied with the station's
    std::string id;            // 8 hex digits from the file or URL; the track's identity, set at load
    std::string legacy;        // the two-digit position older versions named the track by, for migration
};

struct Station
{
    std::string name;          // the station CName, e.g. radio_station_20_tool
    float frequency = -1.0f;   // the station's place on the dial, e.g. 104.9; set once a manifest is accepted, unless shardsOnly
    std::string displayName;   // the station's name alone, plain text; the label shown is Label()
    bool showFrequency = true; // whether the label carries the frequency in front of the name
    std::string icon;          // an inkatlas part name, a UIIcon record name, or empty for the framework's glyph
    std::string atlas;         // the inkatlas resource holding that part, or empty for the framework's
    bool news = false;         // Stanley's news and greetings may reach the station
    bool shardsOnly = false;   // its songs are for shards and All songs; no radio tunes it and it has no frequency
    bool addUnlistedFiles = false; // audio in the folder that `tracks` does not list is added at load
    float gain = kDefaultGain; // level trim applied to every track's samples, 0..kMaxGain; see RadioXL_StationGain
    std::vector<Track> tracks;
    std::string description;   // text for every language, or empty; see Description()
    std::vector<std::pair<std::string, std::string>> descriptions;  // language code, text
    std::vector<std::pair<std::string, std::string>> extensions;    // consuming mod, its value as JSON text
    std::string source;        // which manifest it came from, for logging
    std::string folder;        // the manifest's own directory, which track files are relative to
    bool shard = false;        // the built-in shard slot: no manifest, no files, its tracks written by script
};

// A frequency as the dial shows it: one decimal, two when the number has them (104.9, 101.0, 88.85).
inline std::string FrequencyText(double aFrequency)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", aFrequency);
    std::string text = buf;
    if (text.size() > 1 && text.back() == '0' && text[text.size() - 2] != '.')
    {
        text.pop_back();
    }
    return text;
}

// The label every receiver shows: the frequency, then the name, the CName standing in for a
// station that gave no name. A station that hides its frequency shows the name alone; the
// frequency still places it on the dial.
inline std::string Label(const Station& aStation)
{
    const std::string& name = aStation.displayName.empty() ? aStation.name : aStation.displayName;
    return aStation.showFrequency && aStation.frequency >= 0.0f ? FrequencyText(aStation.frequency) + " " + name : name;
}

// Whether a word reads as a frequency: a number of 10 or more standing on its own, so "104.9" and
// "88" do and "2Pac" and "3" do not.
inline bool ReadsAsFrequency(const std::string& aWord)
{
    const char* text = aWord.c_str();
    char* end = nullptr;
    const double v = std::strtod(text, &end);
    return end && end != text && *end == '\0' && v >= 10.0;
}

inline std::string FirstWord(const std::string& aText)
{
    return aText.substr(0, aText.find(' '));
}

inline std::string LastWord(const std::string& aText)
{
    const size_t at = aText.rfind(' ');
    return at == std::string::npos ? aText : aText.substr(at + 1);
}

// The name rules: the label is composed as "<frequency> <name>", so the name carries no
// frequency of its own, at either end or inside, and is tidy enough to show as it is.
inline bool NameIsUntidy(const std::string& aName)
{
    if (aName.empty() || aName.front() == ' ' || aName.back() == ' ' || aName.find("  ") != std::string::npos)
    {
        return true;
    }
    for (const unsigned char c : aName)
    {
        if (c < 0x20 || c == 0x7f)
        {
            return true;
        }
    }
    return false;
}

// A depot path uses backslashes. A manifest may write either.
inline std::string DepotPath(std::string aPath)
{
    for (auto& c : aPath)
    {
        if (c == '/')
        {
            c = '\\';
        }
    }
    return aPath;
}

// The schedule length every stream track is given. A live stream has no end to schedule against;
// when AudioXL ends the voice (the station stopped sending) the engine posts the same slot again,
// which reconnects.
constexpr float kStreamDuration = 3600.0f;

inline bool IsStreamUrl(std::string_view aUrl)
{
    auto starts = [&](std::string_view aPrefix)
    {
        if (aUrl.size() <= aPrefix.size())
        {
            return false;
        }
        for (size_t i = 0; i < aPrefix.size(); ++i)
        {
            const char c = aUrl[i];
            if ((c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c) != aPrefix[i])
            {
                return false;
            }
        }
        return true;
    };
    return starts("http://") || starts("https://");
}

// A TweakDB UIIcon record by name, `UIIcon.RadioHipHop`, rather than a part in an atlas.
inline bool IsIconRecord(std::string_view aIcon)
{
    constexpr std::string_view kPrefix = "UIIcon.";
    return aIcon.size() > kPrefix.size() && aIcon.substr(0, kPrefix.size()) == kPrefix;
}

// A station name becomes a CName, an event-name prefix and a TweakDB record id, and the last of
// those splits on '.', so the name is held to what every one of them accepts.
inline bool IsStationName(std::string_view aName)
{
    if (aName.empty())
    {
        return false;
    }
    for (const char c : aName)
    {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

// A description is data for other mods, read through the script API; RadioXL shows it nowhere.
// The limit counts characters, not bytes, so a translation is held to the same length.
constexpr size_t kMaxDescription = 1000;

inline size_t Utf8Length(std::string_view aText)
{
    size_t n = 0;
    for (const char c : aText)
    {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
        {
            ++n;
        }
    }
    return n;
}

// A language as the game names it in its settings and its localization folders: `en-us`, `pl-pl`.
inline bool IsLanguageCode(std::string_view aCode)
{
    auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
    return aCode.size() == 5 && lower(aCode[0]) && lower(aCode[1]) && aCode[2] == '-' && lower(aCode[3]) && lower(aCode[4]);
}

// The description in aLanguage: that language's text, else the plain text, else the `en-us` text.
inline std::string Description(const Station& aStation, std::string_view aLanguage)
{
    const std::string* english = nullptr;
    for (const auto& [code, text] : aStation.descriptions)
    {
        if (code == aLanguage)
        {
            return text;
        }
        if (code == "en-us")
        {
            english = &text;
        }
    }
    if (!aStation.description.empty())
    {
        return aStation.description;
    }
    return english ? *english : std::string();
}

// The value a station carries for one consuming mod, as JSON text, or empty when it has none.
inline std::string Extension(const Station& aStation, std::string_view aMod)
{
    for (const auto& [mod, json] : aStation.extensions)
    {
        if (mod == aMod)
        {
            return json;
        }
    }
    return std::string();
}

using ManifestLog = std::function<void(const std::string&)>;

// Reads aText as the manifest at aWhere ("<Mod>/station.json") into aOut. Every line written to
// aLog is `<where>:<line>: <what>`. Returns false when the station must not be registered; a
// warning is logged the same way and does not fail the manifest.
inline bool ReadManifest(std::string_view aText, const std::string& aWhere, Station& aOut, const ManifestLog& aLog)
{
    JsonValue root;
    JsonError error;
    if (!ParseJson(aText, root, error))
    {
        aLog(aWhere + ":" + std::to_string(error.line) + ":" + std::to_string(error.column) + ": " + error.what);
        return false;
    }

    bool ok = true;
    auto at = [&](int aLine, const std::string& aWhat) { aLog(aWhere + ":" + std::to_string(aLine) + ": " + aWhat); };
    auto fail = [&](int aLine, const std::string& aWhat)
    {
        at(aLine, aWhat);
        ok = false;
    };

    if (!root.Is(JsonValue::Kind::Object))
    {
        fail(root.line, "the manifest must be an object, { ... }");
        return false;
    }

    // A member that is present must be the kind the field wants; absent is fine for an optional one.
    auto expect = [&](const JsonValue& aObject, std::string_view aKey, JsonValue::Kind aKind, bool aRequired) -> const JsonValue*
    {
        const JsonValue* value = aObject.Find(aKey);
        if (!value)
        {
            if (aRequired)
            {
                fail(aObject.line, "\"" + std::string(aKey) + "\" is missing");
            }
            return nullptr;
        }
        if (!value->Is(aKind))
        {
            fail(value->line, "\"" + std::string(aKey) + "\" must be " + JsonValue::KindName(aKind) + ", not " +
                                  JsonValue::KindName(value->kind));
            return nullptr;
        }
        return value;
    };

    auto unknownKeys = [&](const JsonValue& aObject, std::initializer_list<std::string_view> aKnown, const char* aWhat)
    {
        for (const auto& [key, value] : aObject.object)
        {
            if (std::find(aKnown.begin(), aKnown.end(), key) == aKnown.end())
            {
                at(value.line, std::string("unknown ") + aWhat + " key \"" + key + "\" - ignored");
            }
        }
    };

    unknownKeys(root, {"name", "frequency", "displayName", "showFrequency", "icon", "atlas", "news", "gain", "tracks",
                       "description", "extensions", "addUnlistedFiles", "shardsOnly"}, "manifest");

    if (const JsonValue* name = expect(root, "name", JsonValue::Kind::String, true))
    {
        if (!IsStationName(name->string))
        {
            fail(name->line, "\"name\" must be letters, digits and underscores only: \"" + name->string + "\"");
        }
        aOut.name = name->string;
    }

    const JsonValue* displayName = expect(root, "displayName", JsonValue::Kind::String, false);
    if (displayName)
    {
        aOut.displayName = displayName->string;
    }

    const JsonValue* icon = expect(root, "icon", JsonValue::Kind::String, false);
    const JsonValue* atlas = expect(root, "atlas", JsonValue::Kind::String, false);
    // An `icon` is either an existing UIIcon record, used as it is, or a part name in `atlas`.
    const bool iconIsRecord = icon && IsIconRecord(icon->string);
    if (iconIsRecord && atlas && !atlas->string.empty())
    {
        at(atlas->line, "\"icon\" names a UIIcon record, which carries its own atlas - \"atlas\" ignored");
        atlas = nullptr;
    }
    if (icon && !iconIsRecord && !icon->string.empty() && (!atlas || atlas->string.empty()))
    {
        fail(icon->line, "\"icon\" names an atlas part, so \"atlas\" must name the inkatlas holding it "
                         "(or name a record, \"UIIcon.RadioHipHop\")");
    }
    if (atlas && !atlas->string.empty() && (!icon || icon->string.empty()))
    {
        at(atlas->line, "\"atlas\" without \"icon\" does nothing - ignored");
    }
    if (icon)
    {
        aOut.icon = icon->string;
    }
    if (atlas)
    {
        aOut.atlas = DepotPath(atlas->string);
    }

    // `news: true` makes the station a Stanley station. The other DJs' lines name their own station,
    // so no other speaker is offered.
    if (const JsonValue* news = expect(root, "news", JsonValue::Kind::Bool, false))
    {
        aOut.news = news->boolean;
    }
    if (const JsonValue* gain = expect(root, "gain", JsonValue::Kind::Number, false))
    {
        if (gain->number < 0.0 || gain->number > kMaxGain)
        {
            at(gain->line, "\"gain\" is 0 to 4 - clamped");
        }
        aOut.gain = std::clamp(static_cast<float>(gain->number), 0.0f, kMaxGain);
    }
    if (const JsonValue* add = expect(root, "addUnlistedFiles", JsonValue::Kind::Bool, false))
    {
        aOut.addUnlistedFiles = add->boolean;
    }
    if (const JsonValue* only = expect(root, "shardsOnly", JsonValue::Kind::Bool, false))
    {
        aOut.shardsOnly = only->boolean;
    }
    if (const JsonValue* show = expect(root, "showFrequency", JsonValue::Kind::Bool, false))
    {
        aOut.showFrequency = show->boolean;
    }

    // `description` is one text for every language, or an object of language codes. A text past
    // the limit is dropped rather than cut mid-sentence; the station still loads.
    if (const JsonValue* description = root.Find("description"))
    {
        auto tooLong = [&](const JsonValue& aText, const std::string& aWhat)
        {
            if (Utf8Length(aText.string) <= kMaxDescription)
            {
                return false;
            }
            at(aText.line, aWhat + " is " + std::to_string(Utf8Length(aText.string)) + " characters, past the " +
                               std::to_string(kMaxDescription) + " allowed - ignored");
            return true;
        };
        if (description->Is(JsonValue::Kind::String))
        {
            if (!tooLong(*description, "\"description\""))
            {
                aOut.description = description->string;
            }
        }
        else if (description->Is(JsonValue::Kind::Object))
        {
            for (const auto& [code, text] : description->object)
            {
                if (!IsLanguageCode(code))
                {
                    at(text.line, "\"description\" key \"" + code + "\" is not a language code like \"en-us\" - ignored");
                }
                else if (!text.Is(JsonValue::Kind::String))
                {
                    fail(text.line, "\"description\" \"" + code + "\" must be " + JsonValue::KindName(JsonValue::Kind::String) +
                                        ", not " + JsonValue::KindName(text.kind));
                }
                else if (!tooLong(text, "\"description\" \"" + code + "\""))
                {
                    aOut.descriptions.emplace_back(code, text.string);
                }
            }
        }
        else
        {
            fail(description->line, std::string("\"description\" must be a string or an object of language codes, not ") +
                                        JsonValue::KindName(description->kind));
        }
    }

    // `extensions` holds one value per consuming mod, handed to that mod as JSON text and never read here.
    if (const JsonValue* extensions = expect(root, "extensions", JsonValue::Kind::Object, false))
    {
        for (const auto& [mod, value] : extensions->object)
        {
            aOut.extensions.emplace_back(mod, WriteJson(value));
        }
    }

    if (const JsonValue* tracks = expect(root, "tracks", JsonValue::Kind::Array, true))
    {
        if (tracks->array.empty())
        {
            fail(tracks->line, "\"tracks\" is empty - a station needs at least one");
        }
        for (const JsonValue& item : tracks->array)
        {
            if (!item.Is(JsonValue::Kind::Object))
            {
                fail(item.line, "each track must be an object, { \"file\": ... }, not " + std::string(JsonValue::KindName(item.kind)));
                continue;
            }
            unknownKeys(item, {"file", "url", "title", "ident", "gain"}, "track");
            Track track;
            const bool hasUrl = item.Find("url") != nullptr;
            if (hasUrl && item.Find("file"))
            {
                fail(item.line, "a track has \"file\" or \"url\", not both");
            }
            if (hasUrl)
            {
                if (const JsonValue* url = expect(item, "url", JsonValue::Kind::String, true))
                {
                    if (!IsStreamUrl(url->string))
                    {
                        fail(url->line, "\"url\" must start with http:// or https://: \"" + url->string + "\"");
                    }
                    track.url = url->string;
                    track.duration = kStreamDuration;
                }
            }
            else if (const JsonValue* file = expect(item, "file", JsonValue::Kind::String, true))
            {
                if (file->string.empty())
                {
                    fail(file->line, "\"file\" is empty");
                }
                track.file = file->string;
            }
            if (const JsonValue* title = expect(item, "title", JsonValue::Kind::String, false))
            {
                track.title = title->string;
            }
            if (const JsonValue* ident = expect(item, "ident", JsonValue::Kind::Bool, false))
            {
                track.ident = ident->boolean;
                if (track.ident && hasUrl)
                {
                    fail(ident->line, "an ident is a file - a \"url\" track cannot be one");
                }
            }
            if (const JsonValue* gain = expect(item, "gain", JsonValue::Kind::Number, false))
            {
                if (gain->number < 0.0 || gain->number > kMaxGain)
                {
                    at(gain->line, "a track's \"gain\" is 0 to 4 - clamped");
                }
                track.gain = std::clamp(static_cast<float>(gain->number), 0.0f, kMaxGain);
            }
            aOut.tracks.push_back(std::move(track));
        }
        const bool streams = std::any_of(aOut.tracks.begin(), aOut.tracks.end(), [](const Track& t) { return !t.url.empty(); });
        if (streams && aOut.tracks.size() > 1)
        {
            fail(tracks->line, "a station with a \"url\" track plays that stream only - it must be the one track");
        }
        const bool songs = std::any_of(aOut.tracks.begin(), aOut.tracks.end(), [](const Track& t) { return !t.ident; });
        if (!aOut.tracks.empty() && !songs)
        {
            fail(tracks->line, "every track is an ident - a station needs at least one song");
        }
        // A stream has no end, so a shard cannot hold it and nothing would ever play it.
        const bool stream = std::any_of(aOut.tracks.begin(), aOut.tracks.end(), [](const Track& t) { return !t.url.empty(); });
        if (aOut.shardsOnly && stream)
        {
            fail(tracks->line, "a \"shardsOnly\" station cannot stream - a shard holds audio files only");
        }
    }

    // The frequency places the station and the name is the name alone; the label is composed
    // from the two. Both are required, except that a shards-only station needs no frequency, and a name that carries a frequency is refused, so every
    // station reads the same way on the dial. Checked last, so an earlier fault is the first logged.
    {
        const JsonValue* frequency = expect(root, "frequency", JsonValue::Kind::Number, false);
        if (frequency)
        {
            if (frequency->number < 10.0 || frequency->number >= 1000.0)
            {
                fail(frequency->line, "\"frequency\" must be a number from 10 to 999, e.g. 104.9");
            }
            else
            {
                aOut.frequency = static_cast<float>(frequency->number);
            }
        }
        else if (!aOut.shardsOnly)
        {
            fail(root.line, "\"frequency\" is missing - the number that places the station on the dial, e.g. 104.9");
        }
        if (!displayName)
        {
            fail(root.line, "\"displayName\" is missing - the station's name, without the frequency");
        }
        else
        {
            const std::string& name = displayName->string;
            if (NameIsUntidy(name))
            {
                fail(displayName->line, "\"displayName\" is empty, or has a space at an end, two spaces in a row, or a control character");
            }
            else
            {
                if (ReadsAsFrequency(FirstWord(name)))
                {
                    fail(displayName->line, "\"displayName\" starts with a number - the frequency goes in \"frequency\", the name is the name alone");
                }
                else if (ReadsAsFrequency(LastWord(name)))
                {
                    fail(displayName->line, "\"displayName\" ends with a number - the frequency goes in \"frequency\"");
                }
                else if (aOut.frequency >= 0.0f && name.find(FrequencyText(aOut.frequency)) != std::string::npos)
                {
                    fail(displayName->line, "\"displayName\" contains the frequency - the label shows it in front already");
                }
            }
        }
        // It has no place on the dial, so a frequency given anyway is not used.
        if (aOut.shardsOnly)
        {
            aOut.frequency = -1.0f;
        }
    }

    return ok;
}
} // namespace radioxl
