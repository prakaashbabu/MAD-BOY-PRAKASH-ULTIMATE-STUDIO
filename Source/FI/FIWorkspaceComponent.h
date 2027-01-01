#pragma once
#include <JuceHeader.h>
#include <memory>
#include "FITrackOffice.h"
#include "FIRealtimeEngine.h"
#include "../Office/Future/OfficeRuntime.h"
#include "../Core/ConfigService.h"

namespace mbp::fi
{
class FIPianoRollComponent;
class FIWorkspaceComponent final : public juce::Component, private juce::Timer
{
public:
    explicit FIWorkspaceComponent(FITrackOffice& office, FIRealtimeEngine& realtime, mbp::ConfigService& settings, office::Boss2IntelligentCore& boss2);
    ~FIWorkspaceComponent() override;
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override;
    void refresh();
    void refreshBoss2Dashboard();
    void setDashboardVisibility();
    void showSelectedBoss2Task();
    FITrackOffice& fi;
    FIRealtimeEngine& realtime;
    mbp::ConfigService& config;
    office::Boss2IntelligentCore& boss2;
    std::array<juce::TextButton, 16> stepButtons;
    juce::Slider tempo, volume, pan, rootNote, velocity, gate;
    juce::ComboBox divisionChoice, sectionChoice, styleChoice;
    juce::Slider sectionBars;
    juce::ComboBox scaleChoice;
    juce::TextButton generatorEnabled { "MIDI OUTPUT" };
    StepMidiGenerator::Parameters selectedParameters;
    juce::ComboBox trackChoice, referenceChoice, midiSourceTrackChoice;
    std::unique_ptr<juce::FileChooser> midiChooser;
    juce::TextButton importExternalMidi { "IMPORT MIDI → TRACK" }, importAllExternalMidi { "IMPORT ALL MIDI TRACKS" };
    juce::TextButton addTrack { "ADD TRACK" }, duplicate { "DUPLICATE" },
        recreate { "RE-CREATE" }, regenerate { "RE-GENERATE" }, approveApply { "APPROVE / APPLY" },
        mute { "MUTE" }, solo { "SOLO" }, lock { "LOCK" }, undo { "UNDO" };
    juce::Label status;
    juce::TextButton pianoRollToggle { "PIANO ROLL" }, exportMidi { "EXPORT MIDI" }, exportAllMidi { "EXPORT ALL" };
    std::unique_ptr<juce::FileChooser> midiExportChooser;
    std::unique_ptr<FIPianoRollComponent> pianoRoll;
    bool pianoRollVisible = false;
    std::array<juce::TextButton, FITrackOffice::percussionPadCount> padButtons;
    std::array<juce::TextButton, 16> padStepButtons;
    juce::ComboBox padLayerChoice;
    juce::Slider padVelocity;
    juce::TextButton padLockToggle { "LOCK PAD" };
    juce::Label padSelectionStatus;
    int selectedPad = 0;
    int selectedTrack = 0;
    int lastPianoRollTrack = -1;
    bool boss2DashboardVisible = false;
    juce::String selectedBoss2TaskId;
    juce::String lastBoss2DashboardSignature = "__initial__";
    juce::TextButton boss2DashboardToggle { "BOSS-2 DASHBOARD" };
    juce::ComboBox taskAssigneeChoice, taskPriorityChoice, boss2TaskChoice;
    juce::TextEditor taskTitleEditor, taskInstructionsEditor, taskReportViewer, taskReviewNoteEditor;
    juce::TextButton createOfficeTask { "CREATE TASK" }, refreshOfficeTasks { "REFRESH" },
        approveOfficeTask { "APPROVE" }, reviseOfficeTask { "REQUEST REVISION" },
        retryOfficeTask { "RETRY" }, cancelOfficeTask { "CANCEL" },
        requestOfficeTaskStatus { "REQUEST STATUS" }, applyApprovedOfficeTask { "APPLY TO FI" };
    juce::Label officeDashboardStatus;
};
}
