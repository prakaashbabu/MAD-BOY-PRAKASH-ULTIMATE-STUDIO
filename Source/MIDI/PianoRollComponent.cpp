#include "PianoRollComponent.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace mbp
{
namespace
{
constexpr int keyHeight = 14;
constexpr int keyboardWidth = 54;
constexpr int gridTop = 54;
constexpr int velocityHeight = 92;

juce::String keyName(int key)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F",
                                   "F#", "G", "G#", "A", "A#", "B" };
    return juce::String(names[key % 12]) + juce::String(key / 12 - 1);
}
}

PianoRollComponent::PianoRollComponent(PianoRollModel& m) : model(m), grid(*this)
{
    setOpaque(false);
    setWantsKeyboardFocus(true);

    updateTrackChoices();
    trackBox.setTooltip("Choose the instrument MIDI track being edited.");
    trackBox.onChange = [this]
    {
        selectedTrack = juce::jlimit(0, PianoRollModel::trackCount - 1, trackBox.getSelectedId() - 1);
        selectedNote = 0;
        refresh();
    };
    addAndMakeVisible(trackBox);

    for (auto item : { std::pair<const char*, int>{ "1/4", 960 },
                       { "1/8", 480 }, { "1/16", 240 },
                       { "1/32", 120 }, { "1/64", 60 } })
        snapBox.addItem(item.first, item.second);
    snapBox.setSelectedId(240);
    snapBox.onChange = [this] { snapTicks = snapBox.getSelectedId(); };
    addAndMakeVisible(snapBox);

    lengthBox.addItem("1/4", 1);
    lengthBox.addItem("1/8", 2);
    lengthBox.addItem("1/16", 3);
    lengthBox.addItem("1/2", 4);
    lengthBox.setSelectedId(2);
    lengthBox.onChange = [this]
    {
        const int id = lengthBox.getSelectedId();
        defaultLength = id == 1 ? 960 : (id == 2 ? 480 : (id == 3 ? 240 : 1920));
    };
    addAndMakeVisible(lengthBox);

    drawButton.setClickingTogglesState(true);
    drawButton.setToggleState(true, juce::dontSendNotification);
    drawButton.onClick = [this]
    {
        drawMode = true;
        drawButton.setToggleState(true, juce::dontSendNotification);
        selectButton.setToggleState(false, juce::dontSendNotification);
    };
    selectButton.setClickingTogglesState(true);
    selectButton.onClick = [this]
    {
        drawMode = false;
        selectButton.setToggleState(true, juce::dontSendNotification);
        drawButton.setToggleState(false, juce::dontSendNotification);
    };

    for (auto* button : { &drawButton, &selectButton, &undoButton, &redoButton,
                          &quantizeButton, &importButton, &exportButton, &clearButton })
        addAndMakeVisible(*button);

    undoButton.onClick = [this] { undo(); };
    redoButton.onClick = [this] { redo(); };
    quantizeButton.onClick = [this]
    {
        pushUndo();
        model.quantizeTrack(selectedTrack, snapTicks);
        refresh();
    };
    clearButton.onClick = [this]
    {
        pushUndo();
        model.clearTrack(selectedTrack);
        selectedNote = 0;
        refresh();
    };

    importButton.onClick = [this]
    {
        auto* chooser = new juce::FileChooser("Import MIDI", juce::File{}, "*.mid;*.midi");
        juce::Component::SafePointer<PianoRollComponent> safeThis(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode
                           | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, chooser](const juce::FileChooser& c)
            {
                if (safeThis != nullptr && c.getResult().existsAsFile())
                    safeThis->importMidi(c.getResult());
                delete chooser;
            });
    };
    exportButton.onClick = [this]
    {
        auto* chooser = new juce::FileChooser(
            "Export MIDI",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                .getChildFile("MAD_BOY_PianoRoll.mid"), "*.mid");
        juce::Component::SafePointer<PianoRollComponent> safeThis(this);
        chooser->launchAsync(juce::FileBrowserComponent::saveMode
                           | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, chooser](const juce::FileChooser& c)
            {
                if (safeThis != nullptr && c.getResult() != juce::File{})
                    safeThis->exportMidi(c.getResult());
                delete chooser;
            });
    };

    hint.setText("DRAW: click to add  |  drag: move  |  right edge: resize  |  right-click: delete  |  velocity: drag bars",
                 juce::dontSendNotification);
    hint.setColour(juce::Label::textColourId, Theme::muted);
    hint.setFont(juce::Font(11.0f));
    addAndMakeVisible(hint);

    viewport.setViewedComponent(&grid, false);
    viewport.setScrollBarsShown(true, true);
    addAndMakeVisible(viewport);
    refresh();
}

PianoRollComponent::~PianoRollComponent()
{
    viewport.setViewedComponent(nullptr, false);
}

void PianoRollComponent::pushUndo()
{
    undoStates.push_back(model.toValueTree());
    if (undoStates.size() > 64)
        undoStates.erase(undoStates.begin());
    redoStates.clear();
}

void PianoRollComponent::undo()
{
    if (undoStates.empty()) return;
    redoStates.push_back(model.toValueTree());
    auto state = undoStates.back();
    undoStates.pop_back();
    model.fromValueTree(state);
    refresh();
}

void PianoRollComponent::redo()
{
    if (redoStates.empty()) return;
    undoStates.push_back(model.toValueTree());
    auto state = redoStates.back();
    redoStates.pop_back();
    model.fromValueTree(state);
    refresh();
}

std::int64_t PianoRollComponent::snap(std::int64_t tick) const noexcept
{
    return snapTicks > 0
        ? juce::jmax<std::int64_t>(0, ((tick + snapTicks / 2) / snapTicks) * snapTicks)
        : tick;
}

std::int64_t PianoRollComponent::tickAt(float x) const noexcept
{
    return viewStart + (std::int64_t) (juce::jmax(0.0f, x - keyboardWidth)
                                       / pixelsPerBeat * 960.0);
}

int PianoRollComponent::keyAt(float y) const noexcept
{
    return juce::jlimit(0, 127, 127 - (int) ((y - gridTop) / keyHeight));
}

void PianoRollComponent::updateTrackChoices()
{
    const int previous = selectedTrack;
    trackBox.clear(juce::dontSendNotification);
    for (int i = 0; i < PianoRollModel::trackCount; ++i)
    {
        const auto& track = model.getTrack(i);
        const auto name = track.name.isNotEmpty() ? track.name : ("INSTRUMENT " + juce::String(i + 1));
        trackBox.addItem(name, i + 1);
    }
    selectedTrack = juce::jlimit(0, PianoRollModel::trackCount - 1, previous);
    trackBox.setSelectedId(selectedTrack + 1, juce::dontSendNotification);
}

void PianoRollComponent::setSelectedTrack(int track) noexcept
{
    selectedTrack = juce::jlimit(0, PianoRollModel::trackCount - 1, track);
    selectedNote = 0;
    trackBox.setSelectedId(selectedTrack + 1, juce::dontSendNotification);
    refresh();
}

void PianoRollComponent::refresh()
{
    const int contentWidth = keyboardWidth + juce::jmax(240, (int) (pixelsPerBeat * 64.0));
    grid.setSize(contentWidth, gridTop + 128 * keyHeight + velocityHeight);
    grid.repaint();
    repaint();
    if (notesChanged) notesChanged(selectedTrack);
}

void PianoRollComponent::paintGrid(juce::Graphics& g)
{
    const int width = getWidth();
    g.fillAll(Theme::background);
    g.setColour(Theme::panelRaised);
    g.fillRect(0, 0, width, gridTop);

    for (int row = 0; row < 128; ++row)
    {
        const int key = 127 - row;
        const int y = gridTop + row * keyHeight;
        const bool black = key % 12 == 1 || key % 12 == 3 || key % 12 == 6
                        || key % 12 == 8 || key % 12 == 10;
        g.setColour(black ? juce::Colour(0xff111a25) : juce::Colour(0xff1a2836));
        g.fillRect(0, y, keyboardWidth, keyHeight);
        if (key % 12 == 0)
        {
            g.setColour(Theme::muted);
            g.setFont(10.0f);
            g.drawText(keyName(key), 2, y, keyboardWidth - 4, keyHeight,
                       juce::Justification::centredLeft);
        }
        g.setColour(black ? juce::Colour(0xff131f2b) : juce::Colour(0xff202d3a));
        g.fillRect(keyboardWidth, y, width - keyboardWidth, keyHeight);
        g.setColour(key % 12 == 0 ? juce::Colour(0xff49647b) : juce::Colour(0xff263747));
        g.drawHorizontalLine(y, 0.0f, (float) width);
    }

    for (int beat = 0; beat < 256; ++beat)
    {
        const float x = keyboardWidth + (float) (beat * pixelsPerBeat);
        if (x >= width) break;
        g.setColour(beat % 4 == 0 ? juce::Colour(0xff49647b) : juce::Colour(0xff263a4c));
        g.drawVerticalLine((int) x, gridTop, gridTop + 128 * keyHeight);
        if (beat % 4 == 0)
        {
            g.setColour(Theme::ice);
            g.setFont(11.0f);
            g.drawText("BAR " + juce::String(beat / 4 + 1), (int) x + 3, 5, 65, 18,
                       juce::Justification::centredLeft);
        }
    }

    const auto notes = model.getTrackSnapshot(selectedTrack).notes;
    for (const auto& note : notes)
    {
        const float x = keyboardWidth + (float) ((note.startTick - viewStart) / 960.0 * pixelsPerBeat);
        const float noteWidth = juce::jmax(4.0f, (float) (note.lengthTicks / 960.0 * pixelsPerBeat));
        const int y = gridTop + (127 - note.key) * keyHeight;
        g.setColour(note.id == selectedNote ? Theme::ice : Theme::sky);
        g.fillRoundedRectangle(x + 1.0f, (float) y + 1.0f,
                               juce::jmax(2.0f, noteWidth - 2.0f),
                               (float) keyHeight - 2.0f, 3.0f);
        g.setColour(Theme::background.withAlpha(0.85f));
        g.drawVerticalLine((int) (x + noteWidth - 4.0f), y + 2, y + keyHeight - 2);
    }

    const int velocityY = gridTop + 128 * keyHeight;
    g.setColour(Theme::panelRaised);
    g.fillRect(0, velocityY, width, velocityHeight);
    g.setColour(Theme::muted);
    g.drawText("VELOCITY", 4, velocityY + 4, keyboardWidth - 8, 16,
               juce::Justification::centred);
    for (const auto& note : notes)
    {
        const float x = keyboardWidth + (float) ((note.startTick - viewStart) / 960.0 * pixelsPerBeat);
        const float barHeight = (note.velocity / 127.0f) * (velocityHeight - 24.0f);
        g.setColour(note.id == selectedNote ? Theme::ice : Theme::glow);
        g.fillRect(x + 2.0f, (float) velocityY + velocityHeight - barHeight - 2.0f,
                   juce::jmax(3.0f, (float) (pixelsPerBeat * snapTicks / 960.0) - 4.0f),
                   barHeight);
    }
}

void PianoRollComponent::paint(juce::Graphics& g)
{
    g.fillAll(Theme::panel);
    g.setColour(Theme::panelRaised);
    g.fillRoundedRectangle(0, 0, (float) getWidth(), 42.0f, 8.0f);
}

void PianoRollComponent::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop(42).reduced(4, 3);
    trackBox.setBounds(top.removeFromLeft(142));
    top.removeFromLeft(5);
    drawButton.setBounds(top.removeFromLeft(56));
    selectButton.setBounds(top.removeFromLeft(64));
    top.removeFromLeft(6);
    undoButton.setBounds(top.removeFromLeft(52));
    redoButton.setBounds(top.removeFromLeft(52));
    top.removeFromLeft(6);
    snapBox.setBounds(top.removeFromLeft(78));
    lengthBox.setBounds(top.removeFromLeft(78));
    top.removeFromLeft(6);
    quantizeButton.setBounds(top.removeFromLeft(82));
    importButton.setBounds(top.removeFromLeft(92));
    exportButton.setBounds(top.removeFromLeft(92));
    clearButton.setBounds(top.removeFromLeft(94));
    hint.setBounds(area.removeFromBottom(22).reduced(4, 0));
    viewport.setBounds(area);
}

void PianoRollComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto p = e.getEventRelativeTo(&grid).position;
    const auto notes = model.getTrackSnapshot(selectedTrack).notes;
    const int velocityTop = gridTop + 128 * keyHeight;

    auto findHit = [&]() -> std::uint64_t
    {
        for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        {
            const float x = keyboardWidth + (float) ((it->startTick - viewStart) / 960.0 * pixelsPerBeat);
            const float w = (float) (it->lengthTicks / 960.0 * pixelsPerBeat);
            const float y = (float) (gridTop + (127 - it->key) * keyHeight);
            if (p.x >= x && p.x <= x + w
                && ((p.y >= y && p.y <= y + keyHeight)
                    || (p.y >= velocityTop && p.y < velocityTop + velocityHeight)))
                return it->id;
        }
        return 0;
    };

    const auto hit = findHit();
    if (e.mods.isRightButtonDown())
    {
        if (hit != 0)
        {
            pushUndo();
            model.deleteNote(selectedTrack, hit);
            if (selectedNote == hit) selectedNote = 0;
            refresh();
        }
        return;
    }

    if (p.y >= velocityTop && p.y < velocityTop + velocityHeight)
    {
        if (hit != 0)
        {
            pushUndo();
            selectedNote = hit;
            editingVelocity = true;
            const int velocity = juce::jlimit(1, 127,
                127 - (int) ((p.y - velocityTop) * 127.0f / (float) velocityHeight));
            model.setNoteVelocity(selectedTrack, selectedNote, velocity);
            refresh();
        }
        return;
    }

    if (p.x < keyboardWidth || p.y < gridTop || p.y >= velocityTop)
        return;

    if (hit != 0)
    {
        selectedNote = hit;
        for (const auto& note : notes)
        {
            if (note.id != hit) continue;
            const float x = keyboardWidth + (float) ((note.startTick - viewStart) / 960.0 * pixelsPerBeat);
            const float w = (float) (note.lengthTicks / 960.0 * pixelsPerBeat);
            selectedKey = note.key;
            originalKey = note.key;
            originalStart = note.startTick;
            originalLength = note.lengthTicks;
            resizing = p.x >= x + w - 7.0f;
            break;
        }
        pushUndo();
        dragging = true;
        dragStartX = p.x;
        dragStartY = p.y;
        refresh();
        return;
    }

    if (drawMode)
    {
        pushUndo();
        selectedNote = model.addNote(selectedTrack, keyAt(p.y), snap(tickAt(p.x)), defaultLength);
        refresh();
    }
    else
    {
        selectedNote = 0;
        refresh();
    }
}

void PianoRollComponent::mouseDrag(const juce::MouseEvent& e)
{
    const auto p = e.getEventRelativeTo(&grid).position;
    if (editingVelocity && selectedNote != 0)
    {
        const int velocityTop = gridTop + 128 * keyHeight;
        const int velocity = juce::jlimit(1, 127,
            127 - (int) ((p.y - velocityTop) * 127.0f / (float) velocityHeight));
        model.setNoteVelocity(selectedTrack, selectedNote, velocity);
        refresh();
        return;
    }
    if (!dragging || selectedNote == 0) return;

    const auto delta = (std::int64_t) ((p.x - dragStartX) / pixelsPerBeat * 960.0);
    if (resizing)
        model.resizeNote(selectedTrack, selectedNote,
            juce::jmax<std::int64_t>(60, snap(originalLength + delta)));
    else
        model.moveNote(selectedTrack, selectedNote,
            snap(juce::jmax<std::int64_t>(0, originalStart + delta)), keyAt(p.y));
    refresh();
}

void PianoRollComponent::mouseUp(const juce::MouseEvent&)
{
    dragging = false;
    resizing = false;
    editingVelocity = false;
}

void PianoRollComponent::mouseWheelMove(const juce::MouseEvent& e,
                                        const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCtrlDown())
    {
        pixelsPerBeat = juce::jlimit(24.0, 180.0,
            pixelsPerBeat * (wheel.deltaY > 0 ? 1.12 : 0.89));
        refresh();
    }
    else
    {
        auto& bar = viewport.getVerticalScrollBar();
        bar.setCurrentRangeStart(bar.getCurrentRangeStart() - wheel.deltaY * 180.0);
    }
}

void PianoRollComponent::importMidi(const juce::File& file)
{
    juce::FileInputStream input(file);
    if (!input.openedOk()) return;
    juce::MidiFile midiFile;
    if (!midiFile.readFrom(input)) return;

    pushUndo();
    model.clearTrack(selectedTrack);
    const int timeFormat = midiFile.getTimeFormat();
    const double scale = timeFormat > 0
        ? (double) PianoRollModel::ticksPerQuarter / (double) timeFormat : 1.0;

    for (int trackIndex = 0; trackIndex < midiFile.getNumTracks(); ++trackIndex)
    {
        auto* sequence = midiFile.getTrack(trackIndex);
        if (sequence == nullptr) continue;
        std::vector<bool> consumedNoteOffs((size_t) sequence->getNumEvents(), false);
        for (int eventIndex = 0; eventIndex < sequence->getNumEvents(); ++eventIndex)
        {
            const auto& message = sequence->getEventPointer(eventIndex)->message;
            if (!message.isNoteOn()) continue;

            double endTime = message.getTimeStamp() + (timeFormat > 0 ? timeFormat * 0.5 : 480.0);
            for (int offIndex = eventIndex + 1; offIndex < sequence->getNumEvents(); ++offIndex)
            {
                const auto& off = sequence->getEventPointer(offIndex)->message;
                if (!consumedNoteOffs[(size_t) offIndex]
                    && (off.isNoteOff() || (off.isNoteOn() && off.getVelocity() == 0))
                    && off.getNoteNumber() == message.getNoteNumber()
                    && off.getChannel() == message.getChannel())
                {
                    endTime = off.getTimeStamp();
                    consumedNoteOffs[(size_t) offIndex] = true;
                    break;
                }
            }

            const auto startTick = juce::jmax<std::int64_t>(0,
                (std::int64_t) std::llround(message.getTimeStamp() * scale));
            const auto endTick = (std::int64_t) std::llround(endTime * scale);
            model.addNote(selectedTrack, message.getNoteNumber(), startTick,
                juce::jmax<std::int64_t>(60, endTick - startTick), message.getVelocity());
        }
    }

    selectedNote = 0;
    refresh();
}

bool PianoRollComponent::importMidiFileToTracks(const juce::File& file, int firstTrack)
{
    if (firstTrack < 0 || firstTrack >= PianoRollModel::trackCount) return false;
    pushUndo();
    const int imported = model.importMidiFileToTracks(file, firstTrack);
    if (imported <= 0) { undoStates.pop_back(); return false; }
    for (int i = 0; i < imported; ++i)
        if (notesChanged) notesChanged(firstTrack + i);
    selectedTrack = firstTrack;
    selectedNote = 0;
    updateTrackChoices();
    refresh();
    return true;
}

void PianoRollComponent::exportMidi(const juce::File& file)
{
    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(PianoRollModel::ticksPerQuarter);
    juce::MidiMessageSequence sequence;

    for (const auto& note : model.getTrackSnapshot(selectedTrack).notes)
    {
        auto on = juce::MidiMessage::noteOn(1, note.key, (juce::uint8) note.velocity);
        auto off = juce::MidiMessage::noteOff(1, note.key);
        on.setTimeStamp((double) note.startTick);
        off.setTimeStamp((double) (note.startTick + note.lengthTicks));
        sequence.addEvent(on);
        sequence.addEvent(off);
    }
    sequence.updateMatchedPairs();
    midiFile.addTrack(sequence);

    juce::FileOutputStream output(file);
    if (output.openedOk())
    {
        midiFile.writeTo(output);
        output.flush();
    }
}

bool PianoRollComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& file : files)
        if (file.endsWithIgnoreCase(".mid") || file.endsWithIgnoreCase(".midi"))
            return true;
    return false;
}

void PianoRollComponent::filesDropped(const juce::StringArray& files, int, int)
{
    if (!files.isEmpty())
        importMidi(juce::File(files[0]));
}
}void PianoRollComponent::exportMidi(const juce::File& file)
{
    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(PianoRollModel::ticksPerQuarter);
    juce::MidiMessageSequence sequence;

    for (const auto& note : model.getTrackSnapshot(selectedTrack).notes)
    {
        auto on = juce::MidiMessage::noteOn(1, note.key, (juce::uint8) note.velocity);
        auto off = juce::MidiMessage::noteOff(1, note.key);
        on.setTimeStamp((double) note.startTick);
        off.setTimeStamp((double) (note.startTick + note.lengthTicks));
        sequence.addEvent(on);
        sequence.addEvent(off);
    }
    sequence.updateMatchedPairs();
    midiFile.addTrack(sequence);

    juce::FileOutputStream output(file);
    if (output.openedOk())
    {
        midiFile.writeTo(output);
        output.flush();
    }
}

bool PianoRollComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& file : files)
        if (file.endsWithIgnoreCase(".mid") || file.endsWithIgnoreCase(".midi"))
            return true;
    return false;
}

void PianoRollComponent::filesDropped(const juce::StringArray& files, int, int)
{
    if (!files.isEmpty())
        importMidi(juce::File(files[0]));
}
}
