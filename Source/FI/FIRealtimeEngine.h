#pragma once

#include "../Modules/StepMidiGenerator.h"
#include "../Core/ConfigService.h"
#include <array>
#include <atomic>

namespace mbp::fi
{
/**
 * Real-time MIDI engine for FI's twenty independent composition destinations.
 * Control/state changes are published through atomics; the audio callback
 * performs no allocation or locking. Each song section owns an independent
 * set of generator patterns, while track routing/mix state remains global.
 */
class FIRealtimeEngine
{
public:
    static constexpr int trackCount = 20;
    static constexpr int sectionCount = 8;
    static constexpr int percussionPadCount = 40;

    FIRealtimeEngine() noexcept;

    void prepare(double sampleRate) noexcept;
    void setHostTransport(bool available, bool playing, double bpm,
                          double ppqPosition, bool ppqAvailable) noexcept;
    void setTrack(int trackId, const StepMidiGenerator::Parameters& parameters,
                  bool active, bool muted, bool solo, float volume, float pan) noexcept;
    StepMidiGenerator::Parameters getParameters(int trackId) const noexcept;
    struct PercussionPattern
    {
        bool enabled = false;
        int velocity = 96;
        std::uint16_t stepMask = 0x1111;
        int midiNote = 60;
    };
    void setPercussionPad(int padIndex, bool enabled, int velocity,
                          std::uint16_t stepMask, int midiNote) noexcept;
    PercussionPattern getPercussionPadPattern(int padIndex) const noexcept;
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

    struct SectionTrackPattern
    {
        std::atomic<int> tempoHundredths { 11000 };
        std::atomic<int> rootNote { 60 };
        std::atomic<int> scale { 0 };
        std::atomic<unsigned int> stepMask { 0x1111u };
        std::atomic<int> gateThousandths { 780 };
        std::atomic<int> velocity { 100 };
        std::atomic<int> midiChannel { 1 };
        std::atomic<int> stepDivision { 4 };
        std::atomic<bool> enabled { false };
    };

    struct SectionPercussionPattern
    {
        std::atomic<bool> enabled { true };
        std::atomic<int> velocity { 96 };
        std::atomic<unsigned int> stepMask { 0x1111u };
        std::atomic<int> midiNote { 60 };
    };

    struct PercussionPadState
    {
        StepMidiGenerator generator;
        std::atomic<bool> enabled { false };
    };

    static void storePattern(SectionTrackPattern& destination,
                             const StepMidiGenerator::Parameters& parameters) noexcept;
    static StepMidiGenerator::Parameters readPattern(const SectionTrackPattern& source) noexcept;

    std::array<TrackState, trackCount> tracks;
    // Audio-thread-only cache: emit MIDI CC 7/10 only when a track's mix state changes.
    std::array<int, trackCount> lastSentVolume {};
    std::array<int, trackCount> lastSentPan {};
    std::array<int, trackCount> lastSentChannel {};
    std::array<PercussionPadState, percussionPadCount> percussionPads;
    std::array<std::array<SectionTrackPattern, trackCount>, sectionCount> sectionPatterns;
    std::array<std::array<SectionPercussionPattern, percussionPadCount>, sectionCount> sectionPercussionPatterns;
    std::array<std::atomic<int>, sectionCount> sectionBars {{
        4, 8, 4, 8, 8, 4, 8, 4
    }};
    std::atomic<int> activeSection { 0 };
};
}
