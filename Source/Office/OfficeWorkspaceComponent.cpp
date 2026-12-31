#include "OfficeWorkspaceComponent.h"
#include "../UI/Theme.h"
#include "Future/Boss3ResearchEngine.h"
#include "Future/Boss3ModelIntelligenceManager.h"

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
    taskInstructions.setTooltip("Detailed instructions sent by BOSS-2 to the selected Office member. BOSS-1 render: MIDI|key|scale|BPM|meter|output.mid or LYRICS|key|scale|BPM|meter|style|language|lyrics|output.mid. BOSS-3: PROCESS_LEARNING_MATERIAL|source-file|whisper-model-or-NONE|report.json (complete staged PRO VIDYA workflow), STAGE_INPUT|absolute-file-path, EXTRACT_STAGED_DOCUMENT|input-id|report.json (PDF/DOCX), OCR_STAGED_IMAGE|input-id|report.json|language, TRANSCRIBE_STAGED_AUDIO|input-id|whisper-model|report.json, REVIEW_STAGED_TEXT|input-id|report.json, REASSEMBLE_STAGED_INPUT|input-id, VERIFY_STAGED_INPUT|input-id, RESUME_STAGED_VERIFY|input-id, PROCESS_STATUS|job-id. Chamber Assistant: BOSS-1|LIST, BOSS-2|CREATE_AUTO:folder|name|md|content, BOSS-3|BATCH_CREATE:folder|json-array.");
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

    startupRecoveryDetails.setMultiLine(true);
    startupRecoveryDetails.setReadOnly(true);
    startupRecoveryDetails.setScrollbarsShown(true);
    startupRecoveryDetails.setCaretVisible(false);
    startupRecoveryDetails.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff2a1d1b));
    startupRecoveryDetails.setColour(juce::TextEditor::textColourId, juce::Colour(0xffffc0ad));
    startupRecoveryDetails.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff9b5548));
    startupRecoveryDetails.setText(officeRuntime.startupRecoveryMessage(), juce::dontSendNotification);
    startupRecoveryDetails.setVisible(officeRuntime.startupRecoveryMessage().isNotEmpty());
    startupRecoveryDetails.setTooltip("Startup recovery failure details and safe manual recovery guidance. Preserve the complete BOSS-2/History folder before any repair.");
    addAndMakeVisible(startupRecoveryDetails);

    persistenceHealthLabel.setJustificationType(juce::Justification::centredLeft);
    persistenceHealthLabel.setTooltip("Live local audit journal and snapshot write health.");
    addAndMakeVisible(persistenceHealthLabel);
    refreshPersistenceHealth();

    const auto learningCategories = officeRuntime.learningSystem().categories();
    learningCategory.addItem("AUTO CLASSIFY", 1);
    for (int i = 0; i < learningCategories.size(); ++i)
        learningCategory.addItem(learningCategories.getReference(i).label, i + 2);
    learningCategory.setSelectedId(1, juce::dontSendNotification);
    learningCategory.setTooltip("AUTO CLASSIFY keeps the suggested category pending for confirmation. Choose a named category to confirm it during import.");
    addAndMakeVisible(learningCategory);
    learningMaterialChoice.setTooltip("Choose an existing source to confirm or change its Music Vidya category. AUTO CLASSIFY items remain outside the research queue until confirmed.");
    addAndMakeVisible(learningMaterialChoice);
    confirmLearningCategoryButton.setTooltip("Save the selected category for the chosen source and make it eligible for research.");
    confirmLearningCategoryButton.onClick = [this]
    {
        const auto materials = officeRuntime.learningSystem().materials();
        const int materialIndex = learningMaterialChoice.getSelectedId() - 1;
        const auto categories = officeRuntime.learningSystem().categories();
        const int categoryIndex = learningCategory.getSelectedId() - 2;
        if (materialIndex < 0 || materialIndex >= materials.size()
            || categoryIndex < 0 || categoryIndex >= categories.size())
        {
            learningStatusLabel.setText("Choose a source and a named category before confirming.", juce::dontSendNotification);
            return;
        }
        juce::String error;
        if (!officeRuntime.learningSystem().setCategory(materials.getReference(materialIndex).id,
                categories.getReference(categoryIndex).id, true, error))
        {
            learningStatusLabel.setText("Category update failed: " + error, juce::dontSendNotification);
            return;
        }
        learningStatusLabel.setText("Category confirmed: " + materials.getReference(materialIndex).fileName
            + " → " + categories.getReference(categoryIndex).label, juce::dontSendNotification);
        refreshLearning();
    };
    addAndMakeVisible(confirmLearningCategoryButton);
    learningNewCategory.setMultiLine(false);
    learningNewCategory.setTextToShowWhenEmpty("New category name", Theme::muted);
    learningNewCategory.setTooltip("Create a user-defined Music Vidya category (1–80 characters).");
    addAndMakeVisible(learningNewCategory);
    createLearningCategoryButton.onClick = [this]
    {
        LearningCategory created;
        juce::String error;
        if (!officeRuntime.learningSystem().createCategory(learningNewCategory.getText(), created, error))
        {
            learningStatusLabel.setText("Category creation failed: " + error, juce::dontSendNotification);
            return;
        }
        const auto categories = officeRuntime.learningSystem().categories();
        learningCategory.clear(juce::dontSendNotification);
        learningCategory.addItem("AUTO CLASSIFY", 1);
        for (int i = 0; i < categories.size(); ++i)
            learningCategory.addItem(categories.getReference(i).label, i + 2);
        learningCategory.setSelectedId(categories.size() + 1, juce::dontSendNotification);
        learningNewCategory.clear();
        learningStatusLabel.setText("Created category: " + created.label, juce::dontSendNotification);
        refreshLearning();
    };
    addAndMakeVisible(createLearningCategoryButton);
    addMaterialButton.onClick = [this]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Add Music Vidya source", juce::File(), "*");
        juce::Component::SafePointer<OfficeWorkspaceComponent> safeThis(this);
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto file = chooser.getResult();
                if (!file.existsAsFile()) return;
                const auto cats = safeThis->officeRuntime.learningSystem().categories();
                const int selectedId = safeThis->learningCategory.getSelectedId();
                const int index = selectedId == 1 ? -1 : selectedId - 2;
                if (index >= cats.size()) return;
                const auto categoryId = index < 0 ? juce::String() : cats.getReference(index).id;
                LearningMaterial material; juce::String error;
                if (safeThis->officeRuntime.learningSystem().ingest(file, categoryId, material, error))
                    safeThis->learningStatusLabel.setText("Added: " + material.fileName, juce::dontSendNotification);
                else safeThis->learningStatusLabel.setText("Import failed: " + error, juce::dontSendNotification);
                safeThis->refreshLearning();
            });
    };
    researchToggleButton.setClickingTogglesState(true);
    researchToggleButton.onClick = [this]
    {
        const bool enabled = researchToggleButton.getToggleState();
        juce::String persistenceError;
        if (!officeRuntime.learningSystem().setResearchEnabled(enabled, persistenceError))
        {
            const bool previousState = officeRuntime.learningSystem().researchState() == ResearchQueueState::Running;
            researchToggleButton.setToggleState(previousState, juce::dontSendNotification);
            researchToggleButton.setButtonText(previousState ? "RESEARCH ON" : "RESEARCH OFF");
            learningStatusLabel.setText("Research setting was not saved: " + persistenceError,
                                        juce::dontSendNotification);
            return;
        }
        if (!enabled && activeLearningTaskId.isNotEmpty())
        {
            officeRuntime.boss2().cancelTask(activeLearningTaskId,
                "PRO VIDYA research queue was disabled by the user.");
            activeLearningTaskId.clear();
            activeLearningMaterialId.clear();
            activeLearningEvidenceId.clear();
            evidenceIdEditor.clear();
        }
        researchToggleButton.setButtonText(enabled ? "RESEARCH ON" : "RESEARCH OFF");
        refreshLearning();
    };
    chooseWhisperModelButton.onClick = [this]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Choose local whisper.cpp model", juce::File(), "*.bin");
        juce::Component::SafePointer<OfficeWorkspaceComponent> safeThis(this);
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto file = chooser.getResult();
                if (file.existsAsFile())
                {
                    auto candidate = safeThis->officeRuntime.coordinator().boss3().core().config();
                    candidate.whisperModelPath = file.getFullPathName();
                    juce::String saveError;
                    if (!safeThis->officeRuntime.coordinator().boss3().core().updateConfig(candidate, saveError))
                    {
                        safeThis->learningStatusLabel.setText("Whisper model path was not saved: " + saveError,
                                                              juce::dontSendNotification);
                        return;
                    }
                    safeThis->whisperModelFile = file;
                    safeThis->learningStatusLabel.setText("Whisper model saved: " + file.getFileName(),
                                                          juce::dontSendNotification);
                }
            });
    };
    addAndMakeVisible(chooseWhisperModelButton);

    // BOSS-3 configuration is applied as one validated, durable settings snapshot.
    boss3ModeChoice.addItem("BALANCED", 1);
    boss3ModeChoice.addItem("ULTRA", 2);
    boss3InputLimitChoice.addItem("64 MiB", 1);
    boss3InputLimitChoice.addItem("128 MiB", 2);
    boss3InputLimitChoice.addItem("256 MiB", 3);
    boss3InputLimitChoice.addItem("400 MiB", 4);
    boss3WorkerChoice.addItem("AUTO CPU", 1);
    boss3WorkerChoice.addItem("1 CPU", 2);
    boss3WorkerChoice.addItem("2 CPU", 3);
    boss3WorkerChoice.addItem("4 CPU", 4);
    boss3WorkerChoice.addItem("8 CPU", 5);
    boss3ConfidenceSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    boss3ConfidenceSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 20);
    boss3ConfidenceSlider.setRange(50.0, 100.0, 1.0);
    boss3ConfidenceSlider.setTextValueSuffix("%");
    boss3ConfidenceSlider.setTooltip("Minimum evidence confidence threshold (50–100%).");
    boss3OfflineFirstToggle.setTooltip("When enabled, network model downloads are prohibited.");
    boss3NetworkDownloadsToggle.setTooltip("Explicit opt-in only. Must be disabled while Offline First is enabled.");
    const auto& initialBoss3Config = officeRuntime.coordinator().boss3().core().config();
    whisperModelFile = juce::File(initialBoss3Config.whisperModelPath);
    boss3ModeChoice.setSelectedId(initialBoss3Config.researchMode == Boss3ResearchMode::Ultra ? 2 : 1, juce::dontSendNotification);
    const auto inputMiB = static_cast<int>(initialBoss3Config.maximumInputBytes / (1024 * 1024));
    boss3InputLimitChoice.setSelectedId(inputMiB <= 64 ? 1 : inputMiB <= 128 ? 2 : inputMiB <= 256 ? 3 : 4, juce::dontSendNotification);
    const int workerCount = initialBoss3Config.maximumCpuWorkers;
    boss3WorkerChoice.setSelectedId(workerCount <= 0 ? 1 : workerCount == 1 ? 2 : workerCount <= 2 ? 3 : workerCount <= 4 ? 4 : 5,
                                    juce::dontSendNotification);
    boss3ConfidenceSlider.setValue(initialBoss3Config.confidenceThreshold * 100.0, juce::dontSendNotification);
    boss3OfflineFirstToggle.setToggleState(initialBoss3Config.offlineFirst, juce::dontSendNotification);
    boss3NetworkDownloadsToggle.setToggleState(initialBoss3Config.allowNetworkModelDownloads, juce::dontSendNotification);
    boss3SettingsStatusLabel.setColour(juce::Label::textColourId, Theme::muted);
    boss3SettingsStatusLabel.setJustificationType(juce::Justification::centredLeft);
    boss3SettingsStatusLabel.setTooltip("Detected hardware and model/runtime capability are reported here; GPU execution is not claimed unless a supported runtime is linked.");
    addAndMakeVisible(boss3ModeChoice);
    addAndMakeVisible(boss3InputLimitChoice);
    addAndMakeVisible(boss3WorkerChoice);
    addAndMakeVisible(boss3ConfidenceSlider);
    addAndMakeVisible(boss3OfflineFirstToggle);
    addAndMakeVisible(boss3NetworkDownloadsToggle);
    // Keep mutually exclusive privacy/network settings valid while the user edits
    // the controls; the durable snapshot is still written only by SAVE SETTINGS.
    boss3OfflineFirstToggle.onClick = [this]
    {
        if (boss3OfflineFirstToggle.getToggleState())
            boss3NetworkDownloadsToggle.setToggleState(false, juce::dontSendNotification);
    };
    boss3NetworkDownloadsToggle.onClick = [this]
    {
        if (boss3NetworkDownloadsToggle.getToggleState())
            boss3OfflineFirstToggle.setToggleState(false, juce::dontSendNotification);
    };
    saveBoss3SettingsButton.onClick = [this]
    {
        auto candidate = officeRuntime.coordinator().boss3().core().config();
        candidate.researchMode = boss3ModeChoice.getSelectedId() == 2 ? Boss3ResearchMode::Ultra : Boss3ResearchMode::Balanced;
        const int inputChoice = boss3InputLimitChoice.getSelectedId();
        const int inputMiB = inputChoice == 1 ? 64 : inputChoice == 2 ? 128 : inputChoice == 3 ? 256 : 400;
        candidate.maximumInputBytes = static_cast<juce::int64>(inputMiB) * 1024 * 1024;
        const int workerChoice = boss3WorkerChoice.getSelectedId();
        candidate.maximumCpuWorkers = workerChoice == 1 ? 0 : workerChoice == 2 ? 1 : workerChoice == 3 ? 2 : workerChoice == 4 ? 4 : 8;
        candidate.confidenceThreshold = boss3ConfidenceSlider.getValue() / 100.0;
        candidate.offlineFirst = boss3OfflineFirstToggle.getToggleState();
        candidate.allowNetworkModelDownloads = boss3NetworkDownloadsToggle.getToggleState();
        juce::String error;
        if (!officeRuntime.coordinator().boss3().core().updateConfig(candidate, error))
        {
            boss3SettingsStatusLabel.setText("NOT SAVED: " + error, juce::dontSendNotification);
            return;
        }
        boss3SettingsStatusLabel.setText(officeRuntime.coordinator().boss3().core().statusSummary(),
                                         juce::dontSendNotification);
        refreshLearning();
    };
    addAndMakeVisible(saveBoss3SettingsButton);
    boss3SettingsStatusLabel.setText(officeRuntime.coordinator().boss3().core().statusSummary(),
                                     juce::dontSendNotification);
    addAndMakeVisible(boss3SettingsStatusLabel);

    // Local model package management: inspect integrity first, then require an
    // explicit user-entered license review ID before registering the package.
    modelLicenseReviewId.setMultiLine(false);
    modelLicenseReviewId.setTextToShowWhenEmpty("User-reviewed license ID", Theme::muted);
    modelLicenseReviewId.setTooltip("Enter the exact license identifier after reviewing the package license. This is a local user attestation, not legal advice or an automatic BOSS-2 approval.");
    modelLicenseReviewId.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    modelLicenseReviewId.setColour(juce::TextEditor::textColourId, Theme::ice);
    addAndMakeVisible(modelLicenseReviewId);

    modelCatalogDetails.setMultiLine(true);
    modelCatalogDetails.setReadOnly(true);
    modelCatalogDetails.setScrollbarsShown(true);
    modelCatalogDetails.setCaretVisible(false);
    modelCatalogDetails.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    modelCatalogDetails.setColour(juce::TextEditor::textColourId, Theme::muted);
    modelCatalogDetails.setTooltip("Local model catalog and detected hardware. Registration does not enable inference without a compatible runtime adapter.");
    addAndMakeVisible(modelCatalogDetails);
    modelPackageStatusLabel.setColour(juce::Label::textColourId, Theme::sky);
    modelPackageStatusLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(modelPackageStatusLabel);

    inspectModelPackageButton.onClick = [this]
    {
        learningFileChooser = std::make_unique<juce::FileChooser>("Inspect local model package manifest", juce::File(), "*.json");
        juce::Component::SafePointer<OfficeWorkspaceComponent> safeThis(this);
        learningFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto manifest = chooser.getResult();
                if (!manifest.existsAsFile()) return;
                juce::String report;
                Boss3ModelPackageInfo inspected;
                safeThis->pendingModelPackageValid = Boss3ModelIntelligenceManager::inspectPackageManifest(
                    manifest, inspected, report);
                if (safeThis->pendingModelPackageValid)
                {
                    safeThis->pendingModelPackage = inspected;
                    safeThis->modelPackageStatusLabel.setText("INTEGRITY VERIFIED — " + inspected.summary()
                        + ". Review license and compatibility before registration.", juce::dontSendNotification);
                    safeThis->activateModelPackageButton.setEnabled(true);
                }
                else
                {
                    safeThis->pendingModelPackage = {};
                    safeThis->modelPackageStatusLabel.setText("MANIFEST REJECTED — " + report, juce::dontSendNotification);
                    safeThis->activateModelPackageButton.setEnabled(false);
                }
            });
    };
    activateModelPackageButton.setEnabled(false);
    activateModelPackageButton.onClick = [this]
    {
        if (!pendingModelPackageValid) return;
        const auto reviewedLicense = modelLicenseReviewId.getText().trim();
        if (reviewedLicense.isEmpty() || !reviewedLicense.equalsIgnoreCase(pendingModelPackage.licenseId))
        {
            modelPackageStatusLabel.setText("REGISTRATION BLOCKED — enter the exact license ID after review.", juce::dontSendNotification);
            return;
        }
        juce::StringArray reviewedIds;
        reviewedIds.add(reviewedLicense);
        auto& core = officeRuntime.coordinator().boss3().core();
        juce::String report, persistenceError;
        if (!Boss3ModelIntelligenceManager::activateVerifiedLocalPackage(
                pendingModelPackage, reviewedIds, core.hardware(), core.models(), report))
        {
            modelPackageStatusLabel.setText("REGISTRATION BLOCKED — " + report, juce::dontSendNotification);
            return;
        }
        if (!core.persistModels(persistenceError))
        {
            modelPackageStatusLabel.setText("REGISTRY SAVE FAILED — " + persistenceError, juce::dontSendNotification);
            return;
        }
        modelPackageStatusLabel.setText("REGISTERED LOCALLY — " + report, juce::dontSendNotification);
        pendingModelPackageValid = false;
        activateModelPackageButton.setEnabled(false);
        refreshModelCatalogButton.onClick();
    };
    refreshModelCatalogButton.onClick = [this]
    {
        auto& core = officeRuntime.coordinator().boss3().core();
        modelCatalogDetails.setText(Boss3ModelIntelligenceManager::catalogSummary(core.models(), core.hardware()),
                                    juce::dontSendNotification);
    };
    addAndMakeVisible(inspectModelPackageButton);
    addAndMakeVisible(activateModelPackageButton);
    addAndMakeVisible(refreshModelCatalogButton);
    refreshModelCatalogButton.onClick();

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
        if (selectedTask != nullptr && selectedTask->title.contains("[MV:"))
        {
            const auto materialId = selectedTask->title.fromFirstOccurrenceOf("[MV:", false, false)
                .upToFirstOccurrenceOf("]", false, false);
            if (!officeRuntime.learningSystem().isActiveResearchItem(materialId))
            {
                statusLabel.setText("PRO VIDYA approval blocked: RESEARCH OFF or the active source claim was withdrawn.",
                                    juce::dontSendNotification);
                return;
            }
            if (activeLearningEvidenceId.isEmpty() || evidenceId != activeLearningEvidenceId)
            {
                statusLabel.setText("PRO VIDYA approval blocked: use the source evidence ID captured for this active research item.",
                                    juce::dontSendNotification);
                return;
            }
        }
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
    retryRecoveryButton.setVisible(!officeRuntime.startupRestoreSucceeded());
    retryRecoveryButton.onClick = [this]
    {
        if (!officeRuntime.retryStartupRecovery())
        {
            startupRecoveryDetails.setText(officeRuntime.startupRecoveryMessage(), juce::dontSendNotification);
            statusLabel.setText("Recovery is still blocked. Existing history remains protected.", juce::dontSendNotification);
            return;
        }
        startupRecoveryDetails.setVisible(false);
        retryRecoveryButton.setVisible(false);
        delegateButton.setEnabled(true);
        chooseWhisperModelButton.setEnabled(true);
        addMaterialButton.setEnabled(true);
        researchToggleButton.setEnabled(true);
        buildPresetButton.setEnabled(true);
        approvePresetButton.setEnabled(!pendingPreset.isVoid() && pendingPreset.getDynamicObject() != nullptr);
        refreshTasks();
        refreshLearning();
        refreshPersistenceHealth();
        statusLabel.setText("BOSS-2 recovery succeeded. Office controls are available again.", juce::dontSendNotification);
        resized();
    };
    addAndMakeVisible(retryRecoveryButton);

    if (!officeRuntime.startupRestoreSucceeded())
    {
        // Keep the Office read-only when its prior state could not be proven.
        delegateButton.setEnabled(false);
        statusButton.setEnabled(false);
        approveButton.setEnabled(false);
        reviseButton.setEnabled(false);
        approveEvidenceButton.setEnabled(false);
        addMaterialButton.setEnabled(false);
        researchToggleButton.setEnabled(false);
        processResearchButton.setEnabled(false);
        buildPresetButton.setEnabled(false);
        approvePresetButton.setEnabled(false);
        chooseWhisperModelButton.setEnabled(false);
        statusLabel.setText("BOSS-2 is in SAFE READ-ONLY MODE. Resolve startup recovery before issuing or processing work.",
                            juce::dontSendNotification);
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
    const auto parsedReport = juce::JSON::parse(task->latestReport);
    if (const auto* envelope = parsedReport.getDynamicObject())
    {
        if (envelope->getProperty("component").toString() == "BOSS-3/PRO VIDYA")
        {
            const auto operation = envelope->getProperty("operation").toString();
            const auto detail = envelope->getProperty("reportText").toString();
            report = "PRO VIDYA / " + operation + "\n"
                + "RESULT: " + (task->reportSucceeded ? "SUCCESS" : "FAILED") + "\n"
                + "BOSS-2 REVIEW: " + (task->reportRequiresReview ? "REQUIRED" : "NOT REQUIRED")
                + "\n\n" + detail;
        }
    }
    taskReport.setText(report, juce::dontSendNotification);
    const bool canOperate = officeRuntime.startupRestoreSucceeded();
    const bool awaiting = task->status == TaskStatus::AwaitingReview;
    statusButton.setEnabled(canOperate && (task->status == TaskStatus::Dispatched || task->status == TaskStatus::NeedsRevision));
    const bool researchTask = task->assignee == MemberId::Boss3Research;
    approveButton.setEnabled(canOperate && awaiting && !researchTask);
    bool canApproveEvidence = canOperate && awaiting && researchTask;
    if (canApproveEvidence && task->title.contains("[MV:"))
    {
        const auto materialId = task->title.fromFirstOccurrenceOf("[MV:", false, false)
            .upToFirstOccurrenceOf("]", false, false);
        canApproveEvidence = officeRuntime.learningSystem().isActiveResearchItem(materialId)
            && activeLearningEvidenceId.isNotEmpty()
            && evidenceIdEditor.getText().trim() == activeLearningEvidenceId;
    }
    approveEvidenceButton.setEnabled(canApproveEvidence);
    reviseButton.setEnabled(canOperate && awaiting);
}

void OfficeWorkspaceComponent::refreshLearning()
{
    const auto items = officeRuntime.learningSystem().materials();
    const auto previousMaterialId = learningMaterialChoice.getSelectedId();
    learningMaterialChoice.clear(juce::dontSendNotification);
    int selectedMaterialChoice = 0;
    for (int i = 0; i < items.size(); ++i)
    {
        const auto& item = items.getReference(i);
        const auto stateLabel = item.categoryConfirmed ? "CONFIRMED" : "NEEDS CATEGORY";
        learningMaterialChoice.addItem(item.fileName + " • " + stateLabel, i + 1);
        if (i + 1 == previousMaterialId) selectedMaterialChoice = i + 1;
    }
    if (selectedMaterialChoice == 0 && !items.isEmpty()) selectedMaterialChoice = 1;
    learningMaterialChoice.setSelectedId(selectedMaterialChoice, juce::dontSendNotification);
    const auto pending = officeRuntime.learningSystem().pendingResearchIds();
    int done = 0; for (const auto& item : items) if (item.deepResearchComplete) ++done;
    const auto queueState = officeRuntime.learningSystem().researchState();
    const bool running = queueState == ResearchQueueState::Running;
    researchToggleButton.setToggleState(running, juce::dontSendNotification);
    researchToggleButton.setButtonText(running ? "RESEARCH ON" : "RESEARCH OFF");
    const auto queueLabel = running ? "QUEUE RUNNING"
        : (queueState == ResearchQueueState::Paused ? "QUEUE PAUSED" : "QUEUE OFF");
    const auto& researchConfig = officeRuntime.coordinator().boss3().core().config();
    const auto modeLabel = researchConfig.researchMode == Boss3ResearchMode::Ultra ? "ULTRA" : "BALANCED";
    const auto tools = Boss3ResearchEngine::detectLocalToolchain(whisperModelFile);
    const auto whisperModelStatus = whisperModelFile == juce::File() ? juce::String("not selected")
        : (whisperModelFile.existsAsFile() ? whisperModelFile.getFileName() : juce::String("saved path missing"));
    learningStatusLabel.setTooltip(tools.summary()
        + " Whisper model: " + whisperModelStatus
        + ". Install local tools and language packs; no network download is performed.");
    learningStatusLabel.setText("PRO VIDYA " + juce::String(modeLabel) + " • ≥" + juce::String(researchConfig.confidenceThreshold * 100.0, 0)
        + "% confidence • " + juce::String(items.size()) + " sources • " + juce::String(done)
        + " researched • " + juce::String(pending.size()) + " waiting • " + queueLabel
        + " • PDF:" + (tools.popplerPdfText ? "✓" : "—")
        + " OCR:" + (tools.tesseractOcr ? "✓" : "—")
        + " ASR:" + (tools.whisperCpp ? "✓" : "—")
        + " DOC:" + (tools.pandocDocument ? "✓" : "—"),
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
    const auto reportFile = file.getSiblingFile(item.id + "-structured-review.json");
    const auto modelPath = whisperModelFile.existsAsFile() ? whisperModelFile.getFullPathName() : "NONE";
    command = "PROCESS_LEARNING_MATERIAL|" + file.getFullPathName() + "|" + modelPath + "|" + reportFile.getFullPathName();
    activeLearningMaterialId = item.id;
    activeLearningEvidenceId.clear();
    evidenceIdEditor.clear();
    const auto recoveryMarker = "[MV:" + item.id + "]";
    for (const auto& existingTask : officeRuntime.boss2().tasks())
    {
        const bool reviewable = existingTask.status == TaskStatus::AwaitingReview
            || existingTask.status == TaskStatus::Approved;
        if (existingTask.assignee == MemberId::Boss3Research
            && reviewable && existingTask.title.contains(recoveryMarker))
        {
            // A previous session may have closed after BOSS-3 returned its
            // report. Rebind the newly reclaimed queue item to that report
            // instead of dispatching duplicate extraction work.
            activeLearningTaskId = existingTask.taskId;
            learningStatusLabel.setText("Recovered pending PRO VIDYA review for "
                + item.fileName + ". Review the report and approve explicitly.",
                juce::dontSendNotification);
            refreshLearning();
            return;
        }
    }
    activeLearningTaskId = officeRuntime.boss2().delegateTask(MemberId::Boss3Research,
        recoveryMarker + " " + item.fileName, command, TaskPriority::High);
    if (activeLearningTaskId.isEmpty())
    {
        juce::String error;
        officeRuntime.learningSystem().failResearch(item.id, "BOSS-2 dispatch failed.", error);
        activeLearningMaterialId.clear();
    }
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
            const auto parsedEnvelope = juce::JSON::parse(report);
            const auto* envelopeObject = parsedEnvelope.getDynamicObject();
            const auto reportText = envelopeObject != nullptr
                ? envelopeObject->getProperty("reportText").toString() : report;

            if (!officeRuntime.learningSystem().isActiveResearchItem(activeLearningMaterialId))
            {
                officeRuntime.boss2().reviewTask(activeLearningTaskId, false,
                    "Research result discarded because the PRO VIDYA research queue was disabled or its active claim was withdrawn.");
                learningStatusLabel.setText("Research result discarded: RESEARCH OFF is a hard processing/approval gate.",
                    juce::dontSendNotification);
                activeLearningTaskId.clear();
                activeLearningMaterialId.clear();
                activeLearningEvidenceId.clear();
            }
            else if (task->reportSucceeded)
            {
                // Capture source provenance once, but never turn an extraction result
                // into an approval. The Office user must explicitly invoke
                // VERIFY + APPROVE EVIDENCE after reviewing the report.
                if (activeLearningEvidenceId.isEmpty())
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
                            reportText, "Automated local extraction is provisional; musical authenticity and interpretation require expert review.",
                            &evidenceRecord);
                    if (captured)
                    {
                        activeLearningEvidenceId = evidenceRecord.evidenceId;
                        evidenceIdEditor.setText(activeLearningEvidenceId, juce::dontSendNotification);
                        learningStatusLabel.setText("Research report ready. Review it, then explicitly select VERIFY + APPROVE EVIDENCE. Evidence: "
                            + activeLearningEvidenceId, juce::dontSendNotification);
                    }
                    else
                    {
                        learningStatusLabel.setText("Could not capture source evidence for BOSS-2 review: "
                            + originalSource.getFullPathName() + ". The report remains unapproved.",
                            juce::dontSendNotification);
                    }
                }
            }
            else
            {
                officeRuntime.boss2().reviewTask(activeLearningTaskId, false,
                    "BOSS-3 extraction failed; configure local tools and retry.");
                juce::String error;
                officeRuntime.learningSystem().failResearch(activeLearningMaterialId, report, error);
                learningStatusLabel.setText("BOSS-3 extraction failed; inspect the task report.",
                    juce::dontSendNotification);
                activeLearningTaskId.clear();
                activeLearningMaterialId.clear();
                activeLearningEvidenceId.clear();
            }
        }
        else if (task != nullptr && task->status == TaskStatus::Approved
            && activeLearningMaterialId.isNotEmpty())
        {
            // The only path to Approved for a PRO VIDYA task is the user's
            // explicit evidence-approval action in the Office workspace.
            juce::String error;
            if (officeRuntime.learningSystem().completeResearch(
                    activeLearningMaterialId, task->latestReport, error))
            {
                learningStatusLabel.setText("BOSS-2 explicitly approved the evidence-backed research report: "
                    + activeLearningEvidenceId, juce::dontSendNotification);
                activeLearningTaskId.clear();
                activeLearningMaterialId.clear();
                activeLearningEvidenceId.clear();
            }
            else
            {
                // Keep the active claim and task association so the durable
                // completion write can be retried on the next Office heartbeat.
                learningStatusLabel.setText("BOSS-2 approval is recorded, but PRO VIDYA completion could not be saved: "
                    + error, juce::dontSendNotification);
            }
        }
        else if (task != nullptr && (task->status == TaskStatus::NeedsRevision
            || task->status == TaskStatus::Failed || task->status == TaskStatus::Cancelled))
        {
            juce::String error;
            const auto reason = task->reviewNote.isNotEmpty() ? task->reviewNote
                : (task->failureReason.isNotEmpty() ? task->failureReason : "BOSS-2 returned the research task without approval.");
            officeRuntime.learningSystem().failResearch(activeLearningMaterialId, reason, error);
            learningStatusLabel.setText("Research was not approved; queue paused. " + reason,
                juce::dontSendNotification);
            activeLearningTaskId.clear();
            activeLearningMaterialId.clear();
            activeLearningEvidenceId.clear();
        }
    }
    refreshTasks();
    refreshPersistenceHealth();
}

void OfficeWorkspaceComponent::refreshPersistenceHealth()
{
    const auto message = officeRuntime.persistenceHealthMessage();
    const bool healthy = officeRuntime.isPersistenceReady();
    persistenceHealthLabel.setColour(juce::Label::textColourId,
        healthy ? Theme::sky : juce::Colour(0xffe08a72));
    persistenceHealthLabel.setText(message, juce::dontSendNotification);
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
    if (startupRecoveryDetails.isVisible()) startupRecoveryDetails.setBounds(area.removeFromTop(82));
    else startupRecoveryDetails.setBounds(0, 0, 0, 0);
    persistenceHealthLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(4);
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
    if (retryRecoveryButton.isVisible()) retryRecoveryButton.setBounds(action.removeFromLeft(142));
    else retryRecoveryButton.setBounds(0, 0, 0, 0);
    area.removeFromTop(8);
    taskInstructions.setBounds(area.removeFromTop(100));
    area.removeFromTop(8);
    taskChoice.setBounds(area.removeFromTop(30));
    area.removeFromTop(6);
    taskReport.setBounds(area.removeFromTop(juce::jmax(70, area.getHeight() - 373)));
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
    auto categoryRow = area.removeFromTop(30);
    learningMaterialChoice.setBounds(categoryRow.removeFromLeft(190)); categoryRow.removeFromLeft(5);
    learningCategory.setBounds(categoryRow.removeFromLeft(160)); categoryRow.removeFromLeft(5);
    confirmLearningCategoryButton.setBounds(categoryRow.removeFromLeft(104)); categoryRow.removeFromLeft(5);
    learningNewCategory.setBounds(categoryRow.removeFromLeft(180)); categoryRow.removeFromLeft(5);
    createLearningCategoryButton.setBounds(categoryRow.removeFromLeft(120));
    area.removeFromTop(4);
    auto learning = area.removeFromTop(30);
    addMaterialButton.setBounds(learning.removeFromLeft(110)); learning.removeFromLeft(5);
    researchToggleButton.setBounds(learning.removeFromLeft(110)); learning.removeFromLeft(5);
    processResearchButton.setBounds(learning.removeFromLeft(110)); learning.removeFromLeft(5);
    chooseWhisperModelButton.setBounds(learning.removeFromLeft(130));
    area.removeFromTop(3); learningStatusLabel.setBounds(area.removeFromTop(22));
    area.removeFromTop(4);
    auto boss3Settings = area.removeFromTop(30);
    boss3ModeChoice.setBounds(boss3Settings.removeFromLeft(100)); boss3Settings.removeFromLeft(5);
    boss3InputLimitChoice.setBounds(boss3Settings.removeFromLeft(90)); boss3Settings.removeFromLeft(5);
    boss3WorkerChoice.setBounds(boss3Settings.removeFromLeft(95)); boss3Settings.removeFromLeft(5);
    boss3ConfidenceSlider.setBounds(boss3Settings.removeFromLeft(135)); boss3Settings.removeFromLeft(5);
    boss3OfflineFirstToggle.setBounds(boss3Settings.removeFromLeft(105)); boss3Settings.removeFromLeft(5);
    boss3NetworkDownloadsToggle.setBounds(boss3Settings.removeFromLeft(150)); boss3Settings.removeFromLeft(5);
    saveBoss3SettingsButton.setBounds(boss3Settings);
    area.removeFromTop(2); boss3SettingsStatusLabel.setBounds(area.removeFromTop(22));
    area.removeFromTop(3);
    auto modelActions = area.removeFromTop(28);
    inspectModelPackageButton.setBounds(modelActions.removeFromLeft(150)); modelActions.removeFromLeft(5);
    modelLicenseReviewId.setBounds(modelActions.removeFromLeft(170)); modelActions.removeFromLeft(5);
    activateModelPackageButton.setBounds(modelActions.removeFromLeft(150)); modelActions.removeFromLeft(5);
    refreshModelCatalogButton.setBounds(modelActions);
    area.removeFromTop(2); modelPackageStatusLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(2); modelCatalogDetails.setBounds(area.removeFromTop(42));
    area.removeFromTop(3);
    auto presets = area.removeFromTop(30);
    presetStyleChoice.setBounds(presets.removeFromLeft(170)); presets.removeFromLeft(5);
    presetFamilyChoice.setBounds(presets.removeFromLeft(145)); presets.removeFromLeft(5);
    buildPresetButton.setBounds(presets.removeFromLeft(112)); presets.removeFromLeft(5);
    approvePresetButton.setBounds(presets.removeFromLeft(132));
    area.removeFromTop(2);
    presetStatusLabel.setBounds(area.removeFromTop(22));
}
}
