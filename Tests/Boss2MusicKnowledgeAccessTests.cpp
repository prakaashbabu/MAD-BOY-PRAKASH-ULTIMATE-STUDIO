#include <JuceHeader.h>
#include "../Source/Office/Future/MusicKnowledge/Boss2MusicKnowledgeAccess.h"

class Boss2MusicKnowledgeAccessTests final : public juce::UnitTest {
public:
    Boss2MusicKnowledgeAccessTests() : UnitTest("BOSS-2 Music Knowledge Access", "Office") {}

    void runTest() override {
        using namespace mbp::office::music;
        const auto& access = Boss2MusicKnowledgeAccess::shared();

        beginTest("BOSS-1 and BOSS-3 receive read-only access");
        expect(access.canRead(MusicKnowledgeConsumer::Boss1Composer));
        expect(access.canRead(MusicKnowledgeConsumer::Boss3Research));
        expect(!access.canWrite(MusicKnowledgeConsumer::Boss1Composer));
        expect(!access.canWrite(MusicKnowledgeConsumer::Boss3Research));

        beginTest("Shared access exposes the same BOSS-2 curriculum and rules");
        expect(access.curriculum().lessons().size() > 0);
        expect(access.curriculum().instruments().size() > 0);
        expect(access.ruleEngine().rules().size() > 0);
        expect(access.swaraPositions().size() == 12);
        expect(access.commonTalas().size() >= 4);
        expect(access.sambalpuriInstruments().size() > 0);
        expect(access.sambalpuriForms().size() > 0);
        expect(access.odissiInstruments().size() > 0);

        beginTest("Versioned snapshot preserves ownership and governance");
        const auto snapshot = access.exportSnapshot();
        expect(snapshot.isObject());
        expectEquals(snapshot.getProperty("schema", {}).toString(), juce::String("mbp.boss2.music-knowledge"));
        expectEquals(static_cast<int>(snapshot.getProperty("schemaVersion", 0)), Boss2MusicKnowledgeAccess::schemaVersion);
        expectEquals(snapshot.getProperty("owner", {}).toString(), juce::String("BOSS-2"));
        expectEquals(snapshot.getProperty("access", {}).toString(), juce::String("read-only"));
        expect(snapshot.getProperty("curriculum", {}).isObject());
        expect(snapshot.getProperty("musicRules", {}).isObject());
        expect(snapshot.getProperty("commonHindustaniTalas", {}).isArray());
        expect(snapshot.getProperty("sambalpuriForms", {}).isArray());
        expect(snapshot.getProperty("governance", {}).isObject());

        beginTest("Knowledge gateway exposes validators without writable catalog handles");
        RagaDefinition invalidDefinition;
        std::vector<RagaGrammarFinding> findings;
        expect(!access.ragaValidator().validateDefinition(invalidDefinition, findings));
        expect(access.schemaName() == "mbp.boss2.music-knowledge");
    }
};

static Boss2MusicKnowledgeAccessTests boss2MusicKnowledgeAccessTests;
