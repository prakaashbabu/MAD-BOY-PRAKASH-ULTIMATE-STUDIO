#include "FIWorkspaceComponent.h"
#include "../UI/Theme.h"
#include <memory>
namespace mbp::fi
{
FIWorkspaceComponent::FIWorkspaceComponent(FITrackOffice& owner, FIRealtimeEngine& engine)
    : fi(owner), realtime(engine)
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
    tempo.setSliderStyle(juce::Slider::LinearHorizontal);
    tempo.setRange(30.0, 300.0, 1.0);
    tempo.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
    tempo.setTextValueSuffix(" BPM");
    tempo.onValueChange = [this] {
        selectedParameters.tempoBpm = static_cast<float>(tempo.getValue());
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(tempo);
    rootNote.setSliderStyle(juce::Slider::LinearHorizontal); rootNote.setRange(0,127,1); rootNote.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); rootNote.setTooltip("MIDI root note");
    velocity.setSliderStyle(juce::Slider::LinearHorizontal); velocity.setRange(1,127,1); velocity.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); velocity.setTooltip("MIDI velocity");
    gate.setSliderStyle(juce::Slider::LinearHorizontal); gate.setRange(0.10,1.0,0.01); gate.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); gate.setTooltip("Note gate length");
    auto updateGenerator = [this] { const auto& t=fi.getTrack(selectedTrack); realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan); };
    rootNote.onValueChange=[this,updateGenerator]{selectedParameters.rootNote=(int)rootNote.getValue();updateGenerator();};
    velocity.onValueChange=[this,updateGenerator]{selectedParameters.velocity=(int)velocity.getValue();updateGenerator();};
    gate.onValueChange=[this,updateGenerator]{selectedParameters.gate=(float)gate.getValue();updateGenerator();};
    addAndMakeVisible(rootNote); addAndMakeVisible(velocity); addAndMakeVisible(gate);
    divisionChoice.addItem("1/4",1); divisionChoice.addItem("1/8",2); divisionChoice.addItem("1/16",4);
    divisionChoice.onChange=[this,updateGenerator]{selectedParameters.stepDivision=divisionChoice.getSelectedId();updateGenerator();};
    addAndMakeVisible(divisionChoice);
    volume.setSliderStyle(juce::Slider::LinearHorizontal);
    volume.setRange(0.0, 1.0, 0.01);
    volume.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
    pan.setSliderStyle(juce::Slider::LinearHorizontal);
    pan.setRange(-1.0, 1.0, 0.01);
    pan.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
    volume.onValueChange = [this] { fi.setTrackVolumePan(selectedTrack, (float) volume.getValue(), (float) pan.getValue()); };
    pan.onValueChange = [this] { fi.setTrackVolumePan(selectedTrack, (float) volume.getValue(), (float) pan.getValue()); };
    addAndMakeVisible(volume); addAndMakeVisible(pan);
    scaleChoice.addItem("MAJOR", 1); scaleChoice.addItem("NATURAL MINOR", 2);
    scaleChoice.onChange = [this] {
        selectedParameters.scale = scaleChoice.getSelectedId() == 2 ? 1 : 0;
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(scaleChoice);
    generatorEnabled.setClickingTogglesState(true);
    generatorEnabled.onClick = [this] {
        selectedParameters.enabled = generatorEnabled.getToggleState();
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(generatorEnabled);
    for (int i = 0; i < 16; ++i) {
        auto& b = stepButtons[(size_t)i];
        b.setButtonText(juce::String(i + 1)); b.setClickingTogglesState(true);
        b.onClick = [this, i] {
            selectedParameters.stepMask = static_cast<std::uint16_t>(selectedParameters.stepMask ^ (1u << i));
            const auto& t = fi.getTrack(selectedTrack);
            realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
        };
        addAndMakeVisible(b);
    }
    tempo.setSliderStyle(juce::Slider::LinearHorizontal); tempo.setRange(30.0,300.0,1.0); tempo.setTextBoxStyle(juce::Slider::TextBoxRight,false,58,22); tempo.setTextValueSuffix(" BPM");
    tempo.onValueChange=[this]{selectedParameters.tempoBpm=(float)tempo.getValue();const auto& t=fi.getTrack(selectedTrack);realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan);}; addAndMakeVisible(tempo);
    volume.setSliderStyle(juce::Slider::LinearHorizontal);volume.setRange(0.0,1.0,0.01);volume.setTextBoxStyle(juce::Slider::TextBoxRight,false,42,22);
    pan.setSliderStyle(juce::Slider::LinearHorizontal);pan.setRange(-1.0,1.0,0.01);pan.setTextBoxStyle(juce::Slider::TextBoxRight,false,42,22);
    volume.onValueChange=[this]{fi.setTrackVolumePan(selectedTrack,(float)volume.getValue(),(float)pan.getValue());refresh();};
    pan.onValueChange=[this]{fi.setTrackVolumePan(selectedTrack,(float)volume.getValue(),(float)pan.getValue());refresh();};
    addAndMakeVisible(volume);addAndMakeVisible(pan);
    scaleChoice.addItem("MAJOR",1);scaleChoice.addItem("NATURAL MINOR",2);scaleChoice.onChange=[this]{selectedParameters.scale=scaleChoice.getSelectedId()==2?1:0;const auto& t=fi.getTrack(selectedTrack);realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan);};addAndMakeVisible(scaleChoice);
    generatorEnabled.setClickingTogglesState(true);generatorEnabled.onClick=[this]{selectedParameters.enabled=generatorEnabled.getToggleState();const auto& t=fi.getTrack(selectedTrack);realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan);};addAndMakeVisible(generatorEnabled);
    for(int i=0;i<16;++i){auto& b=stepButtons[(size_t)i];b.setButtonText(juce::String(i+1));b.setClickingTogglesState(true);b.onClick=[this,i]{selectedParameters.stepMask=(std::uint16_t)(selectedParameters.stepMask^(1u<<i));const auto& t=fi.getTrack(selectedTrack);realtime.setTrack(selectedTrack,selectedParameters,t.active,t.muted,t.solo,t.volume,t.pan);};addAndMakeVisible(b);}

    addAndMakeVisible(addTrack); addAndMakeVisible(duplicate);
    addAndMakeVisible(recreate); addAndMakeVisible(regenerate);
    addAndMakeVisible(mute); addAndMakeVisible(solo); addAndMakeVisible(lock); addAndMakeVisible(undo);
    addTrack.onClick = [this]
    {
        const int id = fi.createTrack("Instrument " + juce::String(fi.compositionTrackCount() + 1), (fi.compositionTrackCount() % 16) + 1);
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
    selectedParameters = realtime.getParameters(selectedTrack);
    realtime.setTrack(selectedTrack, selectedParameters, selected.active, selected.muted, selected.solo, selected.volume, selected.pan);
    tempo.setValue(selectedParameters.tempoBpm, juce::dontSendNotification);
    rootNote.setValue(selectedParameters.rootNote,juce::dontSendNotification);
    velocity.setValue(selectedParameters.velocity,juce::dontSendNotification);
    gate.setValue(selectedParameters.gate,juce::dontSendNotification);
    divisionChoice.setSelectedId(selectedParameters.stepDivision,juce::dontSendNotification);
    volume.setValue(selected.volume, juce::dontSendNotification);
    pan.setValue(selected.pan, juce::dontSendNotification);
    scaleChoice.setSelectedId(selectedParameters.scale + 1, juce::dontSendNotification);
    generatorEnabled.setToggleState(selectedParameters.enabled, juce::dontSendNotification);
    for (int i = 0; i < 16; ++i)
        stepButtons[(size_t)i].setToggleState((selectedParameters.stepMask & (1u << i)) != 0, juce::dontSendNotification);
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
    juce::Component* controls[] = { &recreate, &regenerate, &mute, &solo, &lock, &undo };
    const int widths[] = { 104, 112, 76, 76, 76, 76 };
    for (size_t i=0;i<6;++i) { controls[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(2)); actions.removeFromLeft(4); }
    area.removeFromTop(5);
    auto generatorRow = area.removeFromTop(28);
    tempo.setBounds(generatorRow.removeFromLeft(170)); generatorRow.removeFromLeft(5);
    scaleChoice.setBounds(generatorRow.removeFromLeft(132)); generatorRow.removeFromLeft(5);
    generatorEnabled.setBounds(generatorRow.removeFromLeft(118)); generatorRow.removeFromLeft(5);
    volume.setBounds(generatorRow.removeFromLeft(112)); generatorRow.removeFromLeft(4);
    pan.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    rootNote.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    velocity.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    gate.setBounds(generatorRow.removeFromLeft(100)); generatorRow.removeFromLeft(3);
    divisionChoice.setBounds(generatorRow.removeFromLeft(80));
    area.removeFromTop(3);
    auto steps = area.removeFromTop(26);
    const int stepWidth = juce::jmax(20, (steps.getWidth() - 30) / 16);
    for (int i = 0; i < 16; ++i) { stepButtons[(size_t)i].setBounds(steps.removeFromLeft(stepWidth).reduced(1)); steps.removeFromLeft(1); }
    area.removeFromTop(3);
    status.setBounds(area.removeFromTop(22));
    area.removeFromTop(4);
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
