#include <JuceHeader.h>
#include <filesystem>
#include <system_error>
#include <chrono>
#include "../Source/Office/Future/Boss3MusicKnowledgeMemory.h"

class Boss3KnowledgeApprovalTests final : public juce::UnitTest
{
public:
    Boss3KnowledgeApprovalTests() : UnitTest("BOSS-3 Knowledge Approval", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto checkpoint = [](const char* label)
        {
            std::fprintf(stderr, "[BOSS3 APPROVAL CHECKPOINT] %s\n", label);
            std::fflush(stderr);
        };

        checkpoint("resolve isolated working directory");
        // Resolve the OS temp directory through the C++17 filesystem API.
        // This avoids JUCE special-location/current-directory calls, which
        // have crashed in the hosted Windows test runner.
        std::error_code tempPathError;
        const auto tempPath = std::filesystem::temp_directory_path(tempPathError);
        if (tempPathError || tempPath.empty())
        {
            expect(false, "Could not resolve the operating-system temporary directory.");
            return;
        }

        const auto tempPathUtf8 = tempPath.u8string();
        const juce::File workingDirectory(juce::String::fromUTF8(
            tempPathUtf8.data(), static_cast<int>(tempPathUtf8.size())));
        if (!workingDirectory.isDirectory())
        {
            expect(false, "The operating-system temporary directory is not accessible.");
            return;
        }

        checkpoint("create isolated temporary root");
        // Create the directory with the same standard-library filesystem API
        // used to resolve the temp location. This avoids a JUCE directory
        // creation crash observed in the hosted Windows test process.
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
            expect(false, "Could not create an isolated temporary test directory.");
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
        checkpoint("call addFact");
        const auto added = memory.addFact(fact, report);
        checkpoint("addFact returned");
        if (!added)
        {
            std::fprintf(stderr, "[BOSS3 APPROVAL FAILURE] addFact: %s\\n", report.toRawUTF8());
            expect(false);
            return;
        }
        // addFact() success is already established by the guarded failure path above.
        // Avoid a redundant JUCE UnitTest assertion here while isolating the hosted-runner crash.
        checkpoint("addFact success confirmed");

        checkpoint("search newly added fact");
        auto rows = memory.search("tala");
        checkpoint("search returned; inspect row count");
        const auto rowCount = rows.size();
        std::fprintf(stderr, "[BOSS3 APPROVAL DIAGNOSTIC] search row count = %d\\n", rowCount);
        std::fflush(stderr);
        checkpoint("row count read returned");
        if (rowCount != 1)
        {
            std::fprintf(stderr, "[BOSS3 APPROVAL FAILURE] expected one row, received %d\\n", rowCount);
            expect(false, "Expected exactly one matching knowledge fact.");
            return;
        }
        checkpoint("row count validated");
        if (rowCount == 1)
        {
            checkpoint("read first search result");
            const auto isApproved = rows.getReference(0).boss2Approved;
            checkpoint("read first search result returned");
            expect(!isApproved);
            checkpoint("approval-state assertion returned");
        }

        checkpoint("reject incomplete and missing approvals");
        expect(!memory.approveFact(fact.factId, {}, "note", "research-task-1", report));
        expect(!memory.approveFact(fact.factId, "BOSS-2-reviewer", "note", {}, report));
        expect(!memory.approveFact("missing-fact", "BOSS-2-reviewer", "note", "research-task-1", report));

        checkpoint("append valid approval");
        expect(memory.approveFact(fact.factId, "BOSS-2-reviewer",
                                  "Source and method reviewed.", "research-task-1", report));

        checkpoint("verify approved fact");
        rows = memory.search("tala");
        expect(rows.size() == 1, "Expected exactly one matching knowledge fact.");
        if (rows.size() == 1)
        {
            expect(rows.getReference(0).boss2Approved);
            expectEquals(rows.getReference(0).approvedBy, juce::String("BOSS-2-reviewer"));
            expectEquals(rows.getReference(0).approvalTaskId, juce::String("research-task-1"));
            expectEquals(rows.getReference(0).approvalNote, juce::String("Source and method reviewed."));
        }

        checkpoint("reject duplicate reviewer approval");
        expect(!memory.approveFact(fact.factId, "BOSS-2-reviewer",
                                   "A second approval must not overwrite provenance.", "research-task-2", report));

        checkpoint("export snapshot");
        const auto snapshot = root.getChildFile("snapshot.json");
        expect(memory.exportSnapshot(snapshot, report));

        checkpoint("restore snapshot");
        auto otherRoot = root.getChildFile("restored");
        expect(otherRoot.createDirectory().wasOk());
        Boss3MusicKnowledgeMemory restored(otherRoot);
        expect(restored.importSnapshot(snapshot, report));
        rows = restored.search("tala");
        expect(rows.size() == 1, "Expected exactly one matching knowledge fact.");
        if (rows.size() == 1)
        {
            expect(rows.getReference(0).boss2Approved);
            expectEquals(rows.getReference(0).approvalTaskId, juce::String("research-task-1"));
        }

        checkpoint("prepare malformed orphan approval snapshot");
        auto malformedRoot = root.getChildFile("malformed");
        expect(malformedRoot.createDirectory().wasOk());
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
        expect(malformedSnapshot.replaceWithText(juce::JSON::toString(juce::var(snapshotObject), true)));
        expect(malformed.importSnapshot(malformedSnapshot, report));

        checkpoint("verify orphan approval was rejected");
        expect(malformed.search({}).isEmpty(), "Malformed orphan approval must not create a knowledge fact.");

        checkpoint("cleanup");
        std::error_code cleanupError;
        std::filesystem::remove_all(rootPath, cleanupError);
        expect(!cleanupError, "Could not remove the isolated temporary test directory.");
        checkpoint("suite complete");
    }
};

static Boss3KnowledgeApprovalTests boss3KnowledgeApprovalTests;
