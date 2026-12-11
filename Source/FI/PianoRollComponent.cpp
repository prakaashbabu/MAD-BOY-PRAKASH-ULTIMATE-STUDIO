#include "PianoRollComponent.h"
#include "../UI/Theme.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace mbp::fi
{
PianoRollComponent::PianoRollComponent(FITrackOffice& owner, std::function<int()> selectedTrack)
    : fi(owner), getSelectedTrack(std::move(selectedTrack))
{
    addAndMakeVisible(undoButton);
    addAndMakeVisible(redoButton);
    addAndMakeVisible(clearButton);
    addAndMakeVisible(exportButton);
    addAndMakeVisible(exportAllButton);
    addAndMakeVisible(help);
    tempoLabel.setText("BPM", juce::dontSendNotification);
    tempoLabel.setColour(juce::Label::textColourId, Theme::muted);
    addAndMakeVisible(tempoLabel);
    tempoSlider.setRange(20.0, 300.0, 1.0);
    tempoSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    tempoSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);
    tempoSlider.setValue(fi.tempoBpm(), juce::dontSendNotification);
    tempoSlider.onValueChange = [this] { fi.setTempoBpm(tempoSlider.getValue()); };
    addAndMakeVisible(tempoSlider);
    undoButton.onClick = [this]
    {
        const auto id = getSelectedTrack();
        if (fi.undoTrack(id)) { refresh(); repaint(); }
    };
    redoButton.onClick = [this]
    {
        const auto id = getSelectedTrack();
        if (fi.redoTrack(id)) { refresh(); repaint(); }
    };
    clearButton.onClick = [this]
    {
        const auto id = getSelectedTrack();
        if (id < 0 || fi.getTrack(id).locked) return;
        fi.setTrackNotes(id, {});
        refresh();
        repaint();
    };
    exportButton.onClick = [this] { exportMidi(false); };
    exportAllButton.onClick = [this] { exportMidi(true); };
    refresh();
    help.setText("4 bars • 1/16 grid • click empty cell to add • right-click note to delete • drag to move • right edge to resize • Alt+drag vertical for velocity • set BPM • export.",
                 juce::dontSendNotification);
    help.setColour(juce::Label::textColourId, Theme::muted);
}

void PianoRollComponent::resized()
{
    auto area = getLocalBounds().reduced(8);
    auto toolbar = area.removeFromTop(30);
    undoButton.setBounds(toolbar.removeFromLeft(66)); toolbar.removeFromLeft(5);
    redoButton.setBounds(toolbar.removeFromLeft(66)); toolbar.removeFromLeft(5);
    clearButton.setBounds(toolbar.removeFromLeft(105)); toolbar.removeFromLeft(5);
    exportButton.setBounds(toolbar.removeFromLeft(112)); toolbar.removeFromLeft(5);
    exportAllButton.setBounds(toolbar.removeFromLeft(142)); toolbar.removeFromLeft(8);
    tempoLabel.setBounds(toolbar.removeFromLeft(36));
    tempoSlider.setBounds(toolbar.removeFromLeft(150));
    help.setBounds(area.removeFromTop(24));
    gridBounds = area.reduced(2);
    refresh();
}

void PianoRollComponent::refresh()
{
    const auto id = getSelectedTrack();
    const bool valid = id >= 0 && fi.getTrack(id).active;
    if (!valid)
    {
        undoButton.setEnabled(false);
        redoButton.setEnabled(false);
        clearButton.setEnabled(false);
        exportButton.setEnabled(false);
        exportAllButton.setEnabled(fi.activeTrackCount() > 0);
        return;
    }
    const auto& track = fi.getTrack(id);
    tempoSlider.setValue(fi.tempoBpm(), juce::dontSendNotification);
    undoButton.setEnabled(fi.historyDepth(id) > 0 && !track.locked);
    redoButton.setEnabled(fi.redoDepth(id) > 0 && !track.locked);
    clearButton.setEnabled(!track.locked);
    exportButton.setEnabled(!track.notes.empty() && !track.locked);
    bool anyNotes = false;
    for (int trackId = 0; trackId < FITrackOffice::maximumTracks; ++trackId)
        anyNotes = anyNotes || (fi.getTrack(trackId).active && !fi.getTrack(trackId).notes.empty());
    exportAllButton.setEnabled(anyNotes);
}

void PianoRollComponent::paint(juce::Graphics& g)
{
    g.fillAll(Theme::panel);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 7.0f, 1.0f);
    const auto id = getSelectedTrack();
    if (id < 0 || !fi.getTrack(id).active)
    {
        g.setColour(Theme::muted);
        g.drawText("Select or create an active FI track to edit MIDI notes.",
                   gridBounds, juce::Justification::centred);
        return;
    }
    const auto& track = fi.getTrack(id);
    juce::ignoreUnused(track);
    const float cellW = static_cast<float>(gridBounds.getWidth()) / (visibleBars * stepsPerBar);
    const float rowH = static_cast<float>(gridBounds.getHeight()) / pitchRows;
    for (int row = 0; row < pitchRows; ++row)
    {
        const int pitch = firstPitch + pitchRows - 1 - row;
        const int semitone = pitch % 12;
        const bool black = semitone == 1 || semitone == 3 || semitone == 6
                        || semitone == 8 || semitone == 10;
        g.setColour(black ? Theme::panelRaised : Theme::panel.withAlpha(0.8f));
        g.fillRect(juce::Rectangle<float>((float)gridBounds.getX(), gridBounds.getY() + row * rowH,
                                          (float)gridBounds.getWidth(), rowH));
        g.setColour(Theme::panelEdge.withAlpha(0.55f));
        g.drawHorizontalLine(juce::roundToInt(gridBounds.getY() + row * rowH),
                             (float)gridBounds.getX(), (float)gridBounds.getRight());
    }
    for (int step = 0; step <= visibleBars * stepsPerBar; ++step)
    {
        const float x = gridBounds.getX() + step * cellW;
        g.setColour(step % stepsPerBar == 0 ? Theme::sky.withAlpha(0.8f)
                                           : (step % 4 == 0 ? Theme::panelEdge : Theme::panelEdge.withAlpha(0.35f)));
        g.drawVerticalLine(juce::roundToInt(x), (float)gridBounds.getY(), (float)gridBounds.getBottom());
    }
    const auto& displayedNotes = draggingNoteIndex >= 0 && dragTrackId == id ? dragNotes : track.notes;
    for (const auto& note : displayedNotes)
    {
        if (note.startBeat >= visibleBars * 4.0) continue;
        const int column = juce::jlimit(0, visibleBars * stepsPerBar - 1,
            static_cast<int>(std::floor(note.startBeat * 4.0 + 0.0001)));
        const int row = firstPitch + pitchRows - 1 - note.note;
        if (row < 0 || row >= pitchRows) continue;
        const float x = gridBounds.getX() + column * cellW + 1.0f;
        const float y = gridBounds.getY() + row * rowH + 1.0f;
        const float width = juce::jmax(3.0f, (float)(note.lengthBeats * 4.0) * cellW - 2.0f);
        const bool selected = draggingNoteIndex >= 0 && dragTrackId == id
            && &note == &displayedNotes[static_cast<size_t>(draggingNoteIndex)];
        g.setColour(selected ? Theme::warning.withAlpha(0.98f) : Theme::sky.withAlpha(0.88f));
        g.fillRoundedRectangle(x, y, juce::jmin(width, (float)gridBounds.getRight() - x), juce::jmax(2.0f, rowH - 2.0f), 3.0f);
        g.setColour(Theme::panel.withAlpha(0.9f));
        g.drawText(juce::String(note.velocity), juce::roundToInt(x + 2.0f), juce::roundToInt(y),
                   juce::jmax(18, juce::roundToInt(width - 4.0f)), juce::jmax(10, juce::roundToInt(rowH - 2.0f)),
                   juce::Justification::centredLeft);
    }
    g.setColour(Theme::muted);
    g.setFont(10.0f);
    g.drawText("C3", gridBounds.getX() - 1, gridBounds.getY() + gridBounds.getHeight() - 14, 20, 12, juce::Justification::centredLeft);
}

void PianoRollComponent::mouseDown(const juce::MouseEvent& event)
{
    const auto id = getSelectedTrack();
    if (id < 0 || !fi.getTrack(id).active || fi.getTrack(id).locked || !gridBounds.contains(event.getPosition()))
        return;
    const float cellW = static_cast<float>(gridBounds.getWidth()) / (visibleBars * stepsPerBar);
    const float rowH = static_cast<float>(gridBounds.getHeight()) / pitchRows;
    const int column = juce::jlimit(0, visibleBars * stepsPerBar - 1,
        static_cast<int>((event.x - gridBounds.getX()) / cellW));
    const int row = juce::jlimit(0, pitchRows - 1,
        static_cast<int>((event.y - gridBounds.getY()) / rowH));
    const int pitch = firstPitch + pitchRows - 1 - row;
    const double startBeat = column * 0.25;
    auto notes = fi.getTrack(id).notes;
    int hitIndex = -1;
    float hitRight = 0.0f;
    for (int i = static_cast<int>(notes.size()) - 1; i >= 0; --i)
    {
        const auto& note = notes[static_cast<size_t>(i)];
        if (note.note != pitch || note.startBeat >= visibleBars * 4.0) continue;
        const float left = gridBounds.getX() + static_cast<float>(note.startBeat * 4.0) * cellW;
        const float right = left + static_cast<float>(note.lengthBeats * 4.0) * cellW;
        if (event.x >= left && event.x <= right) { hitIndex = i; hitRight = right; break; }
    }
    if (event.mods.isRightButtonDown() && hitIndex < 0)
        return;
    if (hitIndex >= 0 && event.mods.isRightButtonDown())
    {
        notes.erase(notes.begin() + hitIndex);
        fi.setTrackNotes(id, notes);
        refresh();
        repaint();
        return;
    }
    if (hitIndex >= 0)
    {
        const auto& note = notes[static_cast<size_t>(hitIndex)];
        draggingNoteIndex = hitIndex;
        dragTrackId = id;
        dragStartX = event.x;
        dragStartY = event.y;
        dragOriginalLength = note.lengthBeats;
        dragOriginalStart = note.startBeat;
        dragOriginalPitch = note.note;
        dragOriginalVelocity = note.velocity;
        dragMode = event.mods.isAltDown() ? 3 : (event.x >= hitRight - 8.0f ? 1 : 2);
        dragNotes = std::move(notes);
        repaint();
        return;
    }
    notes.push_back({ pitch, 96, startBeat, 0.25 });
    std::sort(notes.begin(), notes.end(), [](const auto& a, const auto& b)
    {
        if (a.startBeat != b.startBeat) return a.startBeat < b.startBeat;
        return a.note < b.note;
    });
    fi.setTrackNotes(id, notes);
    refresh();
    repaint();
}

void PianoRollComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (draggingNoteIndex < 0 || dragTrackId < 0 || draggingNoteIndex >= static_cast<int>(dragNotes.size()))
        return;
    const float cellW = static_cast<float>(gridBounds.getWidth()) / (visibleBars * stepsPerBar);
    auto& note = dragNotes[static_cast<size_t>(draggingNoteIndex)];
    if (dragMode == 1)
    {
        const int delta = juce::roundToInt((event.x - dragStartX) / juce::jmax(1.0f, cellW));
        note.lengthBeats = juce::jlimit(0.25, 64.0, dragOriginalLength + delta * 0.25);
    }
    else if (dragMode == 2)
    {
        const float rowH = static_cast<float>(gridBounds.getHeight()) / pitchRows;
        const int stepDelta = juce::roundToInt((event.x - dragStartX) / juce::jmax(1.0f, cellW));
        const int pitchDelta = -juce::roundToInt((event.y - dragStartY) / juce::jmax(1.0f, rowH));
        note.startBeat = juce::jmax(0.0, dragOriginalStart + stepDelta * 0.25);
        note.note = juce::jlimit(0, 127, dragOriginalPitch + pitchDelta);
    }
    else if (dragMode == 3)
    {
        const int velocityDelta = -juce::roundToInt((event.y - dragStartY) * 0.75f);
        note.velocity = juce::jlimit(1, 127, dragOriginalVelocity + velocityDelta);
    }
    repaint();
}

void PianoRollComponent::mouseUp(const juce::MouseEvent&)
{
    if (draggingNoteIndex < 0 || dragTrackId < 0)
        return;
    std::sort(dragNotes.begin(), dragNotes.end(), [](const auto& a, const auto& b)
    {
        if (a.startBeat != b.startBeat) return a.startBeat < b.startBeat;
        return a.note < b.note;
    });
    fi.setTrackNotes(dragTrackId, dragNotes);
    draggingNoteIndex = -1;
    dragTrackId = -1;
    dragMode = 0;
    dragNotes.clear();
    refresh();
    repaint();
}

void PianoRollComponent::exportMidi(bool allTracks)
{
    const auto selectedId = getSelectedTrack();
    if (!allTracks && (selectedId < 0 || fi.getTrack(selectedId).notes.empty())) return;
    const auto suggestedName = allTracks ? juce::String("MAD BOY - Multitrack Song.mid")
        : fi.getTrack(selectedId).name + ".mid";
    chooser = std::make_unique<juce::FileChooser>(allTracks ? "Export all FI tracks as multitrack MIDI"
                                                            : "Export selected FI track as MIDI",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(suggestedName),
        "*.mid");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode
                         | juce::FileBrowserComponent::canSelectFiles
                         | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, allTracks, selectedId](const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file == juce::File()) return;
            if (!file.hasFileExtension(".mid")) file = file.withFileExtension(".mid");
            juce::MidiFile midi;
            midi.setTicksPerQuarterNote(960);
            const double secondsPerBeat = 60.0 / fi.tempoBpm();
            const int microsecondsPerQuarter = juce::jlimit(200000, 3000000,
                juce::roundToInt(secondsPerBeat * 1000000.0));
            juce::MidiMessageSequence conductor;
            conductor.addEvent(juce::MidiMessage::tempoMetaEvent(microsecondsPerQuarter), 0.0);
            conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0.0);
            midi.addTrack(conductor);

            auto appendTrack = [&midi, secondsPerBeat](const FITrackOffice::Track& track)
            {
                if (!track.active || track.notes.empty()) return;
                juce::MidiMessageSequence sequence;
                const int channel = juce::jlimit(1, 16, track.midiChannel);
                for (const auto& note : track.notes)
                {
                    const double start = note.startBeat * secondsPerBeat;
                    const double end = (note.startBeat + note.lengthBeats) * secondsPerBeat;
                    sequence.addEvent(juce::MidiMessage::noteOn(channel, note.note,
                        static_cast<juce::uint8>(juce::jlimit(1, 127, note.velocity))), start);
                    sequence.addEvent(juce::MidiMessage::noteOff(channel, note.note), end);
                }
                sequence.updateMatchedPairs();
                midi.addTrack(sequence);
            };

            if (allTracks)
            {
                for (int trackId = 0; trackId < FITrackOffice::maximumTracks; ++trackId)
                    appendTrack(fi.getTrack(trackId));
            }
            else
                appendTrack(fi.getTrack(selectedId));

            if (midi.getNumTracks() <= 1) return;
            juce::FileOutputStream stream(file);
            if (stream.openedOk())
            {
                stream.setPosition(0);
                stream.truncate();
                if (midi.writeTo(stream))
                {
                    stream.flush();
                    help.setText(stream.getStatus().wasOk()
                        ? "MIDI export completed: " + file.getFileName()
                        : "MIDI export failed while writing the file.", juce::dontSendNotification);
                }
                else
                    help.setText("MIDI export failed: the Standard MIDI File could not be written.", juce::dontSendNotification);
            }
            else
                help.setText("MIDI export failed: could not open the destination file.", juce::dontSendNotification);
        });
}
}
