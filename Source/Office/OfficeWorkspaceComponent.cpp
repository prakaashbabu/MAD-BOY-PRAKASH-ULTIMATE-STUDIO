#include "OfficeWorkspaceComponent.h"
#include "../UI/Theme.h"

namespace mbp::office
{
juce::String OfficeWorkspaceComponent::statusName(TaskStatus status)
{
    switch (status)
    {
        case TaskStatus::Dispatched: return "DISPATCHED";
        case TaskStatus::Blocked: return "BLOCKED";
        case TaskStatus::AwaitingReview: return "AWAITING REVIEW";
        case TaskStatus::Approved: return "APPROVED";
        case TaskStatus::NeedsRevision: return "NEEDS REVISION";
        case TaskStatus::Failed: return "FAILED";
        case TaskStatus::Cancelled: return "CANCELLED";
    }
    return "UNKNOWN";
}

OfficeWorkspaceComponent::OfficeWorkspaceComponent(OfficeRuntime& runtime)
    : officeRuntime(runtime)
{
    assigneeChoice.addItem("BOSS-1 — COMPOSER", 1);
    assigneeChoice.addItem("BOSS-3 — R&D ENGINE", 2);
    assigneeChoice.addItem("CHAMBER ASSISTANT", 3);
    assigneeChoice.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(assigneeChoice);

    priorityChoice.addItem("LOW", 1);
    priorityChoice.addItem("NORMAL", 2);
    priorityChoice.addItem("HIGH", 3);
    priorityChoice.addItem("CRITICAL", 4);
    priorityChoice.setSelectedId(2, juce::dontSendNotification);
    addAndMakeVisible(priorityChoice);

    taskTitle.setText("Prepare composition brief", juce::dontSendNotification);
    taskTitle.setMultiLine(false);
    taskTitle.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    taskTitle.setColour(juce::TextEditor::textColourId, Theme::ice);
    taskTitle.setTooltip("Task title. BOSS-2 remains the only Office task issuer.");
    addAndMakeVisible(taskTitle);

    taskInstructions.setMultiLine(true);
    taskInstructions.setReturnKeyStartsNewLine(true);
    taskInstructions.setScrollbarsShown(true);
    taskInstructions.setText("Describe the work, required output and any exact constraints.", juce::dontSendNotification);
    taskInstructions.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    taskInstructions.setColour(juce::TextEditor::textColourId, Theme::ice);
    taskInstructions.setTooltip("Detailed instructions sent by BOSS-2 to the selected Office member.");
    addAndMakeVisible(taskInstructions);

    taskChoice.onChange = [this]
    {
        const auto index = taskChoice.getSelectedId() - 1;
        const auto& tasks = officeRuntime.boss2().tasks();
        if (index >= 0 && index < static_cast<int>(tasks.size()))
            selectedTaskId = tasks[static_cast<size_t>(index)].taskId;
        refreshSelectedTask();
    };
    addAndMakeVisible(taskChoice);

    taskReport.setMultiLine(true);
    taskReport.setReadOnly(true);
    taskReport.setScrollbarsShown(true);
    taskReport.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    taskReport.setColour(juce::TextEditor::textColourId, Theme::muted);
    taskReport.setTooltip("Latest worker report and BOSS-2 review state.");
    addAndMakeVisible(taskReport);

    reviewNote.setMultiLine(false);
    reviewNote.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    reviewNote.setColour(juce::TextEditor::textColourId, Theme::ice);
    reviewNote.setTooltip("BOSS-2 approval note or revision instructions.");
    addAndMakeVisible(reviewNote);

    evidenceIdEditor.setMultiLine(false);
    evidenceIdEditor.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    evidenceIdEditor.setColour(juce::TextEditor::textColourId, Theme::ice);
    evidenceIdEditor.setTooltip("Evidence ID captured from the uploaded source and BOSS-3 research report.");
    evidenceIdEditor.setTextToShowWhenEmpty("Evidence ID (auto-filled after BOSS-3 research)", Theme::muted);
    addAndMakeVisible(evidenceIdEditor);

    statusLabel.setColour(juce::Label::textColourId, Theme::sky);
    statusLabel.setJustificationType(juce::Justification::centredLeft);
    statusLabel.setText("BOSS-2 controls assignments, receives reports and approves completed work.",
                        juce::dontSendNotification);
    addAndMakeVisible(statusLabel);
    officeStatusLabel.setColour(juce::Label::textColourId, Theme::muted);
    officeStatusLabel.setJustificationType(juce::Justification::centredLeft);
    officeStatusLabel.setTooltip("Live worker-seat counters and BOSS-2 review queue.");
    addAndMakeVisible(officeStatusLabel);

    const auto learningCategories = officeRuntime.learningSystem().categories();
    for (int i = 0; i < learningCategories.size(); ++i)
        learningCategory.addItem(learningCategories.getReference(i).label, i + 1);
    if (!learningCategories.isEmpty()) learningCategory.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(learningCategory);
    addMaterialButton.onClick = [this]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Add Music Vidya source", juce::File(), "*");
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();
                if (!file.existsAsFile()) return;
                const auto cats = officeRuntime.learningSystem().categories();
                const int index = learningCategory.getSelectedId() - 1;
                if (index < 0 || index >= cats.size()) return;
                LearningMaterial material; juce::String error;
                if (officeRuntime.learningSystem().ingest(file, cats.getReference(index).id, material, error))
                    learningStatusLabel.setText("Added: " + material.fileName, juce::dontSendNotification);
                else learningStatusLabel.setText("Import failed: " + error, juce::dontSendNotification);
                refreshLearning();
            });
    };
    researchToggleButton.setClickingTogglesState(true);
    researchToggleButton.onClick = [this]
    {
        const bool enabled = researchToggleButton.getToggleState();
        officeRuntime.learningSystem().setResearchEnabled(enabled);
        researchToggleButton.setButtonText(enabled ? "RESEARCH ON" : "RESEARCH OFF");
        refreshLearning();
    };
    chooseWhisperModelButton.onClick = [this]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Choose local whisper.cpp model", juce::File(), "*.bin");
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser) { const auto f = chooser.getResult(); if (f.existsAsFile()) { whisperModelFile = f; learningStatusLabel.setText("Whisper model: " + f.getFileName(), juce::dontSendNotification); } });
    };
    addAndMakeVisible(chooseWhisperModelButton);

    presetStyleChoice.addItem("CUSTOM", 1);
    presetStyleChoice.addItem("ODIA", 2);
    presetStyleChoice.addItem("SAMBALPURI / KOSLI", 3);
    presetStyleChoice.addItem("HINDUSTANI", 4);
    presetStyleChoice.addItem("BHAJAN", 5);
    presetStyleChoice.addItem("HINDI FILM", 6);
    presetStyleChoice.addItem("GHAZAL", 7);
    presetStyleChoice.setSelectedId(3, juce::dontSendNotification);
    addAndMakeVisible(presetStyleChoice);
    presetFamilyChoice.addItem("FOLK ACOUSTIC", 1);
    presetFamilyChoice.addItem("FOLK DANCE", 2);
    presetFamilyChoice.addItem("DEVOTIONAL", 3);
    presetFamilyChoice.addItem("CLASSICAL", 4);
    presetFamilyChoice.addItem("CINEMATIC", 5);
    presetFamilyChoice.addItem("HYBRID", 6);
    presetFamilyChoice.setSelectedId(2, juce::dontSendNotification);
    addAndMakeVisible(presetFamilyChoice);
    approvedPresetDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("MadBoyPrakash").getChildFile("ApprovedMusicPresets");
    buildPresetButton.onClick = [this]
    {
        MusicPresetRequest request;
        switch (presetStyleChoice.getSelectedId())
        {
            case 2: request.style = MusicStyleId::Odia; break;
            case 3: request.style = MusicStyleId::Sambalpuri; break;
            case 4: request.style = MusicStyleId::Hindustani; break;
            case 5: request.style = MusicStyleId::Bhajan; break;
            case 6: request.style = MusicStyleId::HindiFilm; break;
            case 7: request.style = MusicStyleId::Ghazal; break;
            default: request.style = MusicStyleId::Custom; break;
        }
        switch (presetFamilyChoice.getSelectedId())
        {
            case 2: request.family = PresetFamily::FolkDance; break;
            case 3: request.family = PresetFamily::Devotional; break;
            case 4: request.family = PresetFamily::Classical; break;
            case 5: request.family = PresetFamily::Cinematic; break;
            case 6: request.family = PresetFamily::Hybrid; break;
            default: request.family = PresetFamily::FolkAcoustic; break;
        }
        request.targetBpm = 100.0;
        const auto profile = presetEngine.buildPreset(request);
        pendingPreset = presetEngine.exportPreset(profile);
        approvePresetButton.setEnabled(true);
        presetStatusLabel.setText("DRAFT: " + profile.displayName + " / " + profile.family
            + " / " + juce::String(profile.bpmMin, 0) + "-" + juce::String(profile.bpmMax, 0)
            + " BPM. Regional details need artist review.", juce::dontSendNotification);
    };
    approvePresetButton.setEnabled(false);
    approvePresetButton.onClick = [this]
    {
        if (pendingPreset.isVoid() || pendingPreset.getDynamicObject() == nullptr)
            return;
        if (!approvedPresetDirectory.createDirectory().wasOk() && !approvedPresetDirectory.isDirectory())
        {
            presetStatusLabel.setText("Could not create the local approved-preset folder.", juce::dontSendNotification);
            return;
        }
        auto approved = pendingPreset;
        if (auto* object = approved.getDynamicObject())
        {
            object->setProperty("approvalStatus", "user-approved-template-artist-review-pending");
            object->setProperty("approvedBy", "local-user");
            object->setProperty("approvedAt", juce::Time::getCurrentTime().toISO8601(true));
            object->setProperty("regionalAuthenticity", "NOT_VERIFIED_ARTIST_REVIEW_REQUIRED");
        }
        auto safeId = pendingPreset.getProperty("id", "preset").toString();
        safeId = safeId.replaceCharacter('/', '_').replaceCharacter('\\', '_').replaceCharacter(':', '_');
        const auto file = approvedPresetDirectory.getChildFile(safeId + ".json");
        if (file.replaceWithText(juce::JSON::toString(approved, true)))
        {
            pendingPreset = approved;
            approvePresetButton.setEnabled(false);
            presetStatusLabel.setText("Saved locally. User-approved template; artist validation remains pending.",
                                      juce::dontSendNotification);
        }
        else presetStatusLabel.setText("Could not save preset approval.", juce::dontSendNotification);
    };
    addAndMakeVisible(buildPresetButton);
    addAndMakeVisible(approvePresetButton);
    presetStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    presetStatusLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(presetStatusLabel);

    processResearchButton.onClick = [this] { processNextResearchItem(); };
    addAndMakeVisible(addMaterialButton); addAndMakeVisible(researchToggleButton); addAndMakeVisible(processResearchButton);
    learningStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    addAndMakeVisible(learningStatusLabel);
    refreshLearning();

    delegateButton.onClick = [this]
    {
        const auto title = taskTitle.getText().trim();
        const auto instructions = taskInstructions.getText().trim();
        MemberId member = MemberId::Boss1Composer;
        if (assigneeChoice.getSelectedId() == 2) member = MemberId::Boss3Research;
        else if (assigneeChoice.getSelectedId() == 3) member = MemberId::ChamberAssistant;
        const auto priority = static_cast<TaskPriority>(
            juce::jlimit(0, 3, priorityChoice.getSelectedId() - 1));
        const auto taskId = officeRuntime.boss2().delegateTask(member, title, instructions, priority);
        statusLabel.setText(taskId.isNotEmpty()
            ? "BOSS-2 dispatched task " + taskId.substring(0, 8) + "."
            : "Task rejected. Check title, instructions and assignee.",
            juce::dontSendNotification);
        if (taskId.isNotEmpty()) selectedTaskId = taskId;
        refreshTasks();
    };

    refreshButton.onClick = [this] { refreshTasks(); };
    statusButton.onClick = [this]
    {
        if (!selectedTaskId.isNotEmpty() || !officeRuntime.boss2().requestTaskStatus(selectedTaskId))
            statusLabel.setText("Status request is available only for dispatched or revision tasks.",
                                juce::dontSendNotification);
        else
            statusLabel.setText("BOSS-2 requested a worker status update.", juce::dontSendNotification);
    };
    approveButton.onClick = [this]
    {
        if (officeRuntime.boss2().reviewTask(selectedTaskId, true,
                reviewNote.getText().trim().isNotEmpty() ? reviewNote.getText().trim() : "Approved in Office workspace."))
            statusLabel.setText("BOSS-2 approved the selected report.", juce::dontSendNotification);
        else
            statusLabel.setText("Approval requires a report awaiting review.", juce::dontSendNotification);
        refreshTasks();
    };
    reviseButton.onClick = [this]
    {
        const auto note = reviewNote.getText().trim();
        const auto* task = officeRuntime.boss2().findTask(selectedTaskId);
        const bool evidenceReview = task != nullptr
            && task->assignee == MemberId::Boss3Research
            && task->researchEvidenceId.isNotEmpty();
        const bool accepted = evidenceReview
            ? officeRuntime.boss2().reviewTaskWithEvidence(selectedTaskId,
                task->researchEvidenceId, false,
                note.isNotEmpty() ? note : "BOSS-2 rejected this evidence and requested revision.")
            : officeRuntime.boss2().reviewTask(selectedTaskId, false, note);
        if (accepted)
            statusLabel.setText(evidenceReview
                ? "Evidence rejected in the ledger; revision requested from BOSS-3."
                : "Revision instructions returned by BOSS-2.", juce::dontSendNotification);
        else
            statusLabel.setText("Enter revision instructions and select a report awaiting review.",
                                juce::dontSendNotification);
        refreshTasks();
    };
    approveEvidenceButton.onClick = [this]
    {
        const auto evidenceId = evidenceIdEditor.getText().trim();
        const auto note = reviewNote.getText().trim();
        if (officeRuntime.boss2().reviewTaskWithEvidence(selectedTaskId, evidenceId, true,
                note.isNotEmpty() ? note : "Evidence verified and approved in Office workspace."))
        {
            statusLabel.setText("BOSS-2 verified source integrity and approved the BOSS-3 report.",
                                juce::dontSendNotification);
            const auto* reviewedTask = officeRuntime.boss2().findTask(selectedTaskId);
            if (reviewedTask != nullptr && reviewedTask->learningMaterialId.isNotEmpty())
            {
                juce::String completionError;
                if (!officeRuntime.learningSystem().completeResearch(
                        reviewedTask->learningMaterialId,
                        reviewedTask->latestReport,
                        true, completionError))
                    learningStatusLabel.setText("Report approved; learning record update failed: " + completionError,
                                                juce::dontSendNotification);
                else
                    learningStatusLabel.setText("BOSS-2 approved and recorded the researched material.",
                                                juce::dontSendNotification);
                pendingEvidenceTaskId.clear();
                pendingEvidenceMaterialId.clear();
                refreshLearning();
            }
        }
        else
            statusLabel.setText("Evidence approval blocked: check task, Evidence ID, report and source integrity.",
                                juce::dontSendNotification);
        refreshTasks();
    };
    addAndMakeVisible(delegateButton);
    addAndMakeVisible(refreshButton);
    addAndMakeVisible(statusButton);
    addAndMakeVisible(approveButton);
    addAndMakeVisible(reviseButton);
    addAndMakeVisible(approveEvidenceButton);

    // If BOSS-2 approval was saved but the Music Vidya state write failed
    // before shutdown, reconcile the learning record from the approved task.
    // Re-check the append-only evidence ledger and source hash before completion.
    for (const auto& task : officeRuntime.boss2().tasks())
    {
        if (task.assignee == MemberId::Boss3Research && task.status == TaskStatus::Approved
            && task.learningMaterialId.isNotEmpty() && task.researchEvidenceId.isNotEmpty())
        {
            EvidenceReviewStatus reviewStatus = EvidenceReviewStatus::Unreviewed;
            juce::String reviewNote, integrity;
            if (officeRuntime.evidenceLedger().latestReviewStatus(task.researchEvidenceId, reviewStatus, reviewNote)
                && reviewStatus == EvidenceReviewStatus::Accepted
                && officeRuntime.evidenceLedger().verifySourceIntegrity(task.researchEvidenceId, integrity))
            {
                const auto materials = officeRuntime.learningSystem().materials();
                for (const auto& material : materials)
                    if (material.id == task.learningMaterialId && !material.deepResearchComplete)
                    {
                        juce::String recoveryError;
                        officeRuntime.learningSystem().completeResearch(material.id,
                            task.latestReport, true, recoveryError);
                        break;
                    }
            }
        }
    }

    for (const auto& task : officeRuntime.boss2().tasks())
    {
        if (task.assignee != MemberId::Boss3Research || task.status != TaskStatus::AwaitingReview
            || !task.title.startsWith("[MV:"))
            continue;
        const int close = task.title.indexOf("]");
        if (close <= 4) continue;
        const auto materialId = task.title.substring(4, close);
        if (task.researchEvidenceId.isNotEmpty())
        {
            selectedTaskId = task.taskId;
            pendingEvidenceTaskId = task.taskId;
            pendingEvidenceMaterialId = task.learningMaterialId;
            evidenceIdEditor.setText(task.researchEvidenceId, juce::dontSendNotification);
            learningStatusLabel.setText("Recovered BOSS-3 evidence for explicit BOSS-2 review: " + task.researchEvidenceId,
                                        juce::dontSendNotification);
        }
        else if (activeLearningTaskId.isEmpty())
        {
            activeLearningTaskId = task.taskId;
            activeLearningMaterialId = materialId;
            selectedTaskId = task.taskId;
            learningStatusLabel.setText("Recovered pending BOSS-3 research task. Waiting for its report/evidence capture.",
                                        juce::dontSendNotification);
        }
    }
    refreshTasks();
    startTimerHz(2);
}

void OfficeWorkspaceComponent::refreshTasks()
{
    const auto previous = selectedTaskId;
    taskChoice.clear(juce::dontSendNotification);
    const auto& tasks = officeRuntime.boss2().tasks();
    int selectedId = 0;
    for (size_t i = 0; i < tasks.size(); ++i)
    {
        const auto& task = tasks[i];
        const int itemId = static_cast<int>(i + 1);
        taskChoice.addItem(task.title + "  •  " + statusName(task.status), itemId);
        if (task.taskId == previous)
            selectedId = itemId;
    }
    if (selectedId == 0 && !tasks.empty())
    {
        selectedId = static_cast<int>(tasks.size());
        selectedTaskId = tasks.back().taskId;
    }
    taskChoice.setSelectedId(selectedId, juce::dontSendNotification);

    const auto& coordinator = officeRuntime.coordinator();
    const auto awaitingReview = officeRuntime.boss2().taskCountByStatus(TaskStatus::AwaitingReview);
    officeStatusLabel.setText(
        "BOSS-1 " + juce::String(static_cast<juce::int64>(coordinator.boss1().completedCommandCount()))
        + " done  |  BOSS-3 " + juce::String(static_cast<juce::int64>(coordinator.boss3().completedCommandCount()))
        + " done  |  CHAMBER " + juce::String(static_cast<juce::int64>(coordinator.assistant().completedCommandCount()))
        + " done  |  BOSS-2 review queue " + juce::String(static_cast<juce::int64>(awaitingReview))
        + "  |  decisions " + juce::String(static_cast<juce::int64>(officeRuntime.boss2().decisionCount())),
        juce::dontSendNotification);
    refreshSelectedTask();
}

void OfficeWorkspaceComponent::refreshSelectedTask()
{
    const auto* task = officeRuntime.boss2().findTask(selectedTaskId);
    if (task == nullptr)
    {
        taskReport.setText("No task selected. Create a task and BOSS-2 will dispatch it to an Office member.",
                           juce::dontSendNotification);
        statusButton.setEnabled(false);
        approveButton.setEnabled(false);
        approveEvidenceButton.setEnabled(false);
        reviseButton.setEnabled(false);
        return;
    }
    juce::String report;
    report << "TASK: " << task->title << "\n"
           << "ASSIGNEE: " << getMemberDescriptors()[static_cast<size_t>(task->assignee)].displayName << "\n"
           << "STATUS: " << statusName(task->status) << "\n"
           << "PRIORITY: " << static_cast<int>(task->priority) << "\n"
           << "INSTRUCTIONS:\n" << task->instructions << "\n\n"
           << "LATEST REPORT:\n"
           << (task->latestReport.isNotEmpty() ? task->latestReport : "No report received yet.") << "\n"
           << "REVIEW NOTE: " << task->reviewNote << "\n"
           << "FAILURE: " << task->failureReason;
    taskReport.setText(report, juce::dontSendNotification);
    const bool awaiting = task->status == TaskStatus::AwaitingReview;
    statusButton.setEnabled(task->status == TaskStatus::Dispatched || task->status == TaskStatus::NeedsRevision);
    const bool researchTask = task->assignee == MemberId::Boss3Research;
    approveButton.setEnabled(awaiting && !researchTask);
    approveEvidenceButton.setEnabled(awaiting && researchTask && task->researchEvidenceId.isNotEmpty());
    if (researchTask && task->researchEvidenceId.isNotEmpty())
        evidenceIdEditor.setText(task->researchEvidenceId, juce::dontSendNotification);
    reviseButton.setEnabled(awaiting);
}

void OfficeWorkspaceComponent::refreshLearning()
{
    const auto items = officeRuntime.learningSystem().materials();
    const auto pending = officeRuntime.learningSystem().pendingResearchIds();
    int done = 0; for (const auto& item : items) if (item.deepResearchComplete) ++done;
    const bool running = officeRuntime.learningSystem().researchState() == ResearchQueueState::Running;
    learningStatusLabel.setText("MUSIC VIDYA • " + juce::String(items.size()) + " sources • " + juce::String(done)
        + " researched • " + juce::String(pending.size()) + " waiting • " + (running ? "QUEUE ON" : "QUEUE PAUSED"),
        juce::dontSendNotification);
    processResearchButton.setEnabled(running && activeLearningTaskId.isEmpty() && !pending.isEmpty());
}

void OfficeWorkspaceComponent::processNextResearchItem()
{
    if (activeLearningTaskId.isNotEmpty()) return;
    LearningMaterial item;
    if (!officeRuntime.learningSystem().claimNextResearchItem(item)) { refreshLearning(); return; }
    const auto file = juce::File(item.path);
    juce::String command;
    if (item.kind == LearningMaterialKind::Pdf)
        command = "PDF|" + file.getFullPathName() + "|" + file.getSiblingFile(item.id + "-extracted.txt").getFullPathName();
    else if (item.kind == LearningMaterialKind::Audio)
    {
        if (whisperModelFile.existsAsFile()) command = "TRANSCRIBE|" + file.getFullPathName() + "|" + whisperModelFile.getFullPathName() + "|" + file.getSiblingFile(item.id + "-transcript.txt").getFullPathName();
        else command = "ANALYSE_AUDIO|" + file.getFullPathName();
    }
    else if (item.kind == LearningMaterialKind::Text) command = "TEXT|" + file.getFullPathName();
    else if (item.kind == LearningMaterialKind::Midi) command = "MIDI|" + file.getFullPathName();
    else if (item.kind == LearningMaterialKind::Document) command = "DOCUMENT|" + file.getFullPathName() + "|" + file.getSiblingFile(item.id + "-extracted.txt").getFullPathName();
    else if (item.kind == LearningMaterialKind::Image) command = "OCR|" + file.getFullPathName() + "|" + file.getSiblingFile(item.id + "-ocr.txt").getFullPathName();
    else { juce::String error; officeRuntime.learningSystem().failResearch(item.id, "No configured local extractor for this file type.", error); refreshLearning(); return; }
    activeLearningMaterialId = item.id;
    activeLearningTaskId = officeRuntime.boss2().delegateTask(MemberId::Boss3Research, "[MV:" + item.id + "] " + item.fileName, command, TaskPriority::High);
    if (activeLearningTaskId.isEmpty()) { juce::String error; officeRuntime.learningSystem().failResearch(item.id, "BOSS-2 dispatch failed.", error); activeLearningMaterialId.clear(); }
    refreshLearning();
}

void OfficeWorkspaceComponent::timerCallback()
{
    if (activeLearningTaskId.isNotEmpty())
    {
        const auto* task = officeRuntime.boss2().findTask(activeLearningTaskId);
        if (task != nullptr && task->status == TaskStatus::AwaitingReview)
        {
            if (task->researchEvidenceId.isNotEmpty())
            {
                selectedTaskId = activeLearningTaskId;
                pendingEvidenceTaskId = activeLearningTaskId;
                pendingEvidenceMaterialId = task->learningMaterialId;
                evidenceIdEditor.setText(task->researchEvidenceId, juce::dontSendNotification);
                learningStatusLabel.setText("Recovered evidence is awaiting explicit BOSS-2 review: "
                    + task->researchEvidenceId, juce::dontSendNotification);
                activeLearningTaskId.clear();
                activeLearningMaterialId.clear();
                refreshTasks();
                return;
            }
            const auto report = task->latestReport;
            if (report.containsIgnoreCase(" succeeded:"))
            {
                juce::String evidenceError;
                ResearchEvidenceRecord evidenceRecord;
                juce::File originalSource;
                for (const auto& material : officeRuntime.learningSystem().materials())
                    if (material.id == activeLearningMaterialId)
                        originalSource = juce::File(material.path);

                const bool captured = originalSource.existsAsFile()
                    && officeRuntime.evidenceLedger().recordSource(originalSource,
                        originalSource.getFileExtension().trimCharactersAtStart("."),
                        "BOSS-3 local extraction; report captured for explicit BOSS-2 review",
                        report, "Automated local extraction is provisional; musical authenticity and interpretation require expert review.",
                        &evidenceRecord);
                if (captured)
                {
                    evidenceIdEditor.setText(evidenceRecord.evidenceId, juce::dontSendNotification);
                    if (!officeRuntime.boss2().attachResearchEvidence(activeLearningTaskId,
                            evidenceRecord.evidenceId, activeLearningMaterialId))
                    {
                        learningStatusLabel.setText("Evidence was captured but task linkage failed. It is NOT ready for approval; retry or inspect the ledger.",
                                                    juce::dontSendNotification);
                    }
                    else
                    {
                        pendingEvidenceTaskId = activeLearningTaskId;
                        pendingEvidenceMaterialId = activeLearningMaterialId;
                        learningStatusLabel.setText(
                            "Evidence captured: " + evidenceRecord.evidenceId
                            + ". Awaiting your explicit BOSS-2 review; no automatic approval was performed.",
                            juce::dontSendNotification);
                    }
                }
                else
                {
                    const auto error = "Could not capture source evidence: " + originalSource.getFullPathName();
                    officeRuntime.boss2().reviewTask(activeLearningTaskId, false, error);
                    juce::String ignored;
                    officeRuntime.learningSystem().failResearch(activeLearningMaterialId, error, ignored);
                    learningStatusLabel.setText(error, juce::dontSendNotification);
                }
            }
            else
            {
                officeRuntime.boss2().reviewTask(activeLearningTaskId, false, "BOSS-3 extraction failed; configure local tools and retry.");
                juce::String error; officeRuntime.learningSystem().failResearch(activeLearningMaterialId, report, error);
                learningStatusLabel.setText("BOSS-3 extraction failed; inspect the task report.", juce::dontSendNotification);
            }
            activeLearningTaskId.clear(); activeLearningMaterialId.clear(); refreshLearning();
        }
    }
    refreshTasks();
}

void OfficeWorkspaceComponent::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour(Theme::panelRaised);
    g.fillRoundedRectangle(area, 10.0f);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(area.reduced(0.5f), 10.0f, 1.0f);
    g.setColour(Theme::sky);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    g.drawText("BOSS OFFICE  /  CENTRAL COMMAND & REVIEW", getLocalBounds().reduced(14).removeFromTop(24),
               juce::Justification::centredLeft);
}

void OfficeWorkspaceComponent::resized()
{
    auto area = getLocalBounds().reduced(14);
    area.removeFromTop(30);
    statusLabel.setBounds(area.removeFromTop(24));
    officeStatusLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(5);
    auto assignment = area.removeFromTop(34);
    assigneeChoice.setBounds(assignment.removeFromLeft(210));
    assignment.removeFromLeft(8);
    priorityChoice.setBounds(assignment.removeFromLeft(120));
    assignment.removeFromLeft(8);
    taskTitle.setBounds(assignment);
    area.removeFromTop(6);
    auto action = area.removeFromTop(32);
    delegateButton.setBounds(action.removeFromLeft(150));
    action.removeFromLeft(6);
    refreshButton.setBounds(action.removeFromLeft(90));
    area.removeFromTop(8);
    taskInstructions.setBounds(area.removeFromTop(100));
    area.removeFromTop(8);
    taskChoice.setBounds(area.removeFromTop(30));
    area.removeFromTop(6);
    taskReport.setBounds(area.removeFromTop(juce::jmax(70, area.getHeight() - 270)));
    area.removeFromTop(6);
    reviewNote.setBounds(area.removeFromTop(30));
    area.removeFromTop(5);
    evidenceIdEditor.setBounds(area.removeFromTop(28));
    area.removeFromTop(5);
    auto review = area.removeFromTop(32);
    statusButton.setBounds(review.removeFromLeft(104));
    review.removeFromLeft(5);
    approveButton.setBounds(review.removeFromLeft(82));
    review.removeFromLeft(5);
    reviseButton.setBounds(review.removeFromLeft(150));
    review.removeFromLeft(5);
    approveEvidenceButton.setBounds(review);
    area.removeFromTop(5);
    auto learning = area.removeFromTop(30);
    learningCategory.setBounds(learning.removeFromLeft(180)); learning.removeFromLeft(5);
    addMaterialButton.setBounds(learning.removeFromLeft(110)); learning.removeFromLeft(5);
    researchToggleButton.setBounds(learning.removeFromLeft(110)); learning.removeFromLeft(5);
    processResearchButton.setBounds(learning.removeFromLeft(110)); learning.removeFromLeft(5);
    chooseWhisperModelButton.setBounds(learning.removeFromLeft(130));
    area.removeFromTop(3); learningStatusLabel.setBounds(area.removeFromTop(22));
    area.removeFromTop(4);
    auto presets = area.removeFromTop(30);
    presetStyleChoice.setBounds(presets.removeFromLeft(170)); presets.removeFromLeft(5);
    presetFamilyChoice.setBounds(presets.removeFromLeft(145)); presets.removeFromLeft(5);
    buildPresetButton.setBounds(presets.removeFromLeft(112)); presets.removeFromLeft(5);
    approvePresetButton.setBounds(presets.removeFromLeft(132));
    area.removeFromTop(2);
    presetStatusLabel.setBounds(area.removeFromTop(22));
}
}
