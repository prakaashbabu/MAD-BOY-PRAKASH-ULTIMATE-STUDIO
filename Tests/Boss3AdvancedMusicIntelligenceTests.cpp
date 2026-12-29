#include <JuceHeader.h>
#include <cmath>
#include "../Source/Office/Future/Boss3AdvancedMusicIntelligence.h"

class Boss3AdvancedMusicIntelligenceTests final : public juce::UnitTest
{
public:
    Boss3AdvancedMusicIntelligenceTests()
        : UnitTest("BOSS-3 Advanced Music Intelligence", "Office-BOSS3")
    {
    }

    void runTest() override
    {
        using mbp::office::Boss3AdvancedMusicIntelligence;
        beginTest("A regular synthetic pulse produces a tempo candidate near 120 BPM");
        {
            constexpr double pulseSampleRate = 48000.0;
            constexpr int pulseSamples = 48000 * 12;
            juce::AudioBuffer<float> pulse(1, pulseSamples);
            pulse.clear();
            for (int beat = 0; beat < 24; ++beat)
            {
                const int start = beat * 24000;
                for (int i = 0; i < 1800 && start + i < pulseSamples; ++i)
                {
                    const float envelope = std::exp(-static_cast<float>(i) / 350.0f);
                    pulse.setSample(0, start + i, 0.8f * envelope
                        * std::sin(static_cast<float>(juce::MathConstants<double>::twoPi * 1200.0 * i / pulseSampleRate)));
                }
            }
            const auto analysis = Boss3AdvancedMusicIntelligence::analyse(pulse, pulseSampleRate, 2.0);
            const auto& rhythm = analysis.rhythm;
            expect(rhythm.tempoBpm > 0.0, "A periodic pulse should produce a tempo candidate.");
            expectWithinAbsoluteError(rhythm.tempoBpm, 120.0, 8.0);
            expect(rhythm.pulseConfidence > 0.15);
            expect(rhythm.onsetCount >= 8);
            expect(analysis.summary().contains("tempo candidate"));
        }

        beginTest("Stereo polarity inversion does not cancel the analysis signal");
        constexpr double sampleRate = 48000.0;
        constexpr int sampleCount = 48000;
        juce::AudioBuffer<float> audio(2, sampleCount);
        for (int sample = 0; sample < sampleCount; ++sample)
        {
            const float value = 0.5f * std::sin(
                juce::MathConstants<double>::twoPi * 440.0 * sample / sampleRate);
            audio.setSample(0, sample, value);
            audio.setSample(1, sample, -value);
        }

        const auto analysis = Boss3AdvancedMusicIntelligence::analyse(audio, sampleRate, 1.0);
        expectEquals(analysis.arrangement.size(), 1);
        if (analysis.arrangement.size() == 1)
            expect(analysis.arrangement.getReference(0).rms > 0.30,
                   "The selected analysis channel should retain the audible RMS.");
    }
};

static Boss3AdvancedMusicIntelligenceTests boss3AdvancedMusicIntelligenceTests;
