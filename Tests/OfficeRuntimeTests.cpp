#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"

class OfficeRuntimeTests final : public juce::UnitTest
{
public:
    OfficeRuntimeTests() : UnitTest("Office Runtime - Four Member Integration", "Office") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("All three worker seats accept and report work through BOSS-2");
        const auto root = juce::File::getSpecialLocation(
            juce::File::tempDirectory).getChildFile("MBP_OfficeRuntimeTests");
        root.deleteRecursively();
        root.createDirectory();
        const auto assistantRoot = root.getChildFile("assistant");
        assistantRoot.createDirectory();
        assistantRoot.getChildFile("welcome.txt").replaceWithText("Office assistant test file.");

        const auto journal = root.getChildFile("office-events.jsonl");
        const auto snapshot = root.getChildFile("office-events.snapshot.json");
        journal.deleteFile();
        snapshot.deleteFile();

        OfficeRuntime runtime(assistantRoot, journal);
        expect(runtime.isPersistenceReady());
        expect(runtime.startupRestoreSucceeded());

        const auto composerTask = runtime.boss2().delegateTask(
            MemberId::Boss1Composer, "Prepare composition brief",
            "Create an Odia folk arrangement brief at 108 BPM.");
        const auto researchTask = runtime.boss2().delegateTask(
            MemberId::Boss3Research, "Research rhythm",
            "Identify evidence needed to validate a Sambalpuri rhythm.");
        const auto assistantTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "List assistant files", "LIST");

        expect(composerTask.isNotEmpty());
        expect(researchTask.isNotEmpty());
        expect(assistantTask.isNotEmpty());

        const auto processed = runtime.tick();
        expectEquals(processed, 3);
        expectEquals(static_cast<int>(runtime.coordinator().boss1().completedCommandCount()), 1);
        expectEquals(static_cast<int>(runtime.coordinator().boss3().completedCommandCount()), 1);
        expectEquals(static_cast<int>(runtime.coordinator().assistant().completedCommandCount()), 1);
        expect(snapshot.existsAsFile()); // Worker activity must checkpoint task and report state.
        expectEquals(runtime.boss2().collectReports(), 0);
        // A late/duplicate worker report must not replace the first report
        // already waiting for BOSS-2 review.
        expect(runtime.transport().send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Late duplicate", "STALE REPORT", composerTask));
        expectEquals(runtime.boss2().collectReports(), 0);
        const auto* firstComposerReport = runtime.boss2().findTask(composerTask);
        expect(firstComposerReport != nullptr);
        if (firstComposerReport != nullptr)
            expect(firstComposerReport->latestReport.contains("BOSS-1 COMPOSITION PLAN"));

        for (const auto* taskId : { &composerTask, &researchTask, &assistantTask })
        {
            const auto* task = runtime.boss2().findTask(*taskId);
            expect(task != nullptr);
            if (task != nullptr)
                expect(task->status == TaskStatus::AwaitingReview);
        }

        const auto* composer = runtime.boss2().findTask(composerTask);
        const auto* research = runtime.boss2().findTask(researchTask);
        const auto* assistant = runtime.boss2().findTask(assistantTask);
        if (composer != nullptr)
            expect(composer->latestReport.contains("BOSS-1 COMPOSITION PLAN"));
        if (research != nullptr)
            expect(research->latestReport.contains("BOSS-3 RESEARCH PLAN"));
        if (assistant != nullptr)
            expect(assistant->latestReport.contains("welcome.txt"));

        beginTest("Chamber Assistant rejects parent traversal");
        const auto unsafeTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Reject unsafe path", "READ:../outside.txt");
        expect(unsafeTask.isNotEmpty());
        expectEquals(runtime.tick(), 1);
        const auto* unsafe = runtime.boss2().findTask(unsafeTask);
        expect(unsafe != nullptr);
        if (unsafe != nullptr)
            expect(unsafe->latestReport.contains("Rejected"));

        beginTest("BOSS-2 approval enforces the BOSS-3 evidence gate and snapshot restores");
        const auto dependentTask = runtime.boss2().delegateTask(
            MemberId::Boss1Composer, "Create approved follow-up", "Prepare the next composition pass.",
            TaskPriority::Normal, composerTask);
        expect(dependentTask.isNotEmpty());
        const auto* blockedFollowUp = runtime.boss2().findTask(dependentTask);
        expect(blockedFollowUp != nullptr);
        if (blockedFollowUp != nullptr)
            expect(blockedFollowUp->status == TaskStatus::Blocked);

        expect(runtime.boss2().reviewTask(composerTask, true, "Composition brief accepted."));
        const auto* releasedFollowUp = runtime.boss2().findTask(dependentTask);
        expect(releasedFollowUp != nullptr);
        if (releasedFollowUp != nullptr)
            expect(releasedFollowUp->status == TaskStatus::Dispatched);
        expectEquals(runtime.tick(), 1);
        const auto* followUpReport = runtime.boss2().findTask(dependentTask);
        expect(followUpReport != nullptr);
        if (followUpReport != nullptr)
            expect(followUpReport->status == TaskStatus::AwaitingReview);
        // Research cannot be approved through the generic path while the
        // runtime evidence ledger is active; it remains awaiting evidence review.
        expect(!runtime.boss2().reviewTask(researchTask, true, "Research plan accepted."));
        const auto* researchAwaitingEvidence = runtime.boss2().findTask(researchTask);
        expect(researchAwaitingEvidence != nullptr);
        if (researchAwaitingEvidence != nullptr)
        {
            expect(researchAwaitingEvidence->status == TaskStatus::AwaitingReview);
            expect(runtime.boss2().attachResearchEvidence(researchTask, "evidence-test-id", "material-test-id"));
        }
        expect(runtime.boss2().reviewTask(assistantTask, true, "Assistant listing accepted."));
        expect(runtime.boss2().reviewTask(unsafeTask, true, "Path rejection verified."));

        // Leave one dispatched task unfinished to verify restart recovery.
        const auto resumeTask = runtime.boss2().delegateTask(
            MemberId::Boss3Research, "Resume pending research", "Continue the research after restart.");
        expect(resumeTask.isNotEmpty());
        expect(runtime.saveOfficeSnapshot());

        // A fresh runtime restores state and re-dispatches unfinished work automatically.
        OfficeRuntime restored(assistantRoot, journal);
        expect(restored.startupRestoreSucceeded());
        expectEquals(static_cast<int>(restored.boss2().taskCount()), 6);
        OfficeMessage resumedCommand;
        expect(restored.transport().tryReceive(MemberId::Boss3Research, resumedCommand));
        expectEquals(resumedCommand.correlationId, resumeTask);
        expectEquals(resumedCommand.subject, juce::String("Resume: Resume pending research"));
        const auto* restoredPending = restored.boss2().findTask(resumeTask);
        expect(restoredPending != nullptr);
        if (restoredPending != nullptr)
            expect(restoredPending->status == TaskStatus::Dispatched);
        // Recovery is idempotent within this runtime: a second call must not
        // enqueue a duplicate command for the same restored task.
        expectEquals(restored.boss2().resumeOutstandingTasks(), 0);
        const auto* restoredComposer = restored.boss2().findTask(composerTask);
        expect(restoredComposer != nullptr);
        if (restoredComposer != nullptr)
            expect(restoredComposer->status == TaskStatus::Approved);
        const auto* restoredResearch = restored.boss2().findTask(researchTask);
        expect(restoredResearch != nullptr);
        if (restoredResearch != nullptr)
        {
            expectEquals(restoredResearch->researchEvidenceId, juce::String("evidence-test-id"));
            expectEquals(restoredResearch->learningMaterialId, juce::String("material-test-id"));
        }

        journal.deleteFile();
        snapshot.deleteFile();
        assistantRoot.getChildFile("welcome.txt").deleteFile();
        assistantRoot.deleteRecursively();
        root.deleteRecursively();
    }
};

static OfficeRuntimeTests officeRuntimeTests;
