#pragma once
#include <JuceHeader.h>
#include <memory>
#include "FITrackOffice.h"
#include "FIRealtimeEngine.h"
#include "../Office/Future/OfficeRuntime.h"

namespace mbp::fi
{
class FIWorkspaceComponent final : public juce::Component, private juce::Timer
{
public:
    explicit FIWorkspaceComponent(FITrackOffice& office, FIRealtimeEngine& realtime);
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
        recreate { "RE-CREATE" }, regenerate { "RE-GENERATE" },
        mute { "MUTE" }, solo { "SOLO" }, lock { "LOCK" }, undo { "UNDO" };
    juce::Label status;
    std::array<juce::TextButton, FITrackOffice::percussionPadCount> padButtons;
    int selectedTrack = 0;
};
}
