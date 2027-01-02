#include "FIWorkspaceComponent.h"
#include "../UI/Theme.h"
#include <memory>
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
    addAndMakeVisible(output);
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
    output.setTooltip("Enable or disable this FI track on the single merged VST3 MIDI output. This is independent of Mute.");
    output.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackOutputEnabled(selectedTrack,!t.outputEnabled); refresh(); };
    mute.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackMute(selectedTrack,!t.muted); refresh(); };
    solo.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackSolo(selectedTrack,!t.solo); refresh(); };
    lock.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackLock(selectedTrack,!t.locked); refresh(); };
    undo.onClick = [this] { status.setText(fi.undoTrack(selectedTrack) ? "Previous track version restored." : "No unlocked history version available.", juce::dontSendNotification); refresh(); };

    status.setColour(juce::Label::textColourId, Theme::sky);
    status.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(status);

    volumeLabel.setText("TRACK VOLUME", juce::dontSendNotification);
    panLabel.setText("TRACK PAN", juce::dontSendNotification);
    for (auto* label : { &volumeLabel, &panLabel })
    {
        label->setColour(juce::Label::textColourId, Theme::muted);
        label->setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        label->setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(*label);
    }
    trackVolume.setSliderStyle(juce::Slider::LinearHorizontal);
    trackVolume.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 20);
    trackVolume.setRange(0.0, 100.0, 1.0);
    trackVolume.setTooltip("Selected FI track MIDI volume (CC 7).");
    trackVolume.onValueChange = [this]
    {
        const auto& track = fi.getTrack(selectedTrack);
        if (track.active)
            fi.setTrackVolumePan(selectedTrack, static_cast<float>(trackVolume.getValue() / 100.0), track.pan);
    };
    trackPan.setSliderStyle(juce::Slider::LinearHorizontal);
    trackPan.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 20);
    trackPan.setRange(-100.0, 100.0, 1.0);
    trackPan.setTooltip("Selected FI track MIDI pan (CC 10).");
    trackPan.onValueChange = [this]
    {
        const auto& track = fi.getTrack(selectedTrack);
        if (track.active)
            fi.setTrackVolumePan(selectedTrack, track.volume, static_cast<float>(trackPan.getValue() / 100.0));
    };
    addAndMakeVisible(trackVolume);
    addAndMakeVisible(trackPan);

    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setButtonText(juce::String(i + 1));
        button.setClickingTogglesState(true);
        button.onClick = [this, i]
        {
            auto pad = fi.getPercussionPad(i);
            if (pad.locked) { status.setText("Pad is locked.", juce::dontSendNotification); return; }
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
    output.setButtonText(selected.outputEnabled ? "MIDI OUTPUT ON" : "MIDI OUTPUT OFF");
    output.setEnabled(selected.active && !selected.locked);
    mute.setButtonText(selected.muted ? "UNMUTE" : "MUTE");
    solo.setButtonText(selected.solo ? "UNSOLO" : "SOLO");
    lock.setButtonText(selected.locked ? "UNLOCK" : "LOCK");
    duplicate.setEnabled(selected.active && fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    addTrack.setEnabled(fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    undo.setEnabled(fi.historyDepth(selectedTrack) > 0 && !selected.locked);
    trackVolume.setEnabled(selected.active && !selected.locked);
    trackPan.setEnabled(selected.active && !selected.locked);
    if (!trackVolume.isMouseButtonDown())
        trackVolume.setValue(static_cast<double>(selected.volume) * 100.0, juce::dontSendNotification);
    if (!trackPan.isMouseButtonDown())
        trackPan.setValue(static_cast<double>(selected.pan) * 100.0, juce::dontSendNotification);
    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        const auto& pad = fi.getPercussionPad(i);
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setToggleState(pad.enabled, juce::dontSendNotification);
        button.setEnabled(!pad.locked);
        button.setColour(juce::TextButton::buttonColourId,
            pad.enabled ? Theme::sky.withAlpha(0.18f) : Theme::panelRaised);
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
    juce::Component* controls[] = { &recreate, &regenerate, &output, &mute, &solo, &lock, &undo };
    const int widths[] = { 104, 112, 116, 76, 76, 76, 76 };
    for (size_t i=0;i<7;++i) { controls[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(2)); actions.removeFromLeft(3); }
    area.removeFromTop(5);
    status.setBounds(area.removeFromTop(26));
    area.removeFromTop(4);
    auto mix = area.removeFromTop(28);
    volumeLabel.setBounds(mix.removeFromLeft(88));
    trackVolume.setBounds(mix.removeFromLeft(juce::jmax(120, mix.getWidth() / 2 - 100)));
    panLabel.setBounds(mix.removeFromLeft(72));
    trackPan.setBounds(mix);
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
