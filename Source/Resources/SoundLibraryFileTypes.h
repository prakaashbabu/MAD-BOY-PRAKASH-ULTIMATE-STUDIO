#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace mbp::resources
{
constexpr std::int64_t maximumSoundLibraryFileBytes = 256ll * 1024ll * 1024ll;
constexpr std::int64_t maximumSoundLibraryPresetFileBytes = 512ll * 1024ll * 1024ll;
constexpr std::int64_t maximumSoundLibraryDecodedBytes = 512ll * 1024ll * 1024ll;
constexpr double maximumSoundLibraryDurationSeconds = 120.0;

inline bool isWithinByteLimit(std::int64_t size, std::int64_t limit) noexcept
{
    return size > 0 && limit > 0 && size <= limit;
}

inline bool calculateDecodedAudioBytes(int channels, std::int64_t samples,
                                       std::int64_t limit, std::int64_t& bytes) noexcept
{
    bytes = 0;
    if (channels < 1 || channels > 2 || samples <= 0 || limit <= 0)
        return false;
    constexpr auto bytesPerSample = static_cast<std::int64_t>(sizeof(float));
    if (samples > limit / bytesPerSample / channels)
        return false;
    bytes = samples * channels * bytesPerSample;
    return true;
}

inline bool wouldExceedByteLimit(std::int64_t current, std::int64_t addition,
                                 std::int64_t limit) noexcept
{
    return current < 0 || addition <= 0 || limit <= 0
        || current > limit || addition > limit - current;
}

inline bool isSupportedSoundLibraryReaderMetadata(int channels, double sampleRate,
                                                   std::int64_t samples) noexcept
{
    return channels >= 1 && channels <= 2
        && std::isfinite(sampleRate) && sampleRate >= 8000.0 && sampleRate <= 384000.0
        && samples > 0
        && static_cast<long double>(samples)
            <= static_cast<long double>(sampleRate) * maximumSoundLibraryDurationSeconds
        && samples <= static_cast<std::int64_t>(std::numeric_limits<int>::max());
}

enum class SoundLibraryCategory
{
    all = 0,
    audioSamples,
    midi,
    presets
};

// Select the oldest active voice by its monotonic note-on order. The same
// ordering is used for note-off pairing and deterministic voice stealing.
template <typename VoiceArray>
inline std::size_t findOldestActiveVoiceIndex(const VoiceArray& voices) noexcept
{
    std::size_t selected = voices.size();
    auto oldestOrder = std::numeric_limits<std::uint64_t>::max();
    for (std::size_t index = 0; index < voices.size(); ++index)
        if (voices[index].active && voices[index].startOrder < oldestOrder)
        {
            selected = index;
            oldestOrder = voices[index].startOrder;
        }
    return selected;
}

// Return adjacent source frames for linear interpolation. At a loop seam the
// second frame wraps to loopStart instead of pinning the final loop sample,
// avoiding a one-sample hold and preserving interpolation across the boundary.
inline std::array<int, 2> sampleInterpolationIndices(double position, int playbackStart,
                                                      int playbackBoundary, int loopStart,
                                                      bool looping) noexcept
{
    const int start = juce::jlimit(0, juce::jmax(0, playbackBoundary - 1), playbackStart);
    const int end = juce::jmax(start + 1, playbackBoundary);
    const double boundedPosition = std::isfinite(position)
        ? juce::jlimit(static_cast<double>(start), static_cast<double>(end - 1), position)
        : static_cast<double>(start);
    const int first = juce::jlimit(start, end - 1, static_cast<int>(boundedPosition));
    int second = first + 1;
    if (looping && second >= end)
        second = juce::jlimit(start, end - 1, loopStart);
    else
        second = juce::jmin(second, end - 1);
    return { first, second };
}

inline bool shouldChokeExclusiveVoice(bool voiceActive, int voiceMidiChannel,
                                        int voiceExclusiveGroup, int incomingMidiChannel,
                                        int incomingOffBy) noexcept
{
    return voiceActive && incomingOffBy > 0
        && voiceMidiChannel == incomingMidiChannel
        && voiceExclusiveGroup == incomingOffBy;
}

template <typename VoiceArray>
inline std::size_t findOldestMatchingVoiceIndex(
    const VoiceArray& voices, int midiChannel, int midiNote) noexcept
{
    std::size_t selected = voices.size();
    auto oldestOrder = std::numeric_limits<std::uint64_t>::max();
    for (std::size_t index = 0; index < voices.size(); ++index)
        if (voices[index].active && voices[index].keyDown && voices[index].midiChannel == midiChannel
            && voices[index].midiNote == midiNote && voices[index].startOrder < oldestOrder)
        {
            selected = index;
            oldestOrder = voices[index].startOrder;
        }
    return selected;
}

struct SoundLibraryInstrumentSettings
{
    int rootNote = 60;
    float gain = 0.22f;
    int attackMs = 5;
    int releaseMs = 80;
};

inline SoundLibraryInstrumentSettings clampInstrumentSettings(SoundLibraryInstrumentSettings settings)
{
    settings.rootNote = juce::jlimit(0, 127, settings.rootNote);
    settings.gain = std::isfinite(settings.gain) ? juce::jlimit(0.0f, 1.0f, settings.gain) : 0.22f;
    settings.attackMs = juce::jlimit(0, 5000, settings.attackMs);
    settings.releaseMs = juce::jlimit(0, 5000, settings.releaseMs);
    return settings;
}

// Decode boundaries are untrusted: discard non-finite samples and cap extreme
// float amplitudes before publishing buffers to the real-time audio renderer.
// A +/-16.0 ceiling preserves substantial headroom while preventing NaN/Inf
// propagation and pathological values from corrupting the output chain.
inline void sanitizeDecodedAudioBuffer(juce::AudioBuffer<float>& audio) noexcept
{
    constexpr float maximumMagnitude = 16.0f;
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
    {
        auto* samples = audio.getWritePointer(channel);
        for (int sample = 0; sample < audio.getNumSamples(); ++sample)
        {
            const float value = samples[sample];
            samples[sample] = std::isfinite(value)
                ? juce::jlimit(-maximumMagnitude, maximumMagnitude, value) : 0.0f;
        }
    }
}

inline float amplitudeKeyTrackGain(int midiNote, int keyCenter, float decibelsPerKey) noexcept
{
    const int boundedNote = juce::jlimit(0, 127, midiNote);
    const int boundedCenter = juce::jlimit(0, 127, keyCenter);
    const float boundedTrack = std::isfinite(decibelsPerKey)
        ? juce::jlimit(-96.0f, 96.0f, decibelsPerKey) : 0.0f;
    const float decibels = juce::jlimit(-96.0f, 96.0f,
        static_cast<float>(boundedNote - boundedCenter) * boundedTrack);
    return juce::Decibels::decibelsToGain(decibels);
}

using SfzAmplitudeVelocityCurve = std::array<float, 128>;

inline SfzAmplitudeVelocityCurve defaultAmplitudeVelocityCurve() noexcept
{
    SfzAmplitudeVelocityCurve curve {};
    curve.fill(-1.0f);
    return curve;
}

inline float velocityCurveGain(float velocity, const SfzAmplitudeVelocityCurve& curve) noexcept
{
    const float position = (std::isfinite(velocity) ? juce::jlimit(0.0f, 1.0f, velocity) : 1.0f) * 127.0f;
    int lower = -1;
    int upper = -1;
    for (int i = 0; i < 128; ++i)
    {
        if (!std::isfinite(curve[static_cast<std::size_t>(i)]) || curve[static_cast<std::size_t>(i)] < 0.0f)
            continue;
        if (static_cast<float>(i) <= position) lower = i;
        if (static_cast<float>(i) >= position) { upper = i; break; }
    }
    if (lower < 0 && upper < 0) return 1.0f;
    if (lower < 0) lower = upper;
    if (upper < 0) upper = lower;
    const float lowGain = juce::jlimit(0.0f, 100.0f, curve[static_cast<std::size_t>(lower)]) / 100.0f;
    const float highGain = juce::jlimit(0.0f, 100.0f, curve[static_cast<std::size_t>(upper)]) / 100.0f;
    if (lower == upper) return lowGain;
    const float proportion = (position - static_cast<float>(lower)) / static_cast<float>(upper - lower);
    return lowGain + (highGain - lowGain) * proportion;
}

// MIDI channel volume (CC7) and expression (CC11) are independent 0..127
// multipliers. Their neutral value is 127; applying both preserves the
// standard channel-level attenuation without changing per-note velocity.
// MIDI CC1 drives a subtle 5 Hz vibrato up to +/-50 cents at full wheel.
// The oscillator phase is kept per voice by the renderer; wheel depth is channel-wide.
inline double modulationPitchRatio(int wheel, double phase) noexcept
{
    const double depthCents = static_cast<double>(juce::jlimit(0, 127, wheel)) / 127.0 * 50.0;
    const double boundedPhase = std::isfinite(phase) ? phase : 0.0;
    return std::pow(2.0, std::sin(boundedPhase) * depthCents / 1200.0);
}

inline float midiChannelGain(int volume, int expression) noexcept
{
    const float volumeGain = static_cast<float>(juce::jlimit(0, 127, volume)) / 127.0f;
    const float expressionGain = static_cast<float>(juce::jlimit(0, 127, expression)) / 127.0f;
    return volumeGain * expressionGain;
}

inline float velocityTrackGain(float velocity, float trackPercent) noexcept
{
    const float boundedVelocity = std::isfinite(velocity) ? juce::jlimit(0.0f, 1.0f, velocity) : 1.0f;
    const float amount = std::isfinite(trackPercent) ? juce::jlimit(0.0f, 1.0f, trackPercent / 100.0f) : 1.0f;
    return 1.0f + (boundedVelocity - 1.0f) * amount;
}

struct StereoBalanceGains
{
    float left = 1.0f;
    float right = 1.0f;
};

// SFZ pan on an already-stereo source is a balance control: centre is unity
// on both channels and moving to either side attenuates only the opposite side.
inline StereoBalanceGains stereoBalanceGains(float pan) noexcept
{
    const float boundedPan = std::isfinite(pan) ? juce::jlimit(-100.0f, 100.0f, pan) / 100.0f : 0.0f;
    const float attenuation = std::cos(std::abs(boundedPan) * juce::MathConstants<float>::halfPi);
    return { boundedPan > 0.0f ? attenuation : 1.0f,
             boundedPan < 0.0f ? attenuation : 1.0f };
}

// SFZ pitch_veltrack spans the full MIDI velocity range: velocity 0 is
// the unshifted reference and velocity 127 reaches the configured cent amount.
inline double pitchVelocityRatio(float velocity, float centsAcrossRange) noexcept
{
    const double boundedVelocity = std::isfinite(velocity)
        ? static_cast<double>(juce::jlimit(0.0f, 1.0f, velocity)) : 1.0;
    const double boundedCents = std::isfinite(centsAcrossRange)
        ? static_cast<double>(juce::jlimit(-9600.0f, 9600.0f, centsAcrossRange)) : 0.0;
    return std::pow(2.0, boundedVelocity * boundedCents / 1200.0);
}

inline double samplePitchRatio(int midiNote, int rootNote, float centsPerKey = 100.0f) noexcept
{
    const double boundedCents = std::isfinite(centsPerKey)
        ? static_cast<double>(juce::jlimit(-1200.0f, 1200.0f, centsPerKey)) : 100.0;
    const int boundedNote = juce::jlimit(0, 127, midiNote);
    const int boundedRoot = juce::jlimit(0, 127, rootNote);
    const double cents = static_cast<double>(boundedNote - boundedRoot) * boundedCents;
    return std::pow(2.0, cents / 1200.0);
}

// Linear one-shot envelope gains. Remaining counts are inclusive: attack starts
// at zero and reaches unity; release starts at unity and ends at exact silence.
inline float linearAttackGain(int samplesRemaining, int totalSamples) noexcept
{
    if (totalSamples <= 1)
        return 1.0f;
    const int remaining = juce::jlimit(1, totalSamples, samplesRemaining);
    return static_cast<float>(totalSamples - remaining) / static_cast<float>(totalSamples - 1);
}

inline float linearReleaseGain(int samplesRemaining, int totalSamples) noexcept
{
    if (totalSamples <= 1)
        return 0.0f;
    const int remaining = juce::jlimit(1, totalSamples, samplesRemaining);
    return static_cast<float>(remaining - 1) / static_cast<float>(totalSamples - 1);
}

// Delay begins at silence; after delay, attack rises to peak, hold stays at peak,
// and decay reaches sustain. With all stages zero, the envelope begins at sustain.
inline float initialEnvelopeLevel(int attackSamples, int decaySamples, float sustainLevel,
                                  int delaySamples = 0, int holdSamples = 0) noexcept
{
    if (delaySamples > 0 || attackSamples > 0)
        return 0.0f;
    if (holdSamples > 0 || decaySamples > 0)
        return 1.0f;
    return std::isfinite(sustainLevel) ? juce::jlimit(0.0f, 1.0f, sustainLevel) : 1.0f;
}

inline bool isAudioSampleExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".wav" || extension == ".aif" || extension == ".aiff"
        || extension == ".flac" || extension == ".mp3" || extension == ".ogg";
}

inline bool isMidiExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".mid" || extension == ".midi";
}

inline bool isPresetExtension(juce::String extension)
{
    extension = extension.toLowerCase();
    return extension == ".sf2" || extension == ".sfz" || extension == ".fst"
        || extension == ".fxp" || extension == ".fxb" || extension == ".nki"
        || extension == ".nksf";
}

inline bool isCataloguedLibraryExtension(juce::String extension)
{
    return isAudioSampleExtension(extension) || isMidiExtension(extension)
        || isPresetExtension(extension);
}

inline bool matchesLibraryCategory(juce::String extension, int category)
{
    switch (static_cast<SoundLibraryCategory>(category))
    {
        case SoundLibraryCategory::all: return isCataloguedLibraryExtension(extension);
        case SoundLibraryCategory::audioSamples: return isAudioSampleExtension(extension);
        case SoundLibraryCategory::midi: return isMidiExtension(extension);
        case SoundLibraryCategory::presets: return isPresetExtension(extension);
        default: return false;
    }
}

inline bool isAudioSampleFile(const juce::File& file)
{
    return isAudioSampleExtension(file.getFileExtension());
}

inline bool isCataloguedLibraryFile(const juce::File& file)
{
    return isCataloguedLibraryExtension(file.getFileExtension());
}
} // namespace mbp::resources
