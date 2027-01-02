#include "OfficeWorkspaceComponent.h"
#include "../UI/Theme.h"
#include "Future/OfficeAdvancedServices.h"
#include "Future/MusicVidyaCreativeWorkspaceComponent.h"

namespace mbp::office
{
namespace
{
class MusicVidyaCreativeWindow final : public juce::DocumentWindow
{
public:
    MusicVidyaCreativeWindow()
        : DocumentWindow("PRO VIDYA — Knowledge Library & Creative Studio",
                         Theme::panel, juce::DocumentWindow::closeButton) {}
    void closeButtonPressed() override { setVisible(false); }
};
}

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

    const auto learningCategories = officeRuntime.learningSystem().categories();
    for (int i = 0; i < learningCategories.size(); ++i)
        learningCategory.addItem(learningCategories.getReference(i).label, i + 1);
    if (!learningCategories.isEmpty()) learningCategory.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(learningCategory);
    newCategoryName.setMultiLine(false);
    newCategoryName.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    newCategoryName.setColour(juce::TextEditor::textColourId, Theme::ice);
    newCategoryName.setTextToShowWhenEmpty("New Music Vidya category", Theme::muted);
    addAndMakeVisible(newCategoryName);
    createCategoryButton.onClick = [this]
    {
        LearningCategory created;
        juce::String error;
        if (!officeRuntime.learningSystem().createCategory(newCategoryName.getText(), created, error))
        {
            learningStatusLabel.setText("Category creation failed: " + error, juce::dontSendNotification);
            return;
        }
        const auto categories = officeRuntime.learningSystem().categories();
        learningCategory.clear(juce::dontSendNotification);
        int selectedId = 0;
        for (int i = 0; i < categories.size(); ++i)
        {
            const int itemId = i + 1;
            learningCategory.addItem(categories.getReference(i).label, itemId);
            if (categories.getReference(i).id == created.id) selectedId = itemId;
        }
        learningCategory.setSelectedId(selectedId, juce::dontSendNotification);
        newCategoryName.clear();
        learningStatusLabel.setText("Created category: " + created.label, juce::dontSendNotification);
        refreshLearning();
    };
    addAndMakeVisible(createCategoryButton);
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
    const auto officeSettings = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio").getChildFile("Office");
    officeSettings.createDirectory();
    const auto whisperPathFile = officeSettings.getChildFile("whisper-model-path.txt");
    if (whisperPathFile.existsAsFile())
    {
        const juce::File savedModel(whisperPathFile.loadFileAsString().trim());
        if (savedModel.existsAsFile()) whisperModelFile = savedModel;
    }
    chooseWhisperModelButton.onClick = [this, whisperPathFile]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Choose local whisper.cpp model", whisperModelFile, "*.bin");
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, whisperPathFile](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();
                if (!file.existsAsFile()) return;
                whisperModelFile = file;
                if (!whisperPathFile.replaceWithText(file.getFullPathName()))
                    learningStatusLabel.setText("Whisper model selected, but its path could not be persisted.", juce::dontSendNotification);
                else
                    learningStatusLabel.setText("Whisper model saved: " + file.getFileName(), juce::dontSendNotification);
            });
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
        .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio")
        .getChildFile("Office").getChildFile("ApprovedMusicPresets");
    presetProposalName.setMultiLine(false);
    presetProposalName.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    presetProposalName.setColour(juce::TextEditor::textColourId, Theme::ice);
    presetProposalName.setTextToShowWhenEmpty("Proposal name", Theme::muted);
    addAndMakeVisible(presetProposalName);
    presetSourceChoice.onChange = [this]
    {
        submitPresetButton.setEnabled(pendingPreset.getDynamicObject() != nullptr
            && presetSourceChoice.getSelectedId() > 0);
    };
    presetProposalChoice.onChange = [this]
    {
        const int index = presetProposalChoice.getSelectedId() - 1;
        if (index < 0 || index >= presetProposalIds.size()) { pendingProposalId.clear(); return; }
        pendingProposalId = presetProposalIds[index];
        for (const auto& proposal : officeRuntime.learningSystem().proposals())
            if (proposal.id == pendingProposalId)
            {
                pendingPreset = juce::JSON::parse(proposal.summary);
                presetProposalName.setText(proposal.name, juce::dontSendNotification);
                validatePresetButton.setEnabled(!proposal.validatedByBoss2);
                approvePresetButton.setEnabled(proposal.validatedByBoss2 && !proposal.approvedByUser);
                presetStatusLabel.setText("Proposal: " + proposal.name
                    + (proposal.approvedByUser ? " • APPROVED"
                       : (proposal.validatedByBoss2 ? " • BOSS-2 VALIDATED" : " • AWAITING BOSS-2")),
                    juce::dontSendNotification);
                break;
            }
    };
    addAndMakeVisible(presetSourceChoice);
    addAndMakeVisible(presetProposalChoice);
    submitPresetButton.setEnabled(false);
    validatePresetButton.setEnabled(false);
    approvePresetButton.setEnabled(false);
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
        presetProposalName.setText(profile.displayName, juce::dontSendNotification);
        pendingProposalId.clear();
        submitPresetButton.setEnabled(presetSourceChoice.getSelectedId() > 0);
        validatePresetButton.setEnabled(false);
        approvePresetButton.setEnabled(false);
        presetStatusLabel.setText("DRAFT: " + profile.displayName + " / " + profile.family
            + " / " + juce::String(profile.bpmMin, 0) + "-" + juce::String(profile.bpmMax, 0)
            + " BPM. Select a researched source and submit for BOSS-2 review.", juce::dontSendNotification);
    };
    submitPresetButton.onClick = [this]
    {
        const int sourceIndex = presetSourceChoice.getSelectedId() - 1;
        if (pendingPreset.isVoid() || sourceIndex < 0 || sourceIndex >= presetSourceMaterialIds.size())
        {
            presetStatusLabel.setText("A completed Music Vidya research source is required.", juce::dontSendNotification);
            return;
        }
        const auto sourceId = presetSourceMaterialIds[sourceIndex];
        LearningMaterial source;
        bool found = false;
        for (const auto& item : officeRuntime.learningSystem().materials())
            if (item.id == sourceId) { source = item; found = true; break; }
        if (!found || !source.deepResearchComplete)
        {
            presetStatusLabel.setText("Selected source has not completed research.", juce::dontSendNotification);
            return;
        }
        PresetProposal proposal;
        proposal.name = presetProposalName.getText().trim();
        proposal.categoryId = source.categoryId;
        proposal.summary = juce::JSON::toString(pendingPreset, true);
        proposal.sourceMaterialIds.add(sourceId);
        juce::String error;
        if (!officeRuntime.learningSystem().submitPresetProposal(proposal, error))
        {
            presetStatusLabel.setText("Proposal rejected: " + error, juce::dontSendNotification);
            return;
        }
        refreshLearning();
        const auto proposals = officeRuntime.learningSystem().proposals();
        pendingProposalId = proposals.isEmpty() ? juce::String() : proposals.getLast().id;
        for (int i = 0; i < presetProposalIds.size(); ++i)
            if (presetProposalIds[i] == pendingProposalId)
                presetProposalChoice.setSelectedId(i + 1, juce::dontSendNotification);
        validatePresetButton.setEnabled(pendingProposalId.isNotEmpty());
        presetStatusLabel.setText("Submitted to Music Vidya. Awaiting BOSS-2 validation.", juce::dontSendNotification);
    };
    validatePresetButton.onClick = [this]
    {
        if (pendingProposalId.isEmpty()) return;
        PresetProposal proposal;
        bool found = false;
        for (const auto& item : officeRuntime.learningSystem().proposals())
            if (item.id == pendingProposalId) { proposal = item; found = true; break; }
        if (!found) { presetStatusLabel.setText("Proposal no longer exists.", juce::dontSendNotification); return; }
        const auto boss2Profile = officeRuntime.boss2().buildMusicPresetFor(proposal.summary);
        if (boss2Profile.displayName.isEmpty())
        {
            presetStatusLabel.setText("BOSS-2 rule validation could not build a profile.", juce::dontSendNotification);
            return;
        }
        juce::String review, error;
        if (!officeRuntime.learningSystem().validatePresetProposal(pendingProposalId, true, review, error))
        {
            presetStatusLabel.setText("BOSS-2 validation failed: " + error, juce::dontSendNotification);
            return;
        }
        if (auto* object = pendingPreset.getDynamicObject())
        {
            object->setProperty("boss2ReviewProfile", boss2Profile.toVar());
            object->setProperty("boss2RuleCatalog", officeRuntime.boss2().exportMusicRuleCatalog());
            object->setProperty("boss2Validation", "BOSS2_RULE_ENGINE_PROFILE_AND_RESEARCH_EVIDENCE_CHECKED");
        }
        approvePresetButton.setEnabled(true);
        validatePresetButton.setEnabled(false);
        refreshLearning();
        presetStatusLabel.setText(review + " User approval is now required; regional authenticity remains unverified.", juce::dontSendNotification);
    };
    approvePresetButton.onClick = [this]
    {
        if (pendingPreset.isVoid() || pendingProposalId.isEmpty()) return;
        juce::String error;
        if (!officeRuntime.learningSystem().approvePresetProposal(pendingProposalId, true, error))
        {
            presetStatusLabel.setText("User approval failed: " + error, juce::dontSendNotification);
            return;
        }
        if (!approvedPresetDirectory.createDirectory().wasOk() && !approvedPresetDirectory.isDirectory())
        {
            presetStatusLabel.setText("Proposal approved, but approved-preset folder could not be created.", juce::dontSendNotification);
            return;
        }
        auto approved = pendingPreset;
        if (auto* object = approved.getDynamicObject())
        {
            object->setProperty("proposalId", pendingProposalId);
            object->setProperty("approvalStatus", "boss2-validated-user-approved-artist-review-pending");
            object->setProperty("approvedBy", "local-user");
            object->setProperty("approvedAt", juce::Time::getCurrentTime().toISO8601(true));
            object->setProperty("regionalAuthenticity", "NOT_VERIFIED_ARTIST_REVIEW_REQUIRED");
        }
        auto safeId = pendingProposalId.replaceCharacter('/', '_').replaceCharacter('\\', '_').replaceCharacter(':', '_');
        const auto file = approvedPresetDirectory.getChildFile(safeId + ".json");
        if (file.replaceWithText(juce::JSON::toString(approved, true)))
        {
            pendingPreset = approved;
            approvePresetButton.setEnabled(false);
            presetStatusLabel.setText("BOSS-2 validated and user-approved. Artist authenticity review remains pending.", juce::dontSendNotification);
        }
        else presetStatusLabel.setText("Proposal approved in Music Vidya, but JSON export failed.", juce::dontSendNotification);
    };
    for (auto* button : { &buildPresetButton, &submitPresetButton, &validatePresetButton, &approvePresetButton })
        addAndMakeVisible(*button);
    presetStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    presetStatusLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(presetStatusLabel);

    creativeLibraryButton.onClick = [this]
    {
        if (creativeLibraryWindow == nullptr)
        {
            creativeLibraryWindow = std::make_unique<MusicVidyaCreativeWindow>();
            creativeLibraryWindow->setUsingNativeTitleBar(true);
            creativeLibraryWindow->setResizable(true, true);
            creativeLibraryWindow->setContentOwned(new MusicVidyaCreativeWorkspaceComponent(officeRuntime), true);
            creativeLibraryWindow->centreWithSize(1040, 720);
        }
        creativeLibraryWindow->setVisible(true);
        creativeLibraryWindow->toFront(true);
    };
    addAndMakeVisible(creativeLibraryButton);

    createBackupButton.onClick = [this]
    {
        const auto workspace = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio").getChildFile("Office");
        const auto backupRoot = workspace.getSiblingFile("Office Backups");
        if (!backupRoot.createDirectory() && !backupRoot.isDirectory())
        {
            backupStatusLabel.setText("Could not create Office Backups folder.", juce::dontSendNotification);
            return;
        }
        const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
        const auto destination = backupRoot.getChildFile("Office-" + stamp);
        juce::String report;
        const bool ok = OfficeWorkspaceBackup::create(workspace, destination, report);
        backupStatusLabel.setText(report, juce::dontSendNotification);
        backupStatusLabel.setColour(juce::Label::textColourId, ok ? Theme::success : Theme::warning);
    };
    restoreBackupButton.onClick = [this]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Select verified Office backup folder",
            juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio").getChildFile("Office Backups"),
            "*");
        juce::Component::SafePointer<OfficeWorkspaceComponent> safeThis(this);
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto backup = chooser.getResult();
                if (!backup.isDirectory()) return;
                const auto parent = backup.getParentDirectory().getParentDirectory();
                const auto destination = parent.getChildFile("Office-Restored-" +
                    juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S"));
                juce::String report;
                const bool ok = OfficeWorkspaceBackup::restore(backup, destination, report);
                safeThis->backupStatusLabel.setText(report, juce::dontSendNotification);
                safeThis->backupStatusLabel.setColour(juce::Label::textColourId, ok ? Theme::success : Theme::warning);
            });
    };
    addAndMakeVisible(createBackupButton);
    addAndMakeVisible(restoreBackupButton);
    backupStatusLabel.setColour(juce::Label::textColourId, Theme::muted);
    backupStatusLabel.setFont(juce::Font(10.0f));
    addAndMakeVisible(backupStatusLabel);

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
        if (officeRuntime.boss2().reviewTask(selectedTaskId, false, note))
            statusLabel.setText("Revision instructions returned by BOSS-2.", juce::dontSendNotification);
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
            statusLabel.setText("BOSS-2 verified source integrity and approved the BOSS-3 report.",
                                juce::dontSendNotification);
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
    approveEvidenceButton.setEnabled(awaiting && researchTask);
    reviseButton.setEnabled(awaiting);
}

void OfficeWorkspaceComponent::refreshLearning()
{
    const auto items = officeRuntime.learningSystem().materials();
    const auto pending = officeRuntime.learningSystem().pendingResearchIds();
    int done = 0; for (const auto& item : items) if (item.deepResearchComplete) ++done;
    const bool running = officeRuntime.learningSystem().researchState() == ResearchQueueState::Running;
    presetSourceChoice.clear(juce::dontSendNotification);
    presetSourceMaterialIds.clear();
    for (const auto& item : items)
        if (item.deepResearchComplete)
        {
            presetSourceMaterialIds.add(item.id);
            presetSourceChoice.addItem(item.fileName + " • " + item.categoryId, presetSourceMaterialIds.size());
        }
    if (presetSourceChoice.getSelectedId() <= 0 && !presetSourceMaterialIds.isEmpty())
        presetSourceChoice.setSelectedId(1, juce::dontSendNotification);
    submitPresetButton.setEnabled(pendingPreset.getDynamicObject() != nullptr
        && presetSourceChoice.getSelectedId() > 0);
    const auto previousProposalId = pendingProposalId;
    presetProposalChoice.clear(juce::dontSendNotification);
    presetProposalIds.clear();
    int selectedProposalItem = 0;
    for (const auto& proposal : officeRuntime.learningSystem().proposals())
    {
        presetProposalIds.add(proposal.id);
        const auto state = proposal.approvedByUser ? "APPROVED"
            : (proposal.validatedByBoss2 ? "VALIDATED" : "REVIEW");
        presetProposalChoice.addItem(proposal.name + " • " + state, presetProposalIds.size());
        if (proposal.id == previousProposalId) selectedProposalItem = presetProposalIds.size();
    }
    if (selectedProposalItem > 0)
        presetProposalChoice.setSelectedId(selectedProposalItem, juce::dontSendNotification);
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
                        "BOSS-3 local extraction; report captured for BOSS-2 review",
                        report, "Automated local extraction is provisional; musical authenticity and interpretation require expert review.",
                        &evidenceRecord);
                if (captured)
                    evidenceIdEditor.setText(evidenceRecord.evidenceId, juce::dontSendNotification);

                const bool accepted = captured && officeRuntime.boss2().reviewTaskWithEvidence(
                    activeLearningTaskId, evidenceRecord.evidenceId, true,
                    "BOSS-2 reviewed BOSS-3 local extraction; source SHA-256 and byte size verified.");
                juce::String error;
                bool researchSaved = false;
                int importedCandidates = 0;
                if (accepted)
                {
                    researchSaved = officeRuntime.learningSystem().completeResearch(activeLearningMaterialId, report, error);
                    if (researchSaved)
                    {
                        LearningMaterial completedMaterial;
                        for (const auto& material : officeRuntime.learningSystem().materials())
                            if (material.id == activeLearningMaterialId) { completedMaterial = material; break; }
                        juce::File extractedFile;
                        if (completedMaterial.kind == LearningMaterialKind::Pdf)
                            extractedFile = originalSource.getSiblingFile(activeLearningMaterialId + "-extracted.txt");
                        else if (completedMaterial.kind == LearningMaterialKind::Document)
                            extractedFile = originalSource.getSiblingFile(activeLearningMaterialId + "-extracted.txt");
                        else if (completedMaterial.kind == LearningMaterialKind::Image)
                            extractedFile = originalSource.getSiblingFile(activeLearningMaterialId + "-ocr.txt");
                        else if (completedMaterial.kind == LearningMaterialKind::Audio)
                            extractedFile = originalSource.getSiblingFile(activeLearningMaterialId + "-transcript.txt");
                        else if (completedMaterial.kind == LearningMaterialKind::Text)
                            extractedFile = originalSource;
                        const auto extracted = extractedFile.existsAsFile()
                            ? extractedFile.loadFileAsString()
                            : report.fromFirstOccurrenceOf(" succeeded: ", false, false).substring(0, 16000);
                        if (extracted.isNotEmpty())
                        {
                            juce::String importError;
                            const auto listName = completedMaterial.categoryId.isNotEmpty()
                                ? completedMaterial.categoryId : "Unsorted Research";
                            const auto sourceType = completedMaterial.kind == LearningMaterialKind::Pdf ? "pdf"
                                : (completedMaterial.kind == LearningMaterialKind::Audio ? "Audio analysis / transcript"
                                : completedMaterial.extension);
                            importedCandidates = officeRuntime.creativeLibrary().importExtractedText(
                                "Research Inbox", listName, completedMaterial.id, sourceType, extracted, importError);
                            if (importedCandidates == 0 && importError.isNotEmpty())
                                juce::Logger::writeToLog("Music Vidya candidate import: " + importError);
                        }
                    }
                }
                else
                    evidenceError = captured ? "BOSS-2 evidence review rejected the report."
                                             : "Could not capture source evidence: " + originalSource.getFullPathName();
                learningStatusLabel.setText(accepted && researchSaved
                    ? "BOSS-2 approved source evidence " + evidenceRecord.evidenceId
                        + ". " + juce::String(importedCandidates) + " provisional knowledge passages added to Research Inbox."
                    : (accepted ? "Research report could not be persisted: " + error : evidenceError),
                    juce::dontSendNotification);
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
    statusLabel.setBounds(area.removeFromTop(26));
    area.removeFromTop(6);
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
    taskInstructions.setBounds(area.removeFromTop(76));
    area.removeFromTop(8);
    taskChoice.setBounds(area.removeFromTop(30));
    area.removeFromTop(6);
    taskReport.setBounds(area.removeFromTop(juce::jmax(48, area.getHeight() - 340)));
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
    area.removeFromTop(4);
    auto categoryRow = area.removeFromTop(28);
    newCategoryName.setBounds(categoryRow.removeFromLeft(220)); categoryRow.removeFromLeft(6);
    createCategoryButton.setBounds(categoryRow.removeFromLeft(140));
    area.removeFromTop(3); learningStatusLabel.setBounds(area.removeFromTop(22));
    area.removeFromTop(4);
    auto presets = area.removeFromTop(30);
    presetStyleChoice.setBounds(presets.removeFromLeft(150)); presets.removeFromLeft(4);
    presetFamilyChoice.setBounds(presets.removeFromLeft(125)); presets.removeFromLeft(4);
    buildPresetButton.setBounds(presets.removeFromLeft(100)); presets.removeFromLeft(4);
    presetSourceChoice.setBounds(presets.removeFromLeft(180)); presets.removeFromLeft(4);
    submitPresetButton.setBounds(presets.removeFromLeft(112));
    area.removeFromTop(3);
    auto proposalRow = area.removeFromTop(28);
    presetProposalName.setBounds(proposalRow.removeFromLeft(150)); proposalRow.removeFromLeft(4);
    presetProposalChoice.setBounds(proposalRow.removeFromLeft(200)); proposalRow.removeFromLeft(4);
    validatePresetButton.setBounds(proposalRow.removeFromLeft(125)); proposalRow.removeFromLeft(4);
    approvePresetButton.setBounds(proposalRow.removeFromLeft(115));
    area.removeFromTop(2);
    presetStatusLabel.setBounds(area.removeFromTop(22));
    area.removeFromTop(3);
    auto backupRow = area.removeFromTop(28);
    creativeLibraryButton.setBounds(backupRow.removeFromLeft(145)); backupRow.removeFromLeft(5);
    createBackupButton.setBounds(backupRow.removeFromLeft(145)); backupRow.removeFromLeft(5);
    restoreBackupButton.setBounds(backupRow.removeFromLeft(165)); backupRow.removeFromLeft(6);
    backupStatusLabel.setBounds(backupRow);
}
}
