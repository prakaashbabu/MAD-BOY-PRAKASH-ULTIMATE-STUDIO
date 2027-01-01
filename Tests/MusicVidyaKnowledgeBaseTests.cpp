#include <JuceHeader.h>
#include "../Source/Office/Future/MusicVidyaKnowledgeBase.h"

class MusicVidyaKnowledgeBaseTests final : public juce::UnitTest
{
public:
    MusicVidyaKnowledgeBaseTests() : UnitTest("Music Vidya Offline Curriculum", "Office-R&D") {}

    void runTest() override
    {
        mbp::office::MusicVidyaKnowledgeBase knowledge;
        beginTest("All embedded language datasets pass manifest and provenance checks");
        expect(knowledge.isReady());
        expectEquals(knowledge.datasetCount(), 3);
        expect(knowledge.hasLanguage("Hindi"));
        expect(knowledge.hasLanguage("Odia"));
        expect(knowledge.hasLanguage("Sambalpuri"));

        beginTest("Regional context carries its declared source references");
        const auto odia = knowledge.contextFor("Odissi and Odia music");
        expect(odia.contains("Odisha Tourism"));
        expect(odia.contains("https://"));
        const auto sambalpuri = knowledge.contextFor("Sambalpuri Dulduli music");
        expect(sambalpuri.contains("Sambalpur District"));
        expect(sambalpuri.contains("Dulduli"));
        expect(!knowledge.contextFor("unknown language").isEmpty());
    }
};

static MusicVidyaKnowledgeBaseTests musicVidyaKnowledgeBaseTests;
