#pragma once
#include <JuceHeader.h>
#include <memory>
#include "FITrackOffice.h"
#include "FIRealtimeEngine.h"
#include "../Office/Future/OfficeRuntime.h"

namespace mbp::fi
{
class FIPianoRollComponent;
class FIWorkspaceComponent final : public juce::Component, private juce::Timer
{
public:
    explicit FIWorkspaceComponent(FITrackOffice& office, FIRealtimeEngine& realtime);
    ~FIWorkspaceComponent() override;
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override;
    void refresh();
    FITrackOffice& fi;
    FIRealtimeEngine& realtime;
    std::array<juce::TextButton, 16> stepButtons;
    juce::Slider tempo, volume, pan, rootNote, velocity, gate;
    juce::ComboBox divisionChoice, sectionChoice;
    juce::Slider sectionBars;
    juce::ComboBox scaleChoice;
    juce::TextButton generatorEnabled { "MIDI OUTPUT" };
    StepMidiGenerator::Parameters selectedParameters;
    juce::ComboBox trackChoice, referenceChoice;
    std::unique_ptr<juce::FileChooser> midiChooser;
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
};
}
