#pragma once
#include <JuceHeader.h>
#include "Future/OfficeRuntime.h"
#include "Future/Boss2MusicRuleEngine.h"
#include "Future/OfficeAdvancedServices.h"
#include <memory>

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
    void processNextResearchItem();
    static juce::String statusName(TaskStatus status);

    OfficeRuntime& officeRuntime;
    juce::ComboBox assigneeChoice, taskChoice, priorityChoice;
    juce::TextEditor taskTitle, taskInstructions, taskReport, reviewNote, evidenceIdEditor;
    juce::TextButton delegateButton { "SEND TO BOSS-2" }, refreshButton { "REFRESH" },
        statusButton { "ASK STATUS" }, approveButton { "APPROVE" }, reviseButton { "RETURN FOR REVISION" },
        approveEvidenceButton { "VERIFY + APPROVE EVIDENCE" };
    juce::Label statusLabel;
    juce::ComboBox learningCategory;
    juce::TextEditor newCategoryName;
    juce::TextButton addMaterialButton { "ADD MATERIAL" }, researchToggleButton { "RESEARCH OFF" },
        processResearchButton { "PROCESS NEXT" }, createCategoryButton { "CREATE CATEGORY" };
    juce::Label learningStatusLabel;
    std::unique_ptr<juce::FileChooser> learningFileChooser;
    juce::String activeLearningTaskId, activeLearningMaterialId;
    juce::File whisperModelFile;
    juce::TextButton chooseWhisperModelButton { "WHISPER MODEL" };
    juce::ComboBox presetStyleChoice, presetFamilyChoice, presetSourceChoice, presetProposalChoice;
    juce::TextEditor presetProposalName;
    juce::TextButton buildPresetButton { "BUILD PRESET" }, submitPresetButton { "SUBMIT PROPOSAL" },
        validatePresetButton { "BOSS-2 VALIDATE" }, approvePresetButton { "USER APPROVE" };
    juce::Label presetStatusLabel;
    Boss2MusicRuleEngine presetEngine;
    juce::var pendingPreset;
    juce::StringArray presetSourceMaterialIds, presetProposalIds;
    juce::String pendingProposalId;
    juce::File approvedPresetDirectory;
    juce::TextButton createBackupButton { "CREATE OFFICE BACKUP" }, restoreBackupButton { "RESTORE TO NEW FOLDER" },
        creativeLibraryButton { "CREATIVE LIBRARY" };
    std::unique_ptr<juce::DocumentWindow> creativeLibraryWindow;
    juce::Label backupStatusLabel;
    juce::String selectedTaskId;
};
}
