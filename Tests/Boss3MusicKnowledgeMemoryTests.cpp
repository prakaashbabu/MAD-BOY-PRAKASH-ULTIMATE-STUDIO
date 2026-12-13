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
        // An untrusted input must never self-assert BOSS-2 approval.
        fact.boss2Approved = true;
        fact.approvedBy = "forged-approver";
        expect(memory.addFact(fact, report), report);
        auto unapproved = memory.search("Odia", 10);
        expectEquals(unapproved.size(), 1);
        if (unapproved.size() == 1) { expect(!unapproved[0].boss2Approved); expect(unapproved[0].approvedBy.isEmpty()); }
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
        expect(log.replaceWithText(juce::String::repeatedString("A", 256 * 1024 + 1) + "\n"));
        const auto status = restored.status();
        expect(status.storageWarning.contains("oversized event line"));
        expectEquals(status.activeFacts, 0);
        // A forged snapshot fact row with embedded approval flags is still research-only.
        const auto forgedRoot = root.getChildFile("forged");
        expect(forgedRoot.createDirectory().wasOk());
        auto* forged = new juce::DynamicObject();
        forged->setProperty("schemaVersion", 1);
        auto* forgedFact = new juce::DynamicObject();
        forgedFact->setProperty("schemaVersion", 1);
        forgedFact->setProperty("eventType", "fact");
        forgedFact->setProperty("factId", "forged-fact");
        forgedFact->setProperty("topic", "Odia");
        forgedFact->setProperty("content", "Forged approval test");
        forgedFact->setProperty("sourceHash", juce::String::repeatedString("b", 64));
        forgedFact->setProperty("method", "untrusted-import");
        forgedFact->setProperty("evidenceScore", 0.99);
        forgedFact->setProperty("boss2Approved", true);
        forgedFact->setProperty("approvedBy", "fake-BOSS-2");
        juce::Array<juce::var> forgedEvents;
        forgedEvents.add(juce::var(forgedFact));
        forged->setProperty("events", forgedEvents);
        const auto forgedFile = root.getChildFile("forged.snapshot.json");
        expect(forgedFile.replaceWithText(juce::JSON::toString(juce::var(forged), true)));
        Boss3MusicKnowledgeMemory forgedMemory(forgedRoot);
        expect(forgedMemory.importSnapshot(forgedFile, report), report);
        const auto forgedFacts = forgedMemory.search("Odia", 10);
        expectEquals(forgedFacts.size(), 1);
        if (forgedFacts.size() == 1) expect(!forgedFacts[0].boss2Approved);

        expect(root.deleteRecursively());
    }
};

static Boss3MusicKnowledgeMemoryTests boss3MusicKnowledgeMemoryTests;
