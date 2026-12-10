#pragma once
#include <JuceHeader.h>
#include "Future/OfficeRuntime.h"
#include "Future/Boss2MusicRuleEngine.h"
#include "Future/RegionalRhythmIntelligence.h"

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
        storageButton { "CHOOSE STORAGE" }, backupButton { "BACKUP OFFICE" },
        restoreButton { "RESTORE OFFICE" },
        statusButton { "ASK STATUS" }, approveButton { "APPROVE" }, reviseButton { "RETURN FOR REVISION" },
        approveEvidenceButton { "VERIFY + APPROVE EVIDENCE" };
    juce::Label statusLabel;
    juce::ComboBox learningCategory;
    juce::TextButton addMaterialButton { "ADD MATERIAL" }, researchToggleButton { "RESEARCH OFF" }, processResearchButton { "PROCESS NEXT" };
    juce::Label learningStatusLabel;
    std::unique_ptr<juce::FileChooser> learningFileChooser, artistReviewChooser;
    std::unique_ptr<juce::FileChooser> storageFileChooser;
    std::unique_ptr<juce::FileChooser> backupParentChooser, restoreBackupChooser, restoreDestinationChooser;
    juce::String activeLearningTaskId, activeLearningMaterialId;
    juce::File whisperModelFile;
    juce::TextButton chooseWhisperModelButton { "WHISPER MODEL" };
    juce::TextButton trainTablaButton { "TRAIN TABLA BOLS" }, classifyTablaButton { "CLASSIFY BOL" }, importTalaButton { "IMPORT TALA REFERENCES" }, matchTalaButton { "MATCH TALA" };
    juce::Label rhythmStatusLabel;
    TablaBolLearningModel tablaBolModel;
    NamedTalaReferenceLibrary namedTalaLibrary;
    juce::File rhythmDataDirectory;
    std::unique_ptr<juce::FileChooser> rhythmFileChooser;
    juce::ComboBox presetStyleChoice, presetFamilyChoice;
    juce::TextButton buildPresetButton { "BUILD PRESET" }, validatePresetButton { "BOSS-2 VALIDATE" },
        approvePresetButton { "USER APPROVE" }, importArtistReviewButton { "IMPORT ARTIST REVIEW" };
    juce::Label presetStatusLabel;
    Boss2MusicRuleEngine presetEngine;
    juce::var pendingPreset;
    juce::File approvedPresetDirectory;
    juce::String selectedTaskId;
};
}
