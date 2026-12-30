#pragma once
#include <JuceHeader.h>
#include "Future/OfficeRuntime.h"
#include "Future/Boss2MusicRuleEngine.h"
#include "Future/Boss3ModelIntelligenceManager.h"

namespace mbp::office
{
class OfficeWorkspaceComponent final : public juce::Component, private juce::Timer
{
public:
    explicit OfficeWorkspaceComponent(OfficeRuntime& runtime);
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    void refreshTasks();
    void refreshSelectedTask();
    void refreshLearning();
    void refreshPersistenceHealth();
    void processNextResearchItem();
    static juce::String statusName(TaskStatus status);

    OfficeRuntime& officeRuntime;
    juce::ComboBox assigneeChoice, taskChoice, priorityChoice;
    juce::TextEditor taskTitle, taskInstructions, taskReport, reviewNote, evidenceIdEditor;
    juce::TextButton delegateButton { "SEND TO BOSS-2" }, refreshButton { "REFRESH" }, retryRecoveryButton { "RETRY RECOVERY" },
        statusButton { "ASK STATUS" }, approveButton { "APPROVE" }, reviseButton { "RETURN FOR REVISION" },
        approveEvidenceButton { "VERIFY + APPROVE EVIDENCE" };
    juce::Label statusLabel, persistenceHealthLabel;
    juce::TextEditor startupRecoveryDetails;
    juce::ComboBox learningCategory, learningMaterialChoice;
    juce::TextEditor learningNewCategory;
    juce::TextButton createLearningCategoryButton { "CREATE CATEGORY" }, confirmLearningCategoryButton { "SET CATEGORY" };
    juce::TextButton addMaterialButton { "ADD MATERIAL" }, researchToggleButton { "RESEARCH OFF" }, processResearchButton { "PROCESS NEXT" };
    juce::Label learningStatusLabel;
    std::unique_ptr<juce::FileChooser> learningFileChooser;
    juce::String activeLearningTaskId, activeLearningMaterialId, activeLearningEvidenceId;
    juce::File whisperModelFile;
    juce::TextButton chooseWhisperModelButton { "WHISPER MODEL" };
    juce::ComboBox boss3ModeChoice, boss3InputLimitChoice, boss3WorkerChoice;
    juce::Slider boss3ConfidenceSlider;
    juce::ToggleButton boss3OfflineFirstToggle { "OFFLINE FIRST" };
    juce::ToggleButton boss3NetworkDownloadsToggle { "ALLOW MODEL DOWNLOADS" };
    juce::TextButton saveBoss3SettingsButton { "SAVE BOSS-3 SETTINGS" };
    juce::Label boss3SettingsStatusLabel;
    juce::TextButton inspectModelPackageButton { "INSPECT MODEL MANIFEST" }, activateModelPackageButton { "REGISTER VERIFIED MODEL" }, refreshModelCatalogButton { "REFRESH MODEL CATALOG" };
    juce::TextEditor modelLicenseReviewId, modelCatalogDetails;
    juce::Label modelPackageStatusLabel;
    Boss3ModelPackageInfo pendingModelPackage;
    bool pendingModelPackageValid = false;
    juce::ComboBox presetStyleChoice, presetFamilyChoice;
    juce::TextButton buildPresetButton { "BUILD PRESET" }, approvePresetButton { "APPROVE PRESET" };
    juce::Label presetStatusLabel;
    Boss2MusicRuleEngine presetEngine;
    juce::var pendingPreset;
    juce::File approvedPresetDirectory;
    juce::String selectedTaskId;
};
}
