#pragma once
#include <JuceHeader.h>
#include "SoundLibraryFileTypes.h"
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace mbp::resources
{
struct SfzSingleRegion
{
    juce::File sampleFile;
    int lowKey = 0;
    int highKey = 127;
    int rootKey = 60;
    float volumeDb = 0.0f;
};

inline bool sfzRegionContainsNote(const SfzSingleRegion& region, int midiNote) noexcept
{
    return midiNote >= region.lowKey && midiNote <= region.highKey;
}

inline bool parseSfzMidiKey(const std::string& value, int& midiNote) noexcept
{
    if (value.empty())
        return false;

    char* end = nullptr;
    const long numeric = std::strtol(value.c_str(), &end, 10);
    if (end != value.c_str() && *end == '\0')
    {
        if (numeric < 0 || numeric > 127)
            return false;
        midiNote = static_cast<int>(numeric);
        return true;
    }

    const char letter = static_cast<char>(std::toupper(static_cast<unsigned char>(value[0])));
    const char* names = "CDEFGAB";
    const char* found = std::strchr(names, letter);
    if (found == nullptr)
        return false;

    static constexpr int semitones[] = { 0, 2, 4, 5, 7, 9, 11 };
    int semitone = semitones[found - names];
    std::size_t octaveIndex = 1;
    if (octaveIndex < value.size() && (value[octaveIndex] == '#' || value[octaveIndex] == 'b'))
    {
        semitone += value[octaveIndex] == '#' ? 1 : -1;
        ++octaveIndex;
    }
    if (octaveIndex >= value.size())
        return false;

    char* octaveEnd = nullptr;
    const long octave = std::strtol(value.c_str() + octaveIndex, &octaveEnd, 10);
    if (octaveEnd == value.c_str() + octaveIndex || *octaveEnd != '\0')
        return false;

    const long note = (octave + 1) * 12 + semitone;
    if (note < 0 || note > 127)
        return false;
    midiNote = static_cast<int>(note);
    return true;
}

// SFZ opcodes are whitespace-delimited, except quoted values (notably sample
// paths) which may contain spaces. Strip both SFZ comment forms without
// treating comment markers inside quoted paths as comments.
inline std::vector<std::string> tokenizeSfz(const std::string& source)
{
    std::vector<std::string> tokens;
    std::string token;
    bool inQuote = false;
    bool inLineComment = false;
    bool inBlockComment = false;

    for (std::size_t i = 0; i < source.size(); ++i)
    {
        const char c = source[i];
        const char next = i + 1 < source.size() ? source[i + 1] : '\0';

        if (inLineComment)
        {
            if (c == '\n')
                inLineComment = false;
            continue;
        }
        if (inBlockComment)
        {
            if (c == '*' && next == '/')
            {
                inBlockComment = false;
                ++i;
            }
            continue;
        }
        if (!inQuote && c == '/' && next == '/')
        {
            inLineComment = true;
            ++i;
            continue;
        }
        if (!inQuote && c == '/' && next == '*')
        {
            inBlockComment = true;
            ++i;
            continue;
        }
        if (c == '"')
        {
            inQuote = !inQuote;
            continue;
        }
        if (!inQuote && std::isspace(static_cast<unsigned char>(c)))
        {
            if (!token.empty())
            {
                tokens.push_back(token);
                token.clear();
            }
            continue;
        }
        token.push_back(c);
    }

    if (!token.empty())
        tokens.push_back(token);
    return tokens;
}

inline bool parseSfzSingleRegion(const juce::File& sfzFile,
                                 SfzSingleRegion& result,
                                 juce::String& report)
{
    constexpr std::int64_t maximumBytes = 1024 * 1024;
    if (!sfzFile.existsAsFile() || sfzFile.getSize() <= 0 || sfzFile.getSize() > maximumBytes)
    {
        report = "SFZ rejected: file must exist and be no larger than 1 MiB.";
        return false;
    }

    const auto source = sfzFile.loadFileAsString();
    if (source.isEmpty())
    {
        report = "SFZ rejected: file is empty or unreadable.";
        return false;
    }

    SfzSingleRegion parsed;
    bool inRegion = false;
    bool hasSample = false;
    int regionCount = 0;
    const auto tokens = tokenizeSfz(source.toStdString());

    for (const auto& token : tokens)
    {
        if (token == "<region>")
        {
            ++regionCount;
            inRegion = true;
            continue;
        }
        if (token.size() > 2 && token.front() == '<' && token.back() == '>')
        {
            inRegion = false;
            continue;
        }
        if (!inRegion)
            continue;

        const auto equals = token.find('=');
        if (equals == std::string::npos)
            continue;

        const auto key = token.substr(0, equals);
        const auto value = token.substr(equals + 1);
        if (value.empty())
            continue;

        if (key == "sample")
        {
            parsed.sampleFile = sfzFile.getParentDirectory()
                .getChildFile(juce::String::fromUTF8(value.c_str()));
            hasSample = true;
        }
        else if (key == "lokey" || key == "hikey" || key == "pitch_keycenter")
        {
            int note = 0;
            if (!parseSfzMidiKey(value, note))
            {
                report = "SFZ rejected: key opcodes must be MIDI notes 0–127 or note names such as C4 or F#3.";
                return false;
            }
            if (key == "lokey")
                parsed.lowKey = note;
            else if (key == "hikey")
                parsed.highKey = note;
            else
                parsed.rootKey = note;
        }
        else if (key == "volume")
        {
            char* end = nullptr;
            const float db = std::strtof(value.c_str(), &end);
            if (end == value.c_str() || *end != '\0' || !std::isfinite(db)
                || db < -60.0f || db > 12.0f)
            {
                report = "SFZ rejected: volume must be between -60 and +12 dB.";
                return false;
            }
            parsed.volumeDb = db;
        }
    }

    if (regionCount != 1)
    {
        report = regionCount > 1
            ? "SFZ rejected: this build supports one region per SFZ file; multi-region mapping is not silently approximated."
            : "SFZ rejected: no <region> block was found.";
        return false;
    }
    if (!hasSample || !parsed.sampleFile.existsAsFile() || !isAudioSampleFile(parsed.sampleFile))
    {
        report = "SFZ rejected: its region must reference an existing supported audio sample.";
        return false;
    }
    if (parsed.lowKey > parsed.highKey)
    {
        report = "SFZ rejected: lokey, hikey and pitch_keycenter form an invalid key range.";
        return false;
    }

    result = parsed;
    report = "Validated single-region SFZ mapping.";
    return true;
}
} // namespace mbp::resources
