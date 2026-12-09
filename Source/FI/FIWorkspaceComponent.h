#pragma once
#include <JuceHeader.h>
#include <memory>
#include "FITrackOffice.h"
#include "../Office/Future/OfficeRuntime.h"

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
        percussionRecreate { "PERCUSSION RE-CREATE" },
        percussionRegenerate { "PERCUSSION RE-GENERATE" },
        percussionUndo { "PERCUSSION UNDO" };
    juce::Label status;
    std::array<juce::TextButton, FITrackOffice::percussionPadCount> padButtons;
    int selectedTrack = 0;
};
}
