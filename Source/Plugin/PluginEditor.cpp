#include "PluginEditor.h"
#include "../FI/FIWorkspaceComponent.h"
#include "../Office/OfficeWorkspaceComponent.h"
#include "../Core/UiStartupDiagnostics.h"
#include "../Resources/SoundLibraryFileTypes.h"

namespace
{
constexpr int pageCount = 9;
const std::array<juce::String, pageCount> pageNames {
    "Studio Overview", "Song Composition", "Rhythm & Percussion", "Instrument Rack",
    "FI MIDI Chamber", "Sound Library", "BOSS Office", "FI Office", "Preferences"
};
const std::array<juce::String, pageCount> pageDescriptions {
    "Your creative command centre. Choose a workspace and shape the next idea.",
    "Build a song with sections, hooks, melodies and connected arrangement ideas.",
    "Organise percussion layers, groove ideas and rhythmic building blocks.",
    "Route generated MIDI to multiple FL Studio instruments through Patcher.",
    "Live MIDI generation is managed in the FI Chamber with the composition tracks and percussion pads.",
    "Organise the planned preset, kit and favourites browsing workflow.",
    "BOSS Office: BOSS-2 assigns work, reviews evidence and controls the worker seats.",
    "FI Office: manage composition slots, percussion pads, MIDI routing and approved regeneration.",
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

class MadBoyPrakashAudioProcessorEditor::StudioPage final : public juce::Component
{
public:
    StudioPage(StudioLookAndFeel& look, MadBoyPrakashAudioProcessor& owner)
        : config(owner.getConfig()), audioProcessor(owner)
    {
        mbp::writeUiStartupDiagnostic("StudioPage: entered");
        setLookAndFeel(&look);
        mbp::writeUiStartupDiagnostic("StudioPage: LookAndFeel assigned");
        // Restore a previously selected Chamber root if available. Never open a native
        // folder chooser while a host is scanning/instantiating the plug-in editor.
        mbp::writeUiStartupDiagnostic("StudioPage: before Chamber root restore");
        auto& chamber = audioProcessor.getOfficeRuntime().coordinator().assistant();
        audioProcessor.getOfficeRuntime().loadAssistantRootFromSettings(config);
        mbp::writeUiStartupDiagnostic("StudioPage: Chamber root restore completed");
        chamberRootStatus.setColour(juce::Label::textColourId, mbp::Theme::sky);
        chamberRootStatus.setText("CHAMBER ROOT: " + chamber.permittedRoot().getFullPathName(), juce::dontSendNotification);
        addAndMakeVisible(chamberRootStatus);
        chamberChooseRoot.setButtonText("CHOOSE CHAMBER FOLDER");
        chamberChooseRoot.onClick = [this] { chooseChamberRoot(); };
        addAndMakeVisible(chamberChooseRoot);
        chamberImport.setButtonText("IMPORT FILE");
        chamberImport.onClick = [this] { importChamberFile(); };
        addAndMakeVisible(chamberImport);
        chamberExport.setButtonText("EXPORT FILE");
        chamberExport.onClick = [this] { exportChamberFile(); };
        addAndMakeVisible(chamberExport);

        // Sound Library: local-first file index. This browser catalogs files only;
        // it never loads or replaces a user's instruments, presets or samples.
        libraryRoot.setColour(juce::Label::textColourId, mbp::Theme::sky);
        libraryRoot.setJustificationType(juce::Justification::centredLeft);
        libraryRoot.setText("LIBRARY FOLDER: " + config.getString("library.root",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getFullPathName()),
            juce::dontSendNotification);
        addAndMakeVisible(libraryRoot);
        libraryChooseFolder.setButtonText("CHOOSE FOLDER");
        libraryChooseFolder.onClick = [this] { chooseLibraryFolder(); };
        addAndMakeVisible(libraryChooseFolder);
        libraryRefresh.setButtonText("REFRESH INDEX");
        libraryRefresh.onClick = [this] { refreshLibraryIndex(); };
        addAndMakeVisible(libraryRefresh);
        libraryPreviewButton.setButtonText("PREVIEW AUDIO");
        libraryPreviewButton.onClick = [this]
        {
            const auto selected = selectedLibraryFile();
            if (selected.existsAsFile())
                previewLibraryFile(selected);
            else
                chooseLibraryPreview();
        };
        addAndMakeVisible(libraryPreviewButton);
        libraryInstrumentButton.setButtonText("LOAD INSTRUMENT");
        libraryInstrumentButton.setTooltip("Load a WAV/AIFF/FLAC/MP3/OGG sample or a multi-region SFZ preset as a 16-voice MIDI-triggered instrument.");
        libraryInstrumentButton.onClick = [this]
        {
            const auto selected = selectedLibraryFile();
            if (selected.existsAsFile())
                loadLibraryInstrumentFile(selected);
            else
                chooseLibraryInstrument();
        };
        addAndMakeVisible(libraryInstrumentButton);
        libraryStopButton.setButtonText("STOP");
        libraryStopButton.onClick = [this]
        {
            audioProcessor.stopSoundLibraryPreview();
            libraryPreviewStatus.setText("Preview stopped.", juce::dontSendNotification);
        };
        addAndMakeVisible(libraryStopButton);
        libraryPreviewStatus.setColour(juce::Label::textColourId, mbp::Theme::sky);
        libraryPreviewStatus.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(libraryPreviewStatus);
        librarySearch.setTextToShowWhenEmpty("Search indexed files…", mbp::Theme::muted);
        librarySearch.onTextChange = [this] { renderLibraryResults(); };
        addAndMakeVisible(librarySearch);
        libraryCategoryChoice.addItem("ALL FILE TYPES", 1);
        libraryCategoryChoice.addItem("AUDIO SAMPLES", 2);
        libraryCategoryChoice.addItem("MIDI FILES", 3);
        libraryCategoryChoice.addItem("PRESETS", 4);
        libraryCategoryChoice.setSelectedId(1, juce::dontSendNotification);
        libraryCategoryChoice.setTooltip("Filter the local index by audio samples, MIDI files or instrument/preset formats.");
        libraryCategoryChoice.onChange = [this] { renderLibraryResults(); };
        addAndMakeVisible(libraryCategoryChoice);
        const auto instrumentSettings = audioProcessor.getSoundLibraryInstrumentSettings();
        const std::array<juce::String, 4> instrumentControlNames {
            "ROOT NOTE", "LEVEL %", "ATTACK ms", "RELEASE ms"
        };
        const std::array<double, 4> instrumentValues {
            static_cast<double>(instrumentSettings.rootNote),
            static_cast<double>(instrumentSettings.gain * 100.0f),
            static_cast<double>(instrumentSettings.attackMs),
            static_cast<double>(instrumentSettings.releaseMs)
        };
        const std::array<double, 4> instrumentMinimums { 0.0, 0.0, 0.0, 0.0 };
        const std::array<double, 4> instrumentMaximums { 127.0, 100.0, 5000.0, 5000.0 };
        const std::array<double, 4> instrumentSteps { 1.0, 1.0, 1.0, 1.0 };
        for (int i = 0; i < 4; ++i)
        {
            auto& label = libraryInstrumentLabels[static_cast<size_t>(i)];
            auto& slider = libraryInstrumentSliders[static_cast<size_t>(i)];
            label.setText(instrumentControlNames[static_cast<size_t>(i)], juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, mbp::Theme::muted);
            label.setJustificationType(juce::Justification::centredLeft);
            addAndMakeVisible(label);
            slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 20);
            slider.setRange(instrumentMinimums[static_cast<size_t>(i)],
                instrumentMaximums[static_cast<size_t>(i)], instrumentSteps[static_cast<size_t>(i)]);
            slider.setValue(instrumentValues[static_cast<size_t>(i)], juce::dontSendNotification);
            slider.setColour(juce::Slider::trackColourId, mbp::Theme::sky);
            slider.setColour(juce::Slider::thumbColourId, mbp::Theme::ice);
            slider.onValueChange = [this]
            {
                mbp::resources::SoundLibraryInstrumentSettings settings;
                settings.rootNote = juce::roundToInt(libraryInstrumentSliders[0].getValue());
                settings.gain = static_cast<float>(libraryInstrumentSliders[1].getValue() / 100.0);
                settings.attackMs = juce::roundToInt(libraryInstrumentSliders[2].getValue());
                settings.releaseMs = juce::roundToInt(libraryInstrumentSliders[3].getValue());
                audioProcessor.setSoundLibraryInstrumentSettings(settings);
                config.setInt("library.instrument.rootNote", settings.rootNote);
                config.setInt("library.instrument.gainPercent", juce::roundToInt(settings.gain * 100.0f));
                config.setInt("library.instrument.attackMs", settings.attackMs);
                config.setInt("library.instrument.releaseMs", settings.releaseMs);
            };
            addAndMakeVisible(slider);
        }
        libraryFileChoice.setTextWhenNothingSelected("Select an indexed file to preview or load…");
        libraryFileChoice.setTooltip("Choose a file from the current search results. Preview and Load use this selection; if nothing is selected, they open the file chooser.");
        libraryFileChoice.onChange = [this]
        {
            const auto selected = selectedLibraryFile();
            librarySelectedPath = selected.existsAsFile() ? selected.getFullPathName() : juce::String();
            updateLibrarySelectionStatus();
        };
        addAndMakeVisible(libraryFileChoice);
        libraryResults.setMultiLine(true);
        libraryResults.setReadOnly(true);
        libraryResults.setScrollbarsShown(true);
        libraryResults.setCaretVisible(false);
        libraryResults.setColour(juce::TextEditor::backgroundColourId, mbp::Theme::panelRaised);
        libraryResults.setColour(juce::TextEditor::textColourId, mbp::Theme::ice);
        libraryResults.setTooltip("Local file catalog. PREVIEW AUDIO auditions supported audio files; LOAD INSTRUMENT loads audio samples or bounded multi-region SFZ presets.");
        addAndMakeVisible(libraryResults);
        refreshLibraryIndex();
        // FIWorkspace is created on demand when the user opens a composition or FI page.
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
        const bool isPatcherAssistantPage = current == 3;
        const bool isBossOfficePage = current == 6;
        const bool isFIOfficePage = current == 1 || current == 2 || current == 4 || current == 7;
        for (int i = 0; i < 4; ++i)
        {
            const bool showPreview = isPatcherAssistantPage;
            labels[(size_t)i].setVisible(showPreview);
            sliders[(size_t)i].setVisible(showPreview);
        }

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
            "FI SLOT → MIDI CHANNEL TAG  •  Native Patcher cables/audio buses still require host-side setup and verification.",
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
                const auto value = sliders[(size_t)i].getValue();
                const auto key = "ui.page." + juce::String(current) + ".control." + juce::String(i);
                config.setInt(key, static_cast<int>(std::lround(value)));
                if (current == 2)
                {
                    const auto layer = static_cast<mbp::fi::FITrackOffice::PadLayer>(i);
                    const int velocity = juce::jlimit(1, 127,
                        static_cast<int>(std::lround(value * 1.27)));
                    auto& office = audioProcessor.getFIOffice();
                    auto& realtime = audioProcessor.getFIRealtimeEngine();
                    for (int padIndex = 0; padIndex < mbp::fi::FITrackOffice::percussionPadCount; ++padIndex)
                    {
                        auto pad = office.getPercussionPad(padIndex);
                        if (pad.layer != layer || pad.locked)
                            continue;
                        pad.velocity = velocity;
                        if (office.setPercussionPad(padIndex, pad))
                            realtime.setPad(padIndex, pad.enabled, false, pad.locked,
                                            pad.velocity, pad.stepMask);
                    }
                    return;
                }
                if (current != 3)
                    return;

                const int slot = routeTrackChoice.getSelectedId() - 1;
                if (slot < 0 || slot >= mbp::fi::FITrackOffice::maximumTracks)
                    return;
                const auto& track = audioProcessor.getFIOffice().getTrack(slot);
                if (!track.active || track.locked)
                    return;

                auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(slot);
                float volume = track.volume;
                switch (i)
                {
                    case 0: parameters.rootNote = juce::jlimit(0, 127, static_cast<int>(std::lround(value))); break;
                    case 1: parameters.velocity = juce::jlimit(1, 127, static_cast<int>(std::lround(value))); break;
                    case 2: parameters.gate = static_cast<float>(juce::jlimit(0.05, 1.0, value / 100.0)); break;
                    case 3: volume = static_cast<float>(juce::jlimit(0.0, 1.0, value / 100.0)); break;
                    default: break;
                }
                audioProcessor.getFIRealtimeEngine().setTrack(slot, parameters, track.active,
                    track.muted, track.solo, volume, track.pan);
                if (i == 3)
                    audioProcessor.getFIOffice().setTrackVolumePan(slot, volume, track.pan);
            };
            addAndMakeVisible(sliders[(size_t)i]);
        }
        // Instrument Rack is connected to FI's persisted 20-slot routing model.
        routeTrackChoice.setTooltip("Select one of the 20 FI composition slots.");
        for (int slot = 0; slot < mbp::fi::FITrackOffice::maximumTracks; ++slot)
            routeTrackChoice.addItem("COMPOSITION SLOT " + juce::String(slot + 1), slot + 1);
        routeTrackChoice.onChange = [this] { refreshInstrumentRoute(); };
        addAndMakeVisible(routeTrackChoice);
        routeInstrumentEditor.setTextToShowWhenEmpty("Destination instrument name", mbp::Theme::muted);
        routeInstrumentEditor.setTooltip("A descriptive destination label for your FL Studio instrument/Patcher connection.");
        addAndMakeVisible(routeInstrumentEditor);
        routeChannelChoice.setTooltip("MIDI channel tag emitted for this FI composition slot. It is not an independent audio bus.");
        for (int channel = 1; channel <= 16; ++channel)
            routeChannelChoice.addItem("MIDI CH " + juce::String(channel), channel);
        addAndMakeVisible(routeChannelChoice);
        routeCreateButton.onClick = [this]
        {
            const int slot = audioProcessor.getFIOffice().createTrack(
                "Instrument " + juce::String(audioProcessor.getFIOffice().compositionTrackCount() + 1),
                juce::jlimit(1, 16, routeChannelChoice.getSelectedId() > 0 ? routeChannelChoice.getSelectedId() : 1));
            if (slot < 0)
            {
                routeStatus.setText("No free FI composition slots remain (maximum 20).", juce::dontSendNotification);
                return;
            }
            const auto& createdTrack = audioProcessor.getFIOffice().getTrack(slot);
            auto createdParameters = audioProcessor.getFIRealtimeEngine().getParameters(slot);
            createdParameters.midiChannel = createdTrack.midiChannel;
            audioProcessor.getFIRealtimeEngine().setTrack(slot, createdParameters, createdTrack.active,
                createdTrack.muted, createdTrack.solo, createdTrack.volume, createdTrack.pan);
            routeTrackChoice.setSelectedId(slot + 1, juce::sendNotification);
            routeStatus.setText("Created FI composition slot " + juce::String(slot + 1) + ".", juce::dontSendNotification);
        };
        addAndMakeVisible(routeCreateButton);
        routeApplyButton.onClick = [this]
        {
            const int slot = routeTrackChoice.getSelectedId() - 1;
            const auto destination = routeInstrumentEditor.getText().trim();
            const int channel = routeChannelChoice.getSelectedId();
            if (slot < 0 || slot >= mbp::fi::FITrackOffice::maximumTracks
                || destination.isEmpty() || channel < 1 || channel > 16)
            {
                routeStatus.setText("Select a slot, destination name and MIDI channel 1–16.", juce::dontSendNotification);
                return;
            }
            if (!audioProcessor.getFIOffice().setTrackRouting(slot, channel, destination))
            {
                routeStatus.setText("Routing not applied. Create/activate this FI slot first.", juce::dontSendNotification);
                return;
            }
            const auto& routedTrack = audioProcessor.getFIOffice().getTrack(slot);
            auto routedParameters = audioProcessor.getFIRealtimeEngine().getParameters(slot);
            routedParameters.midiChannel = routedTrack.midiChannel;
            audioProcessor.getFIRealtimeEngine().setTrack(slot, routedParameters, routedTrack.active,
                routedTrack.muted, routedTrack.solo, routedTrack.volume, routedTrack.pan);
            routeStatus.setText("Saved FI slot " + juce::String(slot + 1) + " → "
                + destination + " • MIDI CH " + juce::String(channel)
                + ". Host project state saves this routing.", juce::dontSendNotification);
        };
        addAndMakeVisible(routeApplyButton);
        routeStatus.setColour(juce::Label::textColourId, mbp::Theme::sky);
        routeStatus.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(routeStatus);
        routeTrackChoice.setSelectedId(1, juce::sendNotification);
        mbp::writeUiStartupDiagnostic("StudioPage: constructor completed");
    }

    ~StudioPage() override { setLookAndFeel(nullptr); }

    void setPage(int index)
    {
        current = juce::jlimit(0, pageCount - 1, index);
        const bool isPatcherAssistantPage = current == 3;
        const bool isBossOfficePage = current == 6;
        const bool isFIOfficePage = current == 1 || current == 2 || current == 4 || current == 7;
        if (isPatcherAssistantPage)
            refreshInstrumentRoute();
        if (isBossOfficePage)
            ensureOfficeWorkspace();
        if (officeWorkspace != nullptr)
            officeWorkspace->setVisible(isBossOfficePage);
        if (isFIOfficePage)
            ensureFIWorkspace();
        if (fiWorkspace != nullptr)
            fiWorkspace->setVisible(isFIOfficePage);
        for (int i = 0; i < 4; ++i)
        {
            const bool showPreview = isPatcherAssistantPage;
            labels[(size_t)i].setVisible(showPreview);
            sliders[(size_t)i].setVisible(showPreview);
        }
        const std::array<std::array<juce::String, 4>, pageCount> captions {{
            { "PROJECT", "TEMPO", "OUTPUT", "CPU" },
            { "SECTIONS", "HOOK", "MELODY", "VARIATION" },
            { "LOW", "MID", "HIGH", "ACCENTS" },
            { "ROOT NOTE", "VELOCITY", "GATE", "LEVEL" },
            { "TEMPO", "ROOT NOTE", "GATE", "VELOCITY" },
            { "PRESETS", "KITS", "FAVOURITES", "RECENT" },
            { "TASKS", "PENDING", "APPROVED", "WORKERS" },
            { "STYLE", "CREATIVITY", "DETAIL", "ASSIST" },
            { "UI SCALE", "GLOW", "ANIMATION", "PERFORMANCE" }
        }};
        const std::array<std::array<juce::String, 4>, pageCount> helpText {{
            { "Project readiness preview; project actions are not connected yet.",
              "Tempo preview in beats per minute.", "Output level preview; no audio gain is changed yet.",
              "Performance placeholder; live CPU metering is not connected." },
            { "Planned song-section count.", "Hook repetition preview.", "Melody intensity preview.",
              "Variation amount preview for future arrangement tools." },
            { "LOW layer MIDI velocity applied to all unlocked LOW pads.",
              "MID layer MIDI velocity applied to all unlocked MID pads.",
              "HIGH layer MIDI velocity applied to all unlocked HIGH pads.",
              "FX layer MIDI velocity applied to all unlocked FX pads." },
            { "Root MIDI note for this FI composition slot.",
              "Generated MIDI note velocity for this FI composition slot.",
              "MIDI note gate length as a percentage of the step.",
              "Track output level, emitted as MIDI volume CC 7." },
            { "Step generator tempo in beats per minute.", "Root MIDI note used by the selected scale.",
              "Note gate ratio from short to full step length.", "Velocity of generated MIDI notes." },
            { "Preset browser progress placeholder.", "Drum-kit browser progress placeholder.",
              "Favourite collection placeholder.", "Recent-items list placeholder." },
            { "Total BOSS-2 managed Office tasks.", "Tasks awaiting a worker or prerequisite.",
              "Tasks approved by BOSS-2.", "Worker seat and review status." },
            { "Composition style influence preview.", "Creative variation amount preview.",
              "Arrangement detail preview.", "Assistant activity preview; no AI request is sent." },
            { "Interface scale preview.", "Visual glow intensity preview.",
              "Interface animation amount preview.", "Performance profile selection preview." }
        }};
        const std::array<std::array<double, 4>, pageCount> minimums {{
            { 0.0, 40.0, 0.0, 0.0 },
            { 2.0, 1.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 1.0, 1.0, 5.0, 0.0 },
            { 1.0, 1.0, 0.0, 1.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 75.0, 0.0, 0.0, 1.0 }
        }};
        const std::array<std::array<double, 4>, pageCount> maximums {{
            { 100.0, 240.0, 100.0, 100.0 },
            { 12.0, 8.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 127.0, 127.0, 100.0, 100.0 },
            { 32.0, 64.0, 100.0, 127.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 150.0, 100.0, 100.0, 4.0 }
        }};
        const std::array<std::array<double, 4>, pageCount> defaults {{
            { 0.0, 104.0, 80.0, 12.0 },
            { 6.0, 2.0, 55.0, 25.0 },
            { 72.0, 58.0, 48.0, 32.0 },
            { 60.0, 96.0, 50.0, 80.0 },
            { 8.0, 8.0, 12.0, 100.0 },
            { 50.0, 50.0, 20.0, 10.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 55.0, 50.0, 60.0, 50.0 },
            { 100.0, 35.0, 25.0, 2.0 }
        }};
        const std::array<std::array<juce::String, 4>, pageCount> suffixes {{
            { "", " BPM", "%", "%" },
            { "", "", "%", "%" },
            { "%", "%", "%", "%" },
            { "", "", "%", "%" },
            { "", " bars", "%", "" },
            { "%", "%", "%", "%" },
            { "", "", "", "" },
            { "%", "%", "%", "%" },
            { "%", "%", "%", "" }
        }};

        // Give each parameter a control shape that matches its job instead of
        // presenting every value as the same rotary knob.
        const std::array<std::array<juce::Slider::SliderStyle, 4>, pageCount> controlStyles {{
            { juce::Slider::LinearHorizontal, juce::Slider::RotaryHorizontalVerticalDrag,
              juce::Slider::LinearHorizontal, juce::Slider::LinearHorizontal },
            { juce::Slider::IncDecButtons, juce::Slider::IncDecButtons,
              juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::RotaryHorizontalVerticalDrag },
            { juce::Slider::LinearVertical, juce::Slider::LinearVertical,
              juce::Slider::LinearVertical, juce::Slider::RotaryHorizontalVerticalDrag },
            { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::LinearHorizontal,
              juce::Slider::LinearHorizontal, juce::Slider::LinearVertical },
            { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::IncDecButtons,
              juce::Slider::LinearHorizontal, juce::Slider::LinearVertical },
            { juce::Slider::LinearHorizontal, juce::Slider::LinearHorizontal,
              juce::Slider::LinearHorizontal, juce::Slider::LinearHorizontal },
            { juce::Slider::LinearHorizontal, juce::Slider::LinearHorizontal,
              juce::Slider::LinearHorizontal, juce::Slider::LinearHorizontal },
            { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::RotaryHorizontalVerticalDrag,
              juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::RotaryHorizontalVerticalDrag },
            { juce::Slider::LinearHorizontal, juce::Slider::RotaryHorizontalVerticalDrag,
              juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::IncDecButtons }
        }};

        for (int i = 0; i < 4; ++i)
        {
            const auto slot = (size_t)i;
            sliders[slot].setSliderStyle(controlStyles[(size_t)current][slot]);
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
            sliders[slot].setTooltip(current == 3 || current == 2
                ? helpText[(size_t)current][slot] + " Changes the live FI engine and is saved with the project."
                : helpText[(size_t)current][slot] + " This is a user-interface preview control; it does not change the audio or composition engine yet.");
            labels[slot].setTooltip(helpText[(size_t)current][slot]);
        }
        if (isPatcherAssistantPage)
            refreshInstrumentRoute();
        if (current == 2)
            refreshPercussionLayers();

        for (int i = 0; i < static_cast<int>(patcherChecklist.size()); ++i)
        {
            patcherChecklist[(size_t)i].setVisible(isPatcherAssistantPage);
            patcherChecklist[(size_t)i].setToggleState(
                config.getInt("patcher.assistant.step." + juce::String(i), 0) != 0,
                juce::dontSendNotification);
        }
        routeTrackChoice.setVisible(isPatcherAssistantPage);
        routeInstrumentEditor.setVisible(isPatcherAssistantPage);
        routeChannelChoice.setVisible(isPatcherAssistantPage);
        routeCreateButton.setVisible(isPatcherAssistantPage);
        routeApplyButton.setVisible(isPatcherAssistantPage);
        routeStatus.setVisible(isPatcherAssistantPage);
        patcherAssistantStatus.setVisible(isPatcherAssistantPage);
        patcherAssistantNotice.setVisible(isPatcherAssistantPage);
        patcherChecklistReset.setVisible(isPatcherAssistantPage);
        updatePatcherChecklistStatus();

        const bool isLibraryPage = current == 5;
        libraryRoot.setVisible(isLibraryPage);
        libraryChooseFolder.setVisible(isLibraryPage);
        libraryRefresh.setVisible(isLibraryPage);
        librarySearch.setVisible(isLibraryPage);
        libraryResults.setVisible(isLibraryPage);
        libraryPreviewButton.setVisible(isLibraryPage);
        libraryInstrumentButton.setVisible(isLibraryPage);
        libraryFileChoice.setVisible(isLibraryPage);
        libraryStopButton.setVisible(isLibraryPage);
        libraryPreviewStatus.setVisible(isLibraryPage);
        const bool isSettingsPage = current == 8;
        chamberRootStatus.setVisible(isSettingsPage);
        chamberChooseRoot.setVisible(isSettingsPage);
        chamberImport.setVisible(isSettingsPage);
        chamberExport.setVisible(isSettingsPage);
        lowCpuModeButton.setVisible(isSettingsPage);
        lowCpuModeButton.setToggleState(config.getInt("performance.lowCpuMode", 0) != 0,
                                        juce::dontSendNotification);
        updateLowCpuModeButton();

        repaint();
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
            g.setColour(mbp::Theme::glow.withAlpha(0.10f));
            g.fillRoundedRectangle(area.reduced(3.0f), 12.0f);
        }
        g.setColour(mbp::Theme::sky);
        g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
        g.drawText(pageNames[(size_t)current], header.removeFromTop(36), juce::Justification::centredLeft);
        g.setColour(mbp::Theme::muted);
        g.setFont(13.0f);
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

        if (current == 0)
        {
            auto live = getLocalBounds().reduced(28);
            live.removeFromTop(112);
            g.setColour(mbp::Theme::ice);
            g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
            g.drawText("LIVE SYSTEM STATUS", live.removeFromTop(28), juce::Justification::centredLeft);
            g.setColour(mbp::Theme::muted);
            g.setFont(13.0f);
            const auto runtime = audioProcessor.isOfficeRuntimeReady()
                ? "BOSS OFFICE: PERSISTENCE READY" : "BOSS OFFICE: PERSISTENCE NOT READY";
            g.drawText(runtime, live.removeFromTop(26), juce::Justification::centredLeft);
            g.drawText("MANAGED OFFICE TASKS: " + juce::String(audioProcessor.getOfficeTaskCount()),
                       live.removeFromTop(26), juce::Justification::centredLeft);
            g.drawText("COMPOSITION, RHYTHM AND TRACK EDITING: OPEN THE CONNECTED FI WORKSPACE",
                       live.removeFromTop(26), juce::Justification::centredLeft);
        }
        else if (current == 5)
        {
            auto library = getLocalBounds().reduced(28);
            library.removeFromTop(112);
            g.setColour(mbp::Theme::ice);
            g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
            g.drawText("LOCAL SOUND LIBRARY INDEX", library.removeFromTop(28), juce::Justification::centredLeft);
            g.setColour(mbp::Theme::muted);
            g.setFont(12.0f);
            g.drawFittedText("Indexes local audio, MIDI and preset files. Supported audio files can be auditioned through the plug-in output; FL Studio instrument instantiation and preset replacement remain host-controlled.",
                             library, juce::Justification::topLeft, 2);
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
            g.drawText("INSTRUMENT RACK  /  FI SLOT ROUTING", assistantArea.removeFromTop(30).reduced(12, 0),
                       juce::Justification::centredLeft);
        }

        auto footer = getLocalBounds().reduced(28);
        g.setColour(mbp::Theme::muted.withAlpha(0.9f));
        g.setFont(11.0f);
        const juce::String note = current == 0
            ? "STAGE 2  /  INTERFACE FOUNDATION  /  MODULE ENGINES ARRIVE IN THEIR DEVELOPMENT STAGES"
            : "MIDI EVENT OUTPUT  /  MULTI-INSTRUMENT ROUTING VIA FL STUDIO PATCHER";
        g.drawText(note, footer.removeFromBottom(20), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(24);
        area.removeFromTop(112);
        if (current == 6)
        {
            if (officeWorkspace != nullptr)
                officeWorkspace->setBounds(area);
            return;
        }
        if (current == 1 || current == 2 || current == 4 || current == 7)
        {
            if (fiWorkspace != nullptr)
                fiWorkspace->setBounds(area);
            return;
        }
        if (current == 5)
        {
            libraryRoot.setBounds(area.removeFromTop(28));
            area.removeFromTop(6);
            auto controls = area.removeFromTop(34);
            libraryChooseFolder.setBounds(controls.removeFromLeft(112).reduced(1));
            controls.removeFromLeft(4);
            libraryRefresh.setBounds(controls.removeFromLeft(108).reduced(1));
            controls.removeFromLeft(4);
            libraryPreviewButton.setBounds(controls.removeFromLeft(104).reduced(1));
            controls.removeFromLeft(4);
            libraryInstrumentButton.setBounds(controls.removeFromLeft(146).reduced(1));
            controls.removeFromLeft(4);
            libraryStopButton.setBounds(controls.removeFromLeft(54).reduced(1));
            controls.removeFromLeft(6);
            libraryCategoryChoice.setBounds(controls.removeFromLeft(128).reduced(1));
            controls.removeFromLeft(5);
            librarySearch.setBounds(controls.reduced(1));
            area.removeFromTop(4);
            libraryFileChoice.setBounds(area.removeFromTop(32));
            area.removeFromTop(3);
            auto instrumentControls = area.removeFromTop(50);
            const int controlGap = 8;
            const int controlWidth = (instrumentControls.getWidth() - controlGap * 3) / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto control = instrumentControls.removeFromLeft(controlWidth);
                libraryInstrumentLabels[static_cast<size_t>(i)].setBounds(control.removeFromTop(18));
                libraryInstrumentSliders[static_cast<size_t>(i)].setBounds(control);
                instrumentControls.removeFromLeft(controlGap);
            }
            area.removeFromTop(3);
            libraryPreviewStatus.setBounds(area.removeFromTop(24));
            area.removeFromTop(4);
            libraryResults.setBounds(area);
            return;
        }
        if (current == 8)
        {
            lowCpuModeButton.setBounds(getWidth() - 222, 72, 194, 28);
            auto settings = area.reduced(8);
            settings.removeFromTop(12);
            chamberRootStatus.setBounds(settings.removeFromTop(30));
            settings.removeFromTop(8);
            auto actions = settings.removeFromTop(38);
            chamberChooseRoot.setBounds(actions.removeFromLeft(220).reduced(2));
            actions.removeFromLeft(8);
            chamberImport.setBounds(actions.removeFromLeft(130).reduced(2));
            actions.removeFromLeft(8);
            chamberExport.setBounds(actions.removeFromLeft(130).reduced(2));
        }
        if (current == 3)
        {
            area.removeFromTop(8);
            patcherAssistantStatus.setBounds(area.removeFromTop(26));
            area.removeFromTop(4);
            auto routing = area.removeFromTop(34);
            routeTrackChoice.setBounds(routing.removeFromLeft(188).reduced(1)); routing.removeFromLeft(5);
            routeCreateButton.setBounds(routing.removeFromLeft(105).reduced(1)); routing.removeFromLeft(5);
            routeInstrumentEditor.setBounds(routing.removeFromLeft(juce::jmax(150, routing.getWidth() - 260)).reduced(1)); routing.removeFromLeft(5);
            routeChannelChoice.setBounds(routing.removeFromLeft(95).reduced(1)); routing.removeFromLeft(5);
            routeApplyButton.setBounds(routing.removeFromLeft(100).reduced(1));
            area.removeFromTop(3);
            routeStatus.setBounds(area.removeFromTop(26));
            area.removeFromTop(3);
            patcherAssistantNotice.setBounds(area.removeFromTop(34));
            area.removeFromTop(5);
            for (auto& item : patcherChecklist)
            {
                item.setBounds(area.removeFromTop(38).reduced(8, 1));
            }
            patcherChecklistReset.setBounds(area.removeFromBottom(30).removeFromRight(170));
            area.removeFromTop(4);
            const int controlGap = 10;
            const int controlWidth = (area.getWidth() - controlGap * 3) / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto card = area.removeFromLeft(controlWidth);
                auto content = card.reduced(6);
                labels[(size_t)i].setBounds(content.removeFromTop(22));
                sliders[(size_t)i].setBounds(content);
                area.removeFromLeft(controlGap);
            }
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
    void ensureFIWorkspace()
    {
        if (fiWorkspace != nullptr)
            return;

        mbp::writeUiStartupDiagnostic("StudioPage: deferred FIWorkspace allocation entered");
        auto workspace = std::make_unique<mbp::fi::FIWorkspaceComponent>(
            audioProcessor.getFIOffice(), audioProcessor.getFIRealtimeEngine(), config,
            audioProcessor.getOfficeRuntime().boss2());
        fiWorkspace = std::move(workspace);
        addAndMakeVisible(*fiWorkspace);
        mbp::writeUiStartupDiagnostic("StudioPage: deferred FIWorkspace allocation completed");
    }

    void ensureOfficeWorkspace()
    {
        if (officeWorkspace != nullptr)
            return;
        auto workspace = std::make_unique<mbp::office::OfficeWorkspaceComponent>(
            audioProcessor.getOfficeRuntime());
        officeWorkspace = std::move(workspace);
        addAndMakeVisible(*officeWorkspace);
    }

    static bool isAudioSampleFile(const juce::File& file)
    {
        return mbp::resources::isAudioSampleFile(file);
    }

    static bool isLibraryFile(const juce::File& file)
    {
        return mbp::resources::isCataloguedLibraryFile(file);
    }

    juce::File selectedLibraryFile() const
    {
        const int selected = libraryFileChoice.getSelectedId() - 1;
        return selected >= 0 && selected < libraryVisibleFiles.size()
            ? juce::File(libraryVisibleFiles[selected]) : juce::File();
    }

    void updateLibrarySelectionStatus()
    {
        const auto selected = selectedLibraryFile();
        if (!selected.existsAsFile())
        {
            libraryInstrumentButton.setButtonText("LOAD INSTRUMENT");
            return;
        }

        const auto extension = selected.getFileExtension().toLowerCase();
        if (extension == ".sfz")
        {
            libraryInstrumentButton.setButtonText("LOAD SFZ INSTRUMENT");
            libraryPreviewStatus.setText(
                "SFZ PRESET SELECTED • Load as a MIDI instrument. PREVIEW AUDIO is for audio samples only.",
                juce::dontSendNotification);
        }
        else if (isAudioSampleFile(selected))
        {
            libraryInstrumentButton.setButtonText("LOAD SAMPLE INSTRUMENT");
            libraryPreviewStatus.setText(
                "AUDIO SAMPLE SELECTED • Preview it or load it as a MIDI instrument.",
                juce::dontSendNotification);
        }
        else if (extension == ".mid" || extension == ".midi")
        {
            libraryInstrumentButton.setButtonText("LOAD INSTRUMENT");
            libraryPreviewStatus.setText(
                "MIDI FILE SELECTED • Use FI MIDI import to bring MIDI notes into a composition track.",
                juce::dontSendNotification);
        }
        else
        {
            libraryInstrumentButton.setButtonText("LOAD INSTRUMENT");
            libraryPreviewStatus.setText(
                "PRESET CATALOG ENTRY • This format is indexed but is not currently loadable as an instrument.",
                juce::dontSendNotification);
        }
    }

    void previewLibraryFile(const juce::File& file)
    {
        if (!isAudioSampleFile(file))
        {
            audioProcessor.stopSoundLibraryPreview();
            libraryPreviewStatus.setText(
                file.getFileExtension().equalsIgnoreCase(".sfz")
                    ? "SFZ PRESET • Load it as a MIDI instrument; it cannot be auditioned with PREVIEW AUDIO."
                    : "Preview supports audio samples only (WAV, AIFF, FLAC, MP3 or OGG). MIDI and other preset files remain catalogued but are not auditionable here.",
                juce::dontSendNotification);
            return;
        }

        juce::String report;
        if (!audioProcessor.loadSoundLibraryPreview(file, report))
            audioProcessor.stopSoundLibraryPreview();
        libraryPreviewStatus.setText(report, juce::dontSendNotification);
    }

    void loadLibraryInstrumentFile(const juce::File& file)
    {
        const bool isSfzPreset = file.getFileExtension().equalsIgnoreCase(".sfz");
        if (!isAudioSampleFile(file) && !isSfzPreset)
        {
            libraryPreviewStatus.setText(
                "Instrument loading supports audio samples (WAV, AIFF, FLAC, MP3, OGG) and bounded multi-region SFZ presets. SF2 and host presets remain catalogued only.",
                juce::dontSendNotification);
            return;
        }

        juce::String report;
        if (!audioProcessor.loadSoundLibraryInstrument(file, report))
            audioProcessor.stopSoundLibraryPreview();
        libraryPreviewStatus.setText(report, juce::dontSendNotification);
    }

    void chooseLibraryInstrument()
    {
        const auto root = juce::File(config.getString("library.root",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getFullPathName()));
        libraryChooser = std::make_unique<juce::FileChooser>("Choose an audio sample or SFZ preset to load as a MIDI instrument", root,
            "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.sfz");
        juce::Component::SafePointer<StudioPage> safeThis(this);
        libraryChooser->launchAsync(juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto file = chooser.getResult();
                if (file.existsAsFile())
                {
                    safeThis->loadLibraryInstrumentFile(file);
                }
            });
    }

    void chooseLibraryPreview()
    {
        const auto root = juce::File(config.getString("library.root",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getFullPathName()));
        libraryChooser = std::make_unique<juce::FileChooser>("Choose an audio file to audition", root,
            "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<StudioPage> safeThis(this);
        libraryChooser->launchAsync(juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto file = chooser.getResult();
                if (file.existsAsFile())
                {
                    safeThis->previewLibraryFile(file);
                }
            });
    }

    void chooseLibraryFolder()
    {
        const auto currentRoot = juce::File(config.getString("library.root",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getFullPathName()));
        libraryChooser = std::make_unique<juce::FileChooser>("Choose a local sound-library folder",
            currentRoot, juce::String());
        juce::Component::SafePointer<StudioPage> safeThis(this);
        libraryChooser->launchAsync(juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;
                const auto folder = chooser.getResult();
                if (folder.isDirectory())
                {
                    safeThis->config.setString("library.root", folder.getFullPathName());
                    safeThis->refreshLibraryIndex();
                }
            });
    }

    void refreshLibraryIndex()
    {
        const auto root = juce::File(config.getString("library.root",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getFullPathName()));
        libraryRoot.setText("LIBRARY FOLDER: " + root.getFullPathName(), juce::dontSendNotification);
        const auto previousSelection = selectedLibraryFile();
        if (previousSelection.existsAsFile())
            librarySelectedPath = previousSelection.getFullPathName();
        libraryIndexedFiles.clear();
        libraryScanLimitReached = false;
        if (!root.isDirectory())
        {
            libraryResults.setText("The selected folder is unavailable. Choose another local folder.",
                                   juce::dontSendNotification);
            return;
        }

        constexpr int maximumIndexedFiles = 5000;
        juce::DirectoryIterator iterator(root, true, "*", juce::File::findFiles);
        while (iterator.next())
        {
            const auto file = iterator.getFile();
            if (!isLibraryFile(file))
                continue;
            if (libraryIndexedFiles.size() >= maximumIndexedFiles)
            {
                libraryScanLimitReached = true;
                break;
            }
            libraryIndexedFiles.add(file.getFullPathName());
        }
        renderLibraryResults();
    }

    void renderLibraryResults()
    {
        const auto currentSelection = selectedLibraryFile();
        if (currentSelection.existsAsFile())
            librarySelectedPath = currentSelection.getFullPathName();
        const auto query = librarySearch.getText().trim().toLowerCase();
        const int category = libraryCategoryChoice.getSelectedId() - 1;
        juce::StringArray lines;
        libraryVisibleFiles.clear();
        libraryFileChoice.clear(juce::dontSendNotification);
        int matched = 0;
        for (const auto& path : libraryIndexedFiles)
        {
            const juce::File file(path);
            const auto name = file.getFileName();
            if (query.isNotEmpty() && !name.toLowerCase().contains(query))
                continue;
            if (!mbp::resources::matchesLibraryCategory(file.getFileExtension(), category))
                continue;
            ++matched;
            if (lines.size() < 500)
            {
                lines.add(name + "    •    " + juce::File::descriptionOfSizeInBytes(file.getSize())
                    + "    •    " + path);
                libraryVisibleFiles.add(path);
                libraryFileChoice.addItem(name, libraryVisibleFiles.size());
            }
        }

        int restoredSelection = 0;
        for (int i = 0; i < libraryVisibleFiles.size(); ++i)
            if (libraryVisibleFiles[i] == librarySelectedPath)
            {
                restoredSelection = i + 1;
                break;
            }
        if (restoredSelection == 0 && libraryVisibleFiles.size() > 0)
            restoredSelection = 1;
        libraryFileChoice.setSelectedId(restoredSelection, juce::dontSendNotification);
        librarySelectedPath = restoredSelection > 0
            ? libraryVisibleFiles[restoredSelection - 1] : juce::String();

        const auto categoryName = libraryCategoryChoice.getText();
        juce::String report = "INDEXED FILES: " + juce::String(libraryIndexedFiles.size())
            + "    •    FILTER: " + categoryName + "    •    MATCHES: " + juce::String(matched);
        if (libraryScanLimitReached)
            report += "    •    SCAN LIMIT REACHED (5000 FILES)";
        report += "\n\n";
        report += lines.isEmpty() ? "No matching audio, MIDI or preset files were found."
                                  : lines.joinIntoString("\n");
        if (matched > lines.size())
            report += "\n\nShowing first " + juce::String(lines.size()) + " matches.";
        libraryResults.setText(report, juce::dontSendNotification);
        updateLibrarySelectionStatus();
    }

    void chooseChamberRoot()
    {
        chamberChooser = std::make_unique<juce::FileChooser>("Choose the Chamber Assistant storage folder",
            audioProcessor.getOfficeRuntime().coordinator().assistant().permittedRoot(), juce::String());
        juce::Component::SafePointer<StudioPage> safeThis(this);
        chamberChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto folder = chooser.getResult();
                auto& assistant = safeThis->audioProcessor.getOfficeRuntime().coordinator().assistant();
                if (folder.isDirectory() && safeThis->audioProcessor.getOfficeRuntime().setAssistantRoot(folder)
                    && assistant.saveRootToSettings(safeThis->config))
                    safeThis->chamberRootStatus.setText("CHAMBER ROOT: " + assistant.permittedRoot().getFullPathName(), juce::dontSendNotification);
                else if (folder != juce::File())
                    safeThis->chamberRootStatus.setText("Folder was not changed; verify access permissions.", juce::dontSendNotification);
            });
    }

    void importChamberFile()
    {
        chamberChooser = std::make_unique<juce::FileChooser>("Import a file into Chamber Assistant / Shared",
            juce::File{}, "*");
        juce::Component::SafePointer<StudioPage> safeThis(this);
        chamberChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto source = chooser.getResult();
                if (source.existsAsFile())
                {
                    const auto relative = "Shared/" + source.getFileName();
                    const bool ok = safeThis->audioProcessor.getOfficeRuntime().coordinator().assistant().importFile(source, relative);
                    safeThis->chamberRootStatus.setText(ok ? "IMPORTED: " + relative : "Import rejected (file exists, too large or inaccessible).",
                                              juce::dontSendNotification);
                }
            });
    }

    void exportChamberFile()
    {
        auto& assistant = audioProcessor.getOfficeRuntime().coordinator().assistant();
        chamberChooser = std::make_unique<juce::FileChooser>("Select a Chamber Assistant file to export",
            assistant.permittedRoot(), "*");
        juce::Component::SafePointer<StudioPage> safeThis(this);
        safeThis->chamberChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto source = chooser.getResult();
                auto& assistant = safeThis->audioProcessor.getOfficeRuntime().coordinator().assistant();
                if (!source.existsAsFile() || !source.isAChildOf(assistant.permittedRoot()))
                    return;
                const auto relative = source.getRelativePathFrom(assistant.permittedRoot());
                safeThis->chamberChooser = std::make_unique<juce::FileChooser>("Export Chamber Assistant file",
                    juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(source.getFileName()), "*");
                safeThis->chamberChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                    [safeThis, relative](const juce::FileChooser& saveChooser)
                    {
                        if (safeThis == nullptr) return;
                        const auto destination = saveChooser.getResult();
                        const bool ok = destination != juce::File()
                            && safeThis->audioProcessor.getOfficeRuntime().coordinator().assistant().exportFile(relative, destination);
                        safeThis->chamberRootStatus.setText(ok ? "EXPORTED: " + destination.getFullPathName()
                            : "Export cancelled or rejected; existing files are not overwritten.", juce::dontSendNotification);
                    });
            });
    }

    mbp::ConfigService& config;
    MadBoyPrakashAudioProcessor& audioProcessor;
    juce::Label libraryRoot;
    juce::TextButton libraryChooseFolder, libraryRefresh, libraryPreviewButton, libraryInstrumentButton, libraryStopButton;
    juce::Label libraryPreviewStatus;
    juce::TextEditor librarySearch, libraryResults;
    juce::ComboBox libraryFileChoice, libraryCategoryChoice;
    std::array<juce::Label, 4> libraryInstrumentLabels;
    std::array<juce::Slider, 4> libraryInstrumentSliders;
    juce::StringArray libraryIndexedFiles, libraryVisibleFiles;
    juce::String librarySelectedPath;
    bool libraryScanLimitReached = false;
    std::unique_ptr<juce::FileChooser> libraryChooser;
    juce::Label chamberRootStatus;
    juce::TextButton chamberChooseRoot, chamberImport, chamberExport;
    std::unique_ptr<juce::FileChooser> chamberChooser;
    std::unique_ptr<mbp::fi::FIWorkspaceComponent> fiWorkspace;
    std::unique_ptr<mbp::office::OfficeWorkspaceComponent> officeWorkspace;
    juce::TextButton lowCpuModeButton { "LOW CPU MODE: OFF" };
    std::array<juce::ToggleButton, 5> patcherChecklist;
    juce::Label patcherAssistantStatus;
    juce::Label patcherAssistantNotice;
    juce::TextButton patcherChecklistReset;
    juce::ComboBox routeTrackChoice, routeChannelChoice;
    juce::TextEditor routeInstrumentEditor;
    juce::TextButton routeCreateButton { "CREATE SLOT" }, routeApplyButton { "APPLY ROUTE" };
    juce::Label routeStatus;
    void refreshPercussionLayers()
    {
        constexpr std::array<mbp::fi::FITrackOffice::PadLayer, 4> layers {
            mbp::fi::FITrackOffice::PadLayer::Low,
            mbp::fi::FITrackOffice::PadLayer::Mid,
            mbp::fi::FITrackOffice::PadLayer::High,
            mbp::fi::FITrackOffice::PadLayer::FX
        };
        std::array<int, 4> velocitySums {};
        std::array<int, 4> counts {};
        const auto& office = audioProcessor.getFIOffice();
        for (int padIndex = 0; padIndex < mbp::fi::FITrackOffice::percussionPadCount; ++padIndex)
        {
            const auto& pad = office.getPercussionPad(padIndex);
            for (size_t layerIndex = 0; layerIndex < layers.size(); ++layerIndex)
                if (pad.layer == layers[layerIndex] && !pad.locked)
                {
                    velocitySums[layerIndex] += pad.velocity;
                    ++counts[layerIndex];
                }
        }
        for (size_t layerIndex = 0; layerIndex < layers.size(); ++layerIndex)
        {
            const double value = counts[layerIndex] > 0
                ? static_cast<double>(velocitySums[layerIndex]) / counts[layerIndex] / 1.27
                : 0.0;
            sliders[layerIndex].setValue(value, juce::dontSendNotification);
            sliders[layerIndex].setEnabled(counts[layerIndex] > 0);
        }
    }

    void refreshInstrumentRoute()
    {
        const int slot = routeTrackChoice.getSelectedId() - 1;
        if (slot < 0 || slot >= mbp::fi::FITrackOffice::maximumTracks)
            return;

        const auto& track = audioProcessor.getFIOffice().getTrack(slot);
        const bool canEditTrack = track.active && !track.locked;
        routeInstrumentEditor.setText(track.instrumentLabel, juce::dontSendNotification);
        routeChannelChoice.setSelectedId(track.midiChannel, juce::dontSendNotification);
        routeInstrumentEditor.setEnabled(canEditTrack);
        routeChannelChoice.setEnabled(canEditTrack);
        routeApplyButton.setEnabled(canEditTrack);
        routeCreateButton.setEnabled(
            audioProcessor.getFIOffice().compositionTrackCount()
                < audioProcessor.getFIOffice().availableCompositionTrackCapacity());

        std::array<double, 4> values { 60.0, 96.0, 50.0, 80.0 };
        if (track.active)
        {
            const auto parameters = audioProcessor.getFIRealtimeEngine().getParameters(slot);
            values = {
                static_cast<double>(parameters.rootNote),
                static_cast<double>(parameters.velocity),
                static_cast<double>(parameters.gate * 100.0f),
                static_cast<double>(track.volume * 100.0f)
            };
        }

        for (int i = 0; i < 4; ++i)
        {
            sliders[(size_t)i].setValue(values[(size_t)i], juce::dontSendNotification);
            sliders[(size_t)i].setEnabled(canEditTrack);
        }

        juce::String status;
        if (!track.active)
            status = "SLOT " + juce::String(slot + 1)
                + " IS EMPTY  •  CREATE SLOT BEFORE APPLYING A DESTINATION";
        else
            status = "SLOT " + juce::String(slot + 1) + "  •  " + track.name + "  •  "
                + (track.instrumentLabel.isNotEmpty() ? track.instrumentLabel : "NO DESTINATION LABEL")
                + "  •  MIDI CH " + juce::String(track.midiChannel)
                + (track.locked ? "  •  LOCKED — UNLOCK IN FI WORKSPACE TO EDIT" : "");

        routeStatus.setText(status, juce::dontSendNotification);
    }
    int current = 0;
    std::array<juce::Label, 4> labels;
    std::array<juce::Slider, 4> sliders;
};

MadBoyPrakashAudioProcessorEditor::MadBoyPrakashAudioProcessorEditor(MadBoyPrakashAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p),
      studioLookAndFeel(std::make_unique<StudioLookAndFeel>())
{
    mbp::writeUiStartupDiagnostic("Editor: constructor entered");
    setLookAndFeel(studioLookAndFeel.get());
    mbp::writeUiStartupDiagnostic("Editor: LookAndFeel assigned");
    mbp::writeUiStartupDiagnostic("Editor: before brand label setup");
    brand.setText("MAD BOY PRAKASH", juce::dontSendNotification);
    brand.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    brand.setColour(juce::Label::textColourId, mbp::Theme::ice);
    addAndMakeVisible(brand);
    mbp::writeUiStartupDiagnostic("Editor: brand label added");

    product.setText("ULTIMATE STUDIO  /  PROFESSIONAL MUSIC WORKSTATION", juce::dontSendNotification);
    product.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    product.setColour(juce::Label::textColourId, mbp::Theme::muted);
    addAndMakeVisible(product);
    mbp::writeUiStartupDiagnostic("Editor: product label added");

    status.setText("MIDI GENERATOR: READY  •  MULTI-ROUTE: PATCHER SETUP REQUIRED", juce::dontSendNotification);
    status.setFont(juce::Font(juce::FontOptions(10.0f)));
    status.setColour(juce::Label::textColourId, mbp::Theme::success);
    status.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(status);
    mbp::writeUiStartupDiagnostic("Editor: status label added");

    pageTitle.setText("WORKSPACE", juce::dontSendNotification);
    pageTitle.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    pageTitle.setColour(juce::Label::textColourId, mbp::Theme::muted);
    addAndMakeVisible(pageTitle);
    mbp::writeUiStartupDiagnostic("Editor: page title label added");

    navigation = { &homeButton, &compositionButton, &rhythmButton, &instrumentsButton,
                   &midiButton, &libraryButton, &bossOfficeButton, &fiButton, &settingsButton };
    const std::array<juce::String, pageCount> navNames {
        "OVERVIEW", "COMPOSITION", "RHYTHM", "INSTRUMENTS",
        "MIDI TOOLS", "LIBRARY", "BOSS OFFICE", "FI OFFICE", "SETTINGS"
    };
    mbp::writeUiStartupDiagnostic("Editor: navigation array assigned");
    for (int i = 0; i < pageCount; ++i)
    {
        auto* button = navigation[(size_t)i];
        button->setButtonText(navNames[(size_t)i]);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(7001);
        button->onClick = [this, i] { showPage(i); };
        addAndMakeVisible(*button);
        mbp::writeUiStartupDiagnostic("Editor: navigation button added " + juce::String(i));
    }

    mbp::writeUiStartupDiagnostic("Editor: before StudioPage allocation");
    page = std::make_unique<StudioPage>(*studioLookAndFeel, processor);
    mbp::writeUiStartupDiagnostic("Editor: StudioPage allocation completed");
    addAndMakeVisible(*page);
    mbp::writeUiStartupDiagnostic("Editor: StudioPage added to component tree");
    mbp::writeUiStartupDiagnostic("Editor: initial bounds retained after component setup");
    showPage(0);
    mbp::writeUiStartupDiagnostic("Editor: initial page selected");

    // setSize() synchronously calls resized(). Defer it until navigation and
    // StudioPage have been created, because resized() lays out those components.
    mbp::writeUiStartupDiagnostic("Editor: before initial setSize");
    setSize(1180, 760);
    mbp::writeUiStartupDiagnostic("Editor: initial setSize completed");
    mbp::writeUiStartupDiagnostic("Editor: before setResizeLimits");
    setResizeLimits(980, 680, 1600, 1100);
    mbp::writeUiStartupDiagnostic("Editor: setResizeLimits completed");
    // Attach the corner resizer only after the initial bounds and limits exist.
    mbp::writeUiStartupDiagnostic("Editor: before setResizable");
    setResizable(true, true);
    mbp::writeUiStartupDiagnostic("Editor: setResizable completed");

    startTimerHz(4); // Office work runs on the message thread, never in processBlock().
    mbp::writeUiStartupDiagnostic("Editor: constructor completed");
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
    const auto officeState = processor.isOfficeRuntimeReady() ? "ONLINE" : "STORAGE UNAVAILABLE";
    status.setText("OFFICE: " + juce::String(officeState)
        + "  •  TASKS: " + juce::String(processor.getOfficeTaskCount())
        + "  •  MIDI: READY", juce::dontSendNotification);
    status.setColour(juce::Label::textColourId,
        processor.isOfficeRuntimeReady() ? mbp::Theme::success : mbp::Theme::warning);
}
