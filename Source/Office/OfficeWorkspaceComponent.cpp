#include "OfficeWorkspaceComponent.h"
#include "../UI/Theme.h"
#include "Future/OfficeAdvancedServices.h"
#include "Future/RegionalArtistValidation.h"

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

    rhythmDataDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("MadBoyPrakash").getChildFile("RegionalRhythm");
    rhythmDataDirectory.createDirectory();
    const auto savedBolModel = rhythmDataDirectory.getChildFile("tabla-bol-model.json");
    if (savedBolModel.existsAsFile()) { juce::String loadReport; if (tablaBolModel.load(savedBolModel, loadReport)) rhythmStatusLabel.setText(loadReport, juce::dontSendNotification); }
    const auto savedTalaRefs = rhythmDataDirectory.getChildFile("named-tala-references.json");
    if (savedTalaRefs.existsAsFile()) { juce::String loadReport; namedTalaLibrary.importReferenceFile(savedTalaRefs, loadReport); }
    trainTablaButton.onClick = [this]
    {
        rhythmFileChooser = std::make_unique<juce::FileChooser>("Choose labelled tabla audio manifest (JSON)", juce::File(), "*.json");
        rhythmFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto manifest = chooser.getResult(); if (!manifest.existsAsFile()) return;
                juce::String report;
                if (tablaBolModel.trainFromLabelledManifest(manifest, report))
                {
                    juce::String saveReport;
                    if (tablaBolModel.save(rhythmDataDirectory.getChildFile("tabla-bol-model.json"), saveReport)) report << "\n" << saveReport;
                    else report << "\nSave failed: " << saveReport;
                }
                rhythmStatusLabel.setText(report, juce::dontSendNotification);
            });
    };
    classifyTablaButton.onClick = [this]
    {
        rhythmFileChooser = std::make_unique<juce::FileChooser>("Choose tabla stroke audio to classify", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        rhythmFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto audio = chooser.getResult(); if (!audio.existsAsFile()) return;
                const auto result = tablaBolModel.classify(audio);
                rhythmStatusLabel.setText(result.accepted ? "BOL HYPOTHESIS: " + result.bol + " | confidence " + juce::String(result.confidence, 2) + " | " + result.status : "NO BOL ASSERTED | " + result.status, juce::dontSendNotification);
            });
    };
    importTalaButton.onClick = [this]
    {
        rhythmFileChooser = std::make_unique<juce::FileChooser>("Import provenance-bearing named tala reference library", juce::File(), "*.json");
        rhythmFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult(); if (!file.existsAsFile()) return;
                juce::String report;
                if (namedTalaLibrary.importReferenceFile(file, report) && !file.copyFileTo(rhythmDataDirectory.getChildFile("named-tala-references.json"))) report << "\nCould not persist imported reference file.";
                rhythmStatusLabel.setText(report, juce::dontSendNotification);
            });
    };
    matchTalaButton.onClick = [this]
    {
        rhythmFileChooser = std::make_unique<juce::FileChooser>("Choose rhythm recording for named-tala reference matching", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        rhythmFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto audio = chooser.getResult(); if (!audio.existsAsFile()) return;
                AudioAnalysisResult analysis; juce::String report;
                if (!OfficeAudioAnalyzer::analyseAudioFile(audio, analysis, report))
                { rhythmStatusLabel.setText("Audio analysis failed: " + report, juce::dontSendNotification); return; }
                const auto match = namedTalaLibrary.match(analysis.beatAccentProfile);
                rhythmStatusLabel.setText(match.matched
                    ? "TALA REFERENCE HYPOTHESIS: " + match.talaName + " | " + juce::String(match.beatCount) + " beats | similarity " + juce::String(match.confidence, 2) + " | " + match.status
                    : "NO NAMED TALA MATCH | " + match.status, juce::dontSendNotification);
            });
    };
    addAndMakeVisible(matchTalaButton);
    addAndMakeVisible(trainTablaButton); addAndMakeVisible(classifyTablaButton); addAndMakeVisible(importTalaButton);
    rhythmStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    rhythmStatusLabel.setText("Tabla model: untrained. Import labelled samples to train; tala references are user-supplied.", juce::dontSendNotification);
    addAndMakeVisible(rhythmStatusLabel);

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
        approvePresetButton.setEnabled(false);
        validatePresetButton.setEnabled(true);
        presetStatusLabel.setText("DRAFT: " + profile.displayName + " / " + profile.family
            + " / " + juce::String(profile.bpmMin, 0) + "-" + juce::String(profile.bpmMax, 0)
            + " BPM. Artist review is optional; this is a technically validated template, not a cultural certification.", juce::dontSendNotification);
    };
    validatePresetButton.setEnabled(false);
    validatePresetButton.onClick = [this]
    {
        if (pendingPreset.isVoid() || pendingPreset.getDynamicObject() == nullptr)
            return;
        juce::String review;
        if (officeRuntime.boss2().validateMusicPreset(pendingPreset, review))
        {
            if (auto* object = pendingPreset.getDynamicObject())
            {
                object->setProperty("boss2ValidationStatus", "validated");
                object->setProperty("boss2ValidationReport", review);
                object->setProperty("boss2ValidatedAt", juce::Time::getCurrentTime().toISO8601(true));
            }
            approvePresetButton.setEnabled(true);
        }
        else
            approvePresetButton.setEnabled(false);
        presetStatusLabel.setText(review, juce::dontSendNotification);
    };
    importArtistReviewButton.onClick = [this]
    {
        if (pendingPreset.isVoid() || pendingPreset.getDynamicObject() == nullptr)
        {
            presetStatusLabel.setText("Build a regional preset before importing its artist review.", juce::dontSendNotification);
            return;
        }
        artistReviewChooser = std::make_unique<juce::FileChooser>(
            "Import Odia/Sambalpuri artist review packet (JSON)", juce::File(), "*.json");
        artistReviewChooser->launchAsync(juce::FileBrowserComponent::openMode
                                         | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();
                if (!file.existsAsFile()) return;
                if (file.getSize() <= 0 || file.getSize() > 2 * 1024 * 1024)
                {
                    presetStatusLabel.setText("Artist review packet must be a non-empty JSON file under 2 MB.", juce::dontSendNotification);
                    return;
                }
                const auto packet = juce::JSON::parse(file.loadFileAsString());
                juce::String review;
                if (!RegionalArtistValidation::validatePacket(packet, officeRuntime.evidenceLedger(), review))
                {
                    presetStatusLabel.setText("ARTIST REVIEW PACKET REJECTED: " + review, juce::dontSendNotification);
                    return;
                }
                const auto packetTradition = packet.getProperty("tradition", {}).toString().toLowerCase();
                const auto presetTradition = pendingPreset.getProperty("style", {}).toString().toLowerCase();
                if ((presetTradition == "odia" && packetTradition != "odia")
                    || (presetTradition == "sambalpuri_kosli" && packetTradition != "sambalpuri_kosli"))
                {
                    presetStatusLabel.setText("Artist review packet tradition does not match the selected preset.", juce::dontSendNotification);
                    return;
                }
                if (auto* object = pendingPreset.getDynamicObject())
                {
                    object->setProperty("artistReviewPacket", packet);
                    object->setProperty("artistReviewStatus", "ARTIST_REVIEW_RECORDED_EVIDENCE_INTEGRITY_VERIFIED");
                    object->setProperty("regionalAuthenticity", "HUMAN_REVIEW_PACKET_RECORDED_NOT_INDEPENDENTLY_CERTIFIED");
                    object->setProperty("artistReviewImportedAt", juce::Time::getCurrentTime().toISO8601(true));
                }
                presetStatusLabel.setText(review, juce::dontSendNotification);
            });
    };
    addAndMakeVisible(importArtistReviewButton);
    approvePresetButton.setEnabled(false);
    approvePresetButton.onClick = [this]
    {
        if (pendingPreset.isVoid() || pendingPreset.getDynamicObject() == nullptr
            || pendingPreset.getProperty("boss2ValidationStatus", {}).toString() != "validated")
            return;
        if (!approvedPresetDirectory.createDirectory().wasOk() && !approvedPresetDirectory.isDirectory())
        {
            presetStatusLabel.setText("Could not create the local approved-preset folder.", juce::dontSendNotification);
            return;
        }
        auto approved = pendingPreset;
        if (auto* object = approved.getDynamicObject())
        {
            object->setProperty("approvalStatus", "user-approved-technical-template");
            object->setProperty("userApprovalStatus", "approved");
            object->setProperty("approvedBy", "local-user");
            object->setProperty("approvedAt", juce::Time::getCurrentTime().toISO8601(true));
            if (object->getProperty("artistReviewStatus").toString()
                != "ARTIST_REVIEW_RECORDED_EVIDENCE_INTEGRITY_VERIFIED")
                object->setProperty("regionalAuthenticity", "NOT_CULTURALLY_CERTIFIED_ARTIST_REVIEW_OPTIONAL");
        }
        auto safeId = pendingPreset.getProperty("id", "preset").toString();
        safeId = safeId.replaceCharacter('/', '_').replaceCharacter('\\', '_').replaceCharacter(':', '_');
        const auto file = approvedPresetDirectory.getChildFile(safeId + ".json");
        if (file.replaceWithText(juce::JSON::toString(approved, true)))
        {
            pendingPreset = approved;
            approvePresetButton.setEnabled(false);
            presetStatusLabel.setText("Saved locally. User-approved technical template. Artist/cultural review is optional and is not represented as completed.",
                                      juce::dontSendNotification);
        }
        else presetStatusLabel.setText("Could not save preset approval.", juce::dontSendNotification);
    };
    addAndMakeVisible(buildPresetButton);
    addAndMakeVisible(validatePresetButton);
    addAndMakeVisible(approvePresetButton);
    addAndMakeVisible(importArtistReviewButton);
    presetStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    presetStatusLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(presetStatusLabel);

    processResearchButton.onClick = [this] { processNextResearchItem(); };
    addAndMakeVisible(addMaterialButton); addAndMakeVisible(researchToggleButton); addAndMakeVisible(processResearchButton);
    learningStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    addAndMakeVisible(learningStatusLabel);
    refreshLearning();

    if (!OfficeRuntime::hasSavedStorageRoot())
    {
        storageFileChooser = std::make_unique<juce::FileChooser>(
            "First launch: choose the shared MAD BOY Office storage folder",
            officeRuntime.storageRoot(), juce::String());
        storageFileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                        | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& chooser)
            {
                const auto folder = chooser.getResult();
                if (folder == juce::File()) return;
                juce::String migrationReport;
                if (officeRuntime.setStorageRoot(folder, migrationReport))
                    statusLabel.setText(migrationReport, juce::dontSendNotification);
                else
                    statusLabel.setText("Storage setup failed: " + migrationReport, juce::dontSendNotification);
            });
    }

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
    storageButton.onClick = [this]
    {
        storageFileChooser = std::make_unique<juce::FileChooser>(
            "Choose shared Office storage folder", officeRuntime.storageRoot(), juce::String());
        storageFileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                        | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& chooser)
            {
                const auto folder = chooser.getResult();
                if (folder == juce::File()) return;
                juce::String migrationReport;
                if (officeRuntime.setStorageRoot(folder, migrationReport))
                    statusLabel.setText(migrationReport, juce::dontSendNotification);
                else
                    statusLabel.setText("Storage change failed: " + migrationReport, juce::dontSendNotification);
            });
    };
    backupButton.onClick = [this]
    {
        backupParentChooser = std::make_unique<juce::FileChooser>(
            "Choose a folder in which to create an Office backup",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), juce::String());
        backupParentChooser->launchAsync(juce::FileBrowserComponent::openMode
                                         | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& chooser)
            {
                const auto parent = chooser.getResult();
                if (parent == juce::File()) return;
                const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
                const auto destination = parent.getChildFile("MAD-BOY-Office-" + stamp);
                juce::String report;
                const bool ok = OfficeWorkspaceBackup::create(officeRuntime.storageRoot(), destination, report);
                statusLabel.setText(ok ? report : "Office backup failed: " + report, juce::dontSendNotification);
            });
    };
    restoreButton.onClick = [this]
    {
        restoreBackupChooser = std::make_unique<juce::FileChooser>(
            "Select a checksum-verified Office backup",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), juce::String());
        restoreBackupChooser->launchAsync(juce::FileBrowserComponent::openMode
                                          | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& chooser)
            {
                const auto backup = chooser.getResult();
                if (backup == juce::File()) return;
                restoreDestinationChooser = std::make_unique<juce::FileChooser>(
                    "Select a missing or empty folder for Office restore",
                    juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), juce::String());
                restoreDestinationChooser->launchAsync(juce::FileBrowserComponent::openMode
                    | juce::FileBrowserComponent::canSelectDirectories,
                    [this, backup](const juce::FileChooser& destinationChooser)
                    {
                        const auto destination = destinationChooser.getResult();
                        if (destination == juce::File()) return;
                        juce::String report;
                        if (!OfficeWorkspaceBackup::restore(backup, destination, report))
                        {
                            statusLabel.setText("Office restore failed: " + report, juce::dontSendNotification);
                            return;
                        }
                        juce::String switchReport;
                        if (officeRuntime.setStorageRoot(destination, switchReport))
                            statusLabel.setText(report + " " + switchReport, juce::dontSendNotification);
                        else
                            statusLabel.setText(report + " Restore is verified, but switching Office storage failed: "
                                + switchReport, juce::dontSendNotification);
                    });
            });
    };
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
        {
            const auto* blockedTask = officeRuntime.boss2().findTask(selectedTaskId);
            statusLabel.setText(blockedTask != nullptr && blockedTask->latestStatusUpdate.isNotEmpty()
                ? blockedTask->latestStatusUpdate : "Approval requires a report awaiting review.",
                juce::dontSendNotification);
        }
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
        const auto* selectedTask = officeRuntime.boss2().findTask(selectedTaskId);
        const bool approved = selectedTask != nullptr
            && officeRuntime.boss2().reviewTaskWithEvidence(selectedTaskId, evidenceId, true,
                note.isNotEmpty() ? note : "Evidence verified and approved in Office workspace.");
        if (approved)
        {
            const auto materialId = selectedTask->title.fromFirstOccurrenceOf("[MV:", false, false)
                .upToFirstOccurrenceOf("]", false, false);
            if (materialId.isNotEmpty())
            {
                juce::String completionError;
                if (officeRuntime.learningSystem().completeResearch(materialId, selectedTask->latestReport, completionError))
                {
                    activeLearningTaskId.clear();
                    activeLearningMaterialId.clear();
                    learningStatusLabel.setText("BOSS-2 approved the researched material with verified evidence.", juce::dontSendNotification);
                    refreshLearning();
                }
                else
                    learningStatusLabel.setText("BOSS-2 approved the report, but Music Vidya could not finalize it: " + completionError,
                                                juce::dontSendNotification);
            }
            statusLabel.setText("BOSS-2 verified source integrity and approved the BOSS-3 report.", juce::dontSendNotification);
        }
        else
            statusLabel.setText("Evidence approval blocked: Evidence ID must belong to this task and its source must be unchanged.",
                                juce::dontSendNotification);
        refreshTasks();
    };
    addAndMakeVisible(delegateButton);
    addAndMakeVisible(refreshButton);
    addAndMakeVisible(storageButton);
    addAndMakeVisible(backupButton);
    addAndMakeVisible(restoreButton);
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
    if (researchTask)
    {
        juce::String linkedEvidenceId;
        if (officeRuntime.evidenceLedger().latestEvidenceForTask(selectedTaskId, linkedEvidenceId))
            evidenceIdEditor.setText(linkedEvidenceId, juce::dontSendNotification);
        else
            evidenceIdEditor.clear();
    }
    reviseButton.setEnabled(awaiting);
}

void OfficeWorkspaceComponent::refreshLearning()
{
    const auto items = officeRuntime.learningSystem().materials();
    const auto pending = officeRuntime.learningSystem().pendingResearchIds();
    int done = 0; for (const auto& item : items) if (item.deepResearchComplete) ++done;
    const bool running = officeRuntime.learningSystem().researchState() == ResearchQueueState::Running;
    const auto queueLabel = officeRuntime.learningSystem().researchState() == ResearchQueueState::Running
        ? "QUEUE ON" : (officeRuntime.learningSystem().researchState() == ResearchQueueState::Paused
            ? "QUEUE PAUSED" : "QUEUE OFF");
    learningStatusLabel.setText("MUSIC VIDYA • " + juce::String(items.size()) + " sources • " + juce::String(done)
        + " researched • " + juce::String(pending.size()) + " waiting • " + queueLabel,
        juce::dontSendNotification);
    processResearchButton.setEnabled(running && activeLearningTaskId.isEmpty() && !pending.isEmpty());
}

void OfficeWorkspaceComponent::processNextResearchItem()
{
    if (officeRuntime.learningSystem().researchState() != ResearchQueueState::Running)
    {
        learningStatusLabel.setText("Research is OFF. Turn RESEARCH ON to dispatch BOSS-3 work.", juce::dontSendNotification);
        return;
    }
    if (activeLearningTaskId.isNotEmpty()) return;

    // Do not dispatch a duplicate Music Vidya job after a queue toggle or host restart.
    for (const auto& pendingTask : officeRuntime.boss2().tasks())
    {
        const bool musicVidyaTask = pendingTask.assignee == MemberId::Boss3Research
            && pendingTask.title.startsWith("[MV:");
        const bool inProgress = pendingTask.status == TaskStatus::Dispatched
            || pendingTask.status == TaskStatus::NeedsRevision
            || pendingTask.status == TaskStatus::AwaitingReview;
        if (musicVidyaTask && inProgress)
        {
            const auto recoveredMaterialId = pendingTask.title
                .fromFirstOccurrenceOf("[MV:", false, false)
                .upToFirstOccurrenceOf("]", false, false);
            juce::String recoveryError;
            if (!officeRuntime.learningSystem().resumeActiveResearch(recoveredMaterialId, recoveryError))
                continue;
            activeLearningTaskId = pendingTask.taskId;
            activeLearningMaterialId = recoveredMaterialId;
            refreshLearning();
            return;
        }
    }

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
    // Recover the active Music Vidya task after a plug-in/host restart.
    // The BOSS-2 task snapshot and learning queue are persisted independently
    // of this transient component instance.
    if (activeLearningTaskId.isEmpty()
        && officeRuntime.learningSystem().researchState() == ResearchQueueState::Running)
    {
        for (const auto& pendingTask : officeRuntime.boss2().tasks())
        {
            const bool musicVidyaTask = pendingTask.assignee == MemberId::Boss3Research
                && pendingTask.title.startsWith("[MV:");
            const bool inProgress = pendingTask.status == TaskStatus::Dispatched
                || pendingTask.status == TaskStatus::NeedsRevision
                || pendingTask.status == TaskStatus::AwaitingReview;
            if (musicVidyaTask && inProgress)
            {
                const auto recoveredMaterialId = pendingTask.title
                    .fromFirstOccurrenceOf("[MV:", false, false)
                    .upToFirstOccurrenceOf("]", false, false);
                juce::String recoveryError;
                if (!officeRuntime.learningSystem().resumeActiveResearch(recoveredMaterialId, recoveryError))
                    continue;
                activeLearningTaskId = pendingTask.taskId;
                activeLearningMaterialId = recoveredMaterialId;
                break;
            }
        }
    }

    if (activeLearningTaskId.isNotEmpty())
    {
        const auto* task = officeRuntime.boss2().findTask(activeLearningTaskId);
        if (task != nullptr && task->status == TaskStatus::AwaitingReview)
        {
            const auto report = task->latestReport;
            if (report.containsIgnoreCase(" succeeded:"))
            {
                ResearchEvidenceRecord evidenceRecord;
                juce::File originalSource;
                for (const auto& material : officeRuntime.learningSystem().materials())
                    if (material.id == activeLearningMaterialId)
                        originalSource = juce::File(material.path);

                juce::String existingEvidenceId;
                const bool alreadyCaptured = officeRuntime.evidenceLedger().latestEvidenceForTask(activeLearningTaskId,
                                                                                                  existingEvidenceId);
                const bool captured = alreadyCaptured || (originalSource.existsAsFile()
                    && officeRuntime.evidenceLedger().recordSource(originalSource,
                        originalSource.getFileExtension().trimCharactersAtStart("."),
                        "BOSS-3 local extraction; awaiting explicit BOSS-2 review",
                        report, "Automated local extraction is provisional; musical authenticity and interpretation require expert review.",
                        &evidenceRecord, activeLearningTaskId));
                if (captured)
                {
                    const auto evidenceId = alreadyCaptured ? existingEvidenceId : evidenceRecord.evidenceId;
                    evidenceIdEditor.setText(evidenceId, juce::dontSendNotification);
                    learningStatusLabel.setText("BOSS-3 report is awaiting BOSS-2 review. Evidence captured: "
                        + evidenceId + ". Select this task and use VERIFY + APPROVE EVIDENCE.", juce::dontSendNotification);
                }
                else
                    learningStatusLabel.setText("Could not capture source evidence: " + originalSource.getFullPathName(),
                                                juce::dontSendNotification);
            }
            else
            {
                officeRuntime.boss2().reviewTask(activeLearningTaskId, false, "BOSS-3 extraction failed; configure local tools and retry.");
                juce::String error; officeRuntime.learningSystem().failResearch(activeLearningMaterialId, report, error);
                learningStatusLabel.setText("BOSS-3 extraction failed; inspect the task report.", juce::dontSendNotification);
            }
            if (!report.containsIgnoreCase(" succeeded:"))
            {
                activeLearningTaskId.clear(); activeLearningMaterialId.clear();
                refreshLearning();
            }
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
    action.removeFromLeft(6);
    storageButton.setBounds(action.removeFromLeft(150));
    action.removeFromLeft(6);
    backupButton.setBounds(action.removeFromLeft(112));
    action.removeFromLeft(6);
    restoreButton.setBounds(action.removeFromLeft(112));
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
    auto rhythm = area.removeFromTop(30);
    trainTablaButton.setBounds(rhythm.removeFromLeft(135)); rhythm.removeFromLeft(5);
    classifyTablaButton.setBounds(rhythm.removeFromLeft(110)); rhythm.removeFromLeft(5);
    importTalaButton.setBounds(rhythm.removeFromLeft(190)); rhythm.removeFromLeft(5);
    matchTalaButton.setBounds(rhythm.removeFromLeft(120));
    area.removeFromTop(2); rhythmStatusLabel.setBounds(area.removeFromTop(22)); area.removeFromTop(4);
    auto presets = area.removeFromTop(30);
    presetStyleChoice.setBounds(presets.removeFromLeft(170)); presets.removeFromLeft(5);
    presetFamilyChoice.setBounds(presets.removeFromLeft(145)); presets.removeFromLeft(5);
    buildPresetButton.setBounds(presets.removeFromLeft(112)); presets.removeFromLeft(5);
    validatePresetButton.setBounds(presets.removeFromLeft(130)); presets.removeFromLeft(5);
    approvePresetButton.setBounds(presets.removeFromLeft(132));
    presets.removeFromLeft(5);
    importArtistReviewButton.setBounds(presets.removeFromLeft(154));
    area.removeFromTop(2);
    presetStatusLabel.setBounds(area.removeFromTop(22));
}
}
