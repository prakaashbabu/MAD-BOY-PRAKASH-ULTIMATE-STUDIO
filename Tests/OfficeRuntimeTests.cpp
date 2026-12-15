#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"

class OfficeRuntimeTests final : public juce::UnitTest
{
public:
    OfficeRuntimeTests() : UnitTest("Office Runtime - Four Member Integration", "Office-Runtime") {}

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
        expectEquals(runtime.boss2().collectReports(), 0);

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
            expect(composer->latestReport.contains("BOSS-1 COMPOSITION RESULT"));
        if (research != nullptr)
            expect(research->latestReport.contains("BOSS-3 RESEARCH INTAKE"));
        if (assistant != nullptr)
            expect(assistant->latestReport.contains("welcome.txt"));

        beginTest("Chamber Assistant creates, reads and protects Office files");
        const auto makeFolderTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Create Composer briefs folder",
            "CREATE_DIR:BOSS1/briefs");
        const auto writeTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Write Composer brief",
            "WRITE:BOSS1/briefs/smoke.md\nFirst generated Office brief.");
        const auto readTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Read Composer brief",
            "READ:BOSS1/briefs/smoke.md");
        const auto overwriteTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Protect existing brief",
            "WRITE:BOSS1/briefs/smoke.md\nReplacement must be refused.");
        expect(makeFolderTask.isNotEmpty());
        expect(writeTask.isNotEmpty());
        expect(readTask.isNotEmpty());
        expect(overwriteTask.isNotEmpty());
        expectEquals(runtime.tick(), 4);

        const auto* makeFolder = runtime.boss2().findTask(makeFolderTask);
        const auto* written = runtime.boss2().findTask(writeTask);
        const auto* read = runtime.boss2().findTask(readTask);
        const auto* overwrite = runtime.boss2().findTask(overwriteTask);
        if (makeFolder != nullptr)
            expect(makeFolder->latestReport.contains("Directory created"));
        if (written != nullptr)
            expect(written->latestReport.contains("File created"));
        if (read != nullptr)
            expect(read->latestReport.contains("First generated Office brief."));
        if (overwrite != nullptr)
            expect(overwrite->latestReport.contains("never overwritten"));

        beginTest("Chamber Assistant rejects parent traversal");
        const auto unsafeTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Reject unsafe path", "READ:../outside.txt");
        expect(unsafeTask.isNotEmpty());
        expectEquals(runtime.tick(), 1);
        const auto* unsafe = runtime.boss2().findTask(unsafeTask);
        expect(unsafe != nullptr);
        if (unsafe != nullptr)
            expect(unsafe->latestReport.contains("Rejected"));

        beginTest("BOSS-2 approval releases completed office work and snapshot restores");
        for (const auto* taskId : { &composerTask, &researchTask, &assistantTask,
                                    &makeFolderTask, &writeTask, &readTask,
                                    &overwriteTask, &unsafeTask })
            expect(runtime.boss2().reviewTask(*taskId, true, "Office task validated."));

        // Leave one dispatched task unfinished to verify restart recovery.
        const auto resumeTask = runtime.boss2().delegateTask(
            MemberId::Boss3Research, "Resume pending research", "Continue the research after restart.");
        expect(resumeTask.isNotEmpty());
        expect(runtime.saveOfficeSnapshot());

        // A fresh runtime restores state and re-dispatches unfinished work automatically.
        OfficeRuntime restored(assistantRoot, journal);
        expect(restored.startupRestoreSucceeded());
        expect(restored.recoveryReport().containsIgnoreCase("re-dispatched"));
        expect(restored.recoveredJournalEventCount() > 0);
        expectEquals(static_cast<int>(restored.boss2().taskCount()), 9);
        OfficeMessage resumedCommand;
        expect(restored.transport().tryReceive(MemberId::Boss3Research, resumedCommand));
        expectEquals(resumedCommand.correlationId, resumeTask);
        expectEquals(resumedCommand.subject, juce::String("Resume: Resume pending research"));
        const auto* restoredPending = restored.boss2().findTask(resumeTask);
        expect(restoredPending != nullptr);
        if (restoredPending != nullptr)
            expect(restoredPending->status == TaskStatus::Dispatched);
        const auto* restoredComposer = restored.boss2().findTask(composerTask);
        expect(restoredComposer != nullptr);
        if (restoredComposer != nullptr)
            expect(restoredComposer->status == TaskStatus::Approved);

        beginTest("BOSS-3 evidence history follows the user-selected Chamber root without data loss");
        const auto evidenceSource = root.getChildFile("evidence-source.txt");
        expect(evidenceSource.replaceWithText("Sambalpuri rhythm source evidence."));
        ResearchEvidenceRecord capturedEvidence;
        expect(restored.coordinator().evidenceLedger().recordSource(
            evidenceSource, "text", "unit-test", "Sambalpuri rhythm source evidence.", {}, &capturedEvidence));
        const auto selectedRoot = root.getChildFile("user-selected-storage");
        expect(restored.saveOfficeSnapshot());
        expect(restored.setAssistantRoot(selectedRoot));
        const auto selectedLedger = selectedRoot.getChildFile("BOSS3").getChildFile("research-evidence.jsonl");
        expect(selectedLedger.existsAsFile());
        expect(selectedLedger.loadFileAsString().contains(capturedEvidence.evidenceId));
        expectEquals(restored.coordinator().evidenceLedger().file().getFullPathName(),
                     selectedLedger.getFullPathName());
        const auto selectedJournal = selectedRoot.getChildFile("BOSS2").getChildFile("office-events.jsonl");
        const auto selectedSnapshot = selectedRoot.getChildFile("BOSS2").getChildFile("office-events.snapshot.json");
        expect(selectedJournal.existsAsFile());
        expect(selectedSnapshot.existsAsFile());
        expect(restored.persistence().file() == selectedJournal);
        expect(selectedJournal.loadFileAsString().contains(resumeTask));

        mbp::ConfigService chamberSettings;
        expect(restored.coordinator().assistant().saveRootToSettings(chamberSettings));
        const auto temporaryRoot = root.getChildFile("temporary-root");
        expect(restored.setAssistantRoot(temporaryRoot));
        const auto secondEvidenceSource = root.getChildFile("evidence-source-second.txt");
        expect(secondEvidenceSource.replaceWithText("A second source captured under the temporary Chamber root."));
        ResearchEvidenceRecord secondCapturedEvidence;
        expect(restored.coordinator().evidenceLedger().recordSource(
            secondEvidenceSource, "text", "unit-test", "Second root evidence record.", {}, &secondCapturedEvidence));
        auto* migrationEvent = new juce::DynamicObject();
        migrationEvent->setProperty("recordType", "migration-test");
        migrationEvent->setProperty("taskId", "root-switch-roundtrip");
        expect(restored.persistence().appendEvent(juce::var(migrationEvent)));
        expect(restored.loadAssistantRootFromSettings(chamberSettings));
        expectEquals(restored.coordinator().assistant().permittedRoot().getFullPathName(),
                     selectedRoot.getFullPathName());
        expect(selectedJournal.loadFileAsString().contains("root-switch-roundtrip"));
        const auto mergedEvidenceText = selectedLedger.loadFileAsString();
        expect(mergedEvidenceText.contains(capturedEvidence.evidenceId));
        expect(mergedEvidenceText.contains(secondCapturedEvidence.evidenceId));
        expectEquals(restored.coordinator().evidenceLedger().file().getFullPathName(),
                     selectedLedger.getFullPathName());

        beginTest("Failed Chamber root switch preserves the previous active root and persistence stores");
        const auto invalidRoot = root.getChildFile("partially-created-root");
        expect(invalidRoot.createDirectory().wasOk());
        expect(invalidRoot.getChildFile("BOSS1").createDirectory().wasOk());
        expect(invalidRoot.getChildFile("BOSS2").replaceWithText("not a directory"));
        expect(!restored.setAssistantRoot(invalidRoot));
        expectEquals(restored.coordinator().assistant().permittedRoot().getFullPathName(),
                     selectedRoot.getFullPathName());
        expect(restored.persistence().file() == selectedJournal);
        expectEquals(restored.coordinator().evidenceLedger().file().getFullPathName(),
                     selectedLedger.getFullPathName());
        expect(selectedJournal.existsAsFile());
        expect(selectedLedger.existsAsFile());

        beginTest("Corrupt snapshot is rejected and reported instead of silently resetting Office history");
        const auto corruptRoot = root.getChildFile("corrupt-snapshot-case");
        const auto corruptAssistant = corruptRoot.getChildFile("assistant");
        expect(corruptAssistant.createDirectory().wasOk());
        const auto corruptJournal = corruptRoot.getChildFile("office-events.jsonl");
        const auto corruptSnapshot = corruptJournal.getSiblingFile("office-events.snapshot.json");
        expect(corruptSnapshot.replaceWithText("{ this is not valid JSON"));
        OfficeRuntime corruptRuntime(corruptAssistant, corruptJournal);
        expect(!corruptRuntime.startupRestoreSucceeded());
        expect(corruptRuntime.recoveryReport().containsIgnoreCase("invalid JSON"));

        journal.deleteFile();
        snapshot.deleteFile();
        assistantRoot.deleteRecursively();
        corruptRoot.deleteRecursively();
        root.deleteRecursively();
    }
};

static OfficeRuntimeTests officeRuntimeTests;
