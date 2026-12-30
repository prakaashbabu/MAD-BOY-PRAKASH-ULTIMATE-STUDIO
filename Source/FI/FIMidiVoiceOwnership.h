#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mbp::fi
{
// Fixed-capacity reference-counted MIDI voice ownership.
// This primitive is deliberately independent of JUCE so it can be tested in isolation.
// Owner IDs are stable source slots: snapshot tracks, step tracks, and percussion pads
// must be assigned distinct IDs by the integration layer.
class FIMidiVoiceOwnership final
{
public:
    static constexpr std::size_t ownerCount = 80; // 20 snapshot + 20 step + 40 pads
    static constexpr std::size_t channelCount = 16;
    static constexpr std::size_t noteCount = 128;
    static constexpr std::size_t keyCount = channelCount * noteCount;
    static constexpr std::size_t snapshotOwnerBase = 0;
    static constexpr std::size_t stepOwnerBase = 20;
    static constexpr std::size_t padOwnerBase = 40;
    static constexpr std::size_t trackOwnerCount = 20;
    static constexpr std::size_t padOwnerCount = 40;

    static constexpr std::size_t snapshotTrackOwner(std::size_t track) noexcept
    {
        return track < trackOwnerCount ? snapshotOwnerBase + track : ownerCount;
    }

    static constexpr std::size_t stepTrackOwner(std::size_t track) noexcept
    {
        return track < trackOwnerCount ? stepOwnerBase + track : ownerCount;
    }

    static constexpr std::size_t percussionPadOwner(std::size_t pad) noexcept
    {
        return pad < padOwnerCount ? padOwnerBase + pad : ownerCount;
    }

    static constexpr bool isValidOwner(std::size_t owner) noexcept
    {
        return owner < ownerCount;
    }

    struct Note
    {
        std::uint8_t channel = 1; // MIDI channel, 1..16
        std::uint8_t pitch = 0;   // MIDI note, 0..127
    };

    // Returns true only when the caller must emit a MIDI Note-On.
    // Repeated/overlapping owners of the same channel+pitch share one sounding voice.
    bool noteOn(std::size_t owner, int channel, int pitch) noexcept
    {
        if (!valid(owner, channel, pitch))
            return false;
        auto& count = owners[keyIndex(channel, pitch)][owner];
        if (count == UINT16_MAX)
            return false;
        const bool wasInactive = !isActive(keyIndex(channel, pitch));
        ++count;
        return wasInactive;
    }

    // Returns true only when the caller must emit a MIDI Note-Off.
    bool noteOff(std::size_t owner, int channel, int pitch) noexcept
    {
        if (!valid(owner, channel, pitch))
            return false;
        const auto key = keyIndex(channel, pitch);
        auto& count = owners[key][owner];
        if (count == 0)
            return false;
        --count;
        return count == 0 && !isActive(key);
    }

    // Release all voices owned by one source. The output array receives the MIDI
    // Note-Offs needed for keys that no other source still owns. If capacity is
    // exhausted, that key remains owned so the caller can retry without losing it.
    std::size_t releaseOwner(std::size_t owner, Note* output, std::size_t capacity) noexcept
    {
        if (owner >= ownerCount)
            return 0;
        if (output == nullptr)
            capacity = 0;
        std::size_t written = 0;
        for (std::size_t key = 0; key < keyCount; ++key)
        {
            auto& count = owners[key][owner];
            if (count == 0)
                continue;
            bool shared = false;
            for (std::size_t other = 0; other < ownerCount; ++other)
                if (other != owner && owners[key][other] != 0)
                {
                    shared = true;
                    break;
                }
            if (!shared && written >= capacity)
                continue;
            count = 0;
            if (!shared && output != nullptr)
            {
                output[written++] = {
                    static_cast<std::uint8_t>(key / noteCount + 1),
                    static_cast<std::uint8_t>(key % noteCount)
                };
            }
        }
        return written;
    }

    void reset() noexcept
    {
        for (auto& keyOwners : owners)
            keyOwners.fill(0);
    }

    bool isActive(int channel, int pitch) const noexcept
    {
        if (channel < 1 || channel > 16 || pitch < 0 || pitch > 127)
            return false;
        return isActive(keyIndex(channel, pitch));
    }

private:
    std::array<std::array<std::uint16_t, ownerCount>, keyCount> owners {};

    static bool valid(std::size_t owner, int channel, int pitch) noexcept
    {
        return owner < ownerCount && channel >= 1 && channel <= 16 && pitch >= 0 && pitch <= 127;
    }

    static constexpr std::size_t keyIndex(int channel, int pitch) noexcept
    {
        return static_cast<std::size_t>(channel - 1) * noteCount + static_cast<std::size_t>(pitch);
    }

    bool isActive(std::size_t key) const noexcept
    {
        for (const auto count : owners[key])
            if (count != 0)
                return true;
        return false;
    }
};
}

namespace mbp::fi
{
// Per-destination reference-counted voice ownership. A separate instance is
// used for each VST3 event output bus so equal channel/pitch notes on different
// buses cannot suppress one another.
template <std::size_t OwnerCount>
class FIMidiDestinationVoiceOwnership final
{
public:
    static_assert(OwnerCount > 0, "A destination ledger needs at least one owner.");
    static constexpr std::size_t channelCount = 16;
    static constexpr std::size_t noteCount = 128;
    static constexpr std::size_t keyCount = channelCount * noteCount;
    static constexpr std::size_t ownerCount = OwnerCount;

    bool noteOn(std::size_t owner, int channel, int pitch) noexcept
    {
        if (!valid(owner, channel, pitch))
            return false;
        const auto key = keyIndex(channel, pitch);
        auto& count = owners[key][owner];
        if (count == UINT16_MAX)
            return false;
        const bool wasInactive = !isActive(key);
        ++count;
        return wasInactive;
    }

    bool noteOff(std::size_t owner, int channel, int pitch) noexcept
    {
        if (!valid(owner, channel, pitch))
            return false;
        const auto key = keyIndex(channel, pitch);
        auto& count = owners[key][owner];
        if (count == 0)
            return false;
        --count;
        return count == 0 && !isActive(key);
    }

    void reset() noexcept
    {
        for (auto& keyOwners : owners)
            keyOwners.fill(0);
    }

    bool isActive(int channel, int pitch) const noexcept
    {
        if (channel < 1 || channel > 16 || pitch < 0 || pitch > 127)
            return false;
        return isActive(keyIndex(channel, pitch));
    }

private:
    std::array<std::array<std::uint16_t, OwnerCount>, keyCount> owners {};

    static bool valid(std::size_t owner, int channel, int pitch) noexcept
    {
        return owner < OwnerCount && channel >= 1 && channel <= 16
            && pitch >= 0 && pitch <= 127;
    }

    static constexpr std::size_t keyIndex(int channel, int pitch) noexcept
    {
        return static_cast<std::size_t>(channel - 1) * noteCount
            + static_cast<std::size_t>(pitch);
    }

    bool isActive(std::size_t key) const noexcept
    {
        for (const auto count : owners[key])
            if (count != 0)
                return true;
        return false;
    }
};
}
