#include <JuceHeader.h>
#include "../Source/Office/Future/MusicVidyaKnowledgeBase.h"

class MusicVidyaKnowledgeBaseTests final : public juce::UnitTest
{
public:
    MusicVidyaKnowledgeBaseTests() : UnitTest("Music Vidya Curriculum Context Integration", "Office-R&D") {}

    void runTest() override
    {
        using namespace mbp::office;
        MusicVidyaKnowledgeBase knowledge;

        beginTest("All embedded curriculum datasets load offline");
        expect(knowledge.isReady());
        expectEquals(knowledge.datasetCount(), 3);
        expect(knowledge.hasLanguage("Odia"));
        expect(knowledge.hasLanguage("Sambalpuri"));
        expect(knowledge.hasLanguage("Hindi"));

        beginTest("Sambalpuri requests remain distinct from the broader Odia dataset");
        const auto sambalpuri = knowledge.contextFor("Sambalpuri Dalkhai rhythm");
        expect(sambalpuri.contains("Sambalpuri curriculum"));
        expect(!sambalpuri.contains("Odia curriculum"));
        expect(sambalpuri.contains("Known research gaps"));
        expect(sambalpuri.contains("Source references"));
        expect(sambalpuri.contains("Quality rules"));
        expect(sambalpuri.contains("not validated audio-recognition profiles"));

        beginTest("Odia and Odissi requests include the Odia curriculum");
        const auto odia = knowledge.contextFor("Odissi music and Odia songcraft");
        expect(odia.contains("Odia curriculum"));
        expect(!odia.contains("Sambalpuri curriculum"));
        expect(odia.contains("odissimusic.co.in"));

        beginTest("Regional context carries source provenance and caution");
        const auto western = knowledge.contextFor("Western Odisha folk music");
        expect(western.contains("Sambalpuri curriculum"));
        expect(western.contains("Sambalpur District"));
        expect(western.contains("Do not infer raga"));
    }
};

static MusicVidyaKnowledgeBaseTests musicVidyaKnowledgeBaseTests;
