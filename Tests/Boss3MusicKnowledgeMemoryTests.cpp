#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3MusicKnowledgeMemory.h"

class Boss3MusicKnowledgeMemoryTests final : public juce::UnitTest
{
public:
    Boss3MusicKnowledgeMemoryTests() : UnitTest("BOSS-3 Persistent Music Knowledge Memory", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP_KnowledgeMemory_" + juce::Uuid().toString().removeCharacters("{}-"));
        expect(root.createDirectory().wasOk());
        Boss3MusicKnowledgeMemory memory(root);
        juce::String report;
        expect(memory.isReady(report), report);

        beginTest("Facts persist, duplicate source facts are rejected, and approvals remain explicit");
        Boss3KnowledgeFact fact;
        fact.factId = "raga-fact-1";
        fact.topic = "Odia classical";
        fact.content = "A reviewed example fact about raga and tala.";
        fact.sourceHash = juce::String::repeatedString("a", 64);
        fact.sourceRef = "lecture-001";
        fact.method = "human-reviewed-glossary";
        fact.evidenceScore = 0.91;
        expect(memory.addFact(fact, report), report);
        expect(!memory.addFact(fact, report));
        expect(report.contains("Duplicate"));
        auto found = memory.search("Odia", 10);
        expectEquals(found.size(), 1);
        expect(!found[0].boss2Approved);
        expect(memory.approveFact(fact.factId, "BOSS-2", "Reviewed against source notes.", "task-17", report), report);
        found = memory.search("Odia", 10);
        expectEquals(found.size(), 1);
        if (found.size() == 1)
        {
            expect(found[0].boss2Approved);
            expectEquals(found[0].approvalTaskId, juce::String("task-17"));
        }
        expect(!memory.approveFact(fact.factId, "BOSS-2", "Duplicate review.", "task-18", report));

        beginTest("Snapshot export and import preserve append-only facts and approval metadata");
        const auto snapshot = root.getChildFile("knowledge.snapshot.json");
        expect(memory.exportSnapshot(snapshot, report), report);
        const auto restoredRoot = root.getChildFile("restored");
        expect(restoredRoot.createDirectory().wasOk());
        Boss3MusicKnowledgeMemory restored(restoredRoot);
        expect(restored.importSnapshot(snapshot, report), report);
        const auto restoredFacts = restored.search("Odia", 10);
        expectEquals(restoredFacts.size(), 1);
        if (restoredFacts.size() == 1)
        {
            expect(restoredFacts[0].boss2Approved);
            expectEquals(restoredFacts[0].approvedBy, juce::String("BOSS-2"));
            expectEquals(restoredFacts[0].approvalTaskId, juce::String("task-17"));
        }

        beginTest("Oversized event rows are skipped and surfaced as a storage warning");
        const auto log = restoredRoot.getChildFile("music-knowledge.jsonl");
        juce::MemoryBlock oversizedLine(256 * 1024 + 1, 0x41);
        {
            juce::FileOutputStream stream(log);
            expect(stream.openedOk());
            expect(stream.write(oversizedLine.getData(), oversizedLine.getSize()));
            expect(stream.writeText("\n", false, false, "\n"));
        }
        const auto status = restored.status();
        expect(status.storageWarning.contains("oversized event line"));
        expectEquals(status.activeFacts, 0);
        expect(root.deleteRecursively());
    }
};

static Boss3MusicKnowledgeMemoryTests boss3MusicKnowledgeMemoryTests;
