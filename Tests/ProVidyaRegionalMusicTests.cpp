#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3RegionalMusicIntelligence.h"
#include <cmath>
#include <limits>

class ProVidyaRegionalMusicTests final : public juce::UnitTest {
public:
    ProVidyaRegionalMusicTests() : UnitTest("PRO VIDYA Odia Sambalpuri Regional Intelligence", "Office-BOSS3") {}
    void runTest() override {
        using namespace mbp::office;
        beginTest("Unreviewed profile is blocked");
        RegionalMusicProfile unreviewed;
        unreviewed.profileId="test";unreviewed.tradition="Odia";unreviewed.styleName="test";
        juce::String reason;
        expect(!Boss3RegionalMusicIntelligence::validateProfile(unreviewed,reason));

        beginTest("Provenance-complete reviewed profile is eligible");
        RegionalMusicProfile reviewed;
        reviewed.profileId="fixture-1";reviewed.tradition="Odia";reviewed.styleName="reviewed fixture";
        reviewed.reviewStatus="reviewed";reviewed.sourceTitle="Test reference";reviewed.sourceCreator="Test author";
        reviewed.sourceLocation="Test archive";reviewed.sourceUrl="https://example.org/archive/item-1";
        reviewed.tempoMinBpm=90.0;reviewed.tempoMaxBpm=120.0;
        expect(Boss3RegionalMusicIntelligence::validateProfile(reviewed,reason));
        beginTest("Source URL must be a plausible HTTP(S) authority");
        auto invalidSource=reviewed;
        invalidSource.sourceUrl.clear();
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidSource,reason));
        invalidSource.sourceUrl="file:///private/archive";
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidSource,reason));
        invalidSource.sourceUrl="https://";
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidSource,reason));
        invalidSource.sourceUrl="https://?query=missing-host";
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidSource,reason));
        invalidSource.sourceUrl="https://example.org/item";
        expect(Boss3RegionalMusicIntelligence::validateProfile(invalidSource,reason));

        beginTest("Non-finite descriptor tolerances are rejected");
        auto invalidTolerance=reviewed;
        invalidTolerance.spectralCentroidToleranceHz=std::numeric_limits<double>::infinity();
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidTolerance,reason));
        invalidTolerance=reviewed;
        invalidTolerance.onsetRateTolerance=std::numeric_limits<double>::quiet_NaN();
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidTolerance,reason));

        beginTest("Partial, reversed and non-finite tempo ranges are rejected");
        auto invalidTempo=reviewed;
        invalidTempo.tempoMaxBpm=0.0;
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidTempo,reason));
        invalidTempo=reviewed;
        invalidTempo.tempoMinBpm=130.0;invalidTempo.tempoMaxBpm=100.0;
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidTempo,reason));
        invalidTempo=reviewed;
        invalidTempo.tempoMinBpm=std::numeric_limits<double>::quiet_NaN();
        expect(!Boss3RegionalMusicIntelligence::validateProfile(invalidTempo,reason));

        beginTest("Script review counts Odia and Devanagari ranges without naming language");
        const auto textReview=Boss3RegionalMusicIntelligence::reviewText(juce::String::fromUTF8("ଓଡ଼ିଆ हिन्दी English"));
        expect(textReview.odiaScriptCount>0);
        expect(textReview.devanagariScriptCount>0);
        expect(textReview.latinLetterCount>0);
        expect(textReview.summary().contains("not proof of language"));

        beginTest("Rhythm sample annotations require provenance, rights and reviewed event sequence");
        RegionalSampleAnnotation annotation;
        annotation.sampleId="fixture-sample";annotation.tradition="Sambalpuri";annotation.formName="test form";
        annotation.talaName="test tala";annotation.audioRelativePath="samples/fixture.wav";
        annotation.audioSha256=juce::String::repeatedString("a",64);annotation.durationSeconds=12.0;
        annotation.sourceTitle="Test field recording";annotation.sourceCreator="Test performer";
        annotation.sourceLocation="Test archive";annotation.sourceUrl="https://example.org/recording/1";
        annotation.rightsStatus="granted";annotation.reviewer="Test reviewer";annotation.reviewStatus="reviewed";
        RegionalRhythmEvent first;first.timeSeconds=0.2;first.beatIndex=1;first.vibhagIndex=1;first.bol="Dha";first.isSam=true;
        RegionalRhythmEvent second;second.timeSeconds=0.8;second.beatIndex=2;second.vibhagIndex=1;second.bol="Ge";
        annotation.events.add(first);annotation.events.add(second);
        expect(Boss3RegionalMusicIntelligence::validateSampleAnnotation(annotation,reason));
        auto unsafeAnnotation=annotation;unsafeAnnotation.audioRelativePath="../outside.wav";
        expect(!Boss3RegionalMusicIntelligence::validateSampleAnnotation(unsafeAnnotation,reason));
        unsafeAnnotation=annotation;unsafeAnnotation.audioRelativePath="..\\\\outside.wav";
        expect(!Boss3RegionalMusicIntelligence::validateSampleAnnotation(unsafeAnnotation,reason));
        unsafeAnnotation=annotation;unsafeAnnotation.rightsStatus.clear();
        expect(!Boss3RegionalMusicIntelligence::validateSampleAnnotation(unsafeAnnotation,reason));
        unsafeAnnotation=annotation;unsafeAnnotation.events.getReference(1).timeSeconds=0.1;
        expect(!Boss3RegionalMusicIntelligence::validateSampleAnnotation(unsafeAnnotation,reason));
        unsafeAnnotation=annotation;unsafeAnnotation.reviewStatus="pending";
        expect(!Boss3RegionalMusicIntelligence::validateSampleAnnotation(unsafeAnnotation,reason));

        beginTest("Audio descriptor analysis never assigns style without a reviewed profile");
        juce::AudioBuffer<float> tone(1,48000);
        for(int i=0;i<tone.getNumSamples();++i)
            tone.setSample(0,i,0.2f*(float)std::sin(2.0*juce::MathConstants<double>::pi*220.0*i/48000.0));
        juce::Array<RegionalMusicProfile> none;
        const auto result=Boss3RegionalMusicIntelligence::analyseAudio(tone,48000.0,none);
        expect(result.matches.isEmpty());
        expect(result.audio.spectralCentroidHz>0.0);
    }
};
static ProVidyaRegionalMusicTests proVidyaRegionalMusicTests;
