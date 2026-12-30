#pragma once
#include "../Modules/StepMidiGenerator.h"
#include "../Core/ConfigService.h"
#include "FINoteSnapshot.h"
#include "FIMidiVoiceOwnership.h"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <array>
#include <atomic>
namespace mbp::fi
{
// Audio-thread-safe FI MIDI engine. Mutable FI note vectors are never accessed here.
class FIRealtimeEngine final
{
public:
    static constexpr int maximumTracks = 20;
    static constexpr int sectionCount = 8;
    static juce::String getSectionName(int section);
    void setActiveSection(int section) noexcept;
    int getActiveSection() const noexcept { return activeSection; }
    int getSectionBars(int section) const noexcept;
    void setSectionBars(int section, int bars) noexcept;
    FIRealtimeEngine() noexcept;
    void prepare(double sampleRate) noexcept;
    void setNoteSnapshot(FINoteSnapshot* snapshot) noexcept { noteSnapshot = snapshot; }
    void setHostTransport(bool available, bool playing, double bpm, double ppq, bool ppqAvailable) noexcept;
    void setTrack(int index, const StepMidiGenerator::Parameters& parameters, bool active,
                  bool muted, bool solo, float volume, float pan) noexcept;
    StepMidiGenerator::Parameters getParameters(int index) const noexcept;
    StepMidiGenerator::Parameters getPadParameters(int index) const noexcept;
    void setPad(int index, bool enabled, bool muted, bool locked, int velocity, std::uint16_t stepMask) noexcept;
    void generateMidi(juce::MidiBuffer& output, int numSamples);\n    // Generates 20 isolated composition-slot streams plus one shared percussion stream.\n    // Host MIDI input is not copied into these generated-only destination buffers.\n    void generateMidiByDestination(\n        std::array<juce::MidiBuffer, maximumTracks>& trackOutputs,\n        juce::MidiBuffer& percussionOutput, int numSamples);
    void saveToConfig(ConfigService& config) const;
    void loadFromConfig(const ConfigService& config) noexcept;
private:
    struct Track
    {
        StepMidiGenerator generator;
        std::atomic<bool> active { false }, muted { false }, solo { false };
        std::atomic<int> lastVolumeCC { -1 }, lastPanCC { -1 };
        std::atomic<float> volume { 0.8f }, pan { 0.0f };
    };
    struct PadVoice
    {
        StepMidiGenerator generator;
        std::atomic<bool> enabled { true }, muted { false }, locked { false };
        std::atomic<int> velocity { 96 };
        std::atomic<std::uint16_t> stepMask { 0x1111 };
    };
    std::array<Track, maximumTracks> tracks;
    std::array<PadVoice, 40> percussionPads;
    std::array<std::array<std::uint16_t, maximumTracks>, sectionCount> sectionMasks {};
    std::array<int, sectionCount> sectionBars { 4, 8, 4, 8, 8, 4, 8, 4 };
    int activeSection = 0;
    // FI notes are stored relative to each song section. Capture the host PPQ
    // at the next audio-block boundary after a section change so local note
    // positions are scheduled in the selected section's timeline.
    std::atomic<bool> pendingSectionOriginReset { false };
    double sectionPpqOrigin = 0.0;
    bool sectionPpqOriginInitialised = false;
    FINoteSnapshot* noteSnapshot = nullptr;
    std::unique_ptr<FIMidiVoiceOwnership> voiceOwnership;\n    using TrackDestinationLedgers = std::array<FIMidiDestinationVoiceOwnership<2>, maximumTracks>;\n    std::unique_ptr<TrackDestinationLedgers> destinationTrackOwnership;\n    std::unique_ptr<FIMidiDestinationVoiceOwnership<40>> destinationPercussionOwnership;\n    enum class OutputMode { Unset, Merged, PerDestination };\n    OutputMode outputMode = OutputMode::Unset;
    struct VoiceEvent { std::size_t owner = 0; int channel = 1; int pitch = 0; int velocity = 0; int sampleOffset = 0; std::uint32_t order = 0; bool noteOn = false; };
    static constexpr std::size_t maximumVoiceEvents = 32768;
    std::unique_ptr<VoiceEvent[]> voiceEvents;
    std::size_t voiceEventCount = 0;
    std::uint32_t nextVoiceEventOrder = 0;
    bool voiceEventOverflow = false;
    juce::MidiBuffer generatorScratch;
    void queueVoiceEvent(std::size_t owner, bool noteOn, int channel, int pitch, int velocity, int sampleOffset) noexcept;
    void collectGeneratorEvents(std::size_t owner);
    void flushOwnedVoiceEvents(juce::MidiBuffer& output);\n    void flushOwnedVoiceEventsByDestination(\n        std::array<juce::MidiBuffer, maximumTracks>& trackOutputs,\n        juce::MidiBuffer& percussionOutput);\n    void resetDestinationVoiceOwnership() noexcept;
    double sampleRateHz = 44100.0;
    double hostBpm = 0.0, hostPpq = 0.0;
    bool hostPlaying = true, hostPpqAvailable = false;
    bool wasPlaying = false, havePreviousBlock = false;
    double expectedNextBeat = 0.0, internalBeatPosition = 0.0;
    struct PendingNoteOff { double beat = 0.0; int note = 0; int channel = 1; int track = -1; };
    static constexpr std::size_t maximumPendingNoteOffs = 8192;
    // Keep the large fixed-capacity queue off the stack: test hosts and plug-in
    // wrappers may create several engines on a small Windows thread stack.
    std::unique_ptr<PendingNoteOff[]> pendingNoteOffs;
    std::size_t pendingNoteOffCount = 0;
    std::array<bool, maximumTracks> snapshotTrackHasNotes {};
    bool snapshotReadSucceeded = false;
    std::uint64_t lastSnapshotGeneration = 0;
    bool haveSnapshotGeneration = false;
    void generateSnapshotMidi(int numSamples);
};
}
