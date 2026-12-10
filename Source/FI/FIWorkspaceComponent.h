#pragma once
#include <JuceHeader.h>
#include <memory>
#include "FITrackOffice.h"
#include "../Office/Future/OfficeRuntime.h"
#include "PianoRollComponent.h"

namespace mbp::fi
{
class FIWorkspaceComponent final : public juce::Component, private juce::Timer
{
public:
    explicit FIWorkspaceComponent(FITrackOffice& office);
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override;
    void refresh();
    FITrackOffice& fi;
    juce::ComboBox trackChoice, referenceChoice;
    std::unique_ptr<juce::FileChooser> midiChooser;
    juce::TextButton addTrack { "ADD TRACK" }, duplicate { "DUPLICATE" },
        recreate { "RE-CREATE" }, regenerate { "RE-GENERATE" },
        mute { "MUTE" }, solo { "SOLO" }, lock { "LOCK" }, undo { "UNDO" },
        showPads { "40 PADS" }, showPianoRoll { "PIANO ROLL" };
    std::unique_ptr<PianoRollComponent> pianoRoll;
    bool pianoRollVisible = false;
    juce::Label status, padSelectionLabel, padStepsLabel;
    juce::ComboBox padLayerChoice;
    juce::Slider padVelocitySlider;
    juce::TextButton padLockButton { "LOCK PAD" };
    std::array<juce::TextButton, FITrackOffice::percussionPadCount> padButtons;
    std::array<juce::TextButton, 16> padStepButtons;
    int selectedTrack = 0;
    int selectedPad = 0;
};
}
