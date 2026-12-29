#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3IndianClassicalIntelligence.h"
#include <cmath>

class ProVidyaIndianClassicalTests final : public juce::UnitTest {
public:
    ProVidyaIndianClassicalTests() : UnitTest("PRO VIDYA Indian Classical Intelligence", "Office-BOSS3") {}
    void runTest() override {
        using namespace mbp::office;
        beginTest("Invalid audio is rejected without inventing tonic");
        juce::AudioBuffer<float> empty(1, 128);
        juce::Array<IndianRagaProfile> ragas;
        juce::Array<IndianTalaProfile> talas;
        const auto invalid = Boss3IndianClassicalIntelligence::analyse(empty, 48000.0, -1, ragas, talas);
        expectEquals(invalid.tonicMidi, -1);

        beginTest("Tonic hint maps a stable tone to Sa");
        juce::AudioBuffer<float> tone(1, 48000);
        for (int i = 0; i < tone.getNumSamples(); ++i)
            tone.setSample(0, i, 0.25f * (float)std::sin(2.0 * juce::MathConstants<double>::pi * 440.0 * i / 48000.0));
        const auto result = Boss3IndianClassicalIntelligence::analyse(tone, 48000.0, 69, ragas, talas);
        expectEquals(result.tonicMidi, 69);
        expectEquals(result.tonicPitchClass, 9);
        expect(result.swaraSequence.size() > 0);
        expectEquals(result.swaraSequence[0], juce::String("S"));

        beginTest("Raga names are only matched against caller-supplied profiles");
        IndianRagaProfile profile;
        profile.name = "Reviewed test profile";
        profile.allowedSwaraSemitones.add(0);
        ragas.add(profile);
        const auto profiled = Boss3IndianClassicalIntelligence::analyse(tone, 48000.0, 69, ragas, talas);
        expectEquals(profiled.ragaCandidate, juce::String("Reviewed test profile"));
        expect(profiled.ragaConfidence >= 0.0 && profiled.ragaConfidence <= 1.0);

        beginTest("Accent analysis estimates cycle and layakari candidates");
        juce::AudioBuffer<float> pulse(1, 48000 * 12);
        pulse.clear();
        for (int beat = 0; beat < 24; ++beat) {
            const int start = beat * 24000;
            for (int i = 0; i < 400; ++i)
                pulse.setSample(0, start + i, (beat % 4 == 0 ? 0.9f : 0.45f) * (float)std::exp(-i / 70.0));
        }
        const auto rhythm = Boss3IndianClassicalIntelligence::analyse(pulse, 48000.0, 69, ragas, talas);
        expect(rhythm.estimatedBeatBpm > 0.0);
        expect(rhythm.layakariRatio >= 0 && rhythm.layakariRatio <= 4);

        beginTest("Profile JSON loads raga grammar and tala structure");
        const auto profileFile = juce::File::createTempFile(".json");
        const auto profileJson = juce::String(R"({"ragas":[{"name":"Fixture Raga","allowedSwaraSemitones":[0,2,4],"aroha":[0,2,4],"avaroha":[4,2,0]}],"talas":[{"name":"Fixture Tala","matraAccentWeights":[1,0.2,0.6,0.2],"samMatraIndex":0,"vibhagStarts":[0,2]}]})");
        expect(profileFile.replaceWithText(profileJson));
        juce::Array<IndianRagaProfile> loadedRagas;
        juce::Array<IndianTalaProfile> loadedTalas;
        juce::String profileReport;
        expect(Boss3IndianClassicalIntelligence::loadProfiles(profileFile, loadedRagas, loadedTalas, profileReport));
        expectEquals(loadedRagas.size(), 1);
        expectEquals(loadedTalas.size(), 1);
        expectEquals(loadedTalas[0].vibhagStarts.size(), 2);
        profileFile.deleteFile();
    }
};
static ProVidyaIndianClassicalTests proVidyaIndianClassicalTests;
