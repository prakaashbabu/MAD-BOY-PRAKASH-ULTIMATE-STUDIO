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

        beginTest("Silence does not invent a tonic");
        juce::AudioBuffer<float> silence(1, 48000);
        silence.clear();
        const auto silentResult = Boss3IndianClassicalIntelligence::analyse(silence, 48000.0, -1, ragas, talas);
        expectEquals(silentResult.tonicMidi, -1);
        expectEquals(silentResult.tonicPitchClass, -1);
        expectEquals(silentResult.tonicConfidence, 0.0);
        expect(silentResult.observedSwaraSet.isEmpty());

        beginTest("Tonic hint maps a stable tone to Sa");
        juce::AudioBuffer<float> tone(1, 48000);
        for (int i = 0; i < tone.getNumSamples(); ++i)
            tone.setSample(0, i, 0.25f * (float)std::sin(2.0 * juce::MathConstants<double>::pi * 440.0 * i / 48000.0));
        const auto result = Boss3IndianClassicalIntelligence::analyse(tone, 48000.0, 69, ragas, talas);
        expectEquals(result.tonicMidi, 69);
        expectEquals(result.tonicPitchClass, 9);
        expect(result.swaraSequence.size() > 0);
        expectEquals(result.swaraSequence[0], juce::String("S"));

        beginTest("Uncorrelated noise does not produce a beat estimate");
        juce::AudioBuffer<float> noise(1, 48000 * 8);
        juce::uint32 noiseState = 0x12345678u;
        for (int i = 0; i < noise.getNumSamples(); ++i) {
            noiseState = noiseState * 1664525u + 1013904223u;
            const float sample = (float)((noiseState >> 8) & 0x00ffffffu) / 8388607.5f - 1.0f;
            noise.setSample(0, i, sample * 0.2f);
        }
        const auto noiseResult = Boss3IndianClassicalIntelligence::analyse(noise, 48000.0, -1, ragas, talas);
        expectEquals(noiseResult.estimatedBeatBpm, 0.0);
        expectEquals(noiseResult.rhythmConfidence, 0.0);

        beginTest("Raga names are only matched against caller-supplied profiles");
        IndianRagaProfile profile;
        profile.name = "Reviewed test profile";
        profile.allowedSwaraSemitones.add(0);
        profile.sourceTitle = "Test source";
        profile.sourceCreator = "Test curator";
        profile.sourceLocation = "Local test fixture";
        profile.reviewStatus = "reviewed";
        ragas.add(profile);
        const auto profiled = Boss3IndianClassicalIntelligence::analyse(tone, 48000.0, 69, ragas, talas);
        expectEquals(profiled.ragaCandidate, juce::String("Reviewed test profile"));
        expect(profiled.ragaConfidence >= 0.0 && profiled.ragaConfidence <= 1.0);
        expect(profiled.ragaSource.contains("Test source"));

        beginTest("Unprovenanced raga names are never emitted as candidates");
        IndianRagaProfile unverified;
        unverified.name = "Unverified name";
        unverified.allowedSwaraSemitones.add(0);
        juce::Array<IndianRagaProfile> unverifiedOnly;
        unverifiedOnly.add(unverified);
        const auto guarded = Boss3IndianClassicalIntelligence::analyse(tone, 48000.0, 69, unverifiedOnly, talas);
        expect(guarded.ragaCandidate.isEmpty());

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
        const auto profileJson = juce::String(R"({"ragas":[{"name":"Fixture Raga","allowedSwaraSemitones":[0,2,4],"aroha":[0,2,4],"avaroha":[4,2,0],"sourceTitle":"Published test reference","sourceCreator":"Test editor","sourceLocation":"fixture://raga","reviewStatus":"reviewed"}],"talas":[{"name":"Fixture Tala","matraAccentWeights":[1,0.2,0.6,0.2],"samMatraIndex":0,"vibhagStarts":[0,2],"sourceTitle":"Published tala reference","sourceCreator":"Test editor","sourceLocation":"fixture://tala","reviewStatus":"source-backed"}]})");
        expect(profileFile.replaceWithText(profileJson));
        juce::Array<IndianRagaProfile> loadedRagas;
        juce::Array<IndianTalaProfile> loadedTalas;
        juce::String profileReport;
        expect(Boss3IndianClassicalIntelligence::loadProfiles(profileFile, loadedRagas, loadedTalas, profileReport));
        expectEquals(loadedRagas.size(), 1);
        expectEquals(loadedTalas.size(), 1);
        expectEquals(loadedTalas[0].vibhagStarts.size(), 2);
        expect(loadedRagas[0].sourceLocation == "fixture://raga");
        expect(loadedTalas[0].sourceLocation == "fixture://tala");

        beginTest("Profiles without source provenance are rejected");
        const auto unprovenancedJson = juce::String(R"({"ragas":[{"name":"Guess","allowedSwaraSemitones":[0,2,4]}],"talas":[{"name":"Guess Tala","matraAccentWeights":[1,0.2,0.5]}]})");
        expect(profileFile.replaceWithText(unprovenancedJson));
        juce::Array<IndianRagaProfile> rejectedRagas;
        juce::Array<IndianTalaProfile> rejectedTalas;
        expect(!Boss3IndianClassicalIntelligence::loadProfiles(profileFile, rejectedRagas, rejectedTalas, profileReport));
        expect(rejectedRagas.isEmpty());
        expect(rejectedTalas.isEmpty());

        beginTest("Malformed tala accent and vibhag layouts are rejected");
        const auto malformedTalaJson = juce::String(R"({"talas":[
            {"name":"Bad weights","matraAccentWeights":[1,0.2,1.4],"samMatraIndex":0,"vibhagStarts":[0],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://bad-weights","reviewStatus":"reviewed"},
            {"name":"Bad vibhag order","matraAccentWeights":[1,0.2,0.6,0.2],"samMatraIndex":0,"vibhagStarts":[0,3,2],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://bad-vibhag","reviewStatus":"reviewed"},
            {"name":"Missing first section","matraAccentWeights":[1,0.2,0.6,0.2],"samMatraIndex":0,"vibhagStarts":[1,3],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://missing-sam","reviewStatus":"reviewed"}
        ]})");
        expect(profileFile.replaceWithText(malformedTalaJson));
        juce::Array<IndianRagaProfile> malformedRagas;
        juce::Array<IndianTalaProfile> malformedTalas;
        expect(!Boss3IndianClassicalIntelligence::loadProfiles(profileFile, malformedRagas,
            malformedTalas, profileReport));
        expect(malformedTalas.isEmpty());
        expect(profileReport.contains("rejected 3"));

        beginTest("Raga phrase grammar must use the profile's allowed swaras");
        const auto malformedRagaJson = juce::String(R"({"ragas":[
            {"name":"Out of scale phrase","allowedSwaraSemitones":[0,2,4],"aroha":[0,3,4],"avaroha":[4,2,0],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://out-of-scale","reviewStatus":"reviewed"},
            {"name":"Duplicate scale entries","allowedSwaraSemitones":[0,2,2],"aroha":[0,2],"avaroha":[2,0],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://duplicate","reviewStatus":"reviewed"}
        ]})");
        expect(profileFile.replaceWithText(malformedRagaJson));
        juce::Array<IndianRagaProfile> malformedRagaProfiles;
        juce::Array<IndianTalaProfile> noTalAs;
        expect(!Boss3IndianClassicalIntelligence::loadProfiles(profileFile, malformedRagaProfiles,
            noTalAs, profileReport));
        expect(malformedRagaProfiles.isEmpty());
        expect(profileReport.contains("rejected 2"));

        beginTest("Profile numeric fields reject strings and fractional semitones");
        const auto malformedNumbersJson = juce::String(R"({"ragas":[
            {"name":"Fractional swara","allowedSwaraSemitones":[0,2.5,4],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://fractional","reviewStatus":"reviewed"},
            {"name":"String swara","allowedSwaraSemitones":[0,"2",4],"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://string","reviewStatus":"reviewed"}
        ],"talas":[
            {"name":"String accent","matraAccentWeights":[1,"0.2",0.5],"samMatraIndex":0,"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://string-accent","reviewStatus":"reviewed"},
            {"name":"Fractional sam","matraAccentWeights":[1,0.2,0.5],"samMatraIndex":1.5,"sourceTitle":"Source","sourceCreator":"Editor","sourceLocation":"fixture://fractional-sam","reviewStatus":"reviewed"}
        ]})");
        expect(profileFile.replaceWithText(malformedNumbersJson));
        juce::Array<IndianRagaProfile> malformedNumberRagas;
        juce::Array<IndianTalaProfile> malformedNumberTalas;
        expect(!Boss3IndianClassicalIntelligence::loadProfiles(profileFile, malformedNumberRagas,
            malformedNumberTalas, profileReport));
        expect(malformedNumberRagas.isEmpty());
        expect(malformedNumberTalas.isEmpty());
        
        profileFile.deleteFile();
    }
};
static ProVidyaIndianClassicalTests proVidyaIndianClassicalTests;
