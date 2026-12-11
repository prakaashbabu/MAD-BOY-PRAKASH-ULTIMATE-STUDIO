#include <JuceHeader.h>
#include <filesystem>
#include <system_error>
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
        const auto uniqueName = "MBP_Boss3KnowledgeApprovalTest-" + juce::Uuid().toString();
        auto root = workingDirectory.getChildFile(uniqueName);
        const auto rootCreated = root.createDirectory();
        expect(rootCreated.wasOk());
        if (!rootCreated.wasOk())
            return;

        checkpoint("construct memory and add fact");
        Boss3MusicKnowledgeMemory memory(root);
        juce::String report;
        Boss3KnowledgeFact fact;
        fact.factId = "fact-approval-1";
        fact.topic = "tala";
        fact.content = "Reviewed rhythmic reference";
        fact.sourceHash = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        fact.method = "reviewed-profile";
        fact.evidenceScore = 0.91;
        expect(memory.addFact(fact, report));

        checkpoint("search newly added fact");
        auto rows = memory.search("tala");
        expectEquals(rows.size(), 1);
        if (rows.size() == 1)
            expect(!rows.getReference(0).boss2Approved);

        checkpoint("reject incomplete and missing approvals");
        expect(!memory.approveFact(fact.factId, {}, "note", "research-task-1", report));
        expect(!memory.approveFact(fact.factId, "BOSS-2-reviewer", "note", {}, report));
        expect(!memory.approveFact("missing-fact", "BOSS-2-reviewer", "note", "research-task-1", report));

        checkpoint("append valid approval");
        expect(memory.approveFact(fact.factId, "BOSS-2-reviewer",
                                  "Source and method reviewed.", "research-task-1", report));

        checkpoint("verify approved fact");
        rows = memory.search("tala");
        expectEquals(rows.size(), 1);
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
        expectEquals(rows.size(), 1);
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
        expectEquals(malformed.search({}).size(), 0);

        checkpoint("cleanup");
        root.deleteRecursively();
        checkpoint("suite complete");
    }
};

static Boss3KnowledgeApprovalTests boss3KnowledgeApprovalTests;
