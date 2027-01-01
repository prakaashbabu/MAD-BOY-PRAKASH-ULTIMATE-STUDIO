#pragma once

#include "../Modules/StepMidiGenerator.h"
#include "../Core/ConfigService.h"
#include <array>
#include <atomic>

namespace mbp::fi
{
/**
 * Real-time MIDI engine for FI's twenty independent composition destinations.
 * Control/state changes are published through atomics owned by StepMidiGenerator
 * and the per-track flags; the audio callback performs no allocation or locking.
 */
class FIRealtimeEngine
{
public:
    static constexpr int trackCount = 20;
    static constexpr int sectionCount = 8;

    FIRealtimeEngine() = default;

    void prepare(double sampleRate) noexcept;
    void setHostTransport(bool available, bool playing, double bpm,
                          double ppqPosition, bool ppqAvailable) noexcept;
    void setTrack(int trackId, const StepMidiGenerator::Parameters& parameters,
                  bool active, bool muted, bool solo, float volume, float pan) noexcept;
    StepMidiGenerator::Parameters getParameters(int trackId) const noexcept;
    void setPercussionPad(int padIndex, bool enabled, int velocity,
                          std::uint16_t stepMask, int midiNote) noexcept;
    void setActiveSection(int section) noexcept;
    int getActiveSection() const noexcept { return activeSection.load(std::memory_order_relaxed); }
    void setSectionBars(int section, int bars) noexcept;
    int getSectionBars(int section) const noexcept;

    void generateMidiByDestination(std::array<juce::MidiBuffer, trackCount>& trackOutputs,
                                   juce::MidiBuffer& percussionOutput,
                                   int numSamples);

    void saveToConfig(ConfigService& config) const;
    void loadFromConfig(const ConfigService& config) noexcept;

private:
    struct TrackState
    {
        StepMidiGenerator generator;
        std::atomic<bool> active { false };
        std::atomic<bool> muted { false };
        std::atomic<bool> solo { false };
        std::atomic<float> volume { 0.8f };
        std::atomic<float> pan { 0.0f };
    };

    struct PercussionPadState
    {
        StepMidiGenerator generator;
        std::atomic<bool> enabled { false };
    };

    std::array<TrackState, trackCount> tracks;
    std::array<PercussionPadState, 40> percussionPads;
    std::array<std::atomic<int>, sectionCount> sectionBars {{
        4, 8, 4, 8, 8, 4, 8, 4
    }};
    std::atomic<int> activeSection { 0 };
};
}
