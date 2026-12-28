#include <JuceHeader.h>
#include <filesystem>
#include <system_error>
#include <chrono>
#include <cstdio>
#include "../Source/Office/Future/Boss3MusicKnowledgeMemory.h"

class Boss3KnowledgeApprovalTests final : public juce::UnitTest
{
public:
    Boss3KnowledgeApprovalTests() : UnitTest("BOSS-3 Knowledge Approval", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;

        // Distinguish a crash during local-object destruction from a crash in JUCE's
        // UnitTestRunner after runTest() returns. This marker is declared first, so
        // it is destroyed after every other local in this function.
        struct LocalTeardownCheckpoint final
        {
            ~LocalTeardownCheckpoint()
            {
                std::fputs("[BOSS3 APPROVAL CHECKPOINT] runTest local teardown complete\\n", stderr);
                std::fflush(stderr);
            }
        } localTeardownCheckpoint;

        // Some hosted Windows JUCE test runs crash inside a successful UnitTest::expect
        // call. Record every check locally and call JUCE's assertion API only once,
        // and only when a real failure occurred.
        int failures = 0;
        const auto check = [&failures](bool passed, const char* message)
        {
            if (passed)
                return;
            ++failures;
            std::fprintf(stderr, "[BOSS3 APPROVAL FAILURE] %s\n", message);
            std::fflush(stderr);
        };
        const auto checkpoint = [](const char* label)
        {
            std::fprintf(stderr, "[BOSS3 APPROVAL CHECKPOINT] %s\n", label);
            std::fflush(stderr);
        };
        const auto finish = [this, &failures]()
        {
            if (failures > 0)
                expect(false, juce::String(failures) + " BOSS-3 knowledge approval checks failed.");
        };

        checkpoint("resolve isolated working directory");
        std::error_code tempPathError;
        const auto tempPath = std::filesystem::temp_directory_path(tempPathError);
        if (tempPathError || tempPath.empty())
        {
            check(false, "Could not resolve the operating-system temporary directory.");
            finish();
            return;
        }

        const auto tempPathUtf8 = tempPath.u8string();
        const juce::File workingDirectory(juce::String::fromUTF8(
            tempPathUtf8.data(), static_cast<int>(tempPathUtf8.size())));
        if (!workingDirectory.isDirectory())
        {
            check(false, "The operating-system temporary directory is not accessible.");
            finish();
            return;
        }

        checkpoint("create isolated temporary root");
        std::filesystem::path rootPath;
        std::error_code createError;
        for (int attempt = 0; attempt < 8; ++attempt)
        {
            const auto uniqueName = "MBP_Boss3KnowledgeApprovalTest-"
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
            check(false, "Could not create an isolated temporary test directory.");
            finish();
            return;
        }

        const auto rootPathUtf8 = rootPath.u8string();
        juce::File root(juce::String::fromUTF8(
            rootPathUtf8.data(), static_cast<int>(rootPathUtf8.size())));

        checkpoint("construct memory and add fact");
        checkpoint("construct knowledge memory");
        Boss3MusicKnowledgeMemory memory(root);
        checkpoint("knowledge memory constructed");

        juce::String report;
        Boss3KnowledgeFact fact;
        fact.factId = "fact-approval-1";
        fact.topic = "tala";
        fact.content = "Reviewed rhythmic reference";
        fact.sourceHash = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        fact.method = "reviewed-profile";

        fact.evidenceScore = 0.91;

        // Build the pinned, review-eligible evidence report required by the
        // knowledge-memory acceptance and BOSS-2 approval gates.
        auto* evidenceRoot = new juce::DynamicObject();
        evidenceRoot->setProperty("schemaVersion", 1);
        evidenceRoot->setProperty("automaticApproval", false);
        auto* evidenceClaim = new juce::DynamicObject();
        evidenceClaim->setProperty("claimId", "claim-tala-1");
        evidenceClaim->setProperty("tier", "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW");
        evidenceClaim->setProperty("confidence", 0.91);
        evidenceClaim->setProperty("conflictDetected", false);
        evidenceClaim->setProperty("independentSourceCount", 2);
        juce::Array<juce::var> evidenceIds;
        evidenceIds.add("source-a");
        evidenceIds.add("source-b");
        evidenceClaim->setProperty("evidenceIds", evidenceIds);
        evidenceClaim->setProperty("independentEvidenceIds", evidenceIds);
        juce::Array<juce::var> claims;
        claims.add(juce::var(evidenceClaim));
        evidenceRoot->setProperty("claims", claims);
        const auto evidenceReport = root.getChildFile("evidence-report.json");
        check(evidenceReport.replaceWithText(juce::JSON::toString(juce::var(evidenceRoot), true)),
              "Evidence report fixture should be written.");
        check(Boss3MusicKnowledgeMemory::fingerprintFile(evidenceReport, fact.evidenceReportHash, report),
              "Evidence report fingerprint should be calculated.");
        fact.evidenceClaimId = "claim-tala-1";
        fact.evidenceTier = "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW";
        fact.evidenceIds.add("source-a");
        fact.evidenceIds.add("source-b");
        fact.independentEvidenceIds.add("source-a");
        fact.independentEvidenceIds.add("source-b");

        checkpoint("call addFact");
        const auto added = memory.addFact(fact, report);
        checkpoint("addFact returned");
        if (!added)
        {
            std::fprintf(stderr, "[BOSS3 APPROVAL FAILURE] addFact: %s\n", report.toRawUTF8());
            check(false, "addFact rejected a valid knowledge fact.");
            std::error_code cleanupError;
            std::filesystem::remove_all(rootPath, cleanupError);
            finish();
            return;
        }
        checkpoint("addFact success confirmed");

        checkpoint("search newly added fact");
        auto rows = memory.search("tala");
        checkpoint("search returned; inspect row count");
        const auto rowCount = rows.size();
        std::fprintf(stderr, "[BOSS3 APPROVAL DIAGNOSTIC] search row count = %d\n", rowCount);
        std::fflush(stderr);
        checkpoint("row count read returned");
        check(rowCount == 1, "Expected exactly one matching knowledge fact.");
        checkpoint("row count validated");

        if (rowCount == 1)
        {
            checkpoint("read first search result");
            const auto isApproved = rows.getReference(0).boss2Approved;
            checkpoint("read first search result returned");
            check(!isApproved, "A newly added fact must remain unapproved until BOSS-2 review.");
            checkpoint("approval-state check returned");
        }

        checkpoint("reject incomplete and missing approvals");
        check(!memory.approveFact(fact.factId, {}, "note", "research-task-1", evidenceReport, report),
              "Approval without reviewer identity must be rejected.");
        check(!memory.approveFact(fact.factId, "BOSS-2-reviewer", "note", {}, evidenceReport, report),
              "Approval without originating research task must be rejected.");
        check(!memory.approveFact("missing-fact", "BOSS-2-reviewer", "note", "research-task-1", evidenceReport, report),
              "Approval for a missing fact must be rejected.");

        checkpoint("append valid approval");
        check(memory.approveFact(fact.factId, "BOSS-2-reviewer",
                                  "Source and method reviewed.", "research-task-1", evidenceReport, report),
              "Valid BOSS-2 approval should be appended.");

        checkpoint("verify approved fact");
        rows = memory.search("tala");
        check(rows.size() == 1, "Expected exactly one matching fact after approval.");
        if (rows.size() == 1)
        {
            const auto approved = rows.getReference(0);
            check(approved.boss2Approved, "Approved fact must expose its approval state.");
            check(approved.approvedBy == "BOSS-2-reviewer", "Approver identity must be preserved.");
            check(approved.approvalTaskId == "research-task-1", "Approval task provenance must be preserved.");
            check(approved.approvalNote == "Source and method reviewed.", "Approval note must be preserved.");
        }

        checkpoint("reject duplicate reviewer approval");
        check(!memory.approveFact(fact.factId, "BOSS-2-reviewer",
                                  "A second approval must not overwrite provenance.", "research-task-2", evidenceReport, report),
              "A duplicate approval by the same reviewer must be rejected.");

        checkpoint("export snapshot");
        const auto snapshot = root.getChildFile("snapshot.json");
        check(memory.exportSnapshot(snapshot, report), "Knowledge snapshot export should succeed.");

        checkpoint("restore snapshot");
        auto otherRoot = root.getChildFile("restored");
        check(otherRoot.createDirectory().wasOk(), "Restore directory should be created.");
        Boss3MusicKnowledgeMemory restored(otherRoot);
        check(restored.importSnapshot(snapshot, report), "Knowledge snapshot import should succeed.");
        rows = restored.search("tala");
        check(rows.size() == 1, "Restored snapshot should contain exactly one matching fact.");
        if (rows.size() == 1)
        {
            const auto restoredFact = rows.getReference(0);
            check(restoredFact.boss2Approved, "Restored fact must retain BOSS-2 approval.");
            check(restoredFact.approvalTaskId == "research-task-1",
                  "Restored fact must retain approval task provenance.");
        }

        checkpoint("prepare malformed orphan approval snapshot");
        auto malformedRoot = root.getChildFile("malformed");
        check(malformedRoot.createDirectory().wasOk(), "Malformed snapshot directory should be created.");
        Boss3MusicKnowledgeMemory malformed(malformedRoot);
        const auto malformedSnapshot = malformedRoot.getChildFile("malformed.json");
        auto* snapshotObject = new juce::DynamicObject();
        snapshotObject->setProperty("schemaVersion", 1);
        juce::Array<juce::var> badEvents;
        auto* badApproval = new juce::DynamicObject();
        badApproval->setProperty("schemaVersion", 1);
        badApproval->setProperty("eventType", "approval");
        badApproval->setProperty("factId", "not-imported");
        badApproval->setProperty("approvedBy", "reviewer");
        badApproval->setProperty("reviewNote", "orphan approval");
        badEvents.add(juce::var(badApproval));
        snapshotObject->setProperty("events", badEvents);

        checkpoint("write and import malformed snapshot");
        check(malformedSnapshot.replaceWithText(juce::JSON::toString(juce::var(snapshotObject), true)),
              "Malformed snapshot fixture should be written.");
        check(malformed.importSnapshot(malformedSnapshot, report),
              "Malformed snapshot should be safely processed.");

        checkpoint("verify orphan approval was rejected");
        check(malformed.search({}).isEmpty(),
              "Malformed orphan approval must not create a knowledge fact.");

        checkpoint("cleanup");
        std::error_code cleanupError;
        std::filesystem::remove_all(rootPath, cleanupError);
        check(!cleanupError, "Could not remove the isolated temporary test directory.");
        checkpoint("suite complete");
        finish();
    }
};

static Boss3KnowledgeApprovalTests boss3KnowledgeApprovalTests;
