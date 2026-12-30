#include <JuceHeader.h>
#include <memory>
#include "../Source/Office/Future/OfficeRuntime.h"
#include "../Source/Core/ConfigService.h"

class OfficeRuntimeTests final : public juce::UnitTest
{
public:
    OfficeRuntimeTests() : UnitTest("Office Runtime - Four Member Integration", "Office-Runtime") {}

    void runTest() override
    {
        juce::Logger::writeToLog("OfficeRuntimeTests: entered runTest");
        beginTest("Creates isolated Office Runtime test fixture");
        using namespace mbp::office;
        juce::Logger::writeToLog("OfficeRuntimeTests: before temp directory lookup");
        const auto root = juce::File::getSpecialLocation(
            juce::File::tempDirectory).getChildFile("MBP_OfficeRuntimeTests");
        juce::Logger::writeToLog("OfficeRuntimeTests: before temp cleanup");
        root.deleteRecursively();
        juce::Logger::writeToLog("OfficeRuntimeTests: after temp cleanup");
        expect(root.createDirectory().wasOk());
        juce::Logger::writeToLog("OfficeRuntimeTests: after root creation");
        const auto assistantRoot = root.getChildFile("assistant");
        expect(assistantRoot.createDirectory().wasOk());
        juce::Logger::writeToLog("OfficeRuntimeTests: after assistant directory creation");
        expect(assistantRoot.getChildFile("welcome.txt").replaceWithText("Office assistant test file."));
        juce::Logger::writeToLog("OfficeRuntimeTests: after welcome file creation");

        const auto journal = root.getChildFile("office-events.jsonl");
        juce::Logger::writeToLog("OfficeRuntimeTests: before first OfficeRuntime construction");
        auto runtime = std::make_unique<OfficeRuntime>(assistantRoot, journal);
        juce::Logger::writeToLog("OfficeRuntimeTests: after first OfficeRuntime construction");
        runtime->boss2().setReviewerIdentityProvider([] { return juce::String("runtime-test-reviewer"); });
        expect(runtime->isPersistenceReady());
        expect(runtime->startupRestoreSucceeded());

        beginTest("All three worker seats accept and report work through BOSS-2");
        const auto composerTask = runtime->boss2().delegateTask(
            MemberId::Boss1Composer, "Prepare composition brief",
            "Create an Odia folk arrangement brief at 108 BPM.");
        const auto researchTask = runtime->boss2().delegateTask(
            MemberId::Boss3Research, "Research rhythm",
            "Identify evidence needed to validate a Sambalpuri rhythm.");
        const auto assistantTask = runtime->boss2().delegateTask(
            MemberId::ChamberAssistant, "List assistant files", "LIST");
        expect(composerTask.isNotEmpty() && researchTask.isNotEmpty() && assistantTask.isNotEmpty());
        expectEquals(runtime->tick(), 3);
        for (const auto* taskId : { &composerTask, &researchTask, &assistantTask })
        {
            const auto* task = runtime->boss2().findTask(*taskId);
            expect(task != nullptr);
            if (task != nullptr) expect(task->status == TaskStatus::AwaitingReview);
        }
        const auto* composer = runtime->boss2().findTask(composerTask);
        const auto* research = runtime->boss2().findTask(researchTask);
        const auto* assistant = runtime->boss2().findTask(assistantTask);
        if (composer != nullptr) expect(composer->latestReport.contains("BOSS-1 COMPOSITION PLAN"));
        if (research != nullptr) expect(research->latestReport.contains("BOSS-3 RESEARCH PLAN"));
        if (assistant != nullptr) expect(assistant->latestReport.contains("welcome.txt"));

        beginTest("Chamber Assistant creates, reads and protects Office files");
        const auto makeFolderTask = runtime->boss2().delegateTask(
            MemberId::ChamberAssistant, "Create Composer briefs folder", "BOSS-1|MKDIR:briefs");
        const auto writeTask = runtime->boss2().delegateTask(
            MemberId::ChamberAssistant, "Write Composer brief",
            "BOSS-1|CREATE:briefs/smoke.md|First generated Office brief.");
        const auto readTask = runtime->boss2().delegateTask(
            MemberId::ChamberAssistant, "Read Composer brief", "BOSS-1|READ:briefs/smoke.md");
        const auto overwriteTask = runtime->boss2().delegateTask(
            MemberId::ChamberAssistant, "Protect existing brief",
            "BOSS-1|CREATE:briefs/smoke.md|Replacement must be refused.");
        expect(makeFolderTask.isNotEmpty() && writeTask.isNotEmpty()
            && readTask.isNotEmpty() && overwriteTask.isNotEmpty());
        expectEquals(runtime->tick(), 4);
        const auto* makeFolder = runtime->boss2().findTask(makeFolderTask);
        const auto* written = runtime->boss2().findTask(writeTask);
        const auto* read = runtime->boss2().findTask(readTask);
        const auto* overwrite = runtime->boss2().findTask(overwriteTask);
        juce::Logger::writeToLog("OfficeRuntimeTests: MKDIR report: " + (makeFolder != nullptr ? makeFolder->latestReport : juce::String("<missing task>")));
        juce::Logger::writeToLog("OfficeRuntimeTests: CREATE report: " + (written != nullptr ? written->latestReport : juce::String("<missing task>")));
        juce::Logger::writeToLog("OfficeRuntimeTests: READ report: " + (read != nullptr ? read->latestReport : juce::String("<missing task>")));
        juce::Logger::writeToLog("OfficeRuntimeTests: OVERWRITE report: " + (overwrite != nullptr ? overwrite->latestReport : juce::String("<missing task>")));
        if (makeFolder != nullptr) expect(makeFolder->latestReport.contains("Created folder:"), "MKDIR report: " + makeFolder->latestReport);
        if (written != nullptr) expect(written->latestReport.contains("Created:"), "CREATE report: " + written->latestReport);
        if (read != nullptr) expect(read->latestReport.contains("First generated Office brief."), "READ report: " + read->latestReport);
        if (overwrite != nullptr) expect(overwrite->latestReport.containsIgnoreCase("overwrite"), "OVERWRITE report: " + overwrite->latestReport);

        beginTest("Chamber Assistant rejects parent traversal");
        const auto unsafeTask = runtime->boss2().delegateTask(
            MemberId::ChamberAssistant, "Reject unsafe path", "READ:../outside.txt");
        expect(unsafeTask.isNotEmpty());
        expectEquals(runtime->tick(), 1);
        const auto* unsafe = runtime->boss2().findTask(unsafeTask);
        expect(unsafe != nullptr);
        if (unsafe != nullptr) expect(unsafe->latestReport.contains("Rejected"));

        beginTest("BOSS-2 approval and snapshot restore re-dispatch unfinished work");
        for (const auto* taskId : { &composerTask, &assistantTask, &makeFolderTask, &writeTask,
                                    &readTask, &overwriteTask, &unsafeTask })
            expect(runtime->boss2().reviewTask(*taskId, true, "Office task validated."));

        const auto researchEvidenceFile = root.getChildFile("research-plan-evidence.txt");
        expect(researchEvidenceFile.replaceWithText("Synthetic evidence fixture for BOSS-3 approval."));
        mbp::office::ResearchEvidenceRecord runtimeResearchEvidence;
        expect(runtime->evidenceLedger().recordSource(researchEvidenceFile, "text", "unit-test",
            "Synthetic evidence fixture for BOSS-3 approval.",
            "Test-only evidence; not a verified research claim.", &runtimeResearchEvidence));
        expect(runtime->boss2().reviewTaskWithEvidence(researchTask, runtimeResearchEvidence.evidenceId,
            true, "BOSS-2 reviewed the evidence integrity and approved the research task."));
        const auto resumeTask = runtime->boss2().delegateTask(
            MemberId::Boss3Research, "Resume pending research", "Continue the research after restart.");
        expect(resumeTask.isNotEmpty());
        expect(runtime->saveOfficeSnapshot());

        auto restored = std::make_unique<OfficeRuntime>(assistantRoot, journal);
        restored->boss2().setReviewerIdentityProvider([] { return juce::String("runtime-test-reviewer"); });
        expect(restored->startupRestoreSucceeded());
        expect(restored->startupRecoveryMessage().isEmpty());
        expectEquals(static_cast<int>(restored->boss2().taskCount()), 9);
        OfficeMessage resumedCommand;
        expect(restored->transport().tryReceive(MemberId::Boss3Research, resumedCommand));
        expectEquals(resumedCommand.correlationId, resumeTask);
        expectEquals(resumedCommand.subject, juce::String("Resume pending research"));
        const auto* restoredPending = restored->boss2().findTask(resumeTask);
        expect(restoredPending != nullptr);
        if (restoredPending != nullptr) expect(restoredPending->status == TaskStatus::Dispatched);
        const auto* restoredComposer = restored->boss2().findTask(composerTask);
        expect(restoredComposer != nullptr);
        if (restoredComposer != nullptr) expect(restoredComposer->status == TaskStatus::Approved);

        beginTest("Evidence ledger records provenance and review without coupling it to Chamber paths");
        const auto evidenceSource = root.getChildFile("evidence-source.txt");
        expect(evidenceSource.replaceWithText("Sambalpuri rhythm source evidence."));
        ResearchEvidenceRecord capturedEvidence;
        expect(restored->evidenceLedger().recordSource(evidenceSource, "text", "unit-test",
            "Sambalpuri rhythm source evidence.", {}, &capturedEvidence));
        expect(capturedEvidence.evidenceId.isNotEmpty());
        expect(restored->evidenceLedger().setReviewStatus(capturedEvidence.evidenceId,
            EvidenceReviewStatus::Accepted, "Reviewed for persistence test."));
        EvidenceReviewStatus status = EvidenceReviewStatus::Unreviewed;
        juce::String reviewNote;
        expect(restored->evidenceLedger().latestReviewStatus(capturedEvidence.evidenceId, status, reviewNote));
        expect(status == EvidenceReviewStatus::Accepted);

        beginTest("Changing Chamber root relocates the Office audit journal and snapshot");
        mbp::ConfigService chamberSettings;
        expect(restored->coordinator().assistant().saveRootToSettings(chamberSettings));
        const auto selectedRoot = root.getChildFile("user-selected-storage");
        expect(restored->setAssistantRoot(selectedRoot));
        const auto selectedJournal = selectedRoot.getChildFile("BOSS-2")
            .getChildFile("History").getChildFile("boss2-audit.jsonl");
        expect(selectedJournal.existsAsFile());
        expect(restored->persistence().file() == selectedJournal);
        expect(restored->saveOfficeSnapshot());
        expect(selectedJournal.getSiblingFile("boss2-audit.snapshot.json").existsAsFile());
        expect(restored->coordinator().assistant().saveRootToSettings(chamberSettings));

        beginTest("Failed Chamber root switch preserves the previous active root and persistence store");
        const auto invalidRoot = root.getChildFile("partially-created-root");
        expect(invalidRoot.createDirectory().wasOk());
        expect(invalidRoot.getChildFile("BOSS-1").createDirectory().wasOk());
        expect(invalidRoot.getChildFile("BOSS-2").replaceWithText("not a directory"));
        expect(!restored->setAssistantRoot(invalidRoot));
        expectEquals(restored->coordinator().assistant().permittedRoot().getFullPathName(),
                     selectedRoot.getFullPathName());
        expect(restored->persistence().file() == selectedJournal);
        expect(selectedJournal.existsAsFile());

        beginTest("Audit relocation failure rolls Chamber root selection back atomically");
        const auto occupiedRoot = root.getChildFile("occupied-audit-destination");
        const auto occupiedHistory = occupiedRoot.getChildFile("BOSS-2").getChildFile("History");
        expect(occupiedHistory.createDirectory().wasOk());
        const auto occupiedJournal = occupiedHistory.getChildFile("boss2-audit.jsonl");
        expect(occupiedJournal.replaceWithText("pre-existing destination journal"));
        expect(!restored->setAssistantRoot(occupiedRoot));
        expectEquals(restored->coordinator().assistant().permittedRoot().getFullPathName(),
                     selectedRoot.getFullPathName());
        expect(restored->persistence().file() == selectedJournal);
        expect(selectedJournal.existsAsFile());
        expectEquals(occupiedJournal.loadFileAsString(), juce::String("pre-existing destination journal"));

        beginTest("Approved task report must match the latest durable journal payload");
        const auto tamperRoot = root.getChildFile("approved-report-tamper-case");
        const auto tamperAssistant = tamperRoot.getChildFile("assistant");
        expect(tamperAssistant.createDirectory().wasOk());
        const auto tamperJournal = tamperRoot.getChildFile("office-events.jsonl");
        const auto tamperSnapshot = tamperJournal.getSiblingFile("office-events.snapshot.json");
        juce::String approvedTaskId;
        {
            OfficeRuntime tamperRuntime(tamperAssistant, tamperJournal);
            tamperRuntime.boss2().setReviewerIdentityProvider([] { return juce::String("runtime-test-reviewer"); });
            approvedTaskId = tamperRuntime.boss2().delegateTask(MemberId::Boss1Composer,
                "Approve immutable composition report", "Prepare a composition plan for approval.");
            expect(approvedTaskId.isNotEmpty());
            expectEquals(tamperRuntime.tick(), 1);
            const auto* pendingApproval = tamperRuntime.boss2().findTask(approvedTaskId);
            expect(pendingApproval != nullptr);
            if (pendingApproval != nullptr) expect(pendingApproval->status == TaskStatus::AwaitingReview);
            expect(tamperRuntime.boss2().reviewTask(approvedTaskId, true, "Reviewed the original composition report."));
            expect(tamperRuntime.saveOfficeSnapshot());
        }
        auto tamperedSnapshot = juce::JSON::parse(tamperSnapshot.loadFileAsString());
        auto* tamperedSnapshotObject = tamperedSnapshot.getDynamicObject();
        expect(tamperedSnapshotObject != nullptr);
        if (tamperedSnapshotObject != nullptr)
        {
            auto taskValues = tamperedSnapshotObject->getProperty("tasks");
            auto* taskArray = taskValues.getArray();
            expect(taskArray != nullptr);
            bool changedApprovedReport = false;
            if (taskArray != nullptr)
                for (auto& taskValue : *taskArray)
                    if (taskValue.getProperty("taskId", {}).toString() == approvedTaskId)
                        if (auto* taskObject = taskValue.getDynamicObject())
                        {
                            taskObject->setProperty("latestReport", "Proposed roles: Substitute");
                            changedApprovedReport = true;
                        }
            expect(changedApprovedReport);
            expect(tamperSnapshot.replaceWithText(juce::JSON::toString(tamperedSnapshot, true)));
        }
        OfficeRuntime tamperedRuntime(tamperAssistant, tamperJournal);
        expect(!tamperedRuntime.startupRestoreSucceeded());
        expect(tamperedRuntime.startupRecoveryMessage().containsIgnoreCase("journal"));

        beginTest("Corrupt snapshot is rejected and recovery reason is explicit");
        const auto corruptRoot = root.getChildFile("corrupt-snapshot-case");
        const auto corruptAssistant = corruptRoot.getChildFile("assistant");
        expect(corruptAssistant.createDirectory().wasOk());
        const auto corruptJournal = corruptRoot.getChildFile("office-events.jsonl");
        const auto corruptSnapshot = corruptJournal.getSiblingFile("office-events.snapshot.json");
        expect(corruptSnapshot.replaceWithText("{ this is not valid JSON"));
        auto corruptRuntime = std::make_unique<OfficeRuntime>(corruptAssistant, corruptJournal);
        expect(!corruptRuntime->startupRestoreSucceeded());
        expect(corruptRuntime->startupRecoveryMessage().containsIgnoreCase("invalid"));

        root.deleteRecursively();
    }
};

static OfficeRuntimeTests officeRuntimeTests;
