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
    FITrackOffice& fi;\n    FIRealtimeEngine& realtime;\n    std::array<juce::TextButton, 16> stepButtons;\n    juce::Slider tempo, volume, pan;\n    juce::ComboBox scaleChoice;\n    juce::TextButton generatorEnabled { "MIDI OUTPUT" };\n    StepMidiGenerator::Parameters selectedParameters;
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
