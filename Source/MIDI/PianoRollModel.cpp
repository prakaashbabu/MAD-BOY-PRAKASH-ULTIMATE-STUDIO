#include "PianoRollModel.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace mbp
{
namespace
{
const std::array<const char*, PianoRollModel::trackCount> defaultNames {
    "Bassline", "Pluck", "Synth Lead", "Pad / Chords", "Keys",
    "Piano", "Strings", "Vocal Melody", "Lead 2", "Bass 2",
    "Arpeggio", "Texture", "Counter Melody", "Brass", "Flute",
    "Oud / Sitar", "Bell", "Drone", "FX Melody", "User Track"
};

juce::String noteType() { return "NOTE"; }
}

bool PianoRollModel::Note::isValid() const noexcept
{
    return id != 0 && key >= 0 && key <= 127 && startTick >= 0
        && lengthTicks > 0 && velocity >= 1 && velocity <= 127;
}

PianoRollModel::PianoRollModel()
{
    for (int i = 0; i < trackCount; ++i)
    {
        tracks[static_cast<size_t>(i)].name = defaultNames[static_cast<size_t>(i)];
        tracks[static_cast<size_t>(i)].midiChannel = i + 1;
    }
}

bool PianoRollModel::validTrack(int index) noexcept
{
    return index >= 0 && index < trackCount;
}

const PianoRollModel::Track& PianoRollModel::getTrack(int index) const noexcept
{
    static const Track empty {};
    return validTrack(index) ? tracks[static_cast<size_t>(index)] : empty;
}

PianoRollModel::Track PianoRollModel::getTrackSnapshot(int index) const
{
    return getTrack(index);
}

bool PianoRollModel::setTrackName(int index, const juce::String& name)
{
    if (!validTrack(index) || name.trim().isEmpty())
        return false;
    tracks[static_cast<size_t>(index)].name = name.substring(0, 96).trim();
    return true;
}

bool PianoRollModel::setTrackMuted(int index, bool muted)
{
    if (!validTrack(index)) return false;
    tracks[static_cast<size_t>(index)].muted = muted;
    return true;
}

bool PianoRollModel::setTrackSolo(int index, bool solo)
{
    if (!validTrack(index)) return false;
    tracks[static_cast<size_t>(index)].solo = solo;
    return true;
}

int PianoRollModel::importMidiFileToTracks(const juce::File& file, int firstTrack)
{
    if (!file.existsAsFile() || firstTrack < 0 || firstTrack >= trackCount) return 0;
    juce::FileInputStream input(file);
    if (!input.openedOk()) return 0;
    juce::MidiFile midiFile;
    if (!midiFile.readFrom(input) || midiFile.getNumTracks() <= 0) return 0;
    const int timeFormat = midiFile.getTimeFormat();
    const double scale = timeFormat > 0 ? static_cast<double>(ticksPerQuarter) / timeFormat : 1.0;
    if (!std::isfinite(scale) || scale <= 0.0) return 0;
    int imported = 0;
    for (int sourceTrack = 0; sourceTrack < midiFile.getNumTracks(); ++sourceTrack)
    {
        auto* sequence = midiFile.getTrack(sourceTrack);
        if (sequence == nullptr) continue;
        bool hasNotes = false;
        for (int i = 0; i < sequence->getNumEvents(); ++i)
            if (sequence->getEventPointer(i)->message.isNoteOn()) { hasNotes = true; break; }
        if (!hasNotes) continue;
        if (firstTrack + imported >= trackCount) break;
        const int destination = firstTrack + imported++;
        clearTrack(destination);
        std::vector<bool> consumed(static_cast<size_t>(sequence->getNumEvents()), false);
        for (int i = 0; i < sequence->getNumEvents(); ++i)
        {
            const auto& on = sequence->getEventPointer(i)->message;
            if (!on.isNoteOn()) continue;
            double end = on.getTimeStamp() + (timeFormat > 0 ? timeFormat * 0.5 : 480.0);
            for (int j = i + 1; j < sequence->getNumEvents(); ++j)
            {
                const auto& off = sequence->getEventPointer(j)->message;
                if (!consumed[static_cast<size_t>(j)]
                    && (off.isNoteOff() || (off.isNoteOn() && off.getVelocity() == 0))
                    && off.getNoteNumber() == on.getNoteNumber() && off.getChannel() == on.getChannel())
                { end = off.getTimeStamp(); consumed[static_cast<size_t>(j)] = true; break; }
            }
            const auto startTick = juce::jmax<std::int64_t>(0,
                static_cast<std::int64_t>(std::llround(on.getTimeStamp() * scale)));
            const auto endTick = static_cast<std::int64_t>(std::llround(end * scale));
            addNote(destination, on.getNoteNumber(), startTick,
                juce::jmax<std::int64_t>(60, endTick - startTick), on.getVelocity());
        }
    }
    return imported;
}

std::uint64_t PianoRollModel::addNote(int track, int key, std::int64_t startTick,
                                      std::int64_t lengthTicks, int velocity)
{
    if (!validTrack(track)) return 0;
    Note note;
    note.id = nextNoteId++;
    note.key = juce::jlimit(0, 127, key);
    note.startTick = juce::jmax<std::int64_t>(0, startTick);
    note.lengthTicks = juce::jmax<std::int64_t>(1, lengthTicks);
    note.velocity = juce::jlimit(1, 127, velocity);
    tracks[static_cast<size_t>(track)].notes.push_back(note);
    return note.id;
}

bool PianoRollModel::moveNote(int track, std::uint64_t noteId,
                              std::int64_t newStartTick, int newKey)
{
    if (!validTrack(track)) return false;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    const auto it = std::find_if(notes.begin(), notes.end(),
        [noteId](const Note& n) { return n.id == noteId; });
    if (it == notes.end()) return false;
    it->startTick = juce::jmax<std::int64_t>(0, newStartTick);
    it->key = juce::jlimit(0, 127, newKey);
    return true;
}

bool PianoRollModel::resizeNote(int track, std::uint64_t noteId,
                                std::int64_t newLengthTicks)
{
    if (!validTrack(track)) return false;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    const auto it = std::find_if(notes.begin(), notes.end(),
        [noteId](const Note& n) { return n.id == noteId; });
    if (it == notes.end()) return false;
    it->lengthTicks = juce::jmax<std::int64_t>(1, newLengthTicks);
    return true;
}

bool PianoRollModel::setNoteVelocity(int track, std::uint64_t noteId, int velocity)
{
    if (!validTrack(track)) return false;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    const auto it = std::find_if(notes.begin(), notes.end(),
        [noteId](const Note& note) { return note.id == noteId; });
    if (it == notes.end()) return false;
    it->velocity = juce::jlimit(1, 127, velocity);
    return true;
}

bool PianoRollModel::deleteNote(int track, std::uint64_t noteId)
{
    if (!validTrack(track)) return false;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    const auto oldSize = notes.size();
    notes.erase(std::remove_if(notes.begin(), notes.end(),
        [noteId](const Note& n) { return n.id == noteId; }), notes.end());
    return notes.size() != oldSize;
}

void PianoRollModel::clearTrack(int track)
{
    if (validTrack(track)) tracks[static_cast<size_t>(track)].notes.clear();
}

std::int64_t PianoRollModel::quantized(std::int64_t tick, std::int64_t grid) noexcept
{
    if (grid <= 0) return tick;
    return static_cast<std::int64_t>(std::llround(static_cast<double>(tick) /
                                                  static_cast<double>(grid))) * grid;
}

int PianoRollModel::quantizeTrack(int track, std::int64_t gridTicks, float strength)
{
    if (!validTrack(track) || gridTicks <= 0) return 0;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    const auto amount = juce::jlimit(0.0f, 1.0f, strength);
    for (auto& note : notes)
    {
        const auto target = quantized(note.startTick, gridTicks);
        note.startTick = juce::jmax<std::int64_t>(0, note.startTick
            + static_cast<std::int64_t>(std::llround((target - note.startTick) * amount)));
    }
    return static_cast<int>(notes.size());
}

int PianoRollModel::transposeTrack(int track, int semitones)
{
    if (!validTrack(track)) return 0;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    for (auto& note : notes) note.key = juce::jlimit(0, 127, note.key + semitones);
    return static_cast<int>(notes.size());
}

int PianoRollModel::humanizeTrack(int track, std::uint32_t seed,
                                  int timingRangeTicks, int velocityRange)
{
    if (!validTrack(track)) return 0;
    auto& notes = tracks[static_cast<size_t>(track)].notes;
    juce::Random random(static_cast<juce::int64>(seed));
    const int timing = juce::jlimit(0, 480, timingRangeTicks);
    const int velocity = juce::jlimit(0, 48, velocityRange);
    for (auto& note : notes)
    {
        if (timing > 0)
            note.startTick = juce::jmax<std::int64_t>(0, note.startTick
                + random.nextInt(juce::Range<int>(-timing, timing + 1)));
        if (velocity > 0)
            note.velocity = juce::jlimit(1, 127, note.velocity
                + random.nextInt(juce::Range<int>(-velocity, velocity + 1)));
    }
    return static_cast<int>(notes.size());
}

juce::ValueTree PianoRollModel::toValueTree() const
{
    juce::ValueTree root("PIANO_ROLL");
    root.setProperty("version", 1, nullptr);
    root.setProperty("nextNoteId", static_cast<juce::int64>(nextNoteId), nullptr);
    for (int i = 0; i < trackCount; ++i)
    {
        const auto& track = tracks[static_cast<size_t>(i)];
        juce::ValueTree trackNode("TRACK");
        trackNode.setProperty("index", i, nullptr);
        trackNode.setProperty("name", track.name, nullptr);
        trackNode.setProperty("channel", track.midiChannel, nullptr);
        trackNode.setProperty("muted", track.muted, nullptr);
        trackNode.setProperty("solo", track.solo, nullptr);
        for (const auto& note : track.notes)
        {
            juce::ValueTree noteNode(noteType());
            noteNode.setProperty("id", static_cast<juce::int64>(note.id), nullptr);
            noteNode.setProperty("key", note.key, nullptr);
            noteNode.setProperty("start", static_cast<juce::int64>(note.startTick), nullptr);
            noteNode.setProperty("length", static_cast<juce::int64>(note.lengthTicks), nullptr);
            noteNode.setProperty("velocity", note.velocity, nullptr);
            noteNode.setProperty("pan", note.pan, nullptr);
            noteNode.setProperty("release", note.release, nullptr);
            noteNode.setProperty("modulation", note.modulation, nullptr);
            noteNode.setProperty("expression", note.expression, nullptr);
            noteNode.setProperty("pitchBend", note.pitchBend, nullptr);
            trackNode.addChild(noteNode, -1, nullptr);
        }
        root.addChild(trackNode, -1, nullptr);
    }
    return root;
}

bool PianoRollModel::fromValueTree(const juce::ValueTree& state)
{
    if (!state.isValid() || !state.hasType("PIANO_ROLL")
        || static_cast<int>(state.getProperty("version", 0)) != 1)
        return false;

    std::array<Track, trackCount> restored;
    std::array<bool, trackCount> seenTracks {};
    std::vector<std::uint64_t> seenNoteIds;
    for (int i = 0; i < trackCount; ++i)
    {
        restored[static_cast<size_t>(i)].name = defaultNames[static_cast<size_t>(i)];
        restored[static_cast<size_t>(i)].midiChannel = i + 1;
    }

    for (int child = 0; child < state.getNumChildren(); ++child)
    {
        const auto trackNode = state.getChild(child);
        if (!trackNode.hasType("TRACK")) continue;
        const int index = static_cast<int>(trackNode.getProperty("index", -1));
        if (!validTrack(index)) continue;
        if (seenTracks[static_cast<size_t>(index)]) return false;
        seenTracks[static_cast<size_t>(index)] = true;
        auto& track = restored[static_cast<size_t>(index)];
        track.name = trackNode.getProperty("name", track.name).toString().substring(0, 96);
        track.midiChannel = index + 1;
        track.muted = static_cast<bool>(trackNode.getProperty("muted", false));
        track.solo = static_cast<bool>(trackNode.getProperty("solo", false));
        for (int n = 0; n < trackNode.getNumChildren(); ++n)
        {
            const auto node = trackNode.getChild(n);
            if (!node.hasType("NOTE")) continue;
            Note note;
            note.id = static_cast<std::uint64_t>(static_cast<juce::int64>(node.getProperty("id", 0)));
            note.key = static_cast<int>(node.getProperty("key", 60));
            note.startTick = static_cast<juce::int64>(node.getProperty("start", 0));
            note.lengthTicks = static_cast<juce::int64>(node.getProperty("length", 1));
            note.velocity = static_cast<int>(node.getProperty("velocity", defaultVelocity));
            note.pan = static_cast<int>(node.getProperty("pan", 0));
            note.release = static_cast<int>(node.getProperty("release", 64));
            note.modulation = static_cast<int>(node.getProperty("modulation", 0));
            note.expression = static_cast<int>(node.getProperty("expression", 127));
            note.pitchBend = static_cast<int>(node.getProperty("pitchBend", 0));
            if (!note.isValid()) continue;
            if (std::find(seenNoteIds.begin(), seenNoteIds.end(), note.id) != seenNoteIds.end()) return false;
            seenNoteIds.push_back(note.id);
            track.notes.push_back(note);
        }
    }
    tracks = std::move(restored);
    nextNoteId = static_cast<std::uint64_t>(juce::jmax<juce::int64>(1,
        static_cast<juce::int64>(state.getProperty("nextNoteId", 1))));
    for (const auto& track : tracks)
        for (const auto& note : track.notes)
            nextNoteId = juce::jmax(nextNoteId, note.id + 1);
    return true;
}
}
