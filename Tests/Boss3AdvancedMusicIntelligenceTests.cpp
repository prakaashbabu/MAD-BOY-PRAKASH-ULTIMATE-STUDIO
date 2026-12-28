#include <JuceHeader.h>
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
