#include "FIWorkspaceComponent.h"
#include "../UI/Theme.h"
#include <memory>
#include <cmath>
namespace mbp::fi
{
FIWorkspaceComponent::FIWorkspaceComponent(FITrackOffice& owner)
    : fi(owner)
{
    for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
        trackChoice.addItem("COMPOSITION SLOT " + juce::String(i + 1), i + 1);
    trackChoice.onChange = [this] { selectedTrack = trackChoice.getSelectedId() - 1; refresh(); };
    addAndMakeVisible(trackChoice);

    referenceChoice.addItem("VOCAL / MAIN MELODY", 1);
    referenceChoice.addItem("EXTERNAL MIDI", 2);
    referenceChoice.setSelectedId(1);
    referenceChoice.onChange = [this]
    {
        if (referenceChoice.getSelectedId() == 1)
            fi.useVocalMainMelodyReference();
        else
        {
            midiChooser = std::make_unique<juce::FileChooser>("Select external MIDI reference", juce::File{}, "*.mid;*.midi");
            midiChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& chooser)
                {
                    const auto file = chooser.getResult();
                    if (file.existsAsFile() && fi.setExternalMidiReference(file))
                        status.setText("External MIDI reference selected: " + file.getFileName(), juce::dontSendNotification);
                    else
                        referenceChoice.setSelectedId(1, juce::dontSendNotification);
                    refresh();
                });
        }
        refresh();
    };
    addAndMakeVisible(referenceChoice);

    addAndMakeVisible(addTrack); addAndMakeVisible(duplicate);
    addAndMakeVisible(recreate); addAndMakeVisible(regenerate);
    addAndMakeVisible(mute); addAndMakeVisible(solo); addAndMakeVisible(lock); addAndMakeVisible(undo);
    addAndMakeVisible(showPads); addAndMakeVisible(showPianoRoll);
    pianoRoll = std::make_unique<PianoRollComponent>(fi, [this] { return selectedTrack; });
    addChildComponent(*pianoRoll);
    showPads.onClick = [this] { pianoRollVisible = false; pianoRoll->setVisible(false); refresh(); resized(); };
    showPianoRoll.onClick = [this] { pianoRollVisible = true; pianoRoll->setVisible(true); refresh(); resized(); };
    addTrack.onClick = [this]
    {
        const int id = fi.createTrack("Instrument " + juce::String(fi.compositionTrackCount() + 1), 1);
        if (id >= 0) { selectedTrack = id; refresh(); }
    };
    duplicate.onClick = [this]
    {
        const int id = fi.duplicateTrack(selectedTrack);
        if (id >= 0) { selectedTrack = id; refresh(); }
    };
    recreate.onClick = [this]
    {
        const auto task = fi.requestTrackWork(selectedTrack, FITrackOffice::Operation::Recreate);
        status.setText(task.isNotEmpty() ? "BOSS-2 assigned RE-CREATE to BOSS-1. Awaiting BOSS-2 review." :
            "Request rejected: track is inactive or locked.", juce::dontSendNotification);
    };
    regenerate.onClick = [this]
    {
        const auto task = fi.requestTrackWork(selectedTrack, FITrackOffice::Operation::Regenerate);
        status.setText(task.isNotEmpty() ? "BOSS-2 assigned RE-GENERATE to BOSS-1. Awaiting BOSS-2 review." :
            "Request rejected: track is inactive or locked.", juce::dontSendNotification);
    };
    mute.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackMute(selectedTrack,!t.muted); refresh(); };
    solo.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackSolo(selectedTrack,!t.solo); refresh(); };
    lock.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackLock(selectedTrack,!t.locked); refresh(); };
    undo.onClick = [this] { status.setText(fi.undoTrack(selectedTrack) ? "Previous track version restored." : "No unlocked history version available.", juce::dontSendNotification); refresh(); };

    status.setColour(juce::Label::textColourId, Theme::sky);
    status.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(status);
    padSelectionLabel.setColour(juce::Label::textColourId, Theme::muted);
    addAndMakeVisible(padSelectionLabel);
    padLayerChoice.addItem("LOW", 1);
    padLayerChoice.addItem("MID", 2);
    padLayerChoice.addItem("HIGH", 3);
    padLayerChoice.addItem("FX", 4);
    padLayerChoice.setSelectedId(2, juce::dontSendNotification);
    padLayerChoice.onChange = [this]
    {
        auto pad = fi.getPercussionPad(selectedPad);
        if (pad.locked) { status.setText("Unlock the selected pad before changing its layer.", juce::dontSendNotification); return; }
        pad.layer = static_cast<FITrackOffice::PadLayer>(juce::jlimit(0, 3, padLayerChoice.getSelectedId() - 1));
        fi.setPercussionPad(selectedPad, pad);
        refresh();
    };
    addAndMakeVisible(padLayerChoice);
    padVelocitySlider.setRange(1.0, 127.0, 1.0);
    padVelocitySlider.setSliderStyle(juce::Slider::LinearHorizontal);
    padVelocitySlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);
    padVelocitySlider.setValue(96, juce::dontSendNotification);
    padVelocitySlider.onValueChange = [this]
    {
        auto pad = fi.getPercussionPad(selectedPad);
        if (pad.locked) return;
        pad.velocity = juce::jlimit(1, 127, (int) std::round(padVelocitySlider.getValue()));
        fi.setPercussionPad(selectedPad, pad);
    };
    addAndMakeVisible(padVelocitySlider);
    padLockButton.onClick = [this]
    {
        const auto& pad = fi.getPercussionPad(selectedPad);
        fi.setPercussionPadLock(selectedPad, !pad.locked);
        refresh();
    };
    addAndMakeVisible(padLockButton);
    padStepsLabel.setText("STEPS", juce::dontSendNotification);
    padStepsLabel.setColour(juce::Label::textColourId, Theme::muted);
    addAndMakeVisible(padStepsLabel);
    for (int step = 0; step < 16; ++step)
    {
        auto& stepButton = padStepButtons[static_cast<size_t>(step)];
        stepButton.setButtonText(juce::String(step + 1));
        stepButton.setClickingTogglesState(true);
        stepButton.onClick = [this, step]
        {
            auto pad = fi.getPercussionPad(selectedPad);
            if (pad.locked) return;
            pad.stepMask = static_cast<std::uint16_t>(pad.stepMask ^ (1u << step));
            fi.setPercussionPad(selectedPad, pad);
            refresh();
        };
        addAndMakeVisible(stepButton);
    }
    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setButtonText(juce::String(i + 1));
        button.setClickingTogglesState(true);
        button.onClick = [this, i]
        {
            selectedPad = i;
            auto pad = fi.getPercussionPad(i);
            if (pad.locked)
            {
                status.setText("Selected PAD " + juce::String(i + 1) + " is locked. Use UNLOCK PAD to edit it.",
                               juce::dontSendNotification);
                refresh();
                return;
            }
            pad.enabled = !pad.enabled;
            fi.setPercussionPad(i, pad);
            refresh();
        };
        addAndMakeVisible(button);
    }
    refresh();
    startTimerHz(3);
}

void FIWorkspaceComponent::refresh()
{
    const int appliedApprovedDrafts = fi.syncApprovedResults();
    if (appliedApprovedDrafts > 0)
        status.setText("BOSS-2 approved and applied " + juce::String(appliedApprovedDrafts)
            + " BOSS-1 MIDI draft(s) to FI tracks.", juce::dontSendNotification);
    const auto& track = fi.getTrack(selectedTrack);
    if (!track.active)
    {
        selectedTrack = -1;
        for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
            if (fi.getTrack(i).active) { selectedTrack = i; break; }
        if (selectedTrack < 0) selectedTrack = 0;
    }
    const auto& selected = fi.getTrack(selectedTrack);
    trackChoice.clear(juce::dontSendNotification);
    for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
    {
        const auto& item = fi.getTrack(i);
        if (item.active)
            trackChoice.addItem(item.name + "  •  CH " + juce::String(item.midiChannel), i + 1);
    }
    trackChoice.setSelectedId(selectedTrack + 1, juce::dontSendNotification);
    mute.setButtonText(selected.muted ? "UNMUTE" : "MUTE");
    solo.setButtonText(selected.solo ? "UNSOLO" : "SOLO");
    lock.setButtonText(selected.locked ? "UNLOCK" : "LOCK");
    duplicate.setEnabled(selected.active && fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    addTrack.setEnabled(fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    undo.setEnabled(fi.historyDepth(selectedTrack) > 0 && !selected.locked);
    pianoRoll->setVisible(pianoRollVisible);
    pianoRoll->refresh();
    showPads.setToggleState(!pianoRollVisible, juce::dontSendNotification);
    showPianoRoll.setToggleState(pianoRollVisible, juce::dontSendNotification);
    padSelectionLabel.setVisible(!pianoRollVisible);
    padLayerChoice.setVisible(!pianoRollVisible);
    padVelocitySlider.setVisible(!pianoRollVisible);
    padLockButton.setVisible(!pianoRollVisible);
    padStepsLabel.setVisible(!pianoRollVisible);
    const auto& selectedPadState = fi.getPercussionPad(selectedPad);
    padSelectionLabel.setText("PAD " + juce::String(selectedPad + 1), juce::dontSendNotification);
    padLayerChoice.setSelectedId(static_cast<int>(selectedPadState.layer) + 1, juce::dontSendNotification);
    padVelocitySlider.setValue(selectedPadState.velocity, juce::dontSendNotification);
    padLayerChoice.setEnabled(!selectedPadState.locked);
    padVelocitySlider.setEnabled(!selectedPadState.locked);
    padLockButton.setButtonText(selectedPadState.locked ? "UNLOCK PAD" : "LOCK PAD");
    for (int step = 0; step < 16; ++step)
    {
        auto& stepButton = padStepButtons[static_cast<size_t>(step)];
        const bool active = (selectedPadState.stepMask & (1u << step)) != 0;
        stepButton.setVisible(!pianoRollVisible);
        stepButton.setToggleState(active, juce::dontSendNotification);
        stepButton.setEnabled(!selectedPadState.locked);
        stepButton.setColour(juce::TextButton::buttonColourId,
            active ? Theme::sky.withAlpha(0.22f) : Theme::panelRaised);
    }
    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        const auto& pad = fi.getPercussionPad(i);
        padButtons[static_cast<size_t>(i)].setVisible(!pianoRollVisible);
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setToggleState(pad.enabled, juce::dontSendNotification);
        button.setEnabled(true);
        button.setColour(juce::TextButton::buttonColourId,
            pad.locked ? Theme::panelEdge : (pad.enabled ? Theme::sky.withAlpha(0.18f) : Theme::panelRaised));
    }
    repaint();
}

void FIWorkspaceComponent::timerCallback()
{
    refresh();
}

void FIWorkspaceComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(Theme::panelRaised);
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.0f);
    auto header = getLocalBounds().reduced(12);
    g.setColour(Theme::sky);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    g.drawText("FI OFFICE  /  TRACK EXECUTION & PERCUSSION", header.removeFromTop(24), juce::Justification::centredLeft);
    g.setColour(Theme::muted);
    g.setFont(11.0f);
    g.drawText("MAX 20 SLOTS (COMPOSITION + OPTIONAL EXTERNAL MIDI)  •  40 PERCUSSION PADS OUTSIDE SLOT COUNT",
        header.removeFromTop(20), juce::Justification::centredLeft);
}

void FIWorkspaceComponent::resized()
{
    auto area = getLocalBounds().reduced(14);
    area.removeFromTop(48);
    auto row = area.removeFromTop(34);
    trackChoice.setBounds(row.removeFromLeft(220)); row.removeFromLeft(8);
    referenceChoice.setBounds(row.removeFromLeft(190)); row.removeFromLeft(8);
    addTrack.setBounds(row.removeFromLeft(100)); row.removeFromLeft(5);
    duplicate.setBounds(row.removeFromLeft(100));
    area.removeFromTop(6);
    auto actions = area.removeFromTop(34);
    juce::Component* controls[] = { &recreate, &regenerate, &mute, &solo, &lock, &undo, &showPads, &showPianoRoll };
    const int widths[] = { 104, 112, 76, 76, 76, 76, 86, 104 };
    for (size_t i=0;i<8;++i) { controls[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(2)); actions.removeFromLeft(4); }
    area.removeFromTop(5);
    status.setBounds(area.removeFromTop(26));
    area.removeFromTop(6);
    if (pianoRollVisible)
    {
        pianoRoll->setBounds(area);
        return;
    }
    auto padOptions = area.removeFromTop(28);
    padSelectionLabel.setBounds(padOptions.removeFromLeft(66));
    padOptions.removeFromLeft(5);
    padLayerChoice.setBounds(padOptions.removeFromLeft(100));
    padOptions.removeFromLeft(8);
    padVelocitySlider.setBounds(padOptions.removeFromLeft(190));
    padOptions.removeFromLeft(8);
    padLockButton.setBounds(padOptions.removeFromLeft(105));
    area.removeFromTop(4);
    auto steps = area.removeFromTop(26);
    padStepsLabel.setBounds(steps.removeFromLeft(52));
    steps.removeFromLeft(4);
    const int stepGap = 3;
    const int stepWidth = juce::jmax(16, (steps.getWidth() - stepGap * 15) / 16);
    for (int step = 0; step < 16; ++step)
    {
        padStepButtons[static_cast<size_t>(step)].setBounds(steps.getX() + step * (stepWidth + stepGap),
            steps.getY(), stepWidth, steps.getHeight());
    }
    area.removeFromTop(5);
    const int gap = 5;
    const int cellW = (area.getWidth() - gap * 9) / 10;
    const int cellH = juce::jmax(26, (area.getHeight() - gap * 3) / 4);
    for (int i=0;i<FITrackOffice::percussionPadCount;++i)
    {
        const int r=i/10, c=i%10;
        padButtons[static_cast<size_t>(i)].setBounds(area.getX()+c*(cellW+gap),
            area.getY()+r*(cellH+gap),cellW,cellH);
    }
}
}
