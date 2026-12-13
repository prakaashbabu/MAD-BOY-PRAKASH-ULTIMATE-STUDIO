#include <JuceHeader.h>
#include <iostream>
#include "../Source/Office/Future/Boss3MusicKnowledgeMemory.h"

class Boss3MusicKnowledgeMemoryTests final : public juce::UnitTest
{
public:
    Boss3MusicKnowledgeMemoryTests() : UnitTest("BOSS-3 Persistent Music Knowledge Memory", "Office-BOSS3") {}

    void runTest() override
    {
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] runTest entered" << std::endl;
        using namespace mbp::office;
        // Keep path construction in separate statements: chained operations on
        // temporary JUCE String/Uuid objects obscured the Windows runner crash.
        const juce::File tempDirectory =
            juce::File::getSpecialLocation(juce::File::tempDirectory);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] temp directory resolved" << std::endl;
        const juce::int64 uniqueTicks = juce::Time::getHighResolutionTicks();
        const juce::String uniqueSuffix(uniqueTicks);
        const juce::File root =
            tempDirectory.getChildFile("MBP_KnowledgeMemory_" + uniqueSuffix);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] isolated root path constructed" << std::endl;
        const auto createRootResult = root.createDirectory();
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] createDirectory returned" << std::endl;
        const bool rootCreated = createRootResult.wasOk();
        if (!rootCreated)
            expect(false, "Could not create isolated knowledge-memory test root: "
                          + createRootResult.getErrorMessage());
        else
            expect(true, "Isolated knowledge-memory test root created");
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] temp root creation validated" << std::endl;
        Boss3MusicKnowledgeMemory memory(root);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] memory constructed" << std::endl;
        juce::String report;
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] calling isReady" << std::endl;
        expect(memory.isReady(report), report);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] isReady returned" << std::endl;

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
        const auto evidenceFile = root.getChildFile("evidence-report.json");
        auto* evidenceRoot = new juce::DynamicObject();
        evidenceRoot->setProperty("schemaVersion", 1);
        evidenceRoot->setProperty("automaticApproval", false);
        auto* claim = new juce::DynamicObject();
        claim->setProperty("claimId", "claim-raga-1");
        claim->setProperty("tier", "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW");
        claim->setProperty("confidence", 0.91);
        claim->setProperty("independentSourceCount", 2);
        claim->setProperty("conflictDetected", false);
        juce::Array<juce::var> evidenceIds, independentIds;
        evidenceIds.add("source-a"); evidenceIds.add("source-b");
        independentIds.add("source-a"); independentIds.add("source-b");
        claim->setProperty("evidenceIds", evidenceIds);
        claim->setProperty("independentEvidenceIds", independentIds);
        juce::Array<juce::var> claims; claims.add(juce::var(claim));
        evidenceRoot->setProperty("claims", claims);
        expect(evidenceFile.replaceWithText(juce::JSON::toString(juce::var(evidenceRoot), true)));
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] calling addFactFromEvidence" << std::endl;
        expect(memory.addFactFromEvidence(fact, evidenceFile, "claim-raga-1", report), report);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] addFactFromEvidence returned" << std::endl;
                Boss3KnowledgeFact noEvidence = fact;
        noEvidence.factId = "missing-evidence-link";
        noEvidence.evidenceScore = 0.9;
        expect(!memory.addFact(noEvidence, report));
        expect(report.contains("linked evidence report"));
        auto unapproved = memory.search("Odia", 10);
        expectEquals(unapproved.size(), 1);
        if (unapproved.size() == 1) { expect(!unapproved[0].boss2Approved); expect(unapproved[0].approvedBy.isEmpty()); }
        expect(!memory.addFact(fact, report));
        expect(report.contains("Duplicate"));
        auto found = memory.search("Odia", 10);
        expectEquals(found.size(), 1);
        expect(!found[0].boss2Approved);
        expect(memory.approveFact(fact.factId, "BOSS-2", "Reviewed against source notes.", "task-17", evidenceFile, report), report);
        found = memory.search("Odia", 10);
        expectEquals(found.size(), 1);
        if (found.size() == 1)
        {
            expect(found[0].boss2Approved);
            expectEquals(found[0].approvalTaskId, juce::String("task-17"));
        }
        expect(!memory.approveFact(fact.factId, "BOSS-2", "Duplicate review.", "task-18", evidenceFile, report));
        Boss3KnowledgeFact unlinked = fact; unlinked.factId = "unlinked-fact";
        unlinked.evidenceReportHash.clear(); unlinked.evidenceClaimId.clear(); unlinked.evidenceIds.clear(); unlinked.independentEvidenceIds.clear();
        expect(!memory.addFact(unlinked, report));
        expect(!memory.approveFact("unlinked-fact", "BOSS-2", "No provenance.", "task-19", evidenceFile, report));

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
        forgedFact->setProperty("evidenceReportHash", juce::String::repeatedString("c", 64));
        forgedFact->setProperty("evidenceClaimId", "fake-claim");
        forgedFact->setProperty("evidenceTier", "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW");
        juce::Array<juce::var> forgedEvidence; forgedEvidence.add("fake-a"); forgedEvidence.add("fake-b");
        forgedFact->setProperty("evidenceIds", forgedEvidence); forgedFact->setProperty("independentEvidenceIds", forgedEvidence);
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
        expect(!forgedMemory.approveFact("forged-fact", "BOSS-2", "Forged snapshot test.", "task-forged", forgedFile, report));

        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] cleaning up root" << std::endl;
        expect(root.deleteRecursively());
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] suite finished" << std::endl;
    }
};

static Boss3MusicKnowledgeMemoryTests boss3MusicKnowledgeMemoryTests;
