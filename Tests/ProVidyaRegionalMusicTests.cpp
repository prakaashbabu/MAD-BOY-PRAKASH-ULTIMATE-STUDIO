#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3RegionalMusicIntelligence.h"
#include <cmath>

class ProVidyaRegionalMusicTests final : public juce::UnitTest {
public:
    ProVidyaRegionalMusicTests() : UnitTest("PRO VIDYA Odia Sambalpuri Regional Intelligence", "Office-BOSS3") {}
    void runTest() override {
        using namespace mbp::office;
        beginTest("Source-backed profile is eligible without expert review");
        RegionalMusicProfile unreviewed;
        unreviewed.profileId="test";unreviewed.tradition="Odia";unreviewed.styleName="test";
        juce::String reason;
        unreviewed.sourceTitle="Public archive record";unreviewed.sourceCreator="Archive publisher";unreviewed.sourceLocation="Public catalogue";unreviewed.reviewStatus="source-backed";
        expect(Boss3RegionalMusicIntelligence::validateProfile(unreviewed,reason));
        unreviewed.reviewStatus="unverified";
        expect(!Boss3RegionalMusicIntelligence::validateProfile(unreviewed,reason));

        beginTest("Provenance-complete reviewed profile is eligible");
        RegionalMusicProfile reviewed;
        reviewed.profileId="fixture-1";reviewed.tradition="Odia";reviewed.styleName="reviewed fixture";
        reviewed.reviewStatus="source-backed";reviewed.sourceTitle="Test reference";reviewed.sourceCreator="Test author";
        reviewed.sourceLocation="Test archive";
        expect(Boss3RegionalMusicIntelligence::validateProfile(reviewed,reason));

        beginTest("Script review counts Odia and Devanagari ranges without naming language");
        const auto textReview=Boss3RegionalMusicIntelligence::reviewText(juce::String::fromUTF8("ଓଡ଼ିଆ हिन्दी English"));
        expect(textReview.odiaScriptCount>0);
        expect(textReview.devanagariScriptCount>0);
        expect(textReview.latinLetterCount>0);
        expect(textReview.summary().contains("not proof of language"));

        beginTest("Audio descriptor analysis never assigns style without a reviewed profile");
        juce::AudioBuffer<float> tone(1,48000);
        for(int i=0;i<tone.getNumSamples();++i)
            tone.setSample(0,i,0.2f*(float)std::sin(2.0*juce::MathConstants<double>::pi*220.0*i/48000.0));
        juce::Array<RegionalMusicProfile> none;
        const auto result=Boss3RegionalMusicIntelligence::analyseAudio(tone,48000.0,none);
        expect(result.matches.isEmpty());
        expect(result.audio.spectralCentroidHz>0.0);
        expect(result.summary().contains("candidate profile matches: 0"));
    }
};
static ProVidyaRegionalMusicTests proVidyaRegionalMusicTests;
