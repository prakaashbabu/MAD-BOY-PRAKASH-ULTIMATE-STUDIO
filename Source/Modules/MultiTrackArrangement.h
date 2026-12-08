#pragma once
#include "StepMidiGenerator.h"
#include "../Core/ConfigService.h"
#include <array>
#include <atomic>

namespace mbp
{
class MultiTrackArrangement
{
public:
    static constexpr int trackCount = 8;
    static constexpr int sectionCount = 8;

    struct TrackInfo
    {
        juce::String name, instrument;
        int midiChannel = 1;
        float volume = 0.8f, pan = 0.0f;
        bool muted = false, solo = false, locked = false;
        StepMidiGenerator::Parameters generator;
    };

    MultiTrackArrangement();
    TrackInfo getTrack(int) const;
    void setTrack(int, const TrackInfo&) noexcept;
    void setMute(int, bool) noexcept;
    void setSolo(int, bool) noexcept;
    void setLock(int, bool) noexcept;
    void setVolumePan(int, float, float) noexcept;
    void setInstrumentName(int, const juce::String&) noexcept;
    bool regenerateTrack(int, std::uint32_t) noexcept;
    void regenerateAll(std::uint32_t) noexcept;

    int getActiveSection() const noexcept { return activeSection; }
    static juce::String getSectionName(int);
    void setActiveSection(int) noexcept;
    int getSectionBars(int) const noexcept;
    void setSectionBars(int, int) noexcept;

    void prepare(double) noexcept;
    void reset() noexcept;
    void setHostTransport(bool, bool, double, double, bool) noexcept;
    void generateMidi(juce::MidiBuffer&, int);
    void saveToConfig(ConfigService&) const;
    void loadFromConfig(const ConfigService&) noexcept;

private:
    struct Track
    {
        juce::String name, instrument;
        StepMidiGenerator generator;
        std::atomic<float> volume { 0.8f }, pan { 0.0f };
        std::atomic<bool> muted { false }, solo { false }, locked { false };
        std::atomic<int> lastVolumeCC { -1 }, lastPanCC { -1 };
    };

    void initialiseSectionPatterns() noexcept;
    std::array<Track, trackCount> tracks;
    std::array<std::array<std::uint16_t, trackCount>, sectionCount> sectionMasks {};
    std::array<int, sectionCount> sectionBars { 4, 8, 4, 8, 8, 4, 8, 4 };
    int activeSection = 0;
};
}
