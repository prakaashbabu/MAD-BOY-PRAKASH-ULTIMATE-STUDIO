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

        beginTest("Audio-to-MIDI export writes a tempo event and note events");
        {
            constexpr double rate = 48000.0;
            juce::AudioBuffer<float> pulse(1, 48000 * 8);
            pulse.clear();
            for (int beat = 0; beat < 16; ++beat)
            {
                const int start = beat * 24000;
                for (int i = 0; i < 1800; ++i)
                {
                    const float decay = std::exp(-static_cast<float>(i) / 350.0f);
                    pulse.setSample(0, start + i, 0.8f * decay
                        * std::sin(static_cast<float>(juce::MathConstants<double>::twoPi * 1200.0 * i / rate)));
                }
            }
            const auto destination = juce::File::getSpecialLocation(juce::File::tempDirectory)
                .getChildFile("mbp-pro-vidya-tempo-" + juce::Uuid().toString() + ".mid");
            juce::String report;
            expect(Boss3AdvancedMusicIntelligence::exportAudioToMidi(pulse, rate, destination, report));
            expect(destination.existsAsFile() && destination.getSize() > 0);
            if (destination.existsAsFile())
            {
                juce::FileInputStream input(destination);
                juce::MidiFile exported;
                expect(input.openedOk() && exported.readFrom(&input));
                const auto* sequence = exported.getTrack(0);
                bool hasTempo = false, hasNote = false;
                if (sequence != nullptr)
                    for (int i = 0; i < sequence->getNumEvents(); ++i)
                    {
                        const auto& message = sequence->getEventPointer(i)->message;
                        hasTempo = hasTempo || message.isTempoMetaEvent();
                        hasNote = hasNote || message.isNoteOn();
                    }
                expect(hasTempo, "Export must include explicit tempo metadata.");
                expect(hasNote, "Export must include note events.");
                expect(report.contains("BPM"));
                destination.deleteFile();
            }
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
