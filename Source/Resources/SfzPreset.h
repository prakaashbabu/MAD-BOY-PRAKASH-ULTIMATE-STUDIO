#pragma once
#include <JuceHeader.h>
#include "SoundLibraryFileTypes.h"
#include <cmath>
#include <cstdlib>
#include <cerrno>
#include <cctype>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include <utility>
#include <array>

namespace mbp::resources
{
struct SfzRegion
{
    juce::File sampleFile;
    int lowKey = 0;
    int highKey = 127;
    int rootKey = 60;
    int lowVelocity = 0;
    int highVelocity = 127;
    float volumeDb = 0.0f;
    float velocityTrack = 100.0f;
    SfzAmplitudeVelocityCurve amplitudeVelocityCurve = defaultAmplitudeVelocityCurve();
    int amplitudeKeyCenter = 60;
    float amplitudeKeyTrackDb = 0.0f;
    float pitchKeyTrack = 100.0f;
    float pitchVelocityTrackCents = 0.0f;
    int exclusiveGroup = 0;
    int offBy = 0;
    float pan = 0.0f;
    float tuneCents = 0.0f;
    float transposeSemitones = 0.0f;
    float delaySeconds = -1.0f;
    float attackSeconds = -1.0f;
    float holdSeconds = -1.0f;
    float decaySeconds = -1.0f;
    float sustainPercent = -1.0f;
    float releaseSeconds = -1.0f;
    int sampleOffset = 0;
    int sampleEnd = -1;
    int loopStart = -1;
    int loopEnd = -1;
    bool loopContinuous = false;
    bool loopSustain = false;
    bool oneShot = false;
};

using SfzSingleRegion = SfzRegion;

struct SfzPreset
{
    std::vector<SfzRegion> regions;
};

inline bool sfzRegionContainsNote(const SfzRegion& region, int midiNote, int velocity = 127) noexcept
{
    return midiNote >= region.lowKey && midiNote <= region.highKey
        && velocity >= region.lowVelocity && velocity <= region.highVelocity;
}

inline bool parseSfzFiniteFloat(const std::string& value, float& parsed) noexcept
{
    char* end = nullptr;
    errno = 0;
    const float number = std::strtof(value.c_str(), &end);
    if (end == value.c_str() || *end != '\0' || errno == ERANGE || !std::isfinite(number))
        return false;
    parsed = number;
    return true;
}

inline bool parseSfzMidiKey(const std::string& value, int& midiNote) noexcept
{
    if (value.empty())
        return false;

    char* end = nullptr;
    errno = 0;
    const long numeric = std::strtol(value.c_str(), &end, 10);
    if (end != value.c_str() && *end == '\0')
    {
        if (errno == ERANGE || numeric < 0 || numeric > 127)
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
    errno = 0;
    const long octave = std::strtol(value.c_str() + octaveIndex, &octaveEnd, 10);
    // MIDI note names can only use octaves -1 through 9. Bound the parsed
    // value before arithmetic so hostile, oversized input cannot overflow.
    if (errno == ERANGE || octaveEnd == value.c_str() + octaveIndex
        || *octaveEnd != '\0' || octave < -1 || octave > 9)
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
inline bool hasWellFormedSfzLexicalStructure(const std::string& source) noexcept
{
    bool inQuote = false;
    bool inBlockComment = false;
    bool inLineComment = false;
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
        if (inQuote && c == '\\' && (next == '"' || next == '\\'))
        {
            ++i;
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
            inQuote = !inQuote;
    }
    return !inQuote && !inBlockComment;
}

inline std::vector<std::string> tokenizeSfz(const std::string& source, bool* exceededLimits = nullptr)
{
    constexpr std::size_t maximumTokens = 16384;
    constexpr std::size_t maximumTokenLength = 4096;
    if (exceededLimits != nullptr)
        *exceededLimits = false;

    std::vector<std::string> tokens;
    std::string token;
    bool inQuote = false;
    bool inLineComment = false;
    bool inBlockComment = false;
    const auto pushToken = [&]() -> bool
    {
        if (token.empty())
            return true;
        if (tokens.size() >= maximumTokens || token.size() > maximumTokenLength)
        {
            if (exceededLimits != nullptr)
                *exceededLimits = true;
            return false;
        }
        tokens.push_back(token);
        token.clear();
        return true;
    };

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
        if (inQuote && c == '\\' && (next == '"' || next == '\\'))
        {
            if (token.size() >= maximumTokenLength)
            {
                if (exceededLimits != nullptr) *exceededLimits = true;
                return {};
            }
            token.push_back(next);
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
            if (!pushToken())
                return {};
            continue;
        }
        if (token.size() >= maximumTokenLength)
        {
            if (exceededLimits != nullptr) *exceededLimits = true;
            return {};
        }
        token.push_back(c);
    }

    if (!pushToken())
        return {};
    return tokens;
}

inline int findSfzRegionForNote(const SfzPreset& preset, int midiNote, int velocity = 127) noexcept
{
    for (std::size_t i = 0; i < preset.regions.size(); ++i)
        if (sfzRegionContainsNote(preset.regions[i], midiNote, velocity))
            return static_cast<int>(i);
    return -1;
}

inline bool parseSfzPreset(const juce::File& sfzFile, SfzPreset& result, juce::String& report)
{
    constexpr std::int64_t maximumBytes = 1024 * 1024;
    constexpr std::size_t maximumRegions = 32;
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

    const auto sourceText = source.toStdString();
    if (!hasWellFormedSfzLexicalStructure(sourceText))
    {
        report = "SFZ rejected: an unterminated quoted value or block comment was found.";
        return false;
    }

    SfzPreset parsed;
    auto sampleBaseDirectory = sfzFile.getParentDirectory();
    SfzRegion globalDefaults;
    SfzRegion groupDefaults;
    int activeRegion = -1;
    bool groupScopeActive = false;
    bool tokenLimitsExceeded = false;
    const auto tokens = tokenizeSfz(sourceText, &tokenLimitsExceeded);
    if (tokenLimitsExceeded)
    {
        report = "SFZ rejected: token count exceeds 16384 or an opcode/path exceeds 4096 characters.";
        return false;
    }
    for (const auto& token : tokens)
    {
        if (token == "<control>")
        {
            activeRegion = -4;
            continue;
        }
        if (token == "<global>")
        {
            globalDefaults = SfzRegion {};
            groupDefaults = globalDefaults;
            groupScopeActive = false;
            activeRegion = -3;
            continue;
        }
        if (token == "<group>")
        {
            // Group values inherit global opcodes, then region values may
            // override only the matching inherited field.
            groupDefaults = globalDefaults;
            groupScopeActive = true;
            activeRegion = -2;
            continue;
        }
        if (token == "<region>")
        {
            if (parsed.regions.size() >= maximumRegions)
            {
                report = "SFZ rejected: the maximum supported region count is 32.";
                return false;
            }
            // Without an explicit <group>, regions inherit directly from <global>.
            // Once a group exists, later regions in that group inherit its defaults.
            parsed.regions.push_back(groupScopeActive ? groupDefaults : globalDefaults);
            activeRegion = static_cast<int>(parsed.regions.size() - 1);
            continue;
        }
        if (token.size() > 2 && token.front() == '<' && token.back() == '>')
        {
            activeRegion = -1;
            continue;
        }
        if (activeRegion == -1)
            continue;

        const auto equals = token.find('=');
        if (equals == std::string::npos)
        {
            report = "SFZ rejected: malformed opcode token '" + juce::String::fromUTF8(token.c_str()) + "'.";
            return false;
        }
        const auto key = token.substr(0, equals);
        const auto value = token.substr(equals + 1);
        if (key.empty() || value.empty())
        {
            report = "SFZ rejected: opcode names and values must not be empty.";
            return false;
        }

        if (activeRegion == -4)
        {
            if (key == "default_path")
            {
                sampleBaseDirectory = sfzFile.getParentDirectory()
                    .getChildFile(juce::String::fromUTF8(value.c_str()));
                continue;
            }
            report = "SFZ rejected: unsupported control opcode '" + juce::String::fromUTF8(key.c_str())
                + "'. The supported control opcode is default_path.";
            return false;
        }

        auto& region = activeRegion == -3
            ? globalDefaults
            : (activeRegion == -2
                ? groupDefaults
                : parsed.regions[static_cast<std::size_t>(activeRegion)]);
        if (key == "sample")
        {
            region.sampleFile = sampleBaseDirectory
                .getChildFile(juce::String::fromUTF8(value.c_str()));
        }
        else if (key == "key" || key == "lokey" || key == "hikey" || key == "pitch_keycenter")
        {
            int note = 0;
            if (!parseSfzMidiKey(value, note))
            {
                report = "SFZ rejected: key opcodes must be MIDI notes 0–127 or note names such as C4 or F#3.";
                return false;
            }
            if (key == "key")
            {
                // SFZ key is the shorthand for a single-key region whose
                // playback root is the same MIDI note.
                region.lowKey = note;
                region.highKey = note;
                region.rootKey = note;
            }
            else if (key == "lokey")
                region.lowKey = note;
            else if (key == "hikey")
                region.highKey = note;
            else
                region.rootKey = note;
        }
        else if (key == "lovel" || key == "hivel")
        {
            char* end = nullptr;
            errno = 0;
            const long velocity = std::strtol(value.c_str(), &end, 10);
            if (end == value.c_str() || *end != '\0' || errno == ERANGE || velocity < 0 || velocity > 127)
            {
                report = "SFZ rejected: lovel/hivel must be MIDI velocities 0–127.";
                return false;
            }
            if (key == "lovel")
                region.lowVelocity = static_cast<int>(velocity);
            else
                region.highVelocity = static_cast<int>(velocity);
        }
        else if (key == "offset" || key == "end" || key == "loop_start" || key == "loop_end")
        {
            char* end = nullptr;
            errno = 0;
            const long position = std::strtol(value.c_str(), &end, 10);
            if (end == value.c_str() || *end != '\0' || errno == ERANGE || position < 0
                || position > static_cast<long>(std::numeric_limits<int>::max()))
            {
                report = "SFZ rejected: offset/end/loop positions must be non-negative sample positions.";
                return false;
            }
            if (key == "offset") region.sampleOffset = static_cast<int>(position);
            else if (key == "end") region.sampleEnd = static_cast<int>(position);
            else if (key == "loop_start") region.loopStart = static_cast<int>(position);
            else region.loopEnd = static_cast<int>(position);
        }
        else if (key == "group" || key == "off_by")
        {
            char* end = nullptr;
            errno = 0;
            const long classNumber = std::strtol(value.c_str(), &end, 10);
            if (end == value.c_str() || *end != '\0' || errno == ERANGE || classNumber < 0 || classNumber > 128)
            {
                report = "SFZ rejected: group/off_by must be an integer from 0 to 128.";
                return false;
            }
            if (key == "group") region.exclusiveGroup = static_cast<int>(classNumber);
            else region.offBy = static_cast<int>(classNumber);
        }
        else if (key == "loop_mode")
        {
            if (value == "loop_continuous")
            {
                region.loopContinuous = true;
                region.loopSustain = false;
                region.oneShot = false;
            }
            else if (value == "loop_sustain")
            {
                region.loopContinuous = false;
                region.loopSustain = true;
                region.oneShot = false;
            }
            else if (value == "no_loop")
            {
                region.loopContinuous = false;
                region.loopSustain = false;
                region.oneShot = false;
            }
            else if (value == "one_shot")
            {
                region.loopContinuous = false;
                region.loopSustain = false;
                region.oneShot = true;
            }
            else
            {
                report = "SFZ rejected: loop_mode supports loop_continuous, loop_sustain, no_loop and one_shot.";
                return false;
            }
        }
        else if (key == "ampeg_delay" || key == "ampeg_attack" || key == "ampeg_hold" || key == "ampeg_decay" || key == "ampeg_sustain" || key == "ampeg_release")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            const bool isSustain = key == "ampeg_sustain";
            const float maximum = isSustain ? 100.0f : 30.0f;
            if (!validNumber
                || number < 0.0f || number > maximum)
            {
                report = isSustain
                    ? "SFZ rejected: ampeg_sustain must be between 0 and 100 percent."
                    : "SFZ rejected: ampeg delay/attack/hold/decay/release times must be between 0 and 30 seconds.";
                return false;
            }
            if (key == "ampeg_delay") region.delaySeconds = number;
            else if (key == "ampeg_attack") region.attackSeconds = number;
            else if (key == "ampeg_hold") region.holdSeconds = number;
            else if (key == "ampeg_decay") region.decaySeconds = number;
            else if (key == "ampeg_sustain") region.sustainPercent = number;
            else region.releaseSeconds = number;
        }
        else if (key == "amp_keycenter")
        {
            int note = 0;
            if (!parseSfzMidiKey(value, note))
            {
                report = "SFZ rejected: amp_keycenter must be a MIDI note 0-127 or a pitch name.";
                return false;
            }
            region.amplitudeKeyCenter = note;
        }
        else if (key == "amp_keytrack")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            if (!validNumber
                || number < -96.0f || number > 96.0f)
            {
                report = "SFZ rejected: amp_keytrack must be between -96 and +96 dB per key.";
                return false;
            }
            region.amplitudeKeyTrackDb = number;
        }
        else if (key == "pitch_keytrack")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            if (!validNumber
                || number < -1200.0f || number > 1200.0f)
            {
                report = "SFZ rejected: pitch_keytrack must be between -1200 and +1200 cents per key.";
                return false;
            }
            region.pitchKeyTrack = number;
        }
        else if (key == "pitch_veltrack")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            if (!validNumber
                || number < -9600.0f || number > 9600.0f)
            {
                report = "SFZ rejected: pitch_veltrack must be between -9600 and +9600 cents across the velocity range.";
                return false;
            }
            region.pitchVelocityTrackCents = number;
        }
        else if (key == "amp_veltrack")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            if (!validNumber
                || number < 0.0f || number > 100.0f)
            {
                report = "SFZ rejected: amp_veltrack must be between 0 and 100 percent.";
                return false;
            }
            region.velocityTrack = number;
        }
        else if (key.rfind("amp_velcurve_", 0) == 0)
        {
            const auto indexText = key.substr(std::strlen("amp_velcurve_"));
            char* indexEnd = nullptr;
            errno = 0;
            const long velocityIndex = std::strtol(indexText.c_str(), &indexEnd, 10);
            const bool velocityIndexOverflowed = errno == ERANGE;
            float gainPercent = 0.0f;
            const bool validGain = parseSfzFiniteFloat(value, gainPercent);
            if (indexEnd == indexText.c_str() || *indexEnd != '\0' || velocityIndexOverflowed || velocityIndex < 0 || velocityIndex > 127
                || !validGain
                || gainPercent < 0.0f || gainPercent > 100.0f)
            {
                report = "SFZ rejected: amp_velcurve_N requires N=0..127 and a gain value from 0 to 100.";
                return false;
            }
            region.amplitudeVelocityCurve[static_cast<std::size_t>(velocityIndex)] = gainPercent;
        }
        else if (key == "transpose")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            if (!validNumber
                || number < -120.0f || number > 120.0f)
            {
                report = "SFZ rejected: transpose must be between -120 and +120 semitones.";
                return false;
            }
            region.transposeSemitones = number;
        }
        else if (key == "volume" || key == "pan" || key == "tune")
        {
            float number = 0.0f;
            const bool validNumber = parseSfzFiniteFloat(value, number);
            const float minimum = key == "volume" ? -60.0f : (key == "pan" ? -100.0f : -1200.0f);
            const float maximum = key == "volume" ? 12.0f : (key == "pan" ? 100.0f : 1200.0f);
            if (!validNumber
                || number < minimum || number > maximum)
            {
                report = key == "volume"
                    ? "SFZ rejected: volume must be between -60 and +12 dB."
                    : (key == "pan"
                        ? "SFZ rejected: pan must be between -100 and +100."
                        : "SFZ rejected: tune must be between -1200 and +1200 cents.");
                return false;
            }
            if (key == "volume") region.volumeDb = number;
            else if (key == "pan") region.pan = number;
            else region.tuneCents = number;
        }
        else
        {
            report = "SFZ rejected: unsupported region opcode '" + juce::String::fromUTF8(key.c_str())
                + "'. Supported opcodes are sample, key, lokey, hikey, pitch_keycenter, lovel, hivel, volume, pan, tune, transpose, pitch_keytrack, pitch_veltrack, amp_velcurve_N and ampeg_delay/attack/hold/decay/sustain/release, offset, end, loop_mode, loop_start and loop_end.";
            return false;
        }
    }

    if (parsed.regions.empty())
    {
        report = "SFZ rejected: no <region> block was found.";
        return false;
    }
    for (std::size_t i = 0; i < parsed.regions.size(); ++i)
    {
        const auto& region = parsed.regions[i];
        if (!region.sampleFile.existsAsFile() || !isAudioSampleFile(region.sampleFile))
        {
            report = "SFZ rejected: every region must reference an existing supported audio sample.";
            return false;
        }
        if (region.sampleOffset < 0 || (region.sampleEnd >= 0 && region.sampleEnd <= region.sampleOffset)
            || (region.loopStart >= 0 && region.loopEnd >= 0 && region.loopStart >= region.loopEnd)
            || ((region.loopStart >= 0) != (region.loopEnd >= 0)))
        {
            report = "SFZ rejected: sample offset/end and loop start/end positions are inconsistent.";
            return false;
        }
        if (region.lowKey > region.highKey)
        {
            report = "SFZ rejected: a region has an invalid lokey/hikey range.";
            return false;
        }
        if (region.lowVelocity > region.highVelocity)
        {
            report = "SFZ rejected: a region has an invalid lovel/hivel range.";
            return false;
        }
    }

    result = std::move(parsed);
    report = "Validated " + juce::String(static_cast<int>(result.regions.size()))
        + " SFZ region(s) (sample/key-zone/root/velocity-zone/volume/pan/tune/pitch-keytrack/pitch-velocity-track/velocity-curve/ADSR/sample-offset/end/continuous-loop/one-shot subset).";
    return true;
}

// Kept for callers that explicitly require a single-region preset. Multi-region
// content must use parseSfzPreset and is never silently collapsed to one sample.
inline bool parseSfzSingleRegion(const juce::File& sfzFile,
                                 SfzSingleRegion& result,
                                 juce::String& report)
{
    SfzPreset preset;
    if (!parseSfzPreset(sfzFile, preset, report))
        return false;
    if (preset.regions.size() != 1)
    {
        report = "SFZ rejected: this caller requires exactly one region.";
        return false;
    }
    result = preset.regions.front();
    return true;
}
} // namespace mbp::resources
