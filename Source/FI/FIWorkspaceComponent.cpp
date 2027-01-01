#include "FIWorkspaceComponent.h"
#include "../UI/Theme.h"
#include "../Core/UiStartupDiagnostics.h"
#include <memory>
#include <algorithm>
#include <cmath>
#include <utility>
namespace mbp::fi
{
class FIPianoRollComponent final : public juce::Component
{
public:
    FIPianoRollComponent(FITrackOffice& owner, int& track) : fi(owner), selectedTrack(track)
    {
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();
        g.fillAll(Theme::panel);
        g.setColour(Theme::panelEdge);
        g.drawRect(bounds, 1.0f);

        auto area = bounds.toFloat();
        const float headerHeight = 18.0f;
        area.removeFromTop(headerHeight);
        const float cellW = area.getWidth() / 32.0f;
        const float cellH = area.getHeight() / 24.0f;

        for (int x = 0; x <= 32; ++x)
        {
            g.setColour(x % 4 == 0 ? Theme::panelEdge : Theme::panelEdge.withAlpha(0.35f));
            g.drawVerticalLine(juce::roundToInt(area.getX() + x * cellW), area.getY(), area.getBottom());
        }
        for (int y = 0; y <= 24; ++y)
        {
            g.setColour(y % 12 == 0 ? Theme::panelEdge : Theme::panelEdge.withAlpha(0.25f));
            g.drawHorizontalLine(juce::roundToInt(area.getY() + y * cellH), area.getX(), area.getRight());
        }

        const auto& notes = fi.getTrack(selectedTrack).notes;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& note = notes[i];
            if (note.note < 48 || note.note > 71 || note.lengthBeats <= 0.0)
                continue;
            const float x = static_cast<float>(note.startBeat * 2.0) * cellW;
            const float y = static_cast<float>(71 - note.note) * cellH;
            const float width = juce::jmax(2.0f, static_cast<float>(note.lengthBeats * 2.0) * cellW);
            const auto noteBounds = juce::Rectangle<float>(area.getX() + x + 1.0f,
                area.getY() + y + 1.0f,
                juce::jmin(area.getRight() - (area.getX() + x), width - 2.0f),
                cellH - 2.0f);
            g.setColour(static_cast<int>(i) == selectedNote ? Theme::warning : Theme::sky.withAlpha(0.82f));
            g.fillRoundedRectangle(noteBounds, 3.0f);
            if (static_cast<int>(i) == selectedNote)
            {
                g.setColour(Theme::text);
                g.drawVerticalLine(juce::roundToInt(noteBounds.getRight() - 2.0f),
                    noteBounds.getY(), noteBounds.getBottom());
            }
        }

        g.setColour(Theme::muted);
        g.setFont(10.0f);
        g.drawText("PIANO ROLL  •  16 BEATS  •  C3–B4  •  DRAG TO MOVE  •  DRAG RIGHT EDGE TO RESIZE  •  WHEEL = VELOCITY",
            bounds.removeFromTop(18), juce::Justification::centredLeft);
    }

    void selectionChanged() noexcept
    {
        selectedNote = -1;
        cancelGesture();
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        cancelGesture();
        if (fi.getTrack(selectedTrack).locked)
            return;
        gestureTrackId = selectedTrack;

        const auto point = toGrid(e.position);
        if (point.second < 0)
            return;

        workingNotes = fi.getTrack(selectedTrack).notes;
        selectedNote = findNoteAt(point.first, point.second);
        if (e.mods.isRightButtonDown())
        {
            if (selectedNote >= 0)
            {
                workingNotes.erase(workingNotes.begin() + selectedNote);
                fi.setTrackNotes(gestureTrackId, workingNotes);
                selectedNote = -1;
                repaint();
            }
            cancelGesture();
            return;
        }

        if (selectedNote < 0)
        {
            if (workingNotes.size() >= FINoteSnapshot::maximumNotesPerTrack)
                return;
            workingNotes.push_back({ point.second, 96, point.first * 0.5, 0.5 });
            selectedNote = static_cast<int>(workingNotes.size()) - 1;
            fi.setTrackNotes(gestureTrackId, workingNotes);
            cancelGesture();
            repaint();
            return;
        }

        const auto& note = workingNotes[static_cast<size_t>(selectedNote)];
        const float noteEndX = static_cast<float>((note.startBeat + note.lengthBeats) * 2.0)
            * getGridCellWidth();
        resizing = e.position.x >= noteEndX - 9.0f;
        dragging = !resizing;
        dragStart = e.position;
        originalStartBeat = note.startBeat;
        originalLengthBeats = note.lengthBeats;
        originalPitch = note.note;
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if ((!dragging && !resizing) || selectedNote < 0
            || selectedNote >= static_cast<int>(workingNotes.size()))
            return;
        // A track switch or lock transition invalidates the in-progress edit.
        // Never commit a stale gesture into whichever slot happens to be selected later.
        if (selectedTrack != gestureTrackId || fi.getTrack(gestureTrackId).locked)
        {
            cancelGesture();
            return;
        }
        auto& note = workingNotes[static_cast<size_t>(selectedNote)];
        const float cellW = getGridCellWidth();
        const float cellH = getGridCellHeight();
        const int deltaSteps = juce::roundToInt((e.position.x - dragStart.x) / juce::jmax(1.0f, cellW));
        if (resizing)
        {
            const int originalSteps = juce::jmax(1, juce::roundToInt(originalLengthBeats * 2.0));
            const int maxSteps = juce::jmax(1, 32 - juce::roundToInt(originalStartBeat * 2.0));
            note.lengthBeats = juce::jlimit(0.5, 16.0,
                juce::jlimit(1, maxSteps, originalSteps + deltaSteps) * 0.5);
        }
        else
        {
            const int deltaPitch = -juce::roundToInt((e.position.y - dragStart.y) / juce::jmax(1.0f, cellH));
            const int startStep = juce::jlimit(0, 31,
                juce::roundToInt(originalStartBeat * 2.0) + deltaSteps);
            note.startBeat = startStep * 0.5;
            note.note = juce::jlimit(48, 71, originalPitch + deltaPitch);
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging || resizing)
        {
            if (gestureTrackId >= 0 && selectedTrack == gestureTrackId
                && !fi.getTrack(gestureTrackId).locked)
                fi.setTrackNotes(gestureTrackId, workingNotes);
        }
        cancelGesture();
        repaint();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (fi.getTrack(selectedTrack).locked || selectedNote < 0)
            return;
        auto notes = fi.getTrack(selectedTrack).notes;
        if (selectedNote >= static_cast<int>(notes.size()))
            return;
        auto& note = notes[static_cast<size_t>(selectedNote)];
        note.velocity = juce::jlimit(1, 127,
            note.velocity + (wheel.deltaY > 0.0f ? 4 : (wheel.deltaY < 0.0f ? -4 : 0)));
        if (fi.setTrackNotes(selectedTrack, notes))
            repaint();
    }

private:
    void cancelGesture() noexcept
    {
        dragging = false;
        resizing = false;
        gestureTrackId = -1;
    }

    std::pair<double, int> toGrid(juce::Point<float> point) const
    {
        const float cellW = getGridCellWidth();
        const float cellH = getGridCellHeight();
        const float y = point.y - 18.0f;
        if (point.x < 0.0f || point.x >= getWidth() || y < 0.0f || y >= getHeight() - 18.0f)
            return { 0.0, -1 };
        const int step = juce::jlimit(0, 31, static_cast<int>(point.x / cellW));
        const int pitch = juce::jlimit(48, 71, 71 - static_cast<int>(y / cellH));
        return { step * 0.5, pitch };
    }

    float getGridCellWidth() const noexcept { return juce::jmax(1.0f, getWidth() / 32.0f); }
    float getGridCellHeight() const noexcept { return juce::jmax(1.0f, (getHeight() - 18.0f) / 24.0f); }

    int findNoteAt(double beat, int pitch) const
    {
        const auto& notes = fi.getTrack(selectedTrack).notes;
        for (int i = static_cast<int>(notes.size()) - 1; i >= 0; --i)
        {
            const auto& note = notes[static_cast<size_t>(i)];
            if (note.note == pitch && beat >= note.startBeat
                && beat < note.startBeat + note.lengthBeats)
                return i;
        }
        return -1;
    }

    FITrackOffice& fi;
    int& selectedTrack;
    std::vector<FITrackOffice::NoteEvent> workingNotes;
    int selectedNote = -1;
    int gestureTrackId = -1;
    bool dragging = false;
    bool resizing = false;
    juce::Point<float> dragStart;
    double originalStartBeat = 0.0;
    double originalLengthBeats = 0.5;
    int originalPitch = 60;
};


FIWorkspaceComponent::FIWorkspaceComponent(FITrackOffice& owner, FIRealtimeEngine& engine, mbp::ConfigService& settings, office::Boss2IntelligentCore& intelligentCore)
    : fi(owner), realtime(engine), config(settings), boss2(intelligentCore)
{
    mbp::writeUiStartupDiagnostic("FIWorkspace: constructor entered");
    for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
        trackChoice.addItem("COMPOSITION SLOT " + juce::String(i + 1), i + 1);
    trackChoice.onChange = [this] { selectedTrack = trackChoice.getSelectedId() - 1; refresh(); };
    addAndMakeVisible(trackChoice);
    mbp::writeUiStartupDiagnostic("FIWorkspace: track selector ready");

    referenceChoice.addItem("VOCAL / MAIN MELODY", 1);
    midiSourceTrackChoice.setTooltip("Source track inside the selected Standard MIDI file");
    addAndMakeVisible(midiSourceTrackChoice);
    referenceChoice.addItem("EXTERNAL MIDI", 2);
    referenceChoice.setSelectedId(1);
    referenceChoice.onChange = [this]
    {
        if (referenceChoice.getSelectedId() == 1)
        {
            fi.useVocalMainMelodyReference();
            midiSourceTrackChoice.clear(juce::dontSendNotification);
        }
        else
        {
            midiChooser = std::make_unique<juce::FileChooser>("Select external MIDI reference", juce::File{}, "*.mid;*.midi");
            juce::Component::SafePointer<FIWorkspaceComponent> safeThis(this);
            midiChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safeThis](const juce::FileChooser& chooser)
                {
                    if (safeThis == nullptr) return;
                    const auto file = chooser.getResult();
                    if (file.existsAsFile() && safeThis->fi.setExternalMidiReference(file))
                    {
                        safeThis->midiSourceTrackChoice.clear(juce::dontSendNotification);
                        const int sourceTracks = safeThis->fi.externalMidiTrackCount();
                        for (int track = 0; track < sourceTracks; ++track)
                            safeThis->midiSourceTrackChoice.addItem("MIDI TRACK " + juce::String(track + 1), track + 1);
                        if (sourceTracks > 0)
                            safeThis->midiSourceTrackChoice.setSelectedId(1, juce::dontSendNotification);
                        safeThis->status.setText("External MIDI selected: " + file.getFileName()
                            + " (" + juce::String(sourceTracks) + " source tracks)", juce::dontSendNotification);
                    }
                    else
                        safeThis->referenceChoice.setSelectedId(1, juce::dontSendNotification);
                    safeThis->refresh();
                });
        }
        refresh();
    };
    addAndMakeVisible(referenceChoice);
    for (int section=0; section<FIRealtimeEngine::sectionCount; ++section)
        sectionChoice.addItem(FIRealtimeEngine::getSectionName(section), section+1);
    sectionChoice.setSelectedId(1);
    sectionChoice.onChange=[this]{const int section=sectionChoice.getSelectedId()-1;if(fi.setActiveSection(section))realtime.setActiveSection(section);refresh();};
    addAndMakeVisible(sectionChoice);
    sectionBars.setSliderStyle(juce::Slider::LinearHorizontal);
    sectionBars.setRange(1,64,1);
    sectionBars.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22);
    sectionBars.setTooltip("Section length in bars");
    sectionBars.onValueChange=[this]{realtime.setSectionBars(realtime.getActiveSection(),(int)sectionBars.getValue());};
    addAndMakeVisible(sectionBars);
    styleChoice.addItem("ODIA / SAMBALPURI FOLK", 1);
    styleChoice.addItem("INDIAN CLASSICAL", 2);
    styleChoice.addItem("GENERAL", 3);
    styleChoice.addItem("ROCK", 4);
    styleChoice.addItem("ELECTRONIC", 5);
    const int savedStyle = juce::jlimit(1, 5, config.getInt("fi.composer.style", 1));
    styleChoice.setSelectedId(savedStyle, juce::dontSendNotification);
    styleChoice.onChange = [this]
    {
        const int styleId = juce::jlimit(1, 5, styleChoice.getSelectedId());
        config.setInt("fi.composer.style", styleId);
    };
    styleChoice.setTooltip("BOSS-1 draft composition style; selection is saved between sessions. Regional patterns remain subject to practitioner review.");
    addAndMakeVisible(styleChoice);
    tempo.setSliderStyle(juce::Slider::LinearHorizontal);
    tempo.setRange(30.0, 300.0, 1.0);
    tempo.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
    tempo.setTextValueSuffix(" BPM");
    tempo.onValueChange = [this] {
        const auto& t = fi.getTrack(selectedTrack);
        if (!t.active || t.locked) return;
        selectedParameters.tempoBpm = static_cast<float>(tempo.getValue());
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(tempo);
    rootNote.setSliderStyle(juce::Slider::LinearHorizontal); rootNote.setRange(0,127,1); rootNote.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); rootNote.setTooltip("MIDI root note");
    velocity.setSliderStyle(juce::Slider::LinearHorizontal); velocity.setRange(1,127,1); velocity.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); velocity.setTooltip("MIDI velocity");
    gate.setSliderStyle(juce::Slider::LinearHorizontal); gate.setRange(0.10,1.0,0.01); gate.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,22); gate.setTooltip("Note gate length");
    auto updateGenerator = [this] {
        const auto& t = fi.getTrack(selectedTrack);
        if (!t.active || t.locked) return;
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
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
    volume.onValueChange = [this] {
        if (!fi.setTrackVolumePan(selectedTrack, static_cast<float>(volume.getValue()),
                                  static_cast<float>(pan.getValue()))) return;
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    pan.onValueChange = [this] {
        if (!fi.setTrackVolumePan(selectedTrack, static_cast<float>(volume.getValue()),
                                  static_cast<float>(pan.getValue()))) return;
        const auto& t = fi.getTrack(selectedTrack);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(volume); addAndMakeVisible(pan);
    scaleChoice.addItem("MAJOR", 1);
    scaleChoice.addItem("NATURAL MINOR", 2);
    scaleChoice.addItem("ROOT PULSE / NO SCALE", 3);
    scaleChoice.setTooltip("Root pulse makes no scale assumption. Choose Major or natural minor only when explicitly intended.");
    scaleChoice.onChange = [this] {
        const auto& t = fi.getTrack(selectedTrack);
        if (!t.active || t.locked) return;
        selectedParameters.scale = juce::jlimit(0, 2, scaleChoice.getSelectedId() - 1);
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(scaleChoice);
    generatorEnabled.setClickingTogglesState(true);
    generatorEnabled.onClick = [this] {
        const auto& t = fi.getTrack(selectedTrack);
        if (!t.active || t.locked) { refresh(); return; }
        selectedParameters.enabled = generatorEnabled.getToggleState();
        realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
    };
    addAndMakeVisible(generatorEnabled);
    for (int i = 0; i < 16; ++i) {
        auto& b = stepButtons[(size_t)i];
        b.setButtonText(juce::String(i + 1)); b.setClickingTogglesState(true);
        b.onClick = [this, i] {
            const auto& t = fi.getTrack(selectedTrack);
            if (!t.active || t.locked) { refresh(); return; }
            selectedParameters.stepMask = static_cast<std::uint16_t>(selectedParameters.stepMask ^ (1u << i));
            realtime.setTrack(selectedTrack, selectedParameters, t.active, t.muted, t.solo, t.volume, t.pan);
        };
        addAndMakeVisible(b);
    }
        addAndMakeVisible(addTrack); addAndMakeVisible(duplicate); addAndMakeVisible(importExternalMidi);
    importAllExternalMidi.setTooltip("Import every note-bearing MIDI source track into its own free FI composition slot. The operation rolls back completely if any track cannot be imported.");
    addAndMakeVisible(importAllExternalMidi);
    importExternalMidi.onClick = [this]
    {
        const int sourceTrack = midiSourceTrackChoice.getSelectedId() - 1;
        const bool imported = sourceTrack >= 0 && fi.importExternalMidiToTrack(selectedTrack, sourceTrack, true);
        status.setText(imported
            ? "Imported external MIDI track " + juce::String(sourceTrack + 1) + " into " + fi.getTrack(selectedTrack).name
            : "MIDI import failed: choose an external MIDI reference and a valid unlocked track.",
            juce::dontSendNotification);
        refresh();
    };
    importAllExternalMidi.onClick = [this]
    {
        std::vector<int> importedIds;
        juce::String report;
        const bool imported = fi.importExternalMidiTracks(importedIds, report);
        if (imported && !importedIds.empty())
            selectedTrack = importedIds.front();
        status.setText(report, juce::dontSendNotification);
        refresh();
    };
    addAndMakeVisible(recreate); addAndMakeVisible(regenerate); addAndMakeVisible(approveApply);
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
    auto buildComposerContext = [this]
    {
        juce::String context;
        context << "Tempo BPM: " << juce::roundToInt(tempo.getValue()) << "\n"
                << "Meter: 4/4\n"
                << "Root MIDI note: " << juce::roundToInt(rootNote.getValue()) << "\n"
                << "Scale: " << scaleChoice.getText() << "\n"
                << "Style: " << styleChoice.getText() << "\n"
                << "Generate editable MIDI note events for this FI track; do not write directly to a file.";
        return context;
    };
    recreate.onClick = [this, buildComposerContext]
    {
        const auto task = fi.requestTrackWork(selectedTrack, FITrackOffice::Operation::Recreate, buildComposerContext());
        status.setText(task.isNotEmpty() ? "BOSS-2 assigned RE-CREATE to BOSS-1. MIDI proposal will await review." :
            "Request rejected: track is inactive or locked.", juce::dontSendNotification);
    };
    regenerate.onClick = [this, buildComposerContext]
    {
        const auto task = fi.requestTrackWork(selectedTrack, FITrackOffice::Operation::Regenerate, buildComposerContext());
        status.setText(task.isNotEmpty() ? "BOSS-2 assigned RE-GENERATE to BOSS-1. MIDI proposal will await review." :
            "Request rejected: track is inactive or locked.", juce::dontSendNotification);
    };
    approveApply.onClick = [this]
    {
        if (fi.pendingRequests().empty()) { status.setText("No pending BOSS-1 proposal.", juce::dontSendNotification); return; }
        const auto taskId = fi.pendingRequests().back().taskId;
        const bool applied = fi.approveAndApplyComposerResult(taskId, "Approved by user in FI Workspace.");
        status.setText(applied ? "BOSS-2 approved and applied BOSS-1 MIDI notes." :
            "Result not ready or rejected; check BOSS-2 task report.", juce::dontSendNotification);
        refresh();
    };
    mute.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackMute(selectedTrack,!t.muted); refresh(); };
    solo.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackSolo(selectedTrack,!t.solo); refresh(); };
    lock.onClick = [this] { const auto& t=fi.getTrack(selectedTrack); fi.setTrackLock(selectedTrack,!t.locked); refresh(); };
    undo.onClick = [this] { status.setText(fi.undoTrack(selectedTrack) ? "Previous track version restored." : "No unlocked history version available.", juce::dontSendNotification); refresh(); };

    mbp::writeUiStartupDiagnostic("FIWorkspace: before PianoRoll allocation");
    pianoRoll = std::make_unique<FIPianoRollComponent>(fi, selectedTrack);
    mbp::writeUiStartupDiagnostic("FIWorkspace: PianoRoll allocation completed");
    addAndMakeVisible(*pianoRoll);
    pianoRoll->setVisible(false);
    pianoRollToggle.onClick = [this] { pianoRollVisible = !pianoRollVisible; refresh(); };
    addAndMakeVisible(pianoRollToggle);
    exportMidi.onClick = [this]
    {
        midiExportChooser = std::make_unique<juce::FileChooser>("Export selected FI track as MIDI",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                .getChildFile(fi.getTrack(selectedTrack).name + ".mid"), "*.mid");
        juce::Component::SafePointer<FIWorkspaceComponent> safeThis(this);
        safeThis->midiExportChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto destination = chooser.getResult();
                const bool ok = destination != juce::File() && safeThis->fi.exportTrackMidiFile(safeThis->selectedTrack, destination);
                safeThis->status.setText(ok ? "MIDI exported: " + destination.getFileName()
                    : "MIDI export cancelled or rejected; existing files are not overwritten.", juce::dontSendNotification);
            });
    };
    addAndMakeVisible(exportMidi);
    exportAllMidi.onClick = [this]
    {
        midiExportChooser = std::make_unique<juce::FileChooser>("Export all FI composition tracks as one multi-track MIDI",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("MAD_BOY_FI_Multitrack.mid"), "*.mid");
        juce::Component::SafePointer<FIWorkspaceComponent> safeThis(this);
        safeThis->midiExportChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr) return;
                const auto destination=chooser.getResult();
                const bool ok=destination!=juce::File()&&safeThis->fi.exportAllTracksMidiFile(destination);
                safeThis->status.setText(ok?"Multi-track MIDI exported: "+destination.getFileName()
                    :"Multi-track export cancelled or rejected; no note data or destination already exists.",juce::dontSendNotification);
            });
    };
    addAndMakeVisible(exportAllMidi);
    status.setColour(juce::Label::textColourId, Theme::sky);
    status.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(status);
    padSelectionStatus.setColour(juce::Label::textColourId, Theme::sky);
    padSelectionStatus.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(padSelectionStatus);
    padLayerChoice.addItem("LOW", 1);
    padLayerChoice.addItem("MID", 2);
    padLayerChoice.addItem("HIGH", 3);
    padLayerChoice.addItem("FX", 4);
    padLayerChoice.onChange = [this]
    {
        if (selectedPad < 0) return;
        auto pad = fi.getPercussionPad(selectedPad);
        if (pad.locked) return;
        pad.layer = static_cast<FITrackOffice::PadLayer>(padLayerChoice.getSelectedId() - 1);
        if (fi.setPercussionPad(selectedPad, pad))
            realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
        refresh();
    };
    addAndMakeVisible(padLayerChoice);
    padVelocity.setSliderStyle(juce::Slider::LinearHorizontal);
    padVelocity.setRange(1, 127, 1);
    padVelocity.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 20);
    padVelocity.setTooltip("Selected percussion pad MIDI velocity");
    padVelocity.onValueChange = [this]
    {
        if (selectedPad < 0) return;
        auto pad = fi.getPercussionPad(selectedPad);
        if (pad.locked) return;
        pad.velocity = static_cast<int>(padVelocity.getValue());
        if (fi.setPercussionPad(selectedPad, pad))
            realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
    };
    addAndMakeVisible(padVelocity);
    padLockToggle.onClick = [this]
    {
        if (selectedPad < 0) return;
        auto pad = fi.getPercussionPad(selectedPad);
        const bool nextLocked = !pad.locked;
        if (fi.setPercussionPadLock(selectedPad, nextLocked))
        {
            pad = fi.getPercussionPad(selectedPad);
            realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
        }
        refresh();
    };
    addAndMakeVisible(padLockToggle);
    for (int step = 0; step < 16; ++step)
    {
        auto& button = padStepButtons[static_cast<size_t>(step)];
        button.setButtonText(juce::String(step + 1));
        button.setClickingTogglesState(false);
        button.onClick = [this, step]
        {
            if (selectedPad < 0) return;
            auto pad = fi.getPercussionPad(selectedPad);
            if (pad.locked) return;
            pad.stepMask = static_cast<std::uint16_t>(pad.stepMask ^ (1u << step));
            if (fi.setPercussionPad(selectedPad, pad))
                realtime.setPad(selectedPad, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
            refresh();
        };
        addAndMakeVisible(button);
    }

    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setButtonText((i < 10 ? "LOW " : (i < 20 ? "MID " : (i < 30 ? "HIGH " : "FX "))) + juce::String((i % 10) + 1));
        button.setClickingTogglesState(false);
        button.onClick = [this, i]
        {
            selectedPad = i;
            auto pad = fi.getPercussionPad(i);
            if (pad.locked)
            {
                refresh();
                status.setText("Pad is locked. Unlock it to edit or toggle playback.", juce::dontSendNotification);
                return;
            }
            pad.enabled = !pad.enabled;
            fi.setPercussionPad(i, pad);
            realtime.setPad(i, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
            refresh();
        };
        addAndMakeVisible(button);
    }
    boss2DashboardToggle.onClick = [this]
    {
        boss2DashboardVisible = !boss2DashboardVisible;
        setDashboardVisibility();
        resized();
        refresh();
    };
    addAndMakeVisible(boss2DashboardToggle);

    taskAssigneeChoice.addItem("BOSS-1 Composer", static_cast<int>(office::MemberId::Boss1Composer) + 1);
    taskAssigneeChoice.addItem("BOSS-3 R&D", static_cast<int>(office::MemberId::Boss3Research) + 1);
    taskAssigneeChoice.addItem("Chamber Assistant", static_cast<int>(office::MemberId::ChamberAssistant) + 1);
    taskAssigneeChoice.setSelectedId(static_cast<int>(office::MemberId::Boss1Composer) + 1);
    addAndMakeVisible(taskAssigneeChoice);
    taskPriorityChoice.addItem("LOW", static_cast<int>(office::TaskPriority::Low) + 1);
    taskPriorityChoice.addItem("NORMAL", static_cast<int>(office::TaskPriority::Normal) + 1);
    taskPriorityChoice.addItem("HIGH", static_cast<int>(office::TaskPriority::High) + 1);
    taskPriorityChoice.addItem("CRITICAL", static_cast<int>(office::TaskPriority::Critical) + 1);
    taskPriorityChoice.setSelectedId(static_cast<int>(office::TaskPriority::Normal) + 1);
    addAndMakeVisible(taskPriorityChoice);
    taskTitleEditor.setTextToShowWhenEmpty("Work order title", Theme::muted);
    taskTitleEditor.setMultiLine(false);
    addAndMakeVisible(taskTitleEditor);
    taskInstructionsEditor.setTextToShowWhenEmpty("BOSS-2 instructions, requirements and expected deliverable", Theme::muted);
    taskInstructionsEditor.setMultiLine(true);
    taskInstructionsEditor.setReturnKeyStartsNewLine(true);
    addAndMakeVisible(taskInstructionsEditor);
    boss2TaskChoice.onChange = [this]
    {
        const int selected = boss2TaskChoice.getSelectedId() - 1;
        if (selected >= 0 && selected < static_cast<int>(boss2.tasks().size()))
            selectedBoss2TaskId = boss2.tasks()[static_cast<size_t>(selected)].taskId;
        showSelectedBoss2Task();
    };
    addAndMakeVisible(boss2TaskChoice);
    taskReportViewer.setMultiLine(true);
    taskReportViewer.setReadOnly(true);
    taskReportViewer.setScrollbarsShown(true);
    taskReportViewer.setColour(juce::TextEditor::backgroundColourId, Theme::panel);
    taskReportViewer.setColour(juce::TextEditor::textColourId, Theme::text);
    addAndMakeVisible(taskReportViewer);
    taskReviewNoteEditor.setMultiLine(true);
    taskReviewNoteEditor.setReturnKeyStartsNewLine(true);
    taskReviewNoteEditor.setTextToShowWhenEmpty("BOSS-2 review note / revision instructions", Theme::muted);
    addAndMakeVisible(taskReviewNoteEditor);
    officeDashboardStatus.setColour(juce::Label::textColourId, Theme::sky);
    officeDashboardStatus.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(officeDashboardStatus);

    createOfficeTask.onClick = [this]
    {
        const auto title = taskTitleEditor.getText().trim();
        const auto instructions = taskInstructionsEditor.getText().trim();
        if (title.isEmpty() || instructions.isEmpty())
        {
            officeDashboardStatus.setText("Enter both a title and complete instructions.", juce::dontSendNotification);
            return;
        }
        const auto assignee = static_cast<office::MemberId>(taskAssigneeChoice.getSelectedId() - 1);
        const auto priority = static_cast<office::TaskPriority>(taskPriorityChoice.getSelectedId() - 1);
        selectedBoss2TaskId = boss2.delegateTask(assignee, title, instructions, priority);
        officeDashboardStatus.setText(selectedBoss2TaskId.isNotEmpty()
            ? "BOSS-2 created and dispatched the work order." : "BOSS-2 rejected the work order.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(createOfficeTask);
    refreshOfficeTasks.onClick = [this] { boss2.collectReports(); refreshBoss2Dashboard(); };
    addAndMakeVisible(refreshOfficeTasks);
    approveOfficeTask.onClick = [this]
    {
        const auto note = taskReviewNoteEditor.getText().trim();
        const bool ok = boss2.reviewTask(selectedBoss2TaskId, true, note);
        officeDashboardStatus.setText(ok ? "BOSS-2 approved the selected task." : "Task is not awaiting review.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(approveOfficeTask);
    reviseOfficeTask.onClick = [this]
    {
        const auto note = taskReviewNoteEditor.getText().trim();
        const bool ok = boss2.reviewTask(selectedBoss2TaskId, false, note);
        officeDashboardStatus.setText(ok ? "Revision instructions sent to the assignee." : "Enter a revision note for a task awaiting review.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(reviseOfficeTask);
    retryOfficeTask.onClick = [this]
    {
        const bool ok = boss2.retryTask(selectedBoss2TaskId);
        officeDashboardStatus.setText(ok ? "BOSS-2 redispatched the task." : "Only failed or revision tasks can be retried.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(retryOfficeTask);
    cancelOfficeTask.onClick = [this]
    {
        const bool ok = boss2.cancelTask(selectedBoss2TaskId, taskReviewNoteEditor.getText().trim().isNotEmpty()
            ? taskReviewNoteEditor.getText().trim() : "Cancelled by user in BOSS-2 dashboard.");
        officeDashboardStatus.setText(ok ? "BOSS-2 cancelled the selected task." : "Task cannot be cancelled in its current state.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(cancelOfficeTask);
    requestOfficeTaskStatus.onClick = [this]
    {
        const bool ok = boss2.requestTaskStatus(selectedBoss2TaskId);
        officeDashboardStatus.setText(ok ? "Status request sent to the assignee." : "Status request is unavailable for this task.", juce::dontSendNotification);
        refreshBoss2Dashboard();
    };
    addAndMakeVisible(requestOfficeTaskStatus);
    applyApprovedOfficeTask.onClick = [this]
    {
        const bool ok = fi.applyApprovedArrangementReport(selectedBoss2TaskId);
        officeDashboardStatus.setText(ok ? "Approved BOSS-1 arrangement applied to FI." : "Selected task has no applicable approved arrangement.", juce::dontSendNotification);
        refresh();
    };
    addAndMakeVisible(applyApprovedOfficeTask);

    mbp::writeUiStartupDiagnostic("FIWorkspace: controls and callbacks constructed");
    mbp::writeUiStartupDiagnostic("FIWorkspace: before initial BOSS-2 dashboard refresh");
    refreshBoss2Dashboard();
    mbp::writeUiStartupDiagnostic("FIWorkspace: initial BOSS-2 dashboard refresh completed");
    setDashboardVisibility();
    mbp::writeUiStartupDiagnostic("FIWorkspace: dashboard visibility configured");
    refresh();
    mbp::writeUiStartupDiagnostic("FIWorkspace: initial FI refresh completed");
    startTimerHz(3);
    mbp::writeUiStartupDiagnostic("FIWorkspace: constructor completed");
}

FIWorkspaceComponent::~FIWorkspaceComponent() = default;

void FIWorkspaceComponent::setDashboardVisibility()
{
    const bool showComposition = !boss2DashboardVisible;
    juce::Component* compositionComponents[] = { &trackChoice, &referenceChoice, &midiSourceTrackChoice, &addTrack, &importExternalMidi, &importAllExternalMidi,
        &duplicate, &recreate, &regenerate, &approveApply, &mute, &solo, &lock, &undo,
        &sectionChoice, &sectionBars, &styleChoice, &tempo, &rootNote, &velocity, &gate, &divisionChoice,
        &volume, &pan, &scaleChoice, &generatorEnabled, &pianoRollToggle, &exportMidi,
        &exportAllMidi, &status, &padLayerChoice, &padVelocity, &padLockToggle, &padSelectionStatus };
    for (auto* component : compositionComponents)
        component->setVisible(showComposition);
    for (auto& button : stepButtons) button.setVisible(showComposition);
    for (auto& button : padStepButtons) button.setVisible(showComposition);
    for (auto& button : padButtons) button.setVisible(showComposition && !pianoRollVisible);
    if (pianoRoll != nullptr) pianoRoll->setVisible(showComposition && pianoRollVisible);

    const bool showDashboard = boss2DashboardVisible;
    juce::Component* dashboardComponents[] = { &taskAssigneeChoice, &taskPriorityChoice,
        &taskTitleEditor, &taskInstructionsEditor, &boss2TaskChoice, &taskReportViewer,
        &taskReviewNoteEditor, &createOfficeTask, &refreshOfficeTasks, &approveOfficeTask,
        &reviseOfficeTask, &retryOfficeTask, &cancelOfficeTask, &requestOfficeTaskStatus,
        &applyApprovedOfficeTask, &officeDashboardStatus };
    for (auto* component : dashboardComponents)
        component->setVisible(showDashboard);
    boss2DashboardToggle.setButtonText(showDashboard ? "BACK TO FI COMPOSITION" : "BOSS-2 DASHBOARD");
}

void FIWorkspaceComponent::showSelectedBoss2Task()
{
    const auto* task = boss2.findTask(selectedBoss2TaskId);
    if (task == nullptr)
    {
        taskReportViewer.clear();
        officeDashboardStatus.setText("No BOSS-2 task selected.", juce::dontSendNotification);
        approveOfficeTask.setEnabled(false);
        reviseOfficeTask.setEnabled(false);
        retryOfficeTask.setEnabled(false);
        cancelOfficeTask.setEnabled(false);
        requestOfficeTaskStatus.setEnabled(false);
        applyApprovedOfficeTask.setEnabled(false);
        return;
    }

    juce::String assignee;
    switch (task->assignee)
    {
        case office::MemberId::Boss1Composer: assignee = "BOSS-1 Composer"; break;
        case office::MemberId::Boss2IntelligentCore: assignee = "BOSS-2"; break;
        case office::MemberId::Boss3Research: assignee = "BOSS-3 R&D"; break;
        case office::MemberId::ChamberAssistant: assignee = "Chamber Assistant"; break;
    }
    juce::String state;
    switch (task->status)
    {
        case office::TaskStatus::Dispatched: state = "DISPATCHED"; break;
        case office::TaskStatus::Blocked: state = "BLOCKED"; break;
        case office::TaskStatus::AwaitingReview: state = "AWAITING REVIEW"; break;
        case office::TaskStatus::Approved: state = "APPROVED"; break;
        case office::TaskStatus::NeedsRevision: state = "NEEDS REVISION"; break;
        case office::TaskStatus::Failed: state = "FAILED"; break;
        case office::TaskStatus::Cancelled: state = "CANCELLED"; break;
    }
    juce::String report;
    report << "TASK: " << task->title << "\nASSIGNEE: " << assignee << "\nSTATUS: " << state
           << "\nPRIORITY: " << static_cast<int>(task->priority) << "\nTASK ID: " << task->taskId
           << "\n\nINSTRUCTIONS\n" << task->instructions
           << "\n\nLATEST STATUS\n" << task->latestStatusUpdate
           << "\n\nREPORT\n" << task->latestReport
           << (task->reviewNote.isNotEmpty() ? "\n\nREVIEW NOTE\n" + task->reviewNote : juce::String())
           << (task->failureReason.isNotEmpty() ? "\n\nFAILURE\n" + task->failureReason : juce::String());
    taskReportViewer.setText(report, false);
    officeDashboardStatus.setText("Selected: " + state + "  •  " + assignee, juce::dontSendNotification);
    const bool awaiting = task->status == office::TaskStatus::AwaitingReview;
    approveOfficeTask.setEnabled(awaiting);
    reviseOfficeTask.setEnabled(awaiting);
    retryOfficeTask.setEnabled(task->status == office::TaskStatus::Failed
        || task->status == office::TaskStatus::NeedsRevision);
    cancelOfficeTask.setEnabled(task->status != office::TaskStatus::Approved
        && task->status != office::TaskStatus::Cancelled && task->status != office::TaskStatus::Failed);
    requestOfficeTaskStatus.setEnabled(task->status == office::TaskStatus::Dispatched
        || task->status == office::TaskStatus::NeedsRevision);
    applyApprovedOfficeTask.setEnabled(task->status == office::TaskStatus::Approved
        && task->latestReport.contains("ARRANGEMENT_ROLE_DATA_V1"));
}

void FIWorkspaceComponent::refreshBoss2Dashboard()
{
    juce::String signature;
    for (const auto& task : boss2.tasks())
        signature << task.taskId << ":" << static_cast<int>(task.status) << ":"
                  << task.latestReport.hashCode64() << ":" << task.latestStatusUpdate.hashCode64()
                  << ":" << task.reviewNote.hashCode64() << ":" << task.failureReason.hashCode64() << "\n";
    if (signature == lastBoss2DashboardSignature)
        return;
    lastBoss2DashboardSignature = signature;

    const auto previousId = selectedBoss2TaskId;
    boss2TaskChoice.clear(juce::dontSendNotification);
    int itemId = 1;
    int selectedId = 0;
    for (const auto& task : boss2.tasks())
    {
        juce::String state;
        switch (task.status)
        {
            case office::TaskStatus::Dispatched: state = "DISPATCHED"; break;
            case office::TaskStatus::Blocked: state = "BLOCKED"; break;
            case office::TaskStatus::AwaitingReview: state = "REVIEW"; break;
            case office::TaskStatus::Approved: state = "APPROVED"; break;
            case office::TaskStatus::NeedsRevision: state = "REVISION"; break;
            case office::TaskStatus::Failed: state = "FAILED"; break;
            case office::TaskStatus::Cancelled: state = "CANCELLED"; break;
        }
        boss2TaskChoice.addItem(state + "  •  " + task.title.substring(0, 52), itemId);
        if (task.taskId == previousId) selectedId = itemId;
        ++itemId;
    }
    if (selectedId == 0 && !boss2.tasks().empty())
    {
        selectedId = static_cast<int>(boss2.tasks().size());
        selectedBoss2TaskId = boss2.tasks().back().taskId;
    }
    boss2TaskChoice.setSelectedId(selectedId, juce::dontSendNotification);
    if (boss2.tasks().empty()) selectedBoss2TaskId.clear();
    showSelectedBoss2Task();
}

void FIWorkspaceComponent::refresh()
{
    if (boss2DashboardVisible) { refreshBoss2Dashboard(); return; }
    const auto& track = fi.getTrack(selectedTrack);
    if (!track.active)
    {
        selectedTrack = -1;
        for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
            if (fi.getTrack(i).active) { selectedTrack = i; break; }
        if (selectedTrack < 0) selectedTrack = 0;
    }
    if (pianoRoll != nullptr && selectedTrack != lastPianoRollTrack)
    {
        pianoRoll->selectionChanged();
        lastPianoRollTrack = selectedTrack;
    }
    const auto& selected = fi.getTrack(selectedTrack);
    selectedParameters = realtime.getParameters(selectedTrack);
    realtime.setTrack(selectedTrack, selectedParameters, selected.active, selected.muted, selected.solo, selected.volume, selected.pan);
    sectionChoice.setSelectedId(realtime.getActiveSection()+1,juce::dontSendNotification);
    referenceChoice.setSelectedId(fi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi
        ? 2 : 1, juce::dontSendNotification);
    if (fi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi)
    {
        const int sourceTracks = fi.externalMidiTrackCount();
        if (midiSourceTrackChoice.getNumItems() != sourceTracks)
        {
            midiSourceTrackChoice.clear(juce::dontSendNotification);
            for (int track = 0; track < sourceTracks; ++track)
                midiSourceTrackChoice.addItem("MIDI TRACK " + juce::String(track + 1), track + 1);
            if (sourceTracks > 0)
                midiSourceTrackChoice.setSelectedId(1, juce::dontSendNotification);
        }
    }
    sectionBars.setValue(realtime.getSectionBars(realtime.getActiveSection()),juce::dontSendNotification);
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
    const bool canEditSelectedTrack = selected.active && !selected.locked;
    tempo.setEnabled(canEditSelectedTrack);
    rootNote.setEnabled(canEditSelectedTrack);
    velocity.setEnabled(canEditSelectedTrack);
    gate.setEnabled(canEditSelectedTrack);
    divisionChoice.setEnabled(canEditSelectedTrack);
    volume.setEnabled(canEditSelectedTrack);
    pan.setEnabled(canEditSelectedTrack);
    scaleChoice.setEnabled(canEditSelectedTrack);
    generatorEnabled.setEnabled(canEditSelectedTrack);
    for (auto& stepButton : stepButtons)
        stepButton.setEnabled(canEditSelectedTrack);
    recreate.setEnabled(canEditSelectedTrack);
    regenerate.setEnabled(canEditSelectedTrack);
    pianoRollToggle.setEnabled(canEditSelectedTrack);
    duplicate.setEnabled(selected.active && !selected.locked
        && fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    importExternalMidi.setEnabled(selected.active && !selected.locked
        && fi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi
        && midiSourceTrackChoice.getSelectedId() > 0);
    addTrack.setEnabled(fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    importAllExternalMidi.setEnabled(fi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi
        && fi.externalMidiTrackCount() > 0 && fi.activeTrackCount() < fi.availableCompositionTrackCapacity());
    undo.setEnabled(fi.historyDepth(selectedTrack) > 0 && !selected.locked);
    approveApply.setEnabled(!fi.pendingRequests().empty());
    const auto getPadLayerName = [](FITrackOffice::PadLayer layer)
    {
        switch (layer)
        {
            case FITrackOffice::PadLayer::Low: return juce::String("LOW");
            case FITrackOffice::PadLayer::Mid: return juce::String("MID");
            case FITrackOffice::PadLayer::High: return juce::String("HIGH");
            case FITrackOffice::PadLayer::FX: return juce::String("FX");
        }
        return juce::String("UNKNOWN");
    };
    const auto& selectedPadData = fi.getPercussionPad(selectedPad);
    const juce::String padGroup = getPadLayerName(selectedPadData.layer);
    padSelectionStatus.setText("PAD " + juce::String(selectedPad + 1) + "  /  " + padGroup
        + "  /  " + (selectedPadData.enabled ? "ON" : "OFF"), juce::dontSendNotification);
    padLayerChoice.setSelectedId(static_cast<int>(selectedPadData.layer) + 1, juce::dontSendNotification);
    padVelocity.setValue(selectedPadData.velocity, juce::dontSendNotification);
    padLayerChoice.setEnabled(!selectedPadData.locked);
    padVelocity.setEnabled(!selectedPadData.locked);
    padLockToggle.setButtonText(selectedPadData.locked ? "UNLOCK PAD" : "LOCK PAD");
    for (int step = 0; step < 16; ++step)
    {
        const bool active = (selectedPadData.stepMask & static_cast<std::uint16_t>(1u << step)) != 0;
        auto& button = padStepButtons[static_cast<size_t>(step)];
        button.setEnabled(!selectedPadData.locked);
        button.setColour(juce::TextButton::buttonColourId,
            active ? Theme::sky.withAlpha(0.24f) : Theme::panelRaised);
        button.setColour(juce::TextButton::textColourOffId, active ? Theme::ice : Theme::muted);
    }
    for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
    {
        const auto& pad = fi.getPercussionPad(i);
        realtime.setPad(i, pad.enabled, false, pad.locked, pad.velocity, pad.stepMask);
        auto& button = padButtons[static_cast<size_t>(i)];
        button.setButtonText("PAD " + juce::String(i + 1).paddedLeft('0', 2)
            + "  •  " + getPadLayerName(pad.layer));
        button.setToggleState(pad.enabled, juce::dontSendNotification);
        // Keep locked pads selectable so the user can reach the UNLOCK PAD control.
        button.setEnabled(true);
        button.setVisible(!pianoRollVisible);
        button.setColour(juce::TextButton::buttonColourId,
            pad.enabled ? Theme::sky.withAlpha(0.18f) : Theme::panelRaised);
    }
    pianoRoll->setVisible(pianoRollVisible);
    pianoRollToggle.setButtonText(pianoRollVisible ? "SHOW PADS" : "PIANO ROLL");
    pianoRoll->repaint();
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
    g.drawText(boss2DashboardVisible ? "BOSS-2  /  INTELLIGENT CORE TASK CONTROL" : "FI OFFICE  /  TRACK EXECUTION & PERCUSSION", header.removeFromTop(24), juce::Justification::centredLeft);
    g.setColour(Theme::muted);
    g.setFont(11.0f);
    g.drawText(boss2DashboardVisible
        ? "WORK ORDERS  •  REPORT REVIEW  •  APPROVAL GATE  •  TASK LIFECYCLE"
        : "MAX 20 SLOTS (COMPOSITION + OPTIONAL EXTERNAL MIDI)  •  40 PERCUSSION PADS OUTSIDE SLOT COUNT",
        header.removeFromTop(20), juce::Justification::centredLeft);
}

void FIWorkspaceComponent::resized()
{
    auto area = getLocalBounds().reduced(14);
    area.removeFromTop(48);
    auto dashboardHeader = area.removeFromTop(28);
    boss2DashboardToggle.setBounds(dashboardHeader.removeFromLeft(190).reduced(1));
    area.removeFromTop(4);
    if (boss2DashboardVisible)
    {
        auto createRow = area.removeFromTop(30);
        taskAssigneeChoice.setBounds(createRow.removeFromLeft(150).reduced(1));
        taskPriorityChoice.setBounds(createRow.removeFromLeft(100).reduced(1));
        taskTitleEditor.setBounds(createRow.removeFromLeft(juce::jmax(160, createRow.getWidth() - 112)).reduced(1));
        createOfficeTask.setBounds(createRow.removeFromRight(108).reduced(1));
        area.removeFromTop(4);
        taskInstructionsEditor.setBounds(area.removeFromTop(64).reduced(1));
        area.removeFromTop(4);
        auto selectionRow = area.removeFromTop(30);
        boss2TaskChoice.setBounds(selectionRow.removeFromLeft(juce::jmax(220, selectionRow.getWidth() - 112)).reduced(1));
        refreshOfficeTasks.setBounds(selectionRow.removeFromRight(108).reduced(1));
        area.removeFromTop(4);
        taskReportViewer.setBounds(area.removeFromTop(juce::jmin(190, juce::jmax(120, area.getHeight() / 2))).reduced(1));
        area.removeFromTop(4);
        taskReviewNoteEditor.setBounds(area.removeFromTop(54).reduced(1));
        area.removeFromTop(4);
        auto actions = area.removeFromTop(32);
        juce::Component* buttons[] = { &approveOfficeTask, &reviseOfficeTask, &retryOfficeTask,
            &cancelOfficeTask, &requestOfficeTaskStatus, &applyApprovedOfficeTask };
        const int widths[] = { 82, 132, 72, 82, 130, 112 };
        for (size_t i = 0; i < 6; ++i)
        {
            buttons[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(1));
            actions.removeFromLeft(3);
        }
        area.removeFromTop(3);
        officeDashboardStatus.setBounds(area.removeFromTop(24));
        return;
    }
    auto row = area.removeFromTop(34);
    trackChoice.setBounds(row.removeFromLeft(220)); row.removeFromLeft(8);
    referenceChoice.setBounds(row.removeFromLeft(190)); row.removeFromLeft(8);
    addTrack.setBounds(row.removeFromLeft(100)); row.removeFromLeft(5);
    duplicate.setBounds(row.removeFromLeft(100)); row.removeFromLeft(5);
    importExternalMidi.setBounds(row.removeFromLeft(154)); row.removeFromLeft(5);
    midiSourceTrackChoice.setBounds(row.removeFromLeft(120));
    area.removeFromTop(6);
    auto actions = area.removeFromTop(34);
    juce::Component* controls[] = { &recreate, &regenerate, &approveApply, &mute, &solo, &lock, &undo };
    const int widths[] = { 104, 112, 124, 76, 76, 76, 76 };
    for (size_t i=0;i<7;++i) { controls[i]->setBounds(actions.removeFromLeft(widths[i]).reduced(2)); actions.removeFromLeft(4); }
    importAllExternalMidi.setBounds(actions.removeFromLeft(150).reduced(2));
    area.removeFromTop(5);
    auto sectionRow = area.removeFromTop(28);
    sectionChoice.setBounds(sectionRow.removeFromLeft(160)); sectionRow.removeFromLeft(6);
    sectionBars.setBounds(sectionRow.removeFromLeft(160)); sectionRow.removeFromLeft(6);
    styleChoice.setBounds(sectionRow.removeFromLeft(190));
    area.removeFromTop(4);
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
    auto padEditRow = area.removeFromTop(28);
    padSelectionStatus.setBounds(padEditRow.removeFromLeft(150));
    padLayerChoice.setBounds(padEditRow.removeFromLeft(92).reduced(1));
    padVelocity.setBounds(padEditRow.removeFromLeft(180).reduced(1));
    padLockToggle.setBounds(padEditRow.removeFromLeft(100).reduced(1));
    area.removeFromTop(2);
    auto padSteps = area.removeFromTop(22);
    const int padStepWidth = juce::jmax(16, (padSteps.getWidth() - 30) / 16);
    for (int step = 0; step < 16; ++step)
    {
        padStepButtons[static_cast<size_t>(step)].setBounds(padSteps.removeFromLeft(padStepWidth).reduced(1));
        padSteps.removeFromLeft(1);
    }
    auto statusRow = area.removeFromTop(26);
    status.setBounds(statusRow.removeFromLeft(juce::jmax(140,statusRow.getWidth()-354)));
    exportAllMidi.setBounds(statusRow.removeFromRight(108).reduced(2));
    exportMidi.setBounds(statusRow.removeFromRight(112).reduced(2));
    pianoRollToggle.setBounds(statusRow.removeFromRight(126).reduced(2));
    area.removeFromTop(4);
    pianoRoll->setBounds(area);
    pianoRoll->setVisible(pianoRollVisible);
    const int gap = 5;
    const int cellW = (area.getWidth() - gap * 9) / 10;
    const int cellH = juce::jmax(26, (area.getHeight() - gap * 3) / 4);
    for (int i=0;i<FITrackOffice::percussionPadCount;++i)
    {
        const int r=i/10, c=i%10;
        padButtons[static_cast<size_t>(i)].setVisible(!pianoRollVisible);
        padButtons[static_cast<size_t>(i)].setBounds(area.getX()+c*(cellW+gap),
            area.getY()+r*(cellH+gap),cellW,cellH);
    }
}
}
