#pragma once

#include "../Interfaces/IMidiGenerator.h"
#include "../FI/FIMidiVoiceOwnership.h"
#include <atomic>
#include <cstdint>

namespace mbp
{
/**
    A real-time-safe, sample-clocked 16-step MIDI phrase generator.

    Parameters are published atomically so the UI/control thread can update them
    without taking a lock in generateMidi(). The generator writes into a caller-
    owned MIDI buffer and does not perform file or host-I/O operations.
*/
class StepMidiGenerator final : public IMidiGenerator
{
public:
    struct Parameters
    {
        float tempoBpm = 110.0f;
        int rootNote = 60;
        int scale = 0; // 0 = major, 1 = natural minor
        std::uint16_t stepMask = 0x1111; // four evenly spaced quarter-note pulses
        float gate = 0.78f;
        int velocity = 100;
        int midiChannel = 1; // 1..16; destinations can filter this channel in the host/Patcher
        int stepDivision = 4; // denominator: 1 = quarter, 2 = eighth, 4 = sixteenth notes
        bool enabled = true;
        bool fixedPitch = false;
    };

    StepMidiGenerator() = default;

    void setParameters(const Parameters& parameters) noexcept;
    Parameters getParameters() const noexcept;
    // Runtime suppression is independent of user parameters and is safe to toggle on the audio thread.
    void setRuntimeSuppressed(bool shouldSuppress) noexcept
    {
        runtimeSuppressed.store(shouldSuppress, std::memory_order_relaxed);
    }
    // FI assigns a stable owner slot so shared channel/pitch voices are reference-counted.
    void setVoiceOwnership(fi::FIMidiVoiceOwnership* ownership, std::size_t owner) noexcept
    {
        voiceOwnership = ownership;
        voiceOwner = owner;
    }
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setHostTransport(bool available, bool playing, double bpm, double ppqPosition, bool ppqAvailable) noexcept;
    void generateMidi(juce::MidiBuffer& destination, int numSamples) override;

private:
    std::atomic<float> tempoBpm { 110.0f };
    std::atomic<int> rootNote { 60 };
    std::atomic<int> scale { 0 };
    std::atomic<std::uint32_t> stepMask { 0x1111u };
    std::atomic<float> gate { 0.78f };
    std::atomic<int> velocity { 100 };
    std::atomic<int> midiChannel { 1 };
    std::atomic<int> stepDivision { 4 };
    std::atomic<bool> enabled { true };
    std::atomic<bool> runtimeSuppressed { false };
    std::atomic<bool> fixedPitch { false };
    std::atomic<bool> hostTransportAvailable { false };
    std::atomic<bool> hostTransportPlaying { true };
    std::atomic<double> hostTempoBpm { 110.0 };
    std::atomic<double> hostPpqPosition { 0.0 };
    std::atomic<bool> hostPpqAvailable { false };
    bool hasLastHostPpqPosition = false;
    double expectedNextHostPpqPosition = 0.0;
    bool wasHostTransportPlaying = false;

    double currentSampleRate = 44100.0;
    double samplesPerStep = 6000.0;
    double samplesUntilStep = 0.0;
    double samplesUntilNoteOff = -1.0;
    float lastTempoBpm = 110.0f;
    int lastStepDivision = 4;
    int currentStep = 0;
    int activeNote = -1;
    int activeNoteChannel = 1;

    fi::FIMidiVoiceOwnership* voiceOwnership = nullptr;
    std::size_t voiceOwner = fi::FIMidiVoiceOwnership::ownerCount;
    void emitNoteOn(juce::MidiBuffer& destination, int channel, int pitch, int noteVelocity, int sampleOffset);
    void emitNoteOff(juce::MidiBuffer& destination, int channel, int pitch, int sampleOffset);
    int getPitchForStep(int step, int root, int scaleType) const noexcept;
};
}
