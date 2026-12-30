#include <JuceHeader.h>
#include <iostream>
#include <filesystem>
#include <system_error>
#include <chrono>
#include <cstdio>
#include "../Source/Office/Future/Boss3MusicKnowledgeMemory.h"

class Boss3MusicKnowledgeMemoryTests final : public juce::UnitTest
{
public:
    Boss3MusicKnowledgeMemoryTests() : UnitTest("BOSS-3 Persistent Music Knowledge Memory", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;

        // Avoid successful JUCE UnitTest::expect calls on hosted Windows runners:
        // they have caused a native crash in this test process. Accumulate failures
        // and report once, only if a real assertion fails.
        int failures = 0;
        const auto check = [&failures](bool passed, const juce::String& message = {})
        {
            if (passed)
                return;
            ++failures;
            std::fprintf(stderr, "[KNOWLEDGE MEMORY FAILURE] %s\n", message.toRawUTF8());
            std::fflush(stderr);
        };
        const auto finish = [this, &failures]()
        {
            if (failures > 0)
                expect(false, juce::String(failures) + " persistent knowledge-memory checks failed.");
        };

        std::error_code tempPathError;
        const auto tempPath = std::filesystem::temp_directory_path(tempPathError);
        if (tempPathError || tempPath.empty())
        {
            check(false, "Could not resolve the operating-system temporary directory.");
            finish();
            return;
        }

        std::filesystem::path rootPath;
        std::error_code createError;
        for (int attempt = 0; attempt < 8; ++attempt)
        {
            const auto uniqueName = "MBP_KnowledgeMemory_"
                + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())
                + "-" + std::to_string(attempt);
            const auto candidate = tempPath / uniqueName;
            createError.clear();
            if (std::filesystem::create_directory(candidate, createError))
            {
                rootPath = candidate;
                break;
            }
            if (createError && createError != std::errc::file_exists)
                break;
        }
        if (rootPath.empty())
        {
            check(false, "Could not create an isolated knowledge-memory test directory.");
            finish();
            return;
        }

        const auto rootPathUtf8 = rootPath.u8string();
        const juce::File root(juce::String::fromUTF8(
            rootPathUtf8.data(), static_cast<int>(rootPathUtf8.size())));
        Boss3MusicKnowledgeMemory memory(root);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] memory constructed" << std::endl;
        juce::String report;
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] calling isReady" << std::endl;
        check(memory.isReady(report), report);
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
        check(evidenceFile.replaceWithText(juce::JSON::toString(juce::var(evidenceRoot), true)));
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] calling addFactFromEvidence" << std::endl;
        const bool factStored = memory.addFactFromEvidence(fact, evidenceFile, "claim-raga-1", report);
        std::cout << "[KNOWLEDGE MEMORY CHECKPOINT] addFactFromEvidence returned: "
                  << (factStored ? "success" : "failure") << "; report: " << report.toRawUTF8() << std::endl;
        check(factStored, report);
                Boss3KnowledgeFact noEvidence = fact;
        noEvidence.factId = "missing-evidence-link";
        noEvidence.evidenceScore = 0.9;
        check(!memory.addFact(noEvidence, report));
        check(report.contains("linked acceptance-eligible evidence report"), "Missing-evidence rejection should explain the linked acceptance-eligible evidence requirement.");
        auto unapproved = memory.search("Odia", 10);
        check(unapproved.size() == 1, "Expected one unapproved fact.");
        if (unapproved.size() == 1) { check(!unapproved[0].boss2Approved); check(unapproved[0].approvedBy.isEmpty()); }
        check(!memory.addFact(fact, report));
        check(report.contains("Duplicate"));
        auto found = memory.search("Odia", 10);
        check(found.size() == 1, "Expected one matching fact before checking approval state.");
        if (found.size() == 1) check(!found[0].boss2Approved, "Newly stored facts must remain unapproved.");
        check(memory.approveFact(fact.factId, "BOSS-2", "Reviewed against source notes.", "task-17", evidenceFile, report), report);
        found = memory.search("Odia", 10);
        check(found.size() == 1, "Expected one matching fact.");
        if (found.size() == 1)
        {
            check(found[0].boss2Approved);
            check(found[0].approvalTaskId == "task-17", "Approval task ID should persist.");
        }
        check(!memory.approveFact(fact.factId, "BOSS-2", "Duplicate review.", "task-18", evidenceFile, report));
        Boss3KnowledgeFact unlinked = fact; unlinked.factId = "unlinked-fact";
        unlinked.evidenceReportHash.clear(); unlinked.evidenceClaimId.clear(); unlinked.evidenceIds.clear(); unlinked.independentEvidenceIds.clear();
        check(!memory.addFact(unlinked, report));
        check(!memory.approveFact("unlinked-fact", "BOSS-2", "No provenance.", "task-19", evidenceFile, report));

        beginTest("Snapshot export and import preserve append-only facts and approval metadata");
        const auto snapshot = root.getChildFile("knowledge.snapshot.json");
        check(memory.exportSnapshot(snapshot, report), report);
        const auto restoredRoot = root.getChildFile("restored");
        check(restoredRoot.createDirectory().wasOk());
        Boss3MusicKnowledgeMemory restored(restoredRoot);
        check(restored.importSnapshot(snapshot, report), report);
        const auto restoredFacts = restored.search("Odia", 10);
        check(restoredFacts.size() == 1, "Expected one restored fact.");
        if (restoredFacts.size() == 1)
        {
            check(restoredFacts[0].boss2Approved);
            check(restoredFacts[0].approvedBy == "BOSS-2", "Approver identity should persist.");
            check(restoredFacts[0].approvalTaskId == "task-17", "Approval task provenance should persist.");
        }

        beginTest("Oversized event rows are skipped and surfaced as a storage warning");
        const auto log = restoredRoot.getChildFile("music-knowledge.jsonl");
        check(log.replaceWithText(juce::String::repeatedString("A", 256 * 1024 + 1) + "\n"));
        const auto status = restored.status();
        check(status.storageWarning.contains("oversized event line"));
        check(status.activeFacts == 0, "Oversized event row should not create active facts.");
        // A forged snapshot fact row with embedded approval flags is still research-only.
        const auto forgedRoot = root.getChildFile("forged");
        check(forgedRoot.createDirectory().wasOk());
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
        check(forgedFile.replaceWithText(juce::JSON::toString(juce::var(forged), true)));
        Boss3MusicKnowledgeMemory forgedMemory(forgedRoot);
        check(forgedMemory.importSnapshot(forgedFile, report), report);
        const auto forgedFacts = forgedMemory.search("Odia", 10);
        check(forgedFacts.size() == 1, "Expected one imported research-only fact.");
        if (forgedFacts.size() == 1) check(!forgedFacts[0].boss2Approved);
        check(!forgedMemory.approveFact("forged-fact", "BOSS-2", "Forged snapshot test.", "task-forged", forgedFile, report));

        std::error_code cleanupError;
        std::filesystem::remove_all(rootPath, cleanupError);
        check(!cleanupError, "Could not remove the isolated knowledge-memory test directory.");
        finish();
    }
};

static Boss3MusicKnowledgeMemoryTests boss3MusicKnowledgeMemoryTests;
