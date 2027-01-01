#include "PluginEditor.h"
#include <functional>
#include <cmath>
#include "../FI/FIWorkspaceComponent.h"
#include "../Office/OfficeWorkspaceComponent.h"
#include "../MIDI/PianoRollComponent.h"
#include "../Office/Future/OfficeAdvancedServices.h"

namespace
{
constexpr int pageCount = 9;
const std::array<juce::String, pageCount> pageNames {
    "Studio Overview", "Song Composition", "Rhythm & Percussion", "Instrument Rack",
    "MIDI Generation", "Sound Library", "BOSS Office", "FI Office", "Preferences"
};
const std::array<juce::String, pageCount> pageDescriptions {
    "Your creative command centre. Choose a workspace and shape the next idea.",
    "Build a song with sections, hooks, melodies and connected arrangement ideas.",
    "Organise percussion layers, groove ideas and rhythmic building blocks.",
    "Route generated MIDI to multiple FL Studio instruments through Patcher.",
    "Generate one merged MIDI stream; FI track identity is carried by MIDI channel events.",
    "Audition audio samples and load SFZ or single-sample instruments into the built-in sampler.",
    "BOSS Office: BOSS-2 assigns work, reviews reports and controls the three worker seats.",
    "FI Office: track execution, BOSS-2 controlled regeneration and dedicated percussion management.",
    "Interface, workflow, performance and project preferences."
};
}

class MadBoyPrakashAudioProcessorEditor::StudioLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    StudioLookAndFeel()
    {
        setColour(juce::Slider::textBoxTextColourId, mbp::Theme::text);
        setColour(juce::Slider::textBoxBackgroundColourId, mbp::Theme::panelRaised);
        setColour(juce::Slider::textBoxOutlineColourId, mbp::Theme::panelEdge);
        setColour(juce::TextButton::buttonColourId, mbp::Theme::panelRaised);
        setColour(juce::TextButton::textColourOffId, mbp::Theme::muted);
        setColour(juce::TextButton::textColourOnId, mbp::Theme::sky);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider&) override
    {
        auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height)
                          .reduced(9.0f, 7.0f);
        const auto diameter = juce::jmin(bounds.getWidth(), bounds.getHeight());
        auto knob = juce::Rectangle<float>(diameter, diameter).withCentre(bounds.getCentre());
        const auto centre = knob.getCentre();
        const auto radius = diameter * 0.5f;
        const auto angle = startAngle + sliderPos * (endAngle - startAngle);

        g.setColour(mbp::Theme::glow.withAlpha(0.10f));
        g.fillEllipse(knob.expanded(5.0f));
        g.setColour(mbp::Theme::panelEdge);
        g.fillEllipse(knob);
        g.setColour(juce::Colour(0xff26394b));
        g.drawEllipse(knob.reduced(2.0f), 1.0f);

        juce::Path track;
        track.addCentredArc(centre.x, centre.y, radius - 5.0f, radius - 5.0f,
                            0.0f, startAngle, endAngle, true);
        g.setColour(mbp::Theme::muted.withAlpha(0.40f));
        g.strokePath(track, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));

        juce::Path active;
        active.addCentredArc(centre.x, centre.y, radius - 5.0f, radius - 5.0f,
                             0.0f, startAngle, angle, true);
        g.setColour(mbp::Theme::glow.withAlpha(0.20f));
        g.strokePath(active, juce::PathStrokeType(8.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
        g.setColour(mbp::Theme::sky);
        g.strokePath(active, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

        const auto pointerLength = radius * 0.57f;
        juce::Path pointer;
        pointer.addRoundedRectangle(-1.6f, -pointerLength, 3.2f, pointerLength * 0.55f, 1.5f);
        g.setColour(mbp::Theme::ice);
        g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
        g.setColour(mbp::Theme::sky.withAlpha(0.75f));
        g.fillEllipse(juce::Rectangle<float>(7.0f, 7.0f).withCentre(centre));
    }
};

class MadBoyPrakashAudioProcessorEditor::StudioPage final : public juce::Component, private juce::Timer
{
public:
    StudioPage(StudioLookAndFeel& look, MadBoyPrakashAudioProcessor& owner)
        : config(owner.getConfig()), audioProcessor(owner)
    {
        setLookAndFeel(&look);
        startTimerHz(15);
        fiWorkspace = std::make_unique<mbp::fi::FIWorkspaceComponent>(audioProcessor.getFIOffice());
        officeWorkspace = std::make_unique<mbp::office::OfficeWorkspaceComponent>(audioProcessor.getOfficeRuntime());
        addAndMakeVisible(*fiWorkspace);
        addAndMakeVisible(*officeWorkspace);
        pianoRoll = std::make_unique<mbp::PianoRollComponent>(audioProcessor.getPianoRoll());
        pianoRoll->setVisible(false);
        pianoRoll->setNotesChangedCallback([this](int track) { audioProcessor.publishPianoRollTrack(track); });
        addAndMakeVisible(*pianoRoll);
        for (int i = 0; i < mbp::fi::FITrackOffice::maximumTracks; ++i)
        {
            const auto& track = audioProcessor.getFIOffice().getTrack(i);
            const auto name = track.active ? track.name : ("EMPTY SLOT " + juce::String(i + 1).paddedLeft('0', 2));
            const auto channel = track.active ? track.midiChannel : (i % 16) + 1;
            trackChoice.addItem(name + "  •  CH " + juce::String(channel).paddedLeft('0', 2), i + 1);
        }
        trackChoice.setSelectedId(1, juce::dontSendNotification);
        trackChoice.setTooltip("Select which independent instrument track you are editing.");
        trackChoice.onChange = [this]
        {
            selectedTrack = juce::jlimit(0, mbp::fi::FITrackOffice::maximumTracks - 1, trackChoice.getSelectedId() - 1);
            refreshSelectedTrackControls();
        };
        addAndMakeVisible(trackChoice);

        for (int i = 0; i < 16; ++i)
        {
            stepButtons[(size_t)i].setButtonText(juce::String(i + 1));
            stepButtons[(size_t)i].setClickingTogglesState(true);
            stepButtons[(size_t)i].setTooltip("Toggle MIDI step " + juce::String(i + 1));
            stepButtons[(size_t)i].onClick = [this, i]
            {
                auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
                const auto bit = static_cast<std::uint16_t>(1u << i);
                parameters.stepMask = static_cast<std::uint16_t>(parameters.stepMask ^ bit);
                const auto& track = audioProcessor.getFIOffice().getTrack(selectedTrack);
                audioProcessor.getFIRealtimeEngine().setTrack(selectedTrack, parameters,
                    track.active, track.muted, track.solo, track.volume, track.pan);
                refreshStepButtons();
            };
            addAndMakeVisible(stepButtons[(size_t)i]);
        }
        scaleChoice.addItem("MAJOR", 1);
        scaleChoice.addItem("NATURAL MINOR", 2);
        scaleChoice.onChange = [this]
        {
            auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
            parameters.scale = scaleChoice.getSelectedId() == 2 ? 1 : 0;
            publishTrackParameters(parameters);
        };
        scaleChoice.setTooltip("Choose the note scale used by the step generator.");
        addAndMakeVisible(scaleChoice);
        divisionChoice.addItem("1/4 NOTE", 1);
        divisionChoice.addItem("1/8 NOTE", 2);
        divisionChoice.addItem("1/16 NOTE", 4);
        divisionChoice.setTooltip("Choose how many generated steps fit inside one quarter-note beat.");
        divisionChoice.onChange = [this]
        {
            auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
            const auto selected = divisionChoice.getSelectedId();
            parameters.stepDivision = selected == 2 ? 2 : (selected == 4 ? 4 : 1);
            publishTrackParameters(parameters);
        };
        addAndMakeVisible(divisionChoice);

        for (int section = 0; section < mbp::MultiTrackArrangement::sectionCount; ++section)
            sectionChoice.addItem(mbp::MultiTrackArrangement::getSectionName(section), section + 1);
        sectionChoice.setTooltip("Choose the song section whose independent track patterns you are editing.");
        sectionChoice.onChange = [this]
        {
            auto& engine = audioProcessor.getFIRealtimeEngine();
            engine.setActiveSection(sectionChoice.getSelectedId() - 1);
            auto& office = audioProcessor.getFIOffice();
            for (int i = 0; i < mbp::fi::FITrackOffice::percussionPadCount; ++i)
            {
                auto pad = office.getPercussionPad(i);
                const auto pattern = engine.getPercussionPadPattern(i);
                pad.enabled = pattern.enabled;
                pad.velocity = pattern.velocity;
                pad.stepMask = pattern.stepMask;
                if (pattern.midiNote >= 36 && pattern.midiNote <= 45)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::Low;
                else if (pattern.midiNote >= 48 && pattern.midiNote <= 57)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::Mid;
                else if (pattern.midiNote >= 60 && pattern.midiNote <= 69)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::High;
                else if (pattern.midiNote >= 72 && pattern.midiNote <= 81)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::FX;
                // A pad lock protects direct editing, not loading another song section.
                const bool wasLocked = pad.locked;
                if (wasLocked)
                    office.setPercussionPadLock(i, false);
                office.setPercussionPad(i, pad);
                if (wasLocked)
                    office.setPercussionPadLock(i, true);
            }
            refreshSelectedTrackControls();
        };
        sectionChoice.setSelectedId(audioProcessor.getFIRealtimeEngine().getActiveSection() + 1,
                                    juce::dontSendNotification);
        addAndMakeVisible(sectionChoice);

        sectionBarsChoice.addItem("1 BAR", 1);
        sectionBarsChoice.addItem("2 BARS", 2);
        sectionBarsChoice.addItem("4 BARS", 4);
        sectionBarsChoice.addItem("8 BARS", 8);
        sectionBarsChoice.addItem("16 BARS", 16);
        sectionBarsChoice.addItem("32 BARS", 32);
        sectionBarsChoice.setTooltip("Set the selected song section length.");
        sectionBarsChoice.onChange = [this]
        {
            auto& engine = audioProcessor.getFIRealtimeEngine();
            engine.setSectionBars(engine.getActiveSection(), sectionBarsChoice.getSelectedId());
        };
        sectionBarsChoice.setSelectedId(
            audioProcessor.getFIRealtimeEngine().getSectionBars(audioProcessor.getFIRealtimeEngine().getActiveSection()),
            juce::dontSendNotification);
        addAndMakeVisible(sectionBarsChoice);

        generatorEnabled.setClickingTogglesState(true);
        generatorEnabled.setButtonText("GENERATOR OFF");
        generatorEnabled.onClick = [this]
        {
            auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
            parameters.enabled = generatorEnabled.getToggleState();
            publishTrackParameters(parameters);
            updateGeneratorButton();
        };
        generatorEnabled.setTooltip("Enable or disable generated MIDI events. All FI tracks and percussion share one host MIDI output; channel numbers distinguish events.");
        addAndMakeVisible(generatorEnabled);

        boss1Key.setText("C", juce::dontSendNotification);
        boss1Scale.setText("major", juce::dontSendNotification);
        boss1Bpm.setText("100", juce::dontSendNotification);
        boss1Meter.setText("4/4", juce::dontSendNotification);
        for (auto* editor : { &boss1Key, &boss1Scale, &boss1Bpm, &boss1Meter })
        {
            editor->setMultiLine(false);
            editor->setColour(juce::TextEditor::backgroundColourId, mbp::Theme::panel);
            editor->setColour(juce::TextEditor::textColourId, mbp::Theme::ice);
            addAndMakeVisible(*editor);
        }
        boss1GenerateMidi.setTooltip("BOSS-1 renders editable multitrack MIDI and inserts each part into consecutive Piano Roll / FI tracks.");
        boss1GenerateMidi.onClick = [this]
        {
            mbp::office::CompositionBrief brief;
            brief.requestedKey = boss1Key.getText().trim();
            brief.requestedScale = boss1Scale.getText().trim();
            brief.tempoBpm = boss1Bpm.getText().getDoubleValue();
            brief.tempoWasSpecified = std::isfinite(brief.tempoBpm) && brief.tempoBpm >= 20.0 && brief.tempoBpm <= 300.0;
            const auto meter = boss1Meter.getText().trim();
            const auto slash = meter.indexOfChar('/');
            if (slash > 0)
            {
                brief.meterNumerator = meter.substring(0, slash).getIntValue();
                brief.meterDenominator = meter.substring(slash + 1).getIntValue();
                brief.meterWasSpecified = brief.meterNumerator > 0
                    && (brief.meterDenominator == 4 || brief.meterDenominator == 8);
            }
            if (brief.requestedKey.isEmpty() || brief.requestedScale.isEmpty()
                || !brief.tempoWasSpecified || !brief.meterWasSpecified)
            {
                boss1MidiStatus.setText("Enter a key, scale, BPM (20–300) and meter (e.g. 4/4 or 6/8).", juce::dontSendNotification);
                return;
            }
            brief.style = "BOSS-1 integrated MIDI";
            const auto output = juce::File::getSpecialLocation(juce::File::tempDirectory)
                .getChildFile("MBP-BOSS1-" + juce::Uuid().toString().removeCharacters("{}-") + ".mid");
            juce::String report;
            if (!mbp::office::Boss1MidiComposer::render(brief, output, report))
            {
                boss1MidiStatus.setText("BOSS-1 render failed: " + report, juce::dontSendNotification);
                return;
            }
            const bool imported = pianoRoll->importMidiFileToTracks(output, selectedTrack);
            output.deleteFile();
            boss1MidiStatus.setText(imported
                ? "BOSS-1 MIDI inserted into Piano Roll tracks " + juce::String(selectedTrack + 1)
                    + "–" + juce::String(juce::jmin(mbp::PianoRollModel::trackCount, selectedTrack + 4)) + "."
                : "MIDI rendered but could not be inserted into Piano Roll.", juce::dontSendNotification);
        };
        addAndMakeVisible(boss1GenerateMidi);
        boss1MidiStatus.setColour(juce::Label::textColourId, mbp::Theme::sky);
        boss1MidiStatus.setFont(juce::Font(10.0f));
        addAndMakeVisible(boss1MidiStatus);

        lowCpuModeButton.setClickingTogglesState(true);
        lowCpuModeButton.onClick = [this]
        {
            config.setInt("performance.lowCpuMode", lowCpuModeButton.getToggleState() ? 1 : 0);
            updateLowCpuModeButton();
            repaint();
        };
        lowCpuModeButton.setTooltip("Reduces this plugin's own visual glow workload. It does not control or suspend external FL Studio/Patcher instruments.");
        addAndMakeVisible(lowCpuModeButton);

        const std::array<juce::String, 5> patcherSteps {
            "1. Open FL Studio Patcher and keep your existing instruments/presets.",
            "2. Connect MAD BOY PRAKASH MIDI/Event output to each instrument's Event input.",
            "3. Connect each instrument Audio output to the Patcher audio output path.",
            "4. Check MIDI channel filters and confirm each instrument receives the intended notes.",
            "5. Save the Patcher preset, then reopen it to verify the routing is retained."
        };
        for (int i = 0; i < static_cast<int>(patcherChecklist.size()); ++i)
        {
            auto& item = patcherChecklist[(size_t)i];
            item.setButtonText(patcherSteps[(size_t)i]);
            item.setClickingTogglesState(true);
            item.setColour(juce::ToggleButton::textColourId, mbp::Theme::text);
            item.setTooltip("Manual Patcher setup checklist. Checking this item records your progress; it does not create or inspect Patcher cables.");
            item.onClick = [this, i]
            {
                config.setInt("patcher.assistant.step." + juce::String(i),
                              patcherChecklist[(size_t)i].getToggleState() ? 1 : 0);
                updatePatcherChecklistStatus();
            };
            addAndMakeVisible(item);
        }
        patcherAssistantStatus.setColour(juce::Label::textColourId, mbp::Theme::sky);
        patcherAssistantStatus.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        patcherAssistantStatus.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(patcherAssistantStatus);
        patcherAssistantNotice.setText(
            "GUIDED CHECKLIST ONLY  •  Native Patcher modules/cables are not created or inspected automatically.",
            juce::dontSendNotification);
        patcherAssistantNotice.setColour(juce::Label::textColourId, mbp::Theme::muted);
        patcherAssistantNotice.setFont(juce::Font(juce::FontOptions(11.0f)));
        patcherAssistantNotice.setJustificationType(juce::Justification::centredLeft);
        patcherAssistantNotice.setMinimumHorizontalScale(0.8f);
        addAndMakeVisible(patcherAssistantNotice);
        patcherChecklistReset.setButtonText("RESET CHECKLIST");
        patcherChecklistReset.onClick = [this]
        {
            for (int i = 0; i < static_cast<int>(patcherChecklist.size()); ++i)
            {
                patcherChecklist[(size_t)i].setToggleState(false, juce::dontSendNotification);
                config.setInt("patcher.assistant.step." + juce::String(i), 0);
            }
            updatePatcherChecklistStatus();
        };
        addAndMakeVisible(patcherChecklistReset);

        libraryLoadInstrument.setButtonText("LOAD INSTRUMENT (SFZ / SF2 / SAMPLE)");
        libraryLoadInstrument.setTooltip("Load a multi-region SFZ, the first playable preset in an SF2 SoundFont bank, or one audio sample into the built-in 16-voice sampler.");
        libraryLoadInstrument.onClick = [this] { chooseLibraryFile(true); };
        addAndMakeVisible(libraryLoadInstrument);

        libraryPreview.setButtonText("AUDITION AUDIO");
        libraryPreview.setTooltip("Load and audition a supported audio sample without replacing the loaded instrument.");
        libraryPreview.onClick = [this] { chooseLibraryFile(false); };
        addAndMakeVisible(libraryPreview);

        libraryStopPreview.setButtonText("STOP PREVIEW");
        libraryStopPreview.onClick = [this]
        {
            audioProcessor.stopSoundLibraryPreview();
            libraryStatus.setText("Preview stopped. The loaded MIDI instrument is unchanged.",
                                  juce::dontSendNotification);
        };
        addAndMakeVisible(libraryStopPreview);

        libraryStatus.setText("Load an instrument or audition a sample, then adjust root note, gain and envelope below. Settings affect the built-in sampler.",
                              juce::dontSendNotification);
        libraryStatus.setColour(juce::Label::textColourId, mbp::Theme::muted);
        libraryStatus.setJustificationType(juce::Justification::centredLeft);
        libraryStatus.setMinimumHorizontalScale(0.75f);
        addAndMakeVisible(libraryStatus);
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            trackNames[(size_t)i].setColour(juce::Label::textColourId, mbp::Theme::text);
            trackNames[(size_t)i].setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
            addAndMakeVisible(trackNames[(size_t)i]);
            auto& instrumentEditor = trackInstrument[(size_t)i];
            instrumentEditor.setMultiLine(false);
            instrumentEditor.setReturnKeyStartsNewLine(false);
            instrumentEditor.setTextToShowWhenEmpty("FL Studio VST name (label only)", mbp::Theme::muted);
            instrumentEditor.setColour(juce::TextEditor::backgroundColourId, mbp::Theme::panelRaised);
            instrumentEditor.setColour(juce::TextEditor::textColourId, mbp::Theme::text);
            instrumentEditor.setColour(juce::TextEditor::outlineColourId, mbp::Theme::panelEdge);
            instrumentEditor.setTooltip("Record the instrument you manually selected in FL Studio Patcher. This is a saved label and routing note; it does not select or load a plugin.");
            const auto commitInstrumentLabel = [this, i]
            {
                const auto value = trackInstrument[(size_t)i].getText().trim();
                audioProcessor.getArrangement().setInstrumentName(i, value);
                config.setString("arrangement.track." + juce::String(i) + ".instrument", value);
            };
            instrumentEditor.onReturnKey = commitInstrumentLabel;
            instrumentEditor.onFocusLost = commitInstrumentLabel;
            addAndMakeVisible(instrumentEditor);
            const std::array<juce::String, 5> actions { "MUTE", "SOLO", "LOCK", "REGEN", "PIANO" };
            for (int a = 0; a < 5; ++a)
            {
                auto& button = trackButtons[(size_t)i][(size_t)a];
                button.setButtonText(actions[(size_t)a]);
                button.setClickingTogglesState(a < 3);
                button.onClick = [this, i, a]
                {
                    auto& arrangement = audioProcessor.getArrangement();
                    if (a == 0) arrangement.setMute(i, trackButtons[(size_t)i][0].getToggleState());
                    else if (a == 1) arrangement.setSolo(i, trackButtons[(size_t)i][1].getToggleState());
                    else if (a == 2) arrangement.setLock(i, trackButtons[(size_t)i][2].getToggleState());
                    else if (a == 3) arrangement.regenerateTrack(i, (std::uint32_t)juce::Time::getMillisecondCounter());
                    else if (openPianoRollCallback) openPianoRollCallback(i);
                    refreshTrackControls();
                };
                addAndMakeVisible(button);
            }
        }
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            auto& volume = trackVolume[(size_t)i]; auto& pan = trackPan[(size_t)i];
            volume.setSliderStyle(juce::Slider::LinearHorizontal); volume.setTextBoxStyle(juce::Slider::TextBoxRight, false, 38, 20); volume.setRange(0.0, 100.0, 1.0); volume.setTooltip("Track MIDI Volume (CC 7)");
            pan.setSliderStyle(juce::Slider::LinearHorizontal); pan.setTextBoxStyle(juce::Slider::TextBoxRight, false, 38, 20); pan.setRange(-100.0, 100.0, 1.0); pan.setTooltip("Track MIDI Pan (CC 10)");
            volume.onValueChange = [this, i] { auto& a = audioProcessor.getArrangement(); const auto t = a.getTrack(i); a.setVolumePan(i, (float)(trackVolume[(size_t)i].getValue()/100.0), t.pan); };
            pan.onValueChange = [this, i] { auto& a = audioProcessor.getArrangement(); const auto t = a.getTrack(i); a.setVolumePan(i, t.volume, (float)(trackPan[(size_t)i].getValue()/100.0)); };
            addAndMakeVisible(volume); addAndMakeVisible(pan);
        }
        for (int i = 0; i < 4; ++i)
        {
            labels[(size_t)i].setJustificationType(juce::Justification::centred);
            labels[(size_t)i].setColour(juce::Label::textColourId, mbp::Theme::muted);
            labels[(size_t)i].setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
            addAndMakeVisible(labels[(size_t)i]);

            sliders[(size_t)i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            sliders[(size_t)i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 20);
            sliders[(size_t)i].setRange(0.0, 100.0, 1.0);
            sliders[(size_t)i].setValue(50.0 + i * 7.0, juce::dontSendNotification);
            sliders[(size_t)i].setPopupDisplayEnabled(true, true, this);
            sliders[(size_t)i].onValueChange = [this, i]
            {
                const auto key = "ui.page." + juce::String(current) + ".control." + juce::String(i);
                config.setInt(key, static_cast<int>(std::lround(sliders[(size_t)i].getValue())));
                if (current == 4)
                    publishSelectedTrackParameters();
                else if (current == 0)
                {
                    auto& engine = audioProcessor.getFIRealtimeEngine();
                    const auto value = static_cast<int>(std::lround(sliders[(size_t)i].getValue()));
                    for (int track = 0; track < mbp::fi::FITrackOffice::maximumTracks; ++track)
                    {
                        auto parameters = engine.getParameters(track);
                        if (i == 1) parameters.tempoBpm = static_cast<float>(value);
                        const auto& info = audioProcessor.getFIOffice().getTrack(track);
                        if (i == 2)
                            audioProcessor.getFIOffice().setTrackVolumePan(track,
                                static_cast<float>(value) / 100.0f, info.pan);
                        const auto& updated = audioProcessor.getFIOffice().getTrack(track);
                        engine.setTrack(track, parameters, updated.active, updated.muted, updated.solo,
                                        updated.volume, updated.pan);
                    }
                    if (i == 3)
                    {
                        const bool lowCpu = value >= 50;
                        config.setInt("performance.lowCpuMode", lowCpu ? 1 : 0);
                        lowCpuModeButton.setToggleState(lowCpu, juce::dontSendNotification);
                        updateLowCpuModeButton();
                    }
                }
                else if (current == 1)
                {
                    auto& engine = audioProcessor.getFIRealtimeEngine();
                    const auto value = static_cast<int>(std::lround(sliders[(size_t)i].getValue()));
                    const int section = engine.getActiveSection();
                    if (i == 0) engine.setSectionBars(section, juce::jlimit(1, 32, value));
                    else
                    {
                        auto parameters = engine.getParameters(selectedTrack);
                        if (i == 1)
                        {
                            const int pulses = juce::jlimit(1, 16, value);
                            std::uint16_t mask = 0;
                            for (int step = 0; step < pulses; ++step)
                                mask |= static_cast<std::uint16_t>(1u << ((step * 16) / pulses));
                            parameters.stepMask = mask;
                        }
                        else if (i == 2) parameters.velocity = juce::jlimit(1, 127, value);
                        else if (i == 3) parameters.gate = static_cast<float>(value) / 100.0f;
                        publishTrackParameters(parameters);
                    }
                }
                else if (current == 2)
                {
                    auto& engine = audioProcessor.getFIRealtimeEngine();
                    const auto value = static_cast<int>(std::lround(sliders[(size_t)i].getValue()));
                    const int firstPad = i * 10;
                    for (int pad = firstPad; pad < firstPad + 10; ++pad)
                    {
                        const auto previous = engine.getPercussionPadPattern(pad);
                        const int velocity = i == 3 ? juce::jlimit(1, 127, value) : juce::jlimit(1, 127, value);
                        const int density = i == 3 ? juce::jlimit(1, 16, value / 6 + 1) : 4;
                        std::uint16_t mask = 0;
                        for (int step = 0; step < density; ++step)
                            mask |= static_cast<std::uint16_t>(1u << ((step * 16) / density));
                        auto& office = audioProcessor.getFIOffice();
                        auto padState = office.getPercussionPad(pad);
                        padState.enabled = value > 0;
                        padState.velocity = velocity;
                        if (i == 3) padState.stepMask = mask;
                        padState.layer = i == 0 ? mbp::fi::FITrackOffice::PadLayer::Low
                            : i == 1 ? mbp::fi::FITrackOffice::PadLayer::Mid
                            : i == 2 ? mbp::fi::FITrackOffice::PadLayer::High
                                     : mbp::fi::FITrackOffice::PadLayer::FX;
                        office.setPercussionPad(pad, padState);
                        engine.setPercussionPad(pad, padState.enabled, padState.velocity,
                                                padState.stepMask, previous.midiNote);
                    }
                }
                else if (current == 3)
                {
                    auto settings = audioProcessor.getSoundLibraryInstrumentSettings();
                    const auto value = static_cast<int>(std::lround(sliders[(size_t)i].getValue()));
                    if (i == 0) settings.rootNote = juce::jlimit(0, 127, 36 + value * 91 / 100);
                    else if (i == 1) settings.attackMs = value;
                    else if (i == 2) settings.releaseMs = value;
                    else settings.gain = static_cast<float>(value) / 100.0f;
                    audioProcessor.setSoundLibraryInstrumentSettings(settings);
                    config.setInt("library.instrument.rootNote", settings.rootNote);
                    config.setInt("library.instrument.gainPercent", static_cast<int>(std::lround(settings.gain * 100.0f)));
                    config.setInt("library.instrument.attackMs", settings.attackMs);
                    config.setInt("library.instrument.releaseMs", settings.releaseMs);
                }
                else if (current == 5)
                {
                    auto settings = audioProcessor.getSoundLibraryInstrumentSettings();
                    const auto value = static_cast<int>(std::lround(sliders[(size_t)i].getValue()));
                    if (i == 0) settings.rootNote = value;
                    else if (i == 1) settings.gain = static_cast<float>(value) / 100.0f;
                    else if (i == 2) settings.attackMs = value;
                    else if (i == 3) settings.releaseMs = value;
                    audioProcessor.setSoundLibraryInstrumentSettings(settings);
                    config.setInt("library.instrument.rootNote", settings.rootNote);
                    config.setInt("library.instrument.gainPercent", static_cast<int>(std::lround(settings.gain * 100.0f)));
                    config.setInt("library.instrument.attackMs", settings.attackMs);
                    config.setInt("library.instrument.releaseMs", settings.releaseMs);
                }
                else if (current == 8)
                {
                    const auto value = static_cast<int>(std::lround(sliders[(size_t)i].getValue()));
                    if (i == 0) config.setInt("ui.scale.percent", value);
                    else if (i == 1) config.setInt("ui.glow.percent", value);
                    else if (i == 2) config.setInt("ui.page.8.control.2", value);
                    else
                    {
                        const bool lowCpu = value >= 3;
                        config.setInt("performance.lowCpuMode", lowCpu ? 1 : 0);
                        lowCpuModeButton.setToggleState(lowCpu, juce::dontSendNotification);
                        updateLowCpuModeButton();
                    }
                    repaint();
                }
            };
            addAndMakeVisible(sliders[(size_t)i]);
        }
    }

    ~StudioPage() override { stopTimer(); setLookAndFeel(nullptr); }

    void timerCallback() override
    {
        if (current == 8 && config.getInt("ui.page.8.control.2", 25) > 0
            && config.getInt("performance.lowCpuMode", 0) == 0)
            repaint();
    }

    void syncRealtimeTracks()
    {
        auto& office = audioProcessor.getFIOffice();
        auto& engine = audioProcessor.getFIRealtimeEngine();
        for (int i = 0; i < mbp::fi::FITrackOffice::maximumTracks; ++i)
        {
            const auto& track = office.getTrack(i);
            auto parameters = engine.getParameters(i);
            if (track.active)
                parameters.midiChannel = track.midiChannel;
            engine.setTrack(i, parameters, track.active, track.muted || !track.outputEnabled, track.solo,
                            track.volume, track.pan);
        }

        audioProcessor.syncPianoRollTrackRouting();

        for (int i = 0; i < mbp::fi::FITrackOffice::percussionPadCount; ++i)
        {
            const auto& pad = office.getPercussionPad(i);
            const int layerBase = pad.layer == mbp::fi::FITrackOffice::PadLayer::Low ? 36
                : (pad.layer == mbp::fi::FITrackOffice::PadLayer::Mid ? 48
                : (pad.layer == mbp::fi::FITrackOffice::PadLayer::High ? 60 : 72));
            const int midiNote = layerBase + (i % 10);
            engine.setPercussionPad(i, pad.enabled, pad.velocity, pad.stepMask, midiNote);
        }

        if (!trackChoice.isPopupActive())
        {
            const int selectedId = juce::jlimit(1, mbp::fi::FITrackOffice::maximumTracks,
                                                 trackChoice.getSelectedId());
            bool choicesChanged = false;
            for (int i = 0; i < mbp::fi::FITrackOffice::maximumTracks; ++i)
            {
                const auto& track = office.getTrack(i);
                const auto expectedName = track.active ? track.name
                    : ("EMPTY SLOT " + juce::String(i + 1).paddedLeft('0', 2));
                const auto expectedChannel = track.active ? track.midiChannel : (i % 16) + 1;
                const auto expectedText = expectedName + "  •  CH "
                    + juce::String(expectedChannel).paddedLeft('0', 2);
                if (trackChoice.getItemText(i) != expectedText)
                {
                    choicesChanged = true;
                    break;
                }
            }
            if (choicesChanged)
            {
                trackChoice.clear(juce::dontSendNotification);
                for (int i = 0; i < mbp::fi::FITrackOffice::maximumTracks; ++i)
                {
                    const auto& track = office.getTrack(i);
                    const auto name = track.active ? track.name
                        : ("EMPTY SLOT " + juce::String(i + 1).paddedLeft('0', 2));
                    const auto channel = track.active ? track.midiChannel : (i % 16) + 1;
                    trackChoice.addItem(name + "  •  CH "
                        + juce::String(channel).paddedLeft('0', 2), i + 1);
                }
                trackChoice.setSelectedId(selectedId, juce::dontSendNotification);
            }
        }
    }

    void setOpenPianoRollCallback(std::function<void(int)> callback) { openPianoRollCallback = std::move(callback); }
    void setPianoRollTrack(int track) noexcept
    {
        selectedTrack = juce::jlimit(0, mbp::fi::FITrackOffice::maximumTracks - 1, track);
        trackChoice.setSelectedId(selectedTrack + 1, juce::dontSendNotification);
        pianoRoll->setSelectedTrack(selectedTrack);
        refreshSelectedTrackControls();
    }

    void setPage(int index)
    {
        current = juce::jlimit(0, pageCount - 1, index);
        const std::array<std::array<juce::String, 4>, pageCount> captions {{
            { "PROJECT", "TEMPO", "OUTPUT", "LOW CPU" },
            { "SECTION BARS", "HOOK PULSES", "MELODY VELOCITY", "NOTE GATE" },
            { "LOW LAYER", "MID LAYER", "HIGH LAYER", "ACCENT DENSITY" },
            { "ROOT NOTE", "ATTACK", "RELEASE", "LEVEL" },
            { "TEMPO", "ROOT NOTE", "GATE", "VELOCITY" },
            { "PRESETS", "KITS", "FAVOURITES", "RECENT" },
            { "TASKS", "PENDING", "APPROVED", "WORKERS" },
            { "STYLE", "CREATIVITY", "DETAIL", "ASSIST" },
            { "UI SCALE", "GLOW", "ANIMATION", "PERFORMANCE" }
        }};
        const std::array<std::array<juce::String, 4>, pageCount> helpText {{
            { "Project workspace status. Set the shared FI generator tempo, output level and low-CPU mode.",
              "Set the tempo of all FI MIDI tracks in beats per minute.", "Set the MIDI volume sent by all FI tracks.",
              "Enable low-CPU visual mode." },
            { "Set the active song section length in bars.", "Set the number of active hook pulses in the selected MIDI track.",
              "Set generated melody note velocity.", "Set note gate length as a percentage of each step." },
            { "Set velocity for the ten low-layer percussion pads.", "Set velocity for the ten mid-layer percussion pads.",
              "Set velocity for the ten high-layer percussion pads.", "Set accent density for all ten FX-layer pads." },
            { "Set the sampler root MIDI note.", "Set sampler attack time in milliseconds.",
              "Set sampler release time in milliseconds.", "Set sampler output gain." },
            { "Step generator tempo in beats per minute.", "Root MIDI note used by the selected scale.",
              "Note gate ratio from short to full step length.", "Velocity of generated MIDI notes." },
            { "Sound Library instrument root note.", "Sound Library instrument gain.",
              "Sound Library attack envelope.", "Sound Library release envelope." },
            { "Total BOSS-2 managed Office tasks.", "Tasks awaiting a worker or prerequisite.",
              "Tasks approved by BOSS-2.", "Three worker seats plus BOSS-2." },
            { "FI Office track style and task controls are available in the FI Office workspace.",
              "Creative variation and regeneration requests are managed by BOSS-2.",
              "Arrangement detail is managed by FI track and section controls.",
              "Assistant activity and approvals are visible in BOSS Office." },
            { "Scale the workspace typography.", "Set the intensity of the interface glow.",
              "Set the subtle interface pulse animation amount; zero disables it.",
              "Choose the performance profile; higher values enable low-CPU mode." }
        }};
        const std::array<std::array<double, 4>, pageCount> minimums {{
            { 0.0, 30.0, 0.0, 0.0 },
            { 1.0, 1.0, 1.0, 5.0 },
            { 1.0, 1.0, 1.0, 1.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 1.0, 1.0, 0.0, 1.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 75.0, 0.0, 0.0, 1.0 }
        }};
        const std::array<std::array<double, 4>, pageCount> maximums {{
            { 100.0, 240.0, 100.0, 100.0 },
            { 32.0, 16.0, 127.0, 100.0 },
            { 127.0, 127.0, 127.0, 96.0 },
            { 127.0, 5000.0, 5000.0, 100.0 },
            { 32.0, 64.0, 100.0, 127.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 150.0, 100.0, 100.0, 4.0 }
        }};
        const std::array<std::array<double, 4>, pageCount> defaults {{
            { 0.0, 110.0, 80.0, 12.0 },
            { 4.0, 4.0, 100.0, 78.0 },
            { 72.0, 64.0, 58.0, 24.0 },
            { 60.0, 5.0, 80.0, 75.0 },
            { 8.0, 8.0, 12.0, 100.0 },
            { 50.0, 50.0, 20.0, 10.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 55.0, 50.0, 60.0, 50.0 },
            { 100.0, 35.0, 25.0, 2.0 }
        }};
        const std::array<std::array<juce::String, 4>, pageCount> suffixes {{
            { "", " BPM", "%", "%" },
            { " bars", " pulses", "", "%" },
            { "", "", "", " steps" },
            { " MIDI", " ms", " ms", "%" },
            { "", " bars", "%", "" },
            { "%", "%", "%", "%" },
            { "", "", "", "" },
            { "%", "%", "%", "%" },
            { "%", "%", "%", "" }
        }};

        for (int i = 0; i < 4; ++i)
        {
            const auto slot = (size_t)i;
            labels[slot].setText(captions[(size_t)current][slot], juce::dontSendNotification);
            sliders[slot].setRange(minimums[(size_t)current][slot],
                                   maximums[(size_t)current][slot], 1.0);
            const auto key = "ui.page." + juce::String(current) + ".control." + juce::String(i);
            const auto savedValue = config.getInt(key, static_cast<int>(defaults[(size_t)current][slot]));
            sliders[slot].setValue(juce::jlimit(minimums[(size_t)current][slot],
                                                maximums[(size_t)current][slot],
                                                static_cast<double>(savedValue)),
                                   juce::dontSendNotification);
            sliders[slot].setTextValueSuffix(suffixes[(size_t)current][slot]);
            sliders[slot].setName(captions[(size_t)current][slot]);
            sliders[slot].setDescription(helpText[(size_t)current][slot]);
            sliders[slot].setTooltip(helpText[(size_t)current][slot]);
            labels[slot].setTooltip(helpText[(size_t)current][slot]);
        }

        if (current == 0)
        {
            labels[0].setText("ACTIVE TRACKS", juce::dontSendNotification);
            sliders[0].setRange(0.0, (double) mbp::fi::FITrackOffice::maximumTracks, 1.0);
            sliders[0].setValue(audioProcessor.getFIOffice().activeTrackCount(), juce::dontSendNotification);
            sliders[0].setEnabled(false);
            sliders[0].setTooltip("Read-only count of active FI composition tracks.");
            sliders[3].setTooltip("Toggle low-CPU visual mode at 50% or above.");
        }
        else
            sliders[0].setEnabled(true);

        if (current == 5)
        {
            const auto settings = audioProcessor.getSoundLibraryInstrumentSettings();
            const std::array<juce::String, 4> libraryCaptions { "ROOT NOTE", "INSTRUMENT GAIN", "ATTACK", "RELEASE" };
            const std::array<double, 4> libraryValues { (double) settings.rootNote, (double) settings.gain * 100.0,
                                                        (double) settings.attackMs, (double) settings.releaseMs };
            const std::array<double, 4> libraryMaximums { 127.0, 100.0, 5000.0, 5000.0 };
            const std::array<juce::String, 4> librarySuffixes { " MIDI", "%", " ms", " ms" };
            for (int i = 0; i < 4; ++i)
            {
                labels[(size_t)i].setText(libraryCaptions[(size_t)i], juce::dontSendNotification);
                sliders[(size_t)i].setRange(0.0, libraryMaximums[(size_t)i], 1.0);
                sliders[(size_t)i].setValue(libraryValues[(size_t)i], juce::dontSendNotification);
                sliders[(size_t)i].setTextValueSuffix(librarySuffixes[(size_t)i]);
                sliders[(size_t)i].setTooltip("Live Sound Library instrument setting. Changes apply to the built-in sampler and are saved with plugin state.");
            }
        }

        const bool isTrackPage = current == 1;
        const bool isPatcherAssistantPage = current == 3;
        const bool isLibraryPage = current == 5;
        const bool isBossOfficePage = current == 6;
        const bool isFIOfficePage = current == 7;
        officeWorkspace->setVisible(isBossOfficePage);
        pianoRoll->setVisible(current == 4);
        fiWorkspace->setVisible(isFIOfficePage);
        for (int i = 0; i < 4; ++i)
        {
            labels[(size_t)i].setVisible(!isPatcherAssistantPage && !isTrackPage && !isBossOfficePage && !isFIOfficePage);
            sliders[(size_t)i].setVisible(!isPatcherAssistantPage && !isTrackPage && !isBossOfficePage && !isFIOfficePage);
        }
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            trackNames[(size_t)i].setVisible(isTrackPage);
            trackInstrument[(size_t)i].setVisible(isTrackPage);
            trackVolume[(size_t)i].setVisible(isTrackPage);
            trackPan[(size_t)i].setVisible(isTrackPage);
            for (auto& button : trackButtons[(size_t)i]) button.setVisible(isTrackPage);
        }
        if (isTrackPage) refreshTrackControls();
        for (int i = 0; i < static_cast<int>(patcherChecklist.size()); ++i)
        {
            patcherChecklist[(size_t)i].setVisible(isPatcherAssistantPage);
            patcherChecklist[(size_t)i].setToggleState(
                config.getInt("patcher.assistant.step." + juce::String(i), 0) != 0,
                juce::dontSendNotification);
        }
        patcherAssistantStatus.setVisible(isPatcherAssistantPage);
        patcherAssistantNotice.setVisible(isPatcherAssistantPage);
        patcherChecklistReset.setVisible(isPatcherAssistantPage);
        libraryLoadInstrument.setVisible(isLibraryPage);
        libraryPreview.setVisible(isLibraryPage);
        libraryStopPreview.setVisible(isLibraryPage);
        libraryStatus.setVisible(isLibraryPage);
        updatePatcherChecklistStatus();

        const bool isSettingsPage = current == 8;
        lowCpuModeButton.setVisible(isSettingsPage);
        lowCpuModeButton.setToggleState(config.getInt("performance.lowCpuMode", 0) != 0,
                                        juce::dontSendNotification);
        updateLowCpuModeButton();

        const bool isMidiPage = current == 4;
        for (auto& button : stepButtons) button.setVisible(isMidiPage);
        scaleChoice.setVisible(isMidiPage);
        divisionChoice.setVisible(isMidiPage);
        sectionChoice.setVisible(isMidiPage);
        sectionBarsChoice.setVisible(isMidiPage);
        trackChoice.setVisible(isMidiPage);
        generatorEnabled.setVisible(isMidiPage);
        boss1Key.setVisible(isMidiPage);
        boss1Scale.setVisible(isMidiPage);
        boss1Bpm.setVisible(isMidiPage);
        boss1Meter.setVisible(isMidiPage);
        boss1GenerateMidi.setVisible(isMidiPage);
        boss1MidiStatus.setVisible(isMidiPage);
        if (isMidiPage)
        {
            auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
            sliders[0].setRange(30.0, 300.0, 1.0);
            sliders[1].setRange(36.0, 84.0, 1.0);
            sliders[2].setRange(0.05, 1.0, 0.01);
            sliders[3].setRange(1.0, 127.0, 1.0);
            sliders[0].setValue(parameters.tempoBpm, juce::dontSendNotification);
            sliders[1].setValue(parameters.rootNote, juce::dontSendNotification);
            sliders[2].setValue(parameters.gate, juce::dontSendNotification);
            sliders[3].setValue(parameters.velocity, juce::dontSendNotification);
            sliders[0].setTextValueSuffix(" BPM");
            sliders[1].setTextValueSuffix(" MIDI");
            sliders[2].setTextValueSuffix(" %");
            sliders[3].setTextValueSuffix("");
            scaleChoice.setSelectedId(parameters.scale == 1 ? 2 : 1, juce::dontSendNotification);
        divisionChoice.setSelectedId(parameters.stepDivision, juce::dontSendNotification);
            trackChoice.setSelectedId(selectedTrack + 1, juce::dontSendNotification);
            generatorEnabled.setToggleState(parameters.enabled, juce::dontSendNotification);
            updateGeneratorButton();
            refreshStepButtons();
        }
        repaint();
    }

    void publishTrackParameters(const mbp::StepMidiGenerator::Parameters& parameters)
    {
        const auto& track = audioProcessor.getFIOffice().getTrack(selectedTrack);
        audioProcessor.getFIRealtimeEngine().setTrack(selectedTrack, parameters,
            track.active, track.muted, track.solo, track.volume, track.pan);
    }

    void publishSelectedTrackParameters()
    {
        auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
        parameters.tempoBpm = static_cast<float>(sliders[0].getValue());
        parameters.rootNote = static_cast<int>(sliders[1].getValue());
        parameters.gate = static_cast<float>(sliders[2].getValue());
        parameters.velocity = static_cast<int>(sliders[3].getValue());
        publishTrackParameters(parameters);
    }

    void refreshSelectedTrackControls()
    {
        const auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack);
        sliders[0].setValue(parameters.tempoBpm, juce::dontSendNotification);
        sliders[1].setValue(parameters.rootNote, juce::dontSendNotification);
        sliders[2].setValue(parameters.gate, juce::dontSendNotification);
        sliders[3].setValue(parameters.velocity, juce::dontSendNotification);
        scaleChoice.setSelectedId(parameters.scale == 1 ? 2 : 1, juce::dontSendNotification);
        divisionChoice.setSelectedId(parameters.stepDivision, juce::dontSendNotification);
        const auto activeSection = audioProcessor.getFIRealtimeEngine().getActiveSection();
        sectionChoice.setSelectedId(activeSection + 1, juce::dontSendNotification);
        sectionBarsChoice.setSelectedId(
            audioProcessor.getFIRealtimeEngine().getSectionBars(activeSection), juce::dontSendNotification);
        generatorEnabled.setToggleState(parameters.enabled, juce::dontSendNotification);
        updateGeneratorButton();
        refreshStepButtons();
    }

    void refreshStepButtons()
    {
        const auto mask = audioProcessor.getFIRealtimeEngine().getParameters(selectedTrack).stepMask;
        for (int i = 0; i < 16; ++i)
        {
            const bool active = (mask & static_cast<std::uint16_t>(1u << i)) != 0;
            stepButtons[(size_t)i].setToggleState(active, juce::dontSendNotification);
            stepButtons[(size_t)i].setColour(juce::TextButton::buttonColourId,
                active ? mbp::Theme::sky.withAlpha(0.22f) : mbp::Theme::panelRaised);
            stepButtons[(size_t)i].setColour(juce::TextButton::textColourOffId,
                active ? mbp::Theme::ice : mbp::Theme::muted);
        }
    }

    void refreshTrackControls()
    {
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            const auto track = audioProcessor.getArrangement().getTrack(i);
            trackNames[(size_t)i].setText(track.name + "  •  CH "
                + juce::String(track.midiChannel).paddedLeft('0', 2)
                + "  •  SLOT " + juce::String(i + 1).paddedLeft('0', 2),
                juce::dontSendNotification);
            if (trackInstrument[(size_t)i].getText() != track.instrument)
                trackInstrument[(size_t)i].setText(track.instrument, false);
            trackButtons[(size_t)i][0].setToggleState(track.muted, juce::dontSendNotification);
            trackButtons[(size_t)i][1].setToggleState(track.solo, juce::dontSendNotification);
            trackButtons[(size_t)i][2].setToggleState(track.locked, juce::dontSendNotification);
            trackVolume[(size_t)i].setValue(track.volume * 100.0, juce::dontSendNotification);
            trackPan[(size_t)i].setValue(track.pan * 100.0, juce::dontSendNotification);
        }
    }

    void updatePatcherChecklistStatus()
    {
        int completed = 0;
        for (const auto& item : patcherChecklist)
            if (item.getToggleState())
                ++completed;
        patcherAssistantStatus.setText(
            "SETUP PROGRESS: " + juce::String(completed) + " / "
                + juce::String(static_cast<int>(patcherChecklist.size())) + " STEPS CHECKED",
            juce::dontSendNotification);
    }

    void updateLowCpuModeButton()
    {
        const bool enabled = lowCpuModeButton.getToggleState();
        lowCpuModeButton.setButtonText(enabled ? "LOW CPU MODE: ON" : "LOW CPU MODE: OFF");
        lowCpuModeButton.setColour(juce::TextButton::buttonColourId,
            enabled ? mbp::Theme::sky.withAlpha(0.22f) : mbp::Theme::panelRaised);
        lowCpuModeButton.setColour(juce::TextButton::textColourOffId,
            enabled ? mbp::Theme::ice : mbp::Theme::muted);
    }

    void updateGeneratorButton()
    {
        const bool active = generatorEnabled.getToggleState();
        generatorEnabled.setButtonText(active ? "GENERATOR ON" : "GENERATOR OFF");
        generatorEnabled.setColour(juce::TextButton::buttonColourId,
            active ? mbp::Theme::sky.withAlpha(0.22f) : mbp::Theme::panelRaised);
        generatorEnabled.setColour(juce::TextButton::textColourOffId,
            active ? mbp::Theme::ice : mbp::Theme::muted);
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour(mbp::Theme::panel);
        g.fillRoundedRectangle(area, 14.0f);
        g.setColour(mbp::Theme::panelEdge);
        g.drawRoundedRectangle(area.reduced(0.5f), 14.0f, 1.0f);

        auto header = getLocalBounds().reduced(26, 22);
        if (config.getInt("performance.lowCpuMode", 0) == 0)
        {
            const float glowAmount = static_cast<float>(juce::jlimit(0, 100,
            config.getInt("ui.glow.percent", 35))) / 100.0f;
        const float animationAmount = static_cast<float>(juce::jlimit(0, 100,
            config.getInt("ui.page.8.control.2", 25))) / 100.0f;
        const float pulse = animationAmount > 0.0f
            ? 0.75f + 0.25f * static_cast<float>(std::sin(juce::Time::getMillisecondCounterHiRes() * 0.0015))
            : 1.0f;
        g.setColour(mbp::Theme::glow.withAlpha(0.22f * glowAmount * pulse));
            g.fillRoundedRectangle(area.reduced(3.0f), 12.0f);
        }
        g.setColour(mbp::Theme::sky);
        const float uiScale = static_cast<float>(juce::jlimit(75, 150,
            config.getInt("ui.scale.percent", 100))) / 100.0f;
        g.setFont(juce::Font(juce::FontOptions(22.0f * uiScale, juce::Font::bold)));
        g.drawText(pageNames[(size_t)current], header.removeFromTop(36), juce::Justification::centredLeft);
        g.setColour(mbp::Theme::muted);
        g.setFont(13.0f * uiScale);
        g.drawFittedText(pageDescriptions[(size_t)current], header.removeFromTop(42),
                         juce::Justification::centredLeft, 2);

        auto cards = getLocalBounds().reduced(24);
        cards.removeFromTop(112);
        const int gap = 12;
        const int cardWidth = (cards.getWidth() - gap * 3) / 4;
        for (int i = 0; i < 4; ++i)
        {
            auto card = cards.removeFromLeft(cardWidth);
            g.setColour(mbp::Theme::panelRaised);
            g.fillRoundedRectangle(card.toFloat(), 10.0f);
            g.setColour(mbp::Theme::panelEdge);
            g.drawRoundedRectangle(card.toFloat().reduced(0.5f), 10.0f, 1.0f);
            cards.removeFromLeft(gap);
        }

        if (current == 3)
        {
            auto assistantArea = getLocalBounds().reduced(28);
            assistantArea.removeFromTop(112);
            g.setColour(mbp::Theme::panelRaised);
            g.fillRoundedRectangle(assistantArea.toFloat(), 10.0f);
            g.setColour(mbp::Theme::panelEdge);
            g.drawRoundedRectangle(assistantArea.toFloat().reduced(0.5f), 10.0f, 1.0f);
            g.setColour(mbp::Theme::sky);
            g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
            g.drawText("PATCHER SETUP ASSISTANT", assistantArea.removeFromTop(30).reduced(12, 0),
                       juce::Justification::centredLeft);
        }

        if (current == 4)
        {
            auto midiArea = getLocalBounds().reduced(28);
            midiArea.removeFromTop(112);
            g.setColour(mbp::Theme::muted);
            g.setFont(11.0f);
            g.drawText("16-STEP PATTERN", midiArea.removeFromTop(20), juce::Justification::centredLeft);
            g.drawText("GENERATOR SETTINGS", midiArea.removeFromBottom(20), juce::Justification::centredLeft);
        }

        auto footer = getLocalBounds().reduced(28);
        g.setColour(mbp::Theme::muted.withAlpha(0.9f));
        g.setFont(11.0f);
        const juce::String note = current == 0
            ? "LIVE OVERVIEW  /  TEMPO, OUTPUT LEVEL AND PERFORMANCE SETTINGS CONTROL THE FI ENGINE"
            : "LIVE ENGINE CONTROLS  /  MIDI EVENT OUTPUT VIA ONE HOST STREAM";
        g.drawText(note, footer.removeFromBottom(20), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(24);
        area.removeFromTop(112);
        if (current == 6)
        {
            officeWorkspace->setBounds(area);
            return;
        }
        if (current == 7)
        {
            fiWorkspace->setBounds(area);
            return;
        }
        if (current == 8)
            lowCpuModeButton.setBounds(getWidth() - 222, 72, 194, 28);
        if (current == 1)
        {
            area.removeFromTop(4);
            for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
            {
                auto row = area.removeFromTop(66).reduced(2, 3);
                trackNames[(size_t)i].setBounds(row.removeFromLeft(126)); row.removeFromLeft(5);
                const int instrumentWidth = juce::jmin(170, juce::jmax(105, row.getWidth() / 6));
                trackInstrument[(size_t)i].setBounds(row.removeFromLeft(instrumentWidth).reduced(2, 15)); row.removeFromLeft(4);
                const int volumeWidth = juce::jmin(112, juce::jmax(70, row.getWidth() / 10));
                trackVolume[(size_t)i].setBounds(row.removeFromLeft(volumeWidth).reduced(2, 12)); row.removeFromLeft(4);
                const int panWidth = juce::jmin(112, juce::jmax(70, row.getWidth() / 10));
                trackPan[(size_t)i].setBounds(row.removeFromLeft(panWidth).reduced(2, 12)); row.removeFromLeft(4);
                const int buttonWidth = juce::jmin(62, juce::jmax(48, row.getWidth() / 9));
                for (int a = 0; a < 5; ++a)
                {
                    trackButtons[(size_t)i][(size_t)a].setBounds(row.removeFromLeft(buttonWidth).reduced(2));
                    row.removeFromLeft(3);
                }
            }
            return;
        }
        if (current == 3)
        {
            area.removeFromTop(8);
            patcherAssistantStatus.setBounds(area.removeFromTop(26));
            area.removeFromTop(4);
            patcherAssistantNotice.setBounds(area.removeFromTop(34));
            area.removeFromTop(8);
            for (auto& item : patcherChecklist)
            {
                item.setBounds(area.removeFromTop(48).reduced(8, 2));
            }
            patcherChecklistReset.setBounds(area.removeFromBottom(34).removeFromRight(170));
            return;
        }
        if (current == 5)
        {
            area.removeFromTop(10);
            libraryLoadInstrument.setBounds(area.removeFromTop(44).reduced(4, 2));
            area.removeFromTop(8);
            libraryPreview.setBounds(area.removeFromTop(44).reduced(4, 2));
            area.removeFromTop(8);
            libraryStopPreview.setBounds(area.removeFromTop(38).removeFromLeft(190).reduced(4, 2));
            area.removeFromTop(10);
            libraryStatus.setBounds(area.removeFromTop(48).reduced(4, 2));
            area.removeFromTop(12);
            const int gap = 12;
            const int cardWidth = (area.getWidth() - gap * 3) / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto card = area.removeFromLeft(cardWidth);
                auto content = card.reduced(8);
                labels[(size_t)i].setBounds(content.removeFromTop(24));
                sliders[(size_t)i].setBounds(content);
                area.removeFromLeft(gap);
            }
            return;
        }
        if (current == 4)
        {
            auto sectionRow = area.removeFromTop(30);
            sectionChoice.setBounds(sectionRow.removeFromLeft(190).reduced(2));
            sectionRow.removeFromLeft(8);
            sectionBarsChoice.setBounds(sectionRow.removeFromLeft(100).reduced(2));
            area.removeFromTop(3);
            auto top = area.removeFromTop(34);
            scaleChoice.setBounds(top.removeFromLeft(140).reduced(2));
            top.removeFromLeft(6);
            trackChoice.setBounds(top.removeFromLeft(190).reduced(2));
            top.removeFromLeft(6);
            divisionChoice.setBounds(top.removeFromLeft(110).reduced(2));
            top.removeFromLeft(6);
            generatorEnabled.setBounds(top.removeFromLeft(140).reduced(2));
            area.removeFromTop(4);
            auto composerRow = area.removeFromTop(30);
            boss1Key.setBounds(composerRow.removeFromLeft(64).reduced(1)); composerRow.removeFromLeft(5);
            boss1Scale.setBounds(composerRow.removeFromLeft(100).reduced(1)); composerRow.removeFromLeft(5);
            boss1Bpm.setBounds(composerRow.removeFromLeft(62).reduced(1)); composerRow.removeFromLeft(5);
            boss1Meter.setBounds(composerRow.removeFromLeft(62).reduced(1)); composerRow.removeFromLeft(6);
            boss1GenerateMidi.setBounds(composerRow.removeFromLeft(210).reduced(1)); composerRow.removeFromLeft(6);
            boss1MidiStatus.setBounds(composerRow);
            area.removeFromTop(5);
            auto stepArea = area.removeFromTop(76);
            const int stepGap = 7;
            const int stepWidth = (stepArea.getWidth() - stepGap * 7) / 8;
            for (int i = 0; i < 16; ++i)
            {
                const int row = i / 8;
                const int column = i % 8;
                auto bounds = juce::Rectangle<int>(stepArea.getX() + column * (stepWidth + stepGap),
                    stepArea.getY() + row * 38, stepWidth, 34);
                stepButtons[(size_t)i].setBounds(bounds);
            }
            area.removeFromTop(6);
            const int gap = 10;
            const int cardWidth = (area.getWidth() - gap * 3) / 4;
            auto controls = area.removeFromTop(72);
            for (int i = 0; i < 4; ++i)
            {
                auto card = controls.removeFromLeft(cardWidth);
                auto content = card.reduced(6, 3);
                labels[(size_t)i].setBounds(content.removeFromTop(22));
                sliders[(size_t)i].setBounds(content);
                controls.removeFromLeft(gap);
            }
            area.removeFromTop(6);
            area.removeFromBottom(20);
            pianoRoll->setBounds(area);
            return;
        }
        const int gap = 12;
        const int cardWidth = (area.getWidth() - gap * 3) / 4;
        for (int i = 0; i < 4; ++i)
        {
            auto card = area.removeFromLeft(cardWidth);
            auto content = card.reduced(8);
            labels[(size_t)i].setBounds(content.removeFromTop(24));
            sliders[(size_t)i].setBounds(content);
            area.removeFromLeft(gap);
        }
    }

private:
    mbp::ConfigService& config;
    MadBoyPrakashAudioProcessor& audioProcessor;
    std::function<void(int)> openPianoRollCallback;
    std::unique_ptr<mbp::fi::FIWorkspaceComponent> fiWorkspace;
    std::unique_ptr<mbp::office::OfficeWorkspaceComponent> officeWorkspace;
    std::unique_ptr<mbp::PianoRollComponent> pianoRoll;
    std::array<juce::TextButton, 16> stepButtons;
    std::array<juce::Label, mbp::MultiTrackArrangement::trackCount> trackNames;
    std::array<juce::TextEditor, mbp::MultiTrackArrangement::trackCount> trackInstrument;
    std::array<std::array<juce::TextButton, 5>, mbp::MultiTrackArrangement::trackCount> trackButtons;
    std::array<juce::Slider, mbp::MultiTrackArrangement::trackCount> trackVolume, trackPan;
    juce::ComboBox trackChoice;
    juce::ComboBox scaleChoice;
    juce::ComboBox divisionChoice;
    juce::ComboBox sectionChoice;
    juce::ComboBox sectionBarsChoice;
    int selectedTrack = 0;
    juce::TextButton generatorEnabled { "GENERATOR OFF" };
    juce::TextEditor boss1Key, boss1Scale, boss1Bpm, boss1Meter;
    juce::TextButton boss1GenerateMidi { "BOSS-1 → FI PIANO ROLL" };
    juce::Label boss1MidiStatus;
    juce::TextButton lowCpuModeButton { "LOW CPU MODE: OFF" };
    std::array<juce::ToggleButton, 5> patcherChecklist;
    juce::Label patcherAssistantStatus;
    juce::Label patcherAssistantNotice;
    juce::TextButton patcherChecklistReset;
    juce::TextButton libraryLoadInstrument;
    juce::TextButton libraryPreview;
    juce::TextButton libraryStopPreview;
    juce::Label libraryStatus;
    std::unique_ptr<juce::FileChooser> libraryFileChooser;

    void chooseLibraryFile(bool asInstrument)
    {
        const auto title = asInstrument ? "Load Sound Library Instrument" : "Audition Sound Library Audio";
        const auto filters = asInstrument
            ? "*.sfz;*.sf2;*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg"
            : "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg";
        libraryFileChooser = std::make_unique<juce::FileChooser>(
            title, juce::File(), filters);
        juce::Component::SafePointer<StudioPage> safeThis(this);
        libraryFileChooser->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, asInstrument](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;
                const auto selected = chooser.getResult();
                if (!selected.existsAsFile())
                    return;
                juce::String report;
                const bool loaded = asInstrument
                    ? safeThis->audioProcessor.loadSoundLibraryInstrument(selected, report)
                    : safeThis->audioProcessor.loadSoundLibraryPreview(selected, report);
                safeThis->libraryStatus.setText(
                    juce::String(loaded ? "SUCCESS  •  " : "FAILED  •  ") + report,
                    juce::dontSendNotification);
                safeThis->libraryStatus.setColour(juce::Label::textColourId,
                    loaded ? mbp::Theme::success : mbp::Theme::warning);
            });
    }
    int current = 0;
    std::array<juce::Label, 4> labels;
    std::array<juce::Slider, 4> sliders;
};

MadBoyPrakashAudioProcessorEditor::MadBoyPrakashAudioProcessorEditor(MadBoyPrakashAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p),
      studioLookAndFeel(std::make_unique<StudioLookAndFeel>())
{
    setLookAndFeel(studioLookAndFeel.get());
    setResizable(true, true);
    setResizeLimits(760, 520, 1600, 1100);
    setSize(1180, 760);

    brand.setText("MAD BOY PRAKASH", juce::dontSendNotification);
    brand.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    brand.setColour(juce::Label::textColourId, mbp::Theme::ice);
    addAndMakeVisible(brand);

    product.setText("ULTIMATE STUDIO  /  PROFESSIONAL MUSIC WORKSTATION", juce::dontSendNotification);
    product.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    product.setColour(juce::Label::textColourId, mbp::Theme::muted);
    addAndMakeVisible(product);

    status.setText("MIDI GENERATOR: READY  •  MULTI-ROUTE: PATCHER SETUP REQUIRED", juce::dontSendNotification);
    status.setFont(juce::Font(juce::FontOptions(10.0f)));
    status.setColour(juce::Label::textColourId, mbp::Theme::success);
    status.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(status);

    pageTitle.setText("WORKSPACE", juce::dontSendNotification);
    pageTitle.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    pageTitle.setColour(juce::Label::textColourId, mbp::Theme::muted);
    addAndMakeVisible(pageTitle);

    navigation = { &homeButton, &compositionButton, &rhythmButton, &instrumentsButton,
                   &midiButton, &libraryButton, &aiButton, &fiButton, &settingsButton };
    const std::array<juce::String, pageCount> navNames {
        "OVERVIEW", "COMPOSITION", "RHYTHM", "INSTRUMENTS",
        "MIDI TOOLS", "LIBRARY", "BOSS OFFICE", "FI OFFICE", "SETTINGS"
    };
    for (int i = 0; i < pageCount; ++i)
    {
        auto* button = navigation[(size_t)i];
        button->setButtonText(navNames[(size_t)i]);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(7001);
        button->onClick = [this, i] { showPage(i); };
        addAndMakeVisible(*button);
    }

    page = std::make_unique<StudioPage>(*studioLookAndFeel, processor);
    page->setOpenPianoRollCallback([this](int track) { page->setPianoRollTrack(track); showPage(4); });
    addAndMakeVisible(*page);
    showPage(0);
    startTimerHz(4); // Office work runs on the message thread, never in processBlock().
}

MadBoyPrakashAudioProcessorEditor::~MadBoyPrakashAudioProcessorEditor()
{
    stopTimer();
    processor.saveOfficeRuntime();
    page.reset();
    setLookAndFeel(nullptr);
}

void MadBoyPrakashAudioProcessorEditor::showPage(int pageIndex)
{
    currentPage = juce::jlimit(0, pageCount - 1, pageIndex);
    page->setPage(currentPage);
    pageTitle.setText(pageNames[(size_t)currentPage].toUpperCase(), juce::dontSendNotification);
    updateNavigation();
    resized();
}

void MadBoyPrakashAudioProcessorEditor::updateNavigation()
{
    for (int i = 0; i < pageCount; ++i)
    {
        auto* button = navigation[(size_t)i];
        button->setToggleState(i == currentPage, juce::dontSendNotification);
        button->setColour(juce::TextButton::buttonColourId,
                          i == currentPage ? mbp::Theme::panelRaised : mbp::Theme::panel);
        button->setColour(juce::TextButton::textColourOffId,
                          i == currentPage ? mbp::Theme::sky : mbp::Theme::muted);
    }
}

void MadBoyPrakashAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(mbp::Theme::background);
    auto bounds = getLocalBounds().toFloat().reduced(10.0f);
    g.setColour(mbp::Theme::sky.withAlpha(0.06f));
    g.fillRoundedRectangle(bounds, 16.0f);
    g.setColour(mbp::Theme::panelEdge.withAlpha(0.8f));
    g.drawRoundedRectangle(bounds, 16.0f, 1.0f);
    g.setColour(mbp::Theme::glow.withAlpha(0.13f));
    g.fillRect(10.0f, 86.0f, (float)getWidth() - 20.0f, 1.0f);
}

void MadBoyPrakashAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(22);
    auto header = area.removeFromTop(62);
    brand.setBounds(header.removeFromTop(30));
    product.setBounds(header);
    status.setBounds(getWidth() - 390, 25, 345, 24);

    area.removeFromTop(14);
    auto workspace = area.removeFromTop(34);
    pageTitle.setBounds(workspace.removeFromLeft(240));
    area.removeFromTop(8);

    auto content = area;
    auto navArea = content.removeFromLeft(166);
    const int navHeight = 39;
    for (auto* button : navigation)
    {
        button->setBounds(navArea.removeFromTop(navHeight).reduced(0, 2));
    }
    content.removeFromLeft(14);
    page->setBounds(content);
}

void MadBoyPrakashAudioProcessorEditor::timerCallback()
{
    processor.tickOfficeRuntime();
    if (page != nullptr)
        page->syncRealtimeTracks();
    const auto officeState = processor.isOfficeRuntimeReady() ? "ONLINE" : "STORAGE UNAVAILABLE";
    status.setText("OFFICE: " + juce::String(officeState)
        + "  •  TASKS: " + juce::String(processor.getOfficeTaskCount())
        + "  •  MIDI: READY", juce::dontSendNotification);
    status.setColour(juce::Label::textColourId,
        processor.isOfficeRuntimeReady() ? mbp::Theme::success : mbp::Theme::warning);
}
