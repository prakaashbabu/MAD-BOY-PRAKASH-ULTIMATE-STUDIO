#include "PluginEditor.h"
#include "../Office/Future/OfficeRuntime.h"

namespace
{
constexpr int pageCount = 9;
const std::array<juce::String, pageCount> pageNames {
    "Studio Overview", "Song Composition", "Rhythm & Percussion", "Instrument Rack",
    "MIDI Generation", "Sound Library", "AI Assistant", "Preferences", "Office Command Centre"
};
const std::array<juce::String, pageCount> pageDescriptions {
    "Your creative command centre. Choose a workspace and shape the next idea.",
    "Build a song with sections, hooks, melodies and connected arrangement ideas.",
    "Organise percussion layers, groove ideas and rhythmic building blocks.",
    "Route generated MIDI to multiple FL Studio instruments through Patcher.",
    "Generate MIDI and distribute event streams to multiple instrument destinations.",
    "Organise the planned preset, kit and favourites browsing workflow.",
    "A workspace reserved for composition assistance and future intelligent tools.",
    "Interface, workflow, performance and project preferences.",
    "Operate BOSS-1, BOSS-2, BOSS-3 and Chamber services from one dashboard."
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

class OfficeDashboard final : public juce::Component
{
public:
    OfficeDashboard()
        : runtime(getOfficeRoot(), getOfficeRoot().getChildFile("office-snapshot.json"))
    {
        configureEditor(taskTitle, "Task title");
        configureEditor(taskInstructions, "Describe the task for the selected office worker");
        configureEditor(evidenceClaim, "Evidence claim");
        configureEditor(evidenceSource, "Source / URL / document");
        configureEditor(evidenceMethod, "Verification method");
        runtime.evidenceRegister().load(getOfficeRoot().getChildFile("evidence-register.json"));
        configureEditor(chamberPath, "Relative path e.g. notes.txt");
        chamberContents.setMultiLine(true);
        chamberContents.setReturnKeyStartsNewLine(true);
        chamberContents.setTextToShowWhenEmpty("Text to create in the Chamber project folder", mbp::Theme::muted);
        chamberContents.setColour(juce::TextEditor::backgroundColourId, mbp::Theme::panelRaised);
        chamberContents.setColour(juce::TextEditor::textColourId, mbp::Theme::text);
        chamberContents.setColour(juce::TextEditor::outlineColourId, mbp::Theme::panelEdge);

        taskMember.addItem("BOSS-1 Composer", 1);
        taskMember.addItem("BOSS-3 Research", 2);
        taskMember.addItem("Chamber Assistant", 3);
        taskMember.setSelectedId(1);
        addAndMakeVisible(taskMember);

        exportMidi.setButtonText("BOSS-1  •  EXPORT MIDI");
        addAndMakeVisible(exportMidi);
        exportMidi.onClick = [this] { exportMidiFile(); };

        delegateTask.setButtonText("BOSS-2  •  DELEGATE TASK");
        addAndMakeVisible(delegateTask);
        delegateTask.onClick = [this] { createTask(); };

        runOffice.setButtonText("RUN OFFICE TICK");
        addAndMakeVisible(runOffice);
        runOffice.onClick = [this]
        {
            const int completed = runtime.tick();
            setStatus("Office tick completed. Worker reports collected: " + juce::String(completed));
            refreshReport();
        };

        refresh.setButtonText("REFRESH");
        addAndMakeVisible(refresh);
        refresh.onClick = [this] { refreshReport(); };

        addAndMakeVisible(taskTitle);
        addAndMakeVisible(taskInstructions);
        addAndMakeVisible(report);
        report.setMultiLine(true);
        report.setReadOnly(true);
        report.setScrollbarsShown(true);
        report.setColour(juce::TextEditor::backgroundColourId, mbp::Theme::panelRaised);
        report.setColour(juce::TextEditor::textColourId, mbp::Theme::text);
        report.setColour(juce::TextEditor::outlineColourId, mbp::Theme::panelEdge);

        addAndMakeVisible(evidenceClaim);
        addAndMakeVisible(evidenceSource);
        addAndMakeVisible(evidenceMethod);
        evidenceAdd.setButtonText("BOSS-3  •  ADD EVIDENCE");
        evidenceSave.setButtonText("SAVE REGISTER");
        addAndMakeVisible(evidenceAdd);
        addAndMakeVisible(evidenceSave);
        evidenceAdd.onClick = [this] { addEvidence(); };
        evidenceSave.onClick = [this]
        {
            const auto file = getOfficeRoot().getChildFile("evidence-register.json");
            setStatus(runtime.evidenceRegister().save(file)
                ? "Evidence register saved: " + file.getFullPathName()
                : "Could not save the evidence register.");
        };

        addAndMakeVisible(chamberPath);
        addAndMakeVisible(chamberContents);
        chamberList.setButtonText("CHAMBER  •  LIST");
        chamberRead.setButtonText("READ");
        chamberCreate.setButtonText("CREATE FILE");
        addAndMakeVisible(chamberList);
        addAndMakeVisible(chamberRead);
        addAndMakeVisible(chamberCreate);
        chamberList.onClick = [this] { report.setText(runtime.chamberFiles().list(), juce::dontSendNotification); setStatus("Chamber project folder listing refreshed."); };
        chamberRead.onClick = [this]
        {
            report.setText(runtime.chamberFiles().read(chamberPath.getText().trim()), juce::dontSendNotification);
            setStatus("Chamber read request completed.");
        };
        chamberCreate.onClick = [this]
        {
            juce::String error;
            const bool ok = runtime.chamberFiles().create(chamberPath.getText().trim(),
                                                           chamberContents.getText(), &error);
            setStatus(ok ? "Chamber file created." : error);
        };

        status.setColour(juce::Label::textColourId, mbp::Theme::sky);
        status.setFont(juce::Font(juce::FontOptions(11.0f)));
        status.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(status);
        refreshReport();
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(mbp::Theme::panel);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 14.0f);
        g.setColour(mbp::Theme::panelEdge);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 14.0f, 1.0f);
        g.setColour(mbp::Theme::sky);
        g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        g.drawText("OFFICE COMMAND CENTRE", 18, 10, getWidth() - 36, 24,
                   juce::Justification::centredLeft);
        g.setColour(mbp::Theme::muted);
        g.setFont(10.5f);
        g.drawText("BOSS-1 MIDI  /  BOSS-2 TASK CONTROL  /  BOSS-3 EVIDENCE  /  CHAMBER FILES",
                   18, 34, getWidth() - 36, 20, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced(16);
        a.removeFromTop(54);
        auto row = a.removeFromTop(32);
        exportMidi.setBounds(row.removeFromLeft(190).reduced(2));
        row.removeFromLeft(6);
        delegateTask.setBounds(row.removeFromLeft(190).reduced(2));
        row.removeFromLeft(6);
        runOffice.setBounds(row.removeFromLeft(150).reduced(2));
        row.removeFromLeft(6);
        refresh.setBounds(row.removeFromLeft(100).reduced(2));

        a.removeFromTop(5);
        row = a.removeFromTop(34);
        taskMember.setBounds(row.removeFromLeft(155).reduced(2));
        row.removeFromLeft(6);
        taskTitle.setBounds(row.removeFromLeft(205).reduced(2));
        row.removeFromLeft(6);
        taskInstructions.setBounds(row.reduced(2));

        a.removeFromTop(5);
        report.setBounds(a.removeFromTop(112).reduced(2));

        a.removeFromTop(6);
        row = a.removeFromTop(32);
        const int evidenceFieldWidth = row.getWidth() / 3;
        evidenceClaim.setBounds(row.removeFromLeft(evidenceFieldWidth).reduced(2));
        evidenceSource.setBounds(row.removeFromLeft(evidenceFieldWidth).reduced(2));
        evidenceMethod.setBounds(row.reduced(2));
        a.removeFromTop(3);
        row = a.removeFromTop(30);
        evidenceAdd.setBounds(row.removeFromLeft(175).reduced(2));
        row.removeFromLeft(6);
        evidenceSave.setBounds(row.removeFromLeft(145).reduced(2));

        a.removeFromTop(5);
        row = a.removeFromTop(32);
        chamberPath.setBounds(row.removeFromLeft(230).reduced(2));
        row.removeFromLeft(6);
        chamberList.setBounds(row.removeFromLeft(145).reduced(2));
        row.removeFromLeft(5);
        chamberRead.setBounds(row.removeFromLeft(90).reduced(2));
        row.removeFromLeft(5);
        chamberCreate.setBounds(row.removeFromLeft(140).reduced(2));
        a.removeFromTop(4);
        chamberContents.setBounds(a.removeFromTop(75).reduced(2));
        a.removeFromTop(4);
        status.setBounds(a.removeFromTop(32));
    }

private:
    static juce::File getOfficeRoot()
    {
        auto root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                        .getChildFile("MAD BOY PRAKASH").getChildFile("Office");
        if (!root.isDirectory())
            root.createDirectory();
        return root;
    }

    static void configureEditor(juce::TextEditor& editor, const juce::String& hint)
    {
        editor.setMultiLine(false);
        editor.setReturnKeyStartsNewLine(false);
        editor.setTextToShowWhenEmpty(hint, mbp::Theme::muted);
        editor.setColour(juce::TextEditor::backgroundColourId, mbp::Theme::panelRaised);
        editor.setColour(juce::TextEditor::textColourId, mbp::Theme::text);
        editor.setColour(juce::TextEditor::outlineColourId, mbp::Theme::panelEdge);
    }

    void setStatus(const juce::String& message)
    {
        status.setText(message, juce::dontSendNotification);
    }

    void refreshReport()
    {
        report.setText(runtime.workflowReport() + "\n\n" +
                       runtime.evidenceRegister().makeReport() + "\n" +
                       runtime.chamberFiles().list(), juce::dontSendNotification);
        setStatus("Office runtime ready. Persistence: " +
                  juce::String(runtime.isPersistenceReady() ? "available" : "not available"));
    }

    void exportMidiFile()
    {
        mbp::office::CompositionBrief brief;
        brief.objective = "Offline starter arrangement exported from the Office dashboard";
        brief.style = "folk";
        brief.tempo = "108 BPM";
        brief.key = "C major";
        brief.meter = "4/4";
        brief.deliverable = "Multi-track Standard MIDI file";
        mbp::office::Boss1MidiComposer::Options options;
        options.bars = 8;
        const auto file = getOfficeRoot().getChildFile("BOSS1-Office-Arrangement.mid");
        juce::String error;
        setStatus(runtime.exportCompositionMidi(brief, file, options, &error)
            ? "BOSS-1 MIDI exported: " + file.getFullPathName()
            : "MIDI export failed: " + error);
    }

    void createTask()
    {
        using namespace mbp::office;
        const int selected = taskMember.getSelectedId();
        const MemberId member = selected == 2 ? MemberId::Boss3Research
                                : selected == 3 ? MemberId::ChamberAssistant
                                                : MemberId::Boss1Composer;
        const auto title = taskTitle.getText().trim();
        const auto instructions = taskInstructions.getText().trim();
        if (title.isEmpty() || instructions.isEmpty())
        {
            setStatus("Enter both a task title and task instructions before delegating.");
            return;
        }
        const auto id = runtime.boss2().delegateTask(member, title, instructions, TaskPriority::Normal);
        setStatus(id.isNotEmpty() ? "Task delegated. ID: " + id : "Task could not be delegated.");
        refreshReport();
    }

    void addEvidence()
    {
        mbp::office::EvidenceEntry entry;
        entry.claim = evidenceClaim.getText().trim();
        entry.source = evidenceSource.getText().trim();
        entry.method = evidenceMethod.getText().trim();
        entry.confidence = mbp::office::EvidenceConfidence::Unrated;
        if (!runtime.evidenceRegister().add(std::move(entry)))
        {
            setStatus("Evidence needs a claim, source and verification method.");
            return;
        }
        setStatus("Evidence entry added. Human review is still required.");
        refreshReport();
    }

    mbp::office::OfficeRuntime runtime;
    juce::TextButton exportMidi, delegateTask, runOffice, refresh;
    juce::ComboBox taskMember;
    juce::TextEditor taskTitle, taskInstructions, report;
    juce::TextEditor evidenceClaim, evidenceSource, evidenceMethod;
    juce::TextButton evidenceAdd, evidenceSave;
    juce::TextEditor chamberPath, chamberContents;
    juce::TextButton chamberList, chamberRead, chamberCreate;
    juce::Label status;
};

class MadBoyPrakashAudioProcessorEditor::StudioPage final : public juce::Component
{
public:
    StudioPage(StudioLookAndFeel& look, MadBoyPrakashAudioProcessor& owner)
        : config(owner.getConfig()), audioProcessor(owner)
    {
        setLookAndFeel(&look);
        addAndMakeVisible(officeDashboard);
        officeDashboard.setVisible(false);
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            auto track = audioProcessor.getArrangement().getTrack(i);
            trackChoice.addItem(track.name + "  •  CH " + juce::String(track.midiChannel).paddedLeft('0', 2), i + 1);
        }
        trackChoice.setSelectedId(1, juce::dontSendNotification);
        trackChoice.setTooltip("Select which independent instrument track you are editing.");
        trackChoice.onChange = [this]
        {
            selectedTrack = juce::jlimit(0, mbp::MultiTrackArrangement::trackCount - 1, trackChoice.getSelectedId() - 1);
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
                auto track = audioProcessor.getArrangement().getTrack(selectedTrack);
                const auto bit = static_cast<std::uint16_t>(1u << i);
                track.generator.stepMask = static_cast<std::uint16_t>(track.generator.stepMask ^ bit);
                audioProcessor.getArrangement().setTrack(selectedTrack, track);
                refreshStepButtons();
            };
            addAndMakeVisible(stepButtons[(size_t)i]);
        }
        scaleChoice.addItem("MAJOR", 1);
        scaleChoice.addItem("NATURAL MINOR", 2);
        scaleChoice.onChange = [this]
        {
            auto track = audioProcessor.getArrangement().getTrack(selectedTrack);
            track.generator.scale = scaleChoice.getSelectedId() == 2 ? 1 : 0;
            audioProcessor.getArrangement().setTrack(selectedTrack, track);
        };
        scaleChoice.setTooltip("Choose the note scale used by the step generator.");
        addAndMakeVisible(scaleChoice);
        divisionChoice.addItem("1/4 NOTE", 1);
        divisionChoice.addItem("1/8 NOTE", 2);
        divisionChoice.addItem("1/16 NOTE", 4);
        divisionChoice.setTooltip("Choose how many generated steps fit inside one quarter-note beat.");
        divisionChoice.onChange = [this]
        {
            auto track = audioProcessor.getArrangement().getTrack(selectedTrack);
            const auto selected = divisionChoice.getSelectedId();
            track.generator.stepDivision = selected == 2 ? 2 : (selected == 4 ? 4 : 1);
            audioProcessor.getArrangement().setTrack(selectedTrack, track);
        };
        addAndMakeVisible(divisionChoice);

        for (int section = 0; section < mbp::MultiTrackArrangement::sectionCount; ++section)
            sectionChoice.addItem(mbp::MultiTrackArrangement::getSectionName(section), section + 1);
        sectionChoice.setTooltip("Choose the song section whose independent track patterns you are editing.");
        sectionChoice.onChange = [this]
        {
            auto& arrangement = audioProcessor.getArrangement();
            arrangement.setActiveSection(sectionChoice.getSelectedId() - 1);
            refreshSelectedTrackControls();
        };
        sectionChoice.setSelectedId(audioProcessor.getArrangement().getActiveSection() + 1,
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
            auto& arrangement = audioProcessor.getArrangement();
            arrangement.setSectionBars(arrangement.getActiveSection(), sectionBarsChoice.getSelectedId());
        };
        sectionBarsChoice.setSelectedId(
            audioProcessor.getArrangement().getSectionBars(audioProcessor.getArrangement().getActiveSection()),
            juce::dontSendNotification);
        addAndMakeVisible(sectionBarsChoice);

        generatorEnabled.setClickingTogglesState(true);
        generatorEnabled.setButtonText("GENERATOR OFF");
        generatorEnabled.onClick = [this]
        {
            auto track = audioProcessor.getArrangement().getTrack(selectedTrack);
            track.generator.enabled = generatorEnabled.getToggleState();
            audioProcessor.getArrangement().setTrack(selectedTrack, track);
            updateGeneratorButton();
        };
        generatorEnabled.setTooltip("Enable or disable generated MIDI events. Route the event output to one or more instrument nodes in FL Studio Patcher.");
        addAndMakeVisible(generatorEnabled);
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
            const std::array<juce::String, 4> actions { "MUTE", "SOLO", "LOCK", "REGEN" };
            for (int a = 0; a < 4; ++a)
            {
                auto& button = trackButtons[(size_t)i][(size_t)a];
                button.setButtonText(actions[(size_t)a]);
                button.setClickingTogglesState(a != 3);
                button.onClick = [this, i, a]
                {
                    auto& arrangement = audioProcessor.getArrangement();
                    if (a == 0) arrangement.setMute(i, trackButtons[(size_t)i][0].getToggleState());
                    else if (a == 1) arrangement.setSolo(i, trackButtons[(size_t)i][1].getToggleState());
                    else if (a == 2) arrangement.setLock(i, trackButtons[(size_t)i][2].getToggleState());
                    else arrangement.regenerateTrack(i, (std::uint32_t)juce::Time::getMillisecondCounter());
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
            };
            addAndMakeVisible(sliders[(size_t)i]);
        }
    }

    ~StudioPage() override { setLookAndFeel(nullptr); }

    void setPage(int index)
    {
        current = juce::jlimit(0, pageCount - 1, index);
        officeDashboard.setVisible(current == 8);
        const std::array<std::array<juce::String, 4>, pageCount> captions {{
            { "PROJECT", "TEMPO", "OUTPUT", "CPU" },
            { "SECTIONS", "HOOK", "MELODY", "VARIATION" },
            { "LOW", "MID", "HIGH", "ACCENTS" },
            { "TONE", "ATTACK", "RELEASE", "LEVEL" },
            { "TEMPO", "ROOT NOTE", "GATE", "VELOCITY" },
            { "PRESETS", "KITS", "FAVOURITES", "RECENT" },
            { "STYLE", "CREATIVITY", "DETAIL", "ASSIST" },
            { "UI SCALE", "GLOW", "ANIMATION", "PERFORMANCE" }
        }};
        const std::array<std::array<juce::String, 4>, pageCount> helpText {{
            { "Project readiness preview; project actions are not connected yet.",
              "Tempo preview in beats per minute.", "Output level preview; no audio gain is changed yet.",
              "Performance placeholder; live CPU metering is not connected." },
            { "Planned song-section count.", "Hook repetition preview.", "Melody intensity preview.",
              "Variation amount preview for future arrangement tools." },
            { "Low percussion layer balance preview.", "Mid percussion layer balance preview.",
              "High percussion layer balance preview.", "Accent and fill density preview." },
            { "Instrument tone character preview.", "Attack-time preview in milliseconds.",
              "Release-time preview in milliseconds.", "Instrument output level preview." },
            { "Step generator tempo in beats per minute.", "Root MIDI note used by the selected scale.",
              "Note gate ratio from short to full step length.", "Velocity of generated MIDI notes." },
            { "Preset browser progress placeholder.", "Drum-kit browser progress placeholder.",
              "Favourite collection placeholder.", "Recent-items list placeholder." },
            { "Composition style influence preview.", "Creative variation amount preview.",
              "Arrangement detail preview.", "Assistant activity preview; no AI request is sent." },
            { "Interface scale preview.", "Visual glow intensity preview.",
              "Interface animation amount preview.", "Performance profile selection preview." }
        }};
        const std::array<std::array<double, 4>, pageCount> minimums {{
            { 0.0, 40.0, 0.0, 0.0 },
            { 2.0, 1.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 1.0, 1.0, 0.0 },
            { 1.0, 1.0, 0.0, 1.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.0 },
            { 75.0, 0.0, 0.0, 1.0 }
        }};
        const std::array<std::array<double, 4>, pageCount> maximums {{
            { 100.0, 240.0, 100.0, 100.0 },
            { 12.0, 8.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 100.0, 2000.0, 5000.0, 100.0 },
            { 32.0, 64.0, 100.0, 127.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 100.0, 100.0, 100.0, 100.0 },
            { 150.0, 100.0, 100.0, 4.0 }
        }};
        const std::array<std::array<double, 4>, pageCount> defaults {{
            { 0.0, 104.0, 80.0, 12.0 },
            { 6.0, 2.0, 55.0, 25.0 },
            { 72.0, 58.0, 48.0, 32.0 },
            { 50.0, 120.0, 900.0, 75.0 },
            { 8.0, 8.0, 12.0, 100.0 },
            { 50.0, 50.0, 20.0, 10.0 },
            { 55.0, 50.0, 60.0, 50.0 },
            { 100.0, 35.0, 25.0, 2.0 }
        }};
        const std::array<std::array<juce::String, 4>, pageCount> suffixes {{
            { "", " BPM", "%", "%" },
            { "", "", "%", "%" },
            { "%", "%", "%", "%" },
            { "%", " ms", " ms", "%" },
            { "", " bars", "%", "" },
            { "%", "%", "%", "%" },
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
            sliders[slot].setTooltip(helpText[(size_t)current][slot]
                + " This is a user-interface preview control; it does not change the audio or composition engine yet.");
            labels[slot].setTooltip(helpText[(size_t)current][slot]);
        }

        const bool isTrackPage = current == 1;
        const bool isPatcherAssistantPage = current == 3;
        for (int i = 0; i < 4; ++i)
        {
            labels[(size_t)i].setVisible(!isPatcherAssistantPage && !isTrackPage && current != 8);
            sliders[(size_t)i].setVisible(!isPatcherAssistantPage && !isTrackPage && current != 8);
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
        updatePatcherChecklistStatus();

        const bool isSettingsPage = current == 7;
        lowCpuModeButton.setVisible(isSettingsPage);
        officeDashboard.setVisible(current == 8);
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
        if (isMidiPage)
        {
            auto parameters = audioProcessor.getArrangement().getTrack(selectedTrack).generator;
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

    void publishSelectedTrackParameters()
    {
        auto track = audioProcessor.getArrangement().getTrack(selectedTrack);
        track.generator.tempoBpm = static_cast<float>(sliders[0].getValue());
        track.generator.rootNote = static_cast<int>(sliders[1].getValue());
        track.generator.gate = static_cast<float>(sliders[2].getValue());
        track.generator.velocity = static_cast<int>(sliders[3].getValue());
        audioProcessor.getArrangement().setTrack(selectedTrack, track);
    }

    void refreshSelectedTrackControls()
    {
        const auto parameters = audioProcessor.getArrangement().getTrack(selectedTrack).generator;
        sliders[0].setValue(parameters.tempoBpm, juce::dontSendNotification);
        sliders[1].setValue(parameters.rootNote, juce::dontSendNotification);
        sliders[2].setValue(parameters.gate, juce::dontSendNotification);
        sliders[3].setValue(parameters.velocity, juce::dontSendNotification);
        scaleChoice.setSelectedId(parameters.scale == 1 ? 2 : 1, juce::dontSendNotification);
        divisionChoice.setSelectedId(parameters.stepDivision, juce::dontSendNotification);
        const auto activeSection = audioProcessor.getArrangement().getActiveSection();
        sectionChoice.setSelectedId(activeSection + 1, juce::dontSendNotification);
        sectionBarsChoice.setSelectedId(
            audioProcessor.getArrangement().getSectionBars(activeSection), juce::dontSendNotification);
        generatorEnabled.setToggleState(parameters.enabled, juce::dontSendNotification);
        updateGeneratorButton();
        refreshStepButtons();
    }

    void refreshStepButtons()
    {
        const auto mask = audioProcessor.getArrangement().getTrack(selectedTrack).generator.stepMask;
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
            ? "STAGE 2  /  INTERFACE FOUNDATION  /  MODULE ENGINES ARRIVE IN THEIR DEVELOPMENT STAGES"
            : "MIDI EVENT OUTPUT  /  MULTI-INSTRUMENT ROUTING VIA FL STUDIO PATCHER";
        g.drawText(note, footer.removeFromBottom(20), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(24);
        area.removeFromTop(112);
        if (current == 7)
            lowCpuModeButton.setBounds(getWidth() - 222, 72, 194, 28);
        if (current == 8)
        {
            officeDashboard.setBounds(getLocalBounds().reduced(2));
            return;
        }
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
                for (int a = 0; a < 4; ++a)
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
        if (current == 4)
        {
            auto sectionRow = area.removeFromTop(38);
            sectionChoice.setBounds(sectionRow.removeFromLeft(210).reduced(2));
            sectionRow.removeFromLeft(8);
            sectionBarsChoice.setBounds(sectionRow.removeFromLeft(110).reduced(2));
            area.removeFromTop(4);
            auto top = area.removeFromTop(42);
            scaleChoice.setBounds(top.removeFromLeft(150).reduced(2));
            top.removeFromLeft(6);
            trackChoice.setBounds(top.removeFromLeft(205).reduced(2));
            top.removeFromLeft(6);
            divisionChoice.setBounds(top.removeFromLeft(125).reduced(2));
            top.removeFromLeft(6);
            generatorEnabled.setBounds(top.removeFromLeft(150).reduced(2));
            area.removeFromTop(8);
            auto stepArea = area.removeFromTop(176);
            const int stepGap = 7;
            const int stepWidth = (stepArea.getWidth() - stepGap * 7) / 8;
            for (int i = 0; i < 16; ++i)
            {
                const int row = i / 8;
                const int column = i % 8;
                auto bounds = juce::Rectangle<int>(stepArea.getX() + column * (stepWidth + stepGap),
                    stepArea.getY() + row * 76, stepWidth, 62);
                stepButtons[(size_t)i].setBounds(bounds);
            }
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
    OfficeDashboard officeDashboard;
    std::array<juce::TextButton, 16> stepButtons;
    std::array<juce::Label, mbp::MultiTrackArrangement::trackCount> trackNames;
    std::array<juce::TextEditor, mbp::MultiTrackArrangement::trackCount> trackInstrument;
    std::array<std::array<juce::TextButton, 4>, mbp::MultiTrackArrangement::trackCount> trackButtons;
    std::array<juce::Slider, mbp::MultiTrackArrangement::trackCount> trackVolume, trackPan;
    juce::ComboBox trackChoice;
    juce::ComboBox scaleChoice;
    juce::ComboBox divisionChoice;
    juce::ComboBox sectionChoice;
    juce::ComboBox sectionBarsChoice;
    int selectedTrack = 0;
    juce::TextButton generatorEnabled { "GENERATOR OFF" };
    juce::TextButton lowCpuModeButton { "LOW CPU MODE: OFF" };
    std::array<juce::ToggleButton, 5> patcherChecklist;
    juce::Label patcherAssistantStatus;
    juce::Label patcherAssistantNotice;
    juce::TextButton patcherChecklistReset;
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
                   &midiButton, &libraryButton, &aiButton, &settingsButton, &officeButton };
    const std::array<juce::String, pageCount> navNames {
        "OVERVIEW", "COMPOSITION", "RHYTHM", "INSTRUMENTS",
        "MIDI TOOLS", "LIBRARY", "AI ASSIST", "SETTINGS", "OFFICE"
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
    addAndMakeVisible(*page);
    showPage(0);
}

MadBoyPrakashAudioProcessorEditor::~MadBoyPrakashAudioProcessorEditor()
{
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
