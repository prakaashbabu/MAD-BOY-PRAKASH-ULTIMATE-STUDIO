#include "FITrackOffice.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace mbp::fi
{
namespace
{
juce::String operationName(FITrackOffice::Operation operation)
{
    return operation == FITrackOffice::Operation::Recreate ? "RECREATE" : "REGENERATE";
}

bool isReadableMidiFile(const juce::File& file)
{
    if (!file.existsAsFile() || !(file.hasFileExtension(".mid") || file.hasFileExtension(".midi")))
        return false;
    auto input = file.createInputStream();
    if (input == nullptr) return false;
    juce::MidiFile midi;
    return midi.readFrom(*input) && midi.getNumTracks() > 0;
}
}

FITrackOffice::FITrackOffice(office::Boss2IntelligentCore& core) : boss2(core)
{
    auto& percussion = tracks[0];
    percussion.id = 0;
    percussion.name = "Percussion";
    percussion.instrumentLabel = "Select percussion instrument in FL Studio";
    percussion.midiChannel = 10;
    percussion.active = true;
    percussion.percussion = true;

    for (int i = 0; i < percussionPadCount; ++i)
    {
        auto& pad = pads[static_cast<size_t>(i)];
        pad.layer = i < 10 ? PadLayer::Low : (i < 20 ? PadLayer::Mid
            : (i < 30 ? PadLayer::High : PadLayer::FX));
        pad.stepMask = static_cast<std::uint16_t>(1u << (i % 16));
    }
}

FITrackOffice::PadLayer FITrackOffice::layerForPadIndex(int index) noexcept
{
    if (index < 0 || index >= percussionPadCount) return PadLayer::FX;
    return index < 10 ? PadLayer::Low : (index < 20 ? PadLayer::Mid
        : (index < 30 ? PadLayer::High : PadLayer::FX));
}

bool FITrackOffice::selectPercussionPad(int index) noexcept
{
    if (index < 0 || index >= percussionPadCount) return false;
    selectedPad = index;
    return true;
}

bool FITrackOffice::isValidTrack(int id) const noexcept
{
    return id >= 0 && id < maximumTracks && tracks[static_cast<size_t>(id)].active;
}

const FITrackOffice::Track& FITrackOffice::getTrack(int id) const noexcept
{
    static const Track invalid {};
    return isValidTrack(id) ? tracks[static_cast<size_t>(id)] : invalid;
}

int FITrackOffice::activeTrackCount() const noexcept
{
    return static_cast<int>(std::count_if(tracks.begin(), tracks.end(),
        [](const Track& track) { return track.active; }));
}

int FITrackOffice::totalSlotCount() const noexcept
{
    return activeTrackCount() + (reference == ReferenceMode::ExternalMidi ? 1 : 0);
}

int FITrackOffice::compositionTrackCount() const noexcept
{
    return activeTrackCount() - (isValidTrack(0) && tracks[0].percussion ? 1 : 0);
}

int FITrackOffice::createTrack(const juce::String& name, int midiChannel)
{
    if (name.trim().isEmpty() || totalSlotCount() >= maximumTracks)
        return -1;
    for (int i = 1; i < maximumTracks; ++i)
    {
        auto& track = tracks[static_cast<size_t>(i)];
        if (track.active)
            continue;
        track = {};
        track.id = i;
        track.name = name.trim().substring(0, 64);
        track.instrumentLabel = "Assign in FL Studio";
        track.midiChannel = juce::jlimit(1, 16, midiChannel);
        track.active = true;
        history[static_cast<size_t>(i)].clear();
        Track previous; previous.id = i;
        history[static_cast<size_t>(i)].push_back(std::move(previous));
        return i;
    }
    return -1;
}

int FITrackOffice::duplicateTrack(int id)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].percussion
        || totalSlotCount() >= maximumTracks)
        return -1;
    for (int i = 1; i < maximumTracks; ++i)
    {
        if (tracks[static_cast<size_t>(i)].active)
            continue;
        auto copy = tracks[static_cast<size_t>(id)];
        copy.id = i;
        copy.name += " Copy";
        copy.name = copy.name.substring(0, 64);
        copy.locked = false;
        tracks[static_cast<size_t>(i)] = std::move(copy);
        history[static_cast<size_t>(i)].clear();
        Track previous; previous.id = i;
        history[static_cast<size_t>(i)].push_back(std::move(previous));
        return i;
    }
    return -1;
}

bool FITrackOffice::replaceTrack(int targetId, int sourceId)
{
    if (!isValidTrack(targetId) || !isValidTrack(sourceId)
        || targetId == sourceId || tracks[static_cast<size_t>(targetId)].locked
        || tracks[static_cast<size_t>(targetId)].percussion
        || tracks[static_cast<size_t>(sourceId)].percussion)
        return false;
    pushHistory(targetId);
    const auto oldId = targetId;
    auto replacement = tracks[static_cast<size_t>(sourceId)];
    replacement.id = oldId;
    replacement.name = tracks[static_cast<size_t>(targetId)].name;
    tracks[static_cast<size_t>(targetId)] = std::move(replacement);
    return true;
}

bool FITrackOffice::setTrackMute(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].muted = value;
    return true;
}

bool FITrackOffice::setTrackSolo(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].solo = value;
    return true;
}

bool FITrackOffice::setTrackLock(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].locked = value;
    return true;
}

bool FITrackOffice::setTrackRouting(int id, int channel, const juce::String& instrument)
{
    if (!isValidTrack(id) || instrument.trim().isEmpty())
        return false;
    auto& track = tracks[static_cast<size_t>(id)];
    track.midiChannel = juce::jlimit(1, 16, channel);
    track.instrumentLabel = instrument.trim().substring(0, 128);
    return true;
}

bool FITrackOffice::setTrackVolumePan(int id, float volume, float pan) noexcept
{
    if (!isValidTrack(id) || !std::isfinite(volume) || !std::isfinite(pan))
        return false;
    auto& track = tracks[static_cast<size_t>(id)];
    track.volume = juce::jlimit(0.0f, 1.0f, volume);
    track.pan = juce::jlimit(-1.0f, 1.0f, pan);
    return true;
}

juce::String FITrackOffice::requestTrackWork(int id, Operation operation,
                                             const juce::String& additional)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].percussion
        || tracks[static_cast<size_t>(id)].locked)
        return {};
    const auto& track = tracks[static_cast<size_t>(id)];
    juce::String instructions;
    instructions << "FI TRACK REQUEST: " << operationName(operation) << "\n"
                 << "Track ID: " << id << "\nTrack: " << track.name << "\n"
                 << "Percussion track: " << (track.percussion ? "yes" : "no") << "\n"
                 << "MIDI channel: " << track.midiChannel << "\n"
                 << "Reference: " << referenceDescription() << "\n"
                 << "Existing note events: " << static_cast<int>(track.notes.size()) << "\n"
                 << "Preserve the track role, reference alignment and all BOSS-2 music rules. "
                 << "Return a proposed plan; do not overwrite the current track until BOSS-2 approves it.\n"
                 << additional.substring(0, 2000);
    const auto taskId = boss2.delegateTask(office::MemberId::Boss1Composer,
        "FI " + operationName(operation) + " — " + track.name, instructions,
        office::TaskPriority::High);
    if (taskId.isNotEmpty())
        requests.push_back({ taskId, id, operation });
    return taskId;
}

bool FITrackOffice::validateNotes(const std::vector<NoteEvent>& notes) noexcept
{
    if (notes.empty() || notes.size() > 100000)
        return false;
    for (const auto& note : notes)
        if (note.note < 0 || note.note > 127 || note.velocity < 1 || note.velocity > 127
            || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
            || note.startBeat < 0.0 || note.lengthBeats <= 0.0)
            return false;
    return true;
}

void FITrackOffice::pushHistory(int id)
{
    if (!isValidTrack(id)) return;
    auto& versions = history[static_cast<size_t>(id)];
    versions.push_back(tracks[static_cast<size_t>(id)]);
    if (static_cast<int>(versions.size()) > maximumHistory)
        versions.erase(versions.begin());
}

bool FITrackOffice::setTrackNotes(int id, const std::vector<NoteEvent>& notes)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].percussion
        || tracks[static_cast<size_t>(id)].locked || notes.size() > 100000
        || (!notes.empty() && !validateNotes(notes)))
        return false;
    pushHistory(id);
    tracks[static_cast<size_t>(id)].notes = notes;
    return true;
}

void FITrackOffice::pushPercussionHistory()
{
    percussionHistory.push_back(pads);
    if (static_cast<int>(percussionHistory.size()) > maximumHistory)
        percussionHistory.erase(percussionHistory.begin());
}

juce::String FITrackOffice::requestPercussionWork(Operation operation, const juce::String& additional)
{
    if (!isValidTrack(0) || !tracks[0].percussion || tracks[0].locked)
        return {};
    juce::String detail;
    detail << "PERCUSSION ARRANGER: exactly 40 pads in four fixed 10-pad layers.\n"
           << "LOW: pads 1-10; MID: pads 11-20; HIGH: pads 21-30; FX: pads 31-40.\n"
           << "Treat percussion as its own selectable, independently regenerable/re-creatable track. "
           << "Do not include it in ALL TRACKS composition operations. Preserve locked pads exactly.\n"
           << "Current pad states follow as index:layer:enabled:velocity:stepMask:locked.\n";
    for (int i = 0; i < percussionPadCount; ++i)
    {
        const auto& p = pads[static_cast<size_t>(i)];
        detail << (i + 1) << ':' << static_cast<int>(p.layer) << ':' << (p.enabled ? 1 : 0)
               << ':' << p.velocity << ':' << static_cast<int>(p.stepMask) << ':' << (p.locked ? 1 : 0) << '\n';
    }
    detail << additional.substring(0, 2000);
    const auto taskId = boss2.delegateTask(office::MemberId::Boss1Composer,
        "FI " + operationName(operation) + " — Percussion 40-Pad Arranger",
        detail, office::TaskPriority::High);
    if (taskId.isNotEmpty())
        requests.push_back({ taskId, 0, operation });
    return taskId;
}

bool FITrackOffice::applyApprovedPercussionResult(const juce::String& taskId,
    const std::array<Pad, percussionPadCount>& proposed)
{
    const auto request = std::find_if(requests.begin(), requests.end(),
        [&taskId](const WorkRequest& item) { return item.taskId == taskId && item.trackId == 0; });
    const auto* task = boss2.findTask(taskId);
    if (request == requests.end() || task == nullptr
        || task->assignee != office::MemberId::Boss1Composer
        || task->status != office::TaskStatus::Approved || tracks[0].locked)
        return false;
    auto validated = proposed;
    for (int i = 0; i < percussionPadCount; ++i)
    {
        auto& p = validated[static_cast<size_t>(i)];
        if (pads[static_cast<size_t>(i)].locked)
        {
            p = pads[static_cast<size_t>(i)];
            continue;
        }
        if (p.velocity < 1 || p.velocity > 127)
            return false;
        p.layer = layerForPadIndex(i);
    }
    pushPercussionHistory();
    pads = std::move(validated);
    requests.erase(request);
    return true;
}

bool FITrackOffice::undoPercussion()
{
    if (tracks[0].locked || percussionHistory.empty()) return false;
    pads = percussionHistory.back();
    percussionHistory.pop_back();
    return true;
}

bool FITrackOffice::applyApprovedResult(const juce::String& taskId,
                                        const std::vector<NoteEvent>& notes)
{
    const auto request = std::find_if(requests.begin(), requests.end(),
        [&taskId](const WorkRequest& item) { return item.taskId == taskId; });
    if (request == requests.end() || !isValidTrack(request->trackId)
        || tracks[static_cast<size_t>(request->trackId)].percussion
        || tracks[static_cast<size_t>(request->trackId)].locked || !validateNotes(notes))
        return false;
    const auto* task = boss2.findTask(taskId);
    if (task == nullptr || task->assignee != office::MemberId::Boss1Composer
        || task->status != office::TaskStatus::Approved)
        return false;

    pushHistory(request->trackId);
    tracks[static_cast<size_t>(request->trackId)].notes = notes;
    requests.erase(request);
    return true;
}

bool FITrackOffice::rejectResult(const juce::String& taskId, const juce::String& reason)
{
    if (reason.trim().isEmpty()) return false;
    const auto request = std::find_if(requests.begin(), requests.end(),
        [&taskId](const WorkRequest& item) { return item.taskId == taskId; });
    if (request == requests.end()) return false;
    const auto* task = boss2.findTask(taskId);
    if (task == nullptr)
        return false;
    if (task->status != office::TaskStatus::Failed
        && !boss2.markTaskFailed(taskId, reason))
        return false;
    requests.erase(request);
    return true;
}

bool FITrackOffice::undoTrack(int id)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].locked)
        return false;
    auto& versions = history[static_cast<size_t>(id)];
    if (versions.empty()) return false;
    tracks[static_cast<size_t>(id)] = versions.back();
    versions.pop_back();
    return true;
}

int FITrackOffice::historyDepth(int id) const noexcept
{
    return isValidTrack(id) ? static_cast<int>(history[static_cast<size_t>(id)].size()) : 0;
}

bool FITrackOffice::setExternalMidiReference(const juce::File& file)
{
    const bool alreadyReserved = reference == ReferenceMode::ExternalMidi;
    if (!isReadableMidiFile(file)
        || (!alreadyReserved && activeTrackCount() >= maximumTracks))
    {
        useVocalMainMelodyReference();
        return false;
    }
    externalMidiPath = file.getFullPathName();
    reference = ReferenceMode::ExternalMidi;
    return true;
}

void FITrackOffice::useVocalMainMelodyReference() noexcept
{
    externalMidiPath.clear();
    reference = ReferenceMode::VocalMainMelody;
}

juce::String FITrackOffice::referenceDescription() const
{
    if (reference == ReferenceMode::ExternalMidi)
        return "External MIDI: " + externalMidiPath;
    if (reference == ReferenceMode::VocalMainMelody)
        return "Vocal/Main Melody";
    return "No reference selected";
}

const FITrackOffice::Pad& FITrackOffice::getPercussionPad(int index) const noexcept
{
    static const Pad invalid { false, true, 0, 0, PadLayer::FX };
    return index >= 0 && index < percussionPadCount
        ? pads[static_cast<size_t>(index)] : invalid;
}

bool FITrackOffice::setPercussionPad(int index, const Pad& value) noexcept
{
    if (index < 0 || index >= percussionPadCount)
        return false;
    auto& pad = pads[static_cast<size_t>(index)];
    if (pad.locked) return false;
    pushPercussionHistory();
    pad.enabled = value.enabled;
    pad.velocity = juce::jlimit(1, 127, value.velocity);
    pad.stepMask = value.stepMask;
    pad.layer = layerForPadIndex(index);
    pad.locked = value.locked;
    return true;
}

bool FITrackOffice::setPercussionPadLock(int index, bool locked) noexcept
{
    if (index < 0 || index >= percussionPadCount)
        return false;
    pads[static_cast<size_t>(index)].locked = locked;
    return true;
}

void FITrackOffice::saveToConfig(ConfigService& config) const
{
    auto* root = new juce::DynamicObject();
    root->setProperty("referenceMode", static_cast<int>(reference));
    root->setProperty("externalMidiPath", externalMidiPath);
    juce::Array<juce::var> trackArray;
    for (const auto& track : tracks)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("id", track.id);
        item->setProperty("name", track.name);
        item->setProperty("instrument", track.instrumentLabel);
        item->setProperty("channel", track.midiChannel);
        item->setProperty("active", track.active);
        item->setProperty("percussion", track.percussion);
        item->setProperty("muted", track.muted);
        item->setProperty("solo", track.solo);
        item->setProperty("locked", track.locked);
        item->setProperty("volume", track.volume);
        item->setProperty("pan", track.pan);
        juce::Array<juce::var> notes;
        for (const auto& note : track.notes)
        {
            auto* n = new juce::DynamicObject();
            n->setProperty("note", note.note); n->setProperty("velocity", note.velocity);
            n->setProperty("start", note.startBeat); n->setProperty("length", note.lengthBeats);
            notes.add(juce::var(n));
        }
        item->setProperty("notes", notes);
        trackArray.add(juce::var(item));
    }
    root->setProperty("tracks", trackArray);
    juce::Array<juce::var> padArray;
    for (const auto& pad : pads)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("enabled", pad.enabled); item->setProperty("locked", pad.locked);
        item->setProperty("velocity", pad.velocity); item->setProperty("mask", static_cast<int>(pad.stepMask));
        item->setProperty("layer", static_cast<int>(pad.layer));
        padArray.add(juce::var(item));
    }
    root->setProperty("pads", padArray);
    config.setString("fi.office.state", juce::JSON::toString(juce::var(root), false));
}

bool FITrackOffice::loadFromConfig(const ConfigService& config)
{
    const auto parsed = juce::JSON::parse(config.getString("fi.office.state"));
    if (!parsed.isObject()) return false;
    const auto trackArray = parsed.getProperty("tracks", {});
    const auto padArray = parsed.getProperty("pads", {});
    if (!trackArray.isArray() || trackArray.getArray()->size() != maximumTracks
        || !padArray.isArray() || padArray.getArray()->size() != percussionPadCount)
        return false;
    std::array<Track, maximumTracks> loadedTracks {};
    for (int i = 0; i < maximumTracks; ++i)
    {
        const auto item = (*trackArray.getArray())[i];
        Track track;
        track.id = static_cast<int>(item.getProperty("id", -1));
        track.name = item.getProperty("name", {}).toString();
        track.instrumentLabel = item.getProperty("instrument", {}).toString();
        track.midiChannel = juce::jlimit(1, 16, static_cast<int>(item.getProperty("channel", 1)));
        track.active = static_cast<bool>(item.getProperty("active", false));
        track.percussion = static_cast<bool>(item.getProperty("percussion", false));
        track.muted = static_cast<bool>(item.getProperty("muted", false));
        track.solo = static_cast<bool>(item.getProperty("solo", false));
        track.locked = static_cast<bool>(item.getProperty("locked", false));
        track.volume = juce::jlimit(0.0f, 1.0f, static_cast<float>(item.getProperty("volume", 0.8)));
        track.pan = juce::jlimit(-1.0f, 1.0f, static_cast<float>(item.getProperty("pan", 0.0)));
        if (track.id != i || (track.active && track.name.isEmpty())) return false;
        const auto noteArray = item.getProperty("notes", {});
        if (!noteArray.isArray() || noteArray.getArray()->size() > 100000) return false;
        for (const auto& n : *noteArray.getArray())
            track.notes.push_back({ static_cast<int>(n.getProperty("note", 60)),
                static_cast<int>(n.getProperty("velocity", 96)),
                static_cast<double>(n.getProperty("start", 0.0)),
                static_cast<double>(n.getProperty("length", 1.0)) });
        if (!track.notes.empty() && !validateNotes(track.notes)) return false;
        loadedTracks[static_cast<size_t>(i)] = std::move(track);
    }
    std::array<Pad, percussionPadCount> loadedPads {};
    for (int i = 0; i < percussionPadCount; ++i)
    {
        const auto item = (*padArray.getArray())[i];
        const int layer = static_cast<int>(item.getProperty("layer", 0));
        if (layer < 0 || layer > 3 || layer != static_cast<int>(layerForPadIndex(i))) return false;
        loadedPads[static_cast<size_t>(i)] = {
            static_cast<bool>(item.getProperty("enabled", true)),
            static_cast<bool>(item.getProperty("locked", false)),
            juce::jlimit(1, 127, static_cast<int>(item.getProperty("velocity", 96))),
            static_cast<std::uint16_t>(static_cast<int>(item.getProperty("mask", 0x1111))),
            static_cast<PadLayer>(layer) };
    }
    const int mode = static_cast<int>(parsed.getProperty("referenceMode", 2));
    if (mode < 0 || mode > 2) return false;
    if (!loadedTracks[0].active || !loadedTracks[0].percussion) return false;
    const int activeCount = static_cast<int>(std::count_if(loadedTracks.begin(), loadedTracks.end(),
        [](const Track& track) { return track.active; }));
    if (activeCount + (mode == static_cast<int>(ReferenceMode::ExternalMidi) ? 1 : 0) > maximumTracks)
        return false;
    for (int i = 1; i < maximumTracks; ++i)
        if (loadedTracks[static_cast<size_t>(i)].active && loadedTracks[static_cast<size_t>(i)].percussion)
            return false;
    tracks = std::move(loadedTracks);
    pads = std::move(loadedPads);
    reference = static_cast<ReferenceMode>(mode);
    externalMidiPath = parsed.getProperty("externalMidiPath", {}).toString();
    if (reference == ReferenceMode::ExternalMidi && !isReadableMidiFile(juce::File(externalMidiPath)))
        useVocalMainMelodyReference();
    for (auto& versions : history) versions.clear();
    percussionHistory.clear();
    selectedPad = 0;
    requests.clear();
    return isValidTrack(0) && tracks[0].percussion;
}
}
