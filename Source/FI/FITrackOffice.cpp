#include "FITrackOffice.h"
#include "../Office/Boss2IntelligentCore.h"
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
}

FITrackOffice::FITrackOffice(office::Boss2IntelligentCore& core) : boss2(core)
{
    // Composition slots are independent from the dedicated 40-pad percussion area.
    for (int i = 0; i < percussionPadCount; ++i)
    {
        auto& pad = pads[static_cast<size_t>(i)];
        pad.enabled = false; // Pads are opt-in; an empty project must not emit forty simultaneous drum notes.
        pad.layer = i < 10 ? PadLayer::Low : (i < 20 ? PadLayer::Mid
            : (i < 30 ? PadLayer::High : PadLayer::FX));
        pad.stepMask = static_cast<std::uint16_t>(1u << (i % 16));
    }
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

void FITrackOffice::storeActiveSectionNotes()
{
    for (int i = 0; i < maximumTracks; ++i)
        sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(i)] = tracks[static_cast<size_t>(i)].notes;
    sectionInitialized[static_cast<size_t>(activeSection)] = true;
}

bool FITrackOffice::setActiveSection(int section)
{
    if (section < 0 || section >= sectionCount) return false;
    if (section == activeSection) return true;
    const auto previousSections = sectionNotes;
    const auto previousInitialized = sectionInitialized;
    const int previousSection = activeSection;
    const auto previousTracks = tracks;
    storeActiveSectionNotes();
    activeSection = section;
    auto& destination = sectionNotes[static_cast<size_t>(section)];
    if (!sectionInitialized[static_cast<size_t>(section)])
    {
        for (int i = 0; i < maximumTracks; ++i)
            destination[static_cast<size_t>(i)] = tracks[static_cast<size_t>(i)].notes;
        sectionInitialized[static_cast<size_t>(section)] = true;
    }
    for (int i = 0; i < maximumTracks; ++i)
        tracks[static_cast<size_t>(i)].notes = destination[static_cast<size_t>(i)];
    for (int i = 0; i < maximumTracks; ++i)
        if (!publishTrackSnapshot(i))
        {
            tracks = previousTracks;
            sectionNotes = previousSections;
            sectionInitialized = previousInitialized;
            activeSection = previousSection;
            for (int restore = 0; restore < maximumTracks; ++restore) publishTrackSnapshot(restore);
            return false;
        }
    return true;
}

int FITrackOffice::activeTrackCount() const noexcept
{
    return static_cast<int>(std::count_if(tracks.begin(), tracks.end(),
        [](const Track& track) { return track.active; }));
}

bool FITrackOffice::applyApprovedCompositionPlan(const juce::String& approvedTaskId,
                                                    const std::vector<juce::String>& roles)
{
    const auto* task = boss2.findTask(approvedTaskId);
    if (task == nullptr || task->assignee != office::MemberId::Boss1Composer
        || task->status != office::TaskStatus::Approved || approvedTaskId.trim().isEmpty()
        || std::find(consumedApprovalTaskIds.begin(), consumedApprovalTaskIds.end(), approvedTaskId)
            != consumedApprovalTaskIds.end()
        || roles.empty() || roles.size() > static_cast<size_t>(availableCompositionTrackCapacity()))
        return false;

    // The caller cannot substitute a different layout after BOSS-2 approval.
    // Require exactly one explicit role declaration in the approved report.
    juce::StringArray reportLines;
    reportLines.addLines(task->latestReport);
    juce::String approvedRoleLine;
    int approvedRoleLineCount = 0;
    for (const auto& rawLine : reportLines)
    {
        const auto line = rawLine.trim();
        if (line.startsWith("Proposed roles:"))
        {
            ++approvedRoleLineCount;
            const auto declaration = line.substring(15);
            // The colon must be followed by whitespace; reject glued-on values.
            if (declaration.isEmpty() || declaration[0] != ' ')
                return false;
            approvedRoleLine = declaration.trim();
        }
    }
    if (approvedRoleLineCount != 1 || approvedRoleLine.isEmpty())
        return false;
    juce::StringArray approvedRoles;
    approvedRoles.addTokens(approvedRoleLine, ",", "");
    approvedRoles.trim();
    // addTokens may omit empty tokens; compare against the literal comma count
    // so "Lead,,Drums" and "Lead, ,Drums" cannot be normalized into valid roles.
    int expectedRoleCount = 1;
    for (int i = 0; i < approvedRoleLine.length(); ++i)
        if (approvedRoleLine[i] == ',')
            ++expectedRoleCount;
    if (approvedRoles.size() != expectedRoleCount
        || approvedRoles.size() != static_cast<int>(roles.size()))
        return false;
    for (const auto& approvedRole : approvedRoles)
        if (approvedRole.trim().isEmpty())
            return false;

    // Validate every role before touching project state.
    std::vector<juce::String> validated;
    validated.reserve(roles.size());
    for (const auto& role : roles)
    {
        const auto name = role.trim().substring(0, 64);
        if (name.isEmpty())
            return false;
        for (const auto& previous : validated)
            if (previous.equalsIgnoreCase(name))
                return false;
        validated.push_back(name);
    }
    if (approvedRoles.size() != static_cast<int>(validated.size()))
        return false;
    for (int i = 0; i < approvedRoles.size(); ++i)
        if (!approvedRoles[i].trim().equalsIgnoreCase(validated[static_cast<size_t>(i)]))
            return false;

    const auto desiredCount = static_cast<int>(validated.size());
    // Shrinking across a locked track is rejected rather than silently deleting it.
    for (int i = desiredCount; i < maximumTracks; ++i)
        if (tracks[static_cast<size_t>(i)].active && tracks[static_cast<size_t>(i)].locked)
            return false;

    // Work on a copy first. Only commit after every precondition has passed.
    auto nextTracks = tracks;
    auto nextHistory = history;
    auto nextSections = sectionNotes;
    int nextChannel = 1;
    for (int i = 0; i < desiredCount; ++i)
    {
        auto& track = nextTracks[static_cast<size_t>(i)];
        if (!track.active)
        {
            track = {};
            track.id = i;
            track.active = true;
            track.midiChannel = nextChannel;
            track.instrumentLabel = "Assign in FL Studio";
            // A reused slot is a new musical identity: never inherit notes from
            // an earlier Track in any of the eight song sections.
            for (int section = 0; section < sectionCount; ++section)
            {
                nextSections[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
                nextHistory[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
                Track initial; initial.id = i;
                nextHistory[static_cast<size_t>(section)][static_cast<size_t>(i)].push_back(std::move(initial));
            }
        }
        else if (track.locked)
        {
            // A locked track may retain its content and role only.
            if (!track.name.equalsIgnoreCase(validated[static_cast<size_t>(i)]))
                return false;
        }
        track.name = validated[static_cast<size_t>(i)];
        nextChannel = (track.midiChannel % 16) + 1;
    }
    for (int i = desiredCount; i < maximumTracks; ++i)
    {
        nextTracks[static_cast<size_t>(i)] = {};
        nextTracks[static_cast<size_t>(i)].id = i;
        for (int section = 0; section < sectionCount; ++section)
        {
            nextSections[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            nextHistory[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
        }
    }

    const auto previousTracks = tracks;
    const auto previousHistory = history;
    const auto previousSections = sectionNotes;
    const auto previousSectionInitialized = sectionInitialized;
    tracks = std::move(nextTracks);
    history = std::move(nextHistory);
    sectionNotes = std::move(nextSections);
    storeActiveSectionNotes();
    for (int i = 0; i < maximumTracks; ++i)
        if (!publishTrackSnapshot(i))
        {
            tracks = previousTracks;
            history = previousHistory;
            sectionNotes = previousSections;
            sectionInitialized = previousSectionInitialized;
            for (int restore = 0; restore < maximumTracks; ++restore)
                publishTrackSnapshot(restore);
            return false;
        }
    consumedApprovalTaskIds.push_back(approvedTaskId);
    return true;
}

int FITrackOffice::createTrack(const juce::String& name, int midiChannel)
{
    if (name.trim().isEmpty() || activeTrackCount() >= availableCompositionTrackCapacity())
        return -1;
    for (int i = 0; i < maximumTracks; ++i)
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
        const auto previousSections = sectionNotes;
        const auto previousHistory = history;
        for (int section = 0; section < sectionCount; ++section)
        {
            sectionNotes[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            history[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            Track previous; previous.id = i;
            history[static_cast<size_t>(section)][static_cast<size_t>(i)].push_back(std::move(previous));
        }
        if (!publishTrackSnapshot(i))
        {
            track = {};
            track.id = i;
            sectionNotes = previousSections;
            history = previousHistory;
            return -1;
        }
        return i;
    }
    return -1;
}

int FITrackOffice::duplicateTrack(int id)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].percussion
        || activeTrackCount() >= availableCompositionTrackCapacity())
        return -1;
    for (int i = 0; i < maximumTracks; ++i)
    {
        if (tracks[static_cast<size_t>(i)].active)
            continue;
        auto copy = tracks[static_cast<size_t>(id)];
        copy.id = i;
        copy.name += " Copy";
        copy.name = copy.name.substring(0, 64);
        copy.locked = false;
        tracks[static_cast<size_t>(i)] = std::move(copy);
        for (int section = 0; section < sectionCount; ++section)
        {
            // Initialized sections have their own arrangement; uninitialized
            // sections inherit the current arrangement when first visited.
            if (sectionInitialized[static_cast<size_t>(section)])
                sectionNotes[static_cast<size_t>(section)][static_cast<size_t>(i)] =
                    sectionNotes[static_cast<size_t>(section)][static_cast<size_t>(id)];
            else
                sectionNotes[static_cast<size_t>(section)][static_cast<size_t>(i)] =
                    tracks[static_cast<size_t>(i)].notes;
            history[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            Track previous; previous.id = i;
            history[static_cast<size_t>(section)][static_cast<size_t>(i)].push_back(std::move(previous));
        }
        if (!publishTrackSnapshot(i))
        {
            tracks[static_cast<size_t>(i)] = {};
            tracks[static_cast<size_t>(i)].id = i;
            for (int section = 0; section < sectionCount; ++section)
            {
                sectionNotes[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
                history[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            }
            return -1;
        }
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

    const auto previousTrack = tracks[static_cast<size_t>(targetId)];
    const auto previousSections = sectionNotes;
    const auto previousHistory = history;
    auto nextSections = sectionNotes;
    auto nextHistory = history;
    auto nextTrack = tracks[static_cast<size_t>(sourceId)];
    nextTrack.id = targetId;
    nextTrack.name = previousTrack.name;

    for (int section = 0; section < sectionCount; ++section)
    {
        const auto sectionIndex = static_cast<size_t>(section);
        const auto targetIndex = static_cast<size_t>(targetId);
        const auto sourceIndex = static_cast<size_t>(sourceId);
        auto oldVersion = previousTrack;
        oldVersion.notes = section == activeSection
            ? previousTrack.notes : previousSections[sectionIndex][targetIndex];
        auto& versions = nextHistory[sectionIndex][targetIndex];
        versions.push_back(std::move(oldVersion));
        if (static_cast<int>(versions.size()) > maximumHistory)
            versions.erase(versions.begin());

        nextSections[sectionIndex][targetIndex] = sectionInitialized[sectionIndex]
            ? sectionNotes[sectionIndex][sourceIndex]
            : tracks[sourceIndex].notes;
    }

    nextTrack.notes = nextSections[static_cast<size_t>(activeSection)]
                                  [static_cast<size_t>(targetId)];
    tracks[static_cast<size_t>(targetId)] = std::move(nextTrack);
    sectionNotes = std::move(nextSections);
    history = std::move(nextHistory);

    if (publishTrackSnapshot(targetId))
        return true;

    tracks[static_cast<size_t>(targetId)] = previousTrack;
    sectionNotes = previousSections;
    history = previousHistory;
    publishTrackSnapshot(targetId);
    return false;
}

bool FITrackOffice::setTrackMute(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].muted = value;
    publishTrackSnapshot(id);
    return true;
}

bool FITrackOffice::setTrackSolo(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].solo = value;
    publishTrackSnapshot(id);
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
    if (track.locked)
        return false;
    track.midiChannel = juce::jlimit(1, 16, channel);
    track.instrumentLabel = instrument.trim().substring(0, 128);
    publishTrackSnapshot(id);
    return true;
}

bool FITrackOffice::setTrackVolumePan(int id, float volume, float pan) noexcept
{
    if (!isValidTrack(id) || !std::isfinite(volume) || !std::isfinite(pan))
        return false;
    auto& track = tracks[static_cast<size_t>(id)];
    if (track.locked)
        return false;
    track.volume = juce::jlimit(0.0f, 1.0f, volume);
    track.pan = juce::jlimit(-1.0f, 1.0f, pan);
    return true;
}

juce::String FITrackOffice::requestTrackWork(int id, Operation operation,
                                             const juce::String& additional)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].locked)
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

bool FITrackOffice::publishTrackSnapshot(int id) noexcept
{
    if (id < 0 || id >= maximumTracks)
        return false;
    const auto& track = tracks[static_cast<size_t>(id)];
    if (track.notes.size() > FINoteSnapshot::maximumNotesPerTrack)
        return false;

    std::array<FINoteSnapshot::Note, FINoteSnapshot::maximumNotesPerTrack> notes {};
    for (size_t i = 0; i < track.notes.size(); ++i)
    {
        const auto& note = track.notes[i];
        notes[i] = { note.note, note.velocity, note.startBeat, note.lengthBeats };
    }

    return noteSnapshotPublisher.publishTrack(id, notes.data(), track.notes.size(),
        track.midiChannel, track.active, track.muted, track.solo);
}

bool FITrackOffice::validateNotes(const std::vector<NoteEvent>& notes) noexcept
{
    if (notes.empty() || notes.size() > FINoteSnapshot::maximumNotesPerTrack)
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
    auto& versions = history[static_cast<size_t>(activeSection)][static_cast<size_t>(id)];
    versions.push_back(tracks[static_cast<size_t>(id)]);
    if (static_cast<int>(versions.size()) > maximumHistory)
        versions.erase(versions.begin());
}

bool FITrackOffice::setTrackNotes(int id, const std::vector<NoteEvent>& notes)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].locked || notes.size() > FINoteSnapshot::maximumNotesPerTrack || (!notes.empty() && !validateNotes(notes))) return false;
    const auto previousTrack = tracks[static_cast<size_t>(id)];
    const auto previousHistory = history[static_cast<size_t>(activeSection)][static_cast<size_t>(id)];
    pushHistory(id);
    tracks[static_cast<size_t>(id)].notes = notes;
    sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(id)] = notes;
    if (publishTrackSnapshot(id))
        return true;
    tracks[static_cast<size_t>(id)] = previousTrack;
    sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(id)] = previousTrack.notes;
    history[static_cast<size_t>(activeSection)][static_cast<size_t>(id)] = previousHistory;
    publishTrackSnapshot(id);
    return false;
}

bool FITrackOffice::applyApprovedResult(const juce::String& taskId,
                                        const std::vector<NoteEvent>& notes)
{
    const auto request = std::find_if(requests.begin(), requests.end(),
        [&taskId](const WorkRequest& item) { return item.taskId == taskId; });
    if (request == requests.end() || !isValidTrack(request->trackId)
        || tracks[static_cast<size_t>(request->trackId)].locked || !validateNotes(notes))
        return false;
    const auto* task = boss2.findTask(taskId);
    if (task == nullptr || task->assignee != office::MemberId::Boss1Composer
        || task->status != office::TaskStatus::Approved)
        return false;

    const int trackId = request->trackId;
    const auto previousTrack = tracks[static_cast<size_t>(trackId)];
    const auto previousHistory = history[static_cast<size_t>(activeSection)][static_cast<size_t>(trackId)];
    pushHistory(trackId);
    tracks[static_cast<size_t>(trackId)].notes = notes;
    sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(trackId)] = notes;
    if (!publishTrackSnapshot(trackId))
    {
        tracks[static_cast<size_t>(trackId)] = previousTrack;
        sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(trackId)] = previousTrack.notes;
        history[static_cast<size_t>(activeSection)][static_cast<size_t>(trackId)] = previousHistory;
        publishTrackSnapshot(trackId);
        return false;
    }
    requests.erase(request);
    return true;
}

bool FITrackOffice::approveAndApplyComposerResult(const juce::String& taskId, const juce::String& reviewNote)
{
    const auto request = std::find_if(requests.begin(), requests.end(),
        [&taskId](const WorkRequest& item) { return item.taskId == taskId; });
    if (request == requests.end() || !isValidTrack(request->trackId)
        || tracks[static_cast<size_t>(request->trackId)].locked)
        return false;

    const auto* task = boss2.findTask(taskId);
    if (task == nullptr || task->status != office::TaskStatus::AwaitingReview
        || task->assignee != office::MemberId::Boss1Composer
        || !task->latestReport.contains("MIDI_NOTE_DATA_V1")
        || reviewNote.trim().isEmpty())
        return false;

    // Check that the target is still editable before changing BOSS-2 task state.
    // Otherwise a locked track could leave an approved result that cannot be applied.
    if (!boss2.reviewTask(taskId, true, reviewNote))
        return false;
    return applyApprovedComposerReport(taskId);
}

bool FITrackOffice::applyApprovedComposerReport(const juce::String& taskId)
{
    const auto* task = boss2.findTask(taskId);
    if (task == nullptr || task->assignee != office::MemberId::Boss1Composer || task->status != office::TaskStatus::Approved) return false;
    juce::StringArray lines;
    lines.addLines(task->latestReport);
    int start = -1, end = -1, markerCount = 0;
    for (int i = 0; i < lines.size(); ++i)
    {
        const auto marker = lines[i].trim();
        if (marker == "MIDI_NOTE_DATA_V1")
        {
            if (start >= 0 || end >= 0) return false;
            start = i + 1;
            ++markerCount;
        }
        else if (marker == "MIDI_NOTE_DATA_END")
        {
            if (start < 0 || end >= 0) return false;
            end = i;
            ++markerCount;
        }
    }
    if (markerCount != 2 || start < 0 || end <= start)
        return false;

    const auto isUnsignedInteger = [](const juce::String& value)
    {
        const auto token = value.trim();
        return token.isNotEmpty() && token.containsOnly("0123456789");
    };
    const auto isUnsignedDecimal = [](const juce::String& value)
    {
        const auto token = value.trim();
        if (token.isEmpty() || !token.containsOnly("0123456789.")
            || token.startsWith(".") || token.endsWith("."))
            return false;
        int decimalPoints = 0;
        for (int i = 0; i < token.length(); ++i)
            if (token[i] == '.') ++decimalPoints;
        return decimalPoints <= 1;
    };

    std::vector<NoteEvent> notes;
    for (int i = start; i < end; ++i)
    {
        const auto row = lines[i].trim();
        if (row.isEmpty()) return false;
        juce::StringArray fields;
        fields.addTokens(row, ",", "");
        if (fields.size() != 4
            || !isUnsignedInteger(fields[0]) || !isUnsignedInteger(fields[1])
            || !isUnsignedDecimal(fields[2]) || !isUnsignedDecimal(fields[3]))
            return false;
        notes.push_back({ fields[0].getIntValue(), fields[1].getIntValue(),
            fields[2].getDoubleValue(), fields[3].getDoubleValue() });
        if (notes.size() > FINoteSnapshot::maximumNotesPerTrack)
            return false;
    }
    return applyApprovedResult(taskId, notes);
}


bool FITrackOffice::applyApprovedArrangementReport(const juce::String& taskId)
{
    const auto* task = boss2.findTask(taskId);
    if (task == nullptr || task->assignee != office::MemberId::Boss1Composer
        || task->status != office::TaskStatus::Approved || taskId.trim().isEmpty()
        || std::find(consumedApprovalTaskIds.begin(), consumedApprovalTaskIds.end(), taskId)
            != consumedApprovalTaskIds.end()
        || !task->latestReport.contains("ARRANGEMENT_ROLE_DATA_V1")
        || 4 > availableCompositionTrackCapacity())
        return false;

    struct RoleData
    {
        juce::String name;
        int channel = 1;
        std::array<std::vector<NoteEvent>, sectionCount> notesBySection;
    };
    std::array<RoleData, 4> roles {};
    std::array<bool, 4> seen {};
    juce::StringArray lines;
    lines.addLines(task->latestReport);
    const auto isUnsignedInteger = [](const juce::String& value)
    {
        const auto token = value.trim();
        return token.isNotEmpty() && token.containsOnly("0123456789");
    };
    const auto isUnsignedDecimal = [](const juce::String& value)
    {
        const auto token = value.trim();
        if (token.isEmpty() || !token.containsOnly("0123456789.")
            || token.startsWith(".") || token.endsWith("."))
            return false;
        int decimalPoints = 0;
        for (int i = 0; i < token.length(); ++i)
            if (token[i] == '.') ++decimalPoints;
        return decimalPoints <= 1;
    };
    int reportSectionCount = 0;
    double sectionLengthBeats = 0.0;
    for (const auto& rawLine : lines)
    {
        const auto line = rawLine.trim();
        if (line.startsWith("Section count:"))
        {
            const auto value = line.fromFirstOccurrenceOf(":", false, false).trim();
            if (!isUnsignedInteger(value)) return false;
            reportSectionCount = value.getIntValue();
        }
        else if (line.startsWith("Section length beats:"))
        {
            const auto value = line.fromFirstOccurrenceOf(":", false, false).trim();
            if (!isUnsignedDecimal(value)) return false;
            sectionLengthBeats = value.getDoubleValue();
        }
    }
    // Older V1 reports did not carry section metadata; preserve their historical
    // behavior by applying the complete phrase to section zero.
    if (reportSectionCount == 0 && sectionLengthBeats == 0.0)
    {
        reportSectionCount = 1;
        sectionLengthBeats = 1.0e12;
    }
    if (reportSectionCount < 1 || reportSectionCount > sectionCount
        || !std::isfinite(sectionLengthBeats) || sectionLengthBeats <= 0.0)
        return false;

    bool inBlock = false, foundEnd = false;
    int currentRole = -1, completedRoles = 0;
    for (const auto& rawLine : lines)
    {
        const auto line = rawLine.trim();
        if (line == "ARRANGEMENT_ROLE_DATA_V1")
        {
            if (inBlock) return false;
            inBlock = true;
            continue;
        }
        if (!inBlock) continue;
        if (line == "ARRANGEMENT_ROLE_DATA_END")
        {
            if (currentRole != -1) return false;
            foundEnd = true;
            break;
        }
        if (line.startsWith("ROLE,"))
        {
            if (currentRole != -1) return false;
            juce::StringArray fields;
            fields.addTokens(line, ",", "");
            if (fields.size() != 4) return false;
            if (!isUnsignedInteger(fields[1]) || !isUnsignedInteger(fields[2]))
                return false;
            const int role = fields[1].getIntValue();
            const int channel = fields[2].getIntValue();
            if (role < 0 || role >= 4 || seen[static_cast<size_t>(role)]
                || channel < 1 || channel > 16 || fields[3].trim().isEmpty())
                return false;
            currentRole = role;
            seen[static_cast<size_t>(role)] = true;
            roles[static_cast<size_t>(role)].name = fields[3].trim().substring(0, 64);
            roles[static_cast<size_t>(role)].channel = channel;
            continue;
        }
        if (line.startsWith("NOTE,"))
        {
            if (currentRole < 0) return false;
            juce::StringArray fields;
            fields.addTokens(line, ",", "");
            if (fields.size() != 5) return false;
            if (!isUnsignedInteger(fields[1]) || !isUnsignedInteger(fields[2])
                || !isUnsignedDecimal(fields[3]) || !isUnsignedDecimal(fields[4]))
                return false;
            const int pitch = fields[1].getIntValue();
            const int velocity = fields[2].getIntValue();
            const double absoluteStart = fields[3].getDoubleValue();
            const double length = fields[4].getDoubleValue();
            if (pitch < 0 || pitch > 127 || velocity < 1 || velocity > 127
                || !std::isfinite(absoluteStart) || !std::isfinite(length)
                || absoluteStart < 0.0 || length <= 0.0)
                return false;
            const int section = static_cast<int>(std::floor((absoluteStart + 1.0e-9) / sectionLengthBeats));
            if (section < 0 || section >= reportSectionCount
                || absoluteStart + length > (section + 1) * sectionLengthBeats + 1.0e-6)
                return false;
            auto& notes = roles[static_cast<size_t>(currentRole)].notesBySection[static_cast<size_t>(section)];
            if (notes.size() >= FINoteSnapshot::maximumNotesPerTrack) return false;
            notes.push_back({ pitch, velocity, juce::jmax(0.0, absoluteStart - section * sectionLengthBeats), length });
            continue;
        }
        if (line == "ROLE_END")
        {
            if (currentRole < 0) return false;
            currentRole = -1;
            ++completedRoles;
            continue;
        }
        if (line.isNotEmpty())
            return false;
    }

    if (!foundEnd || completedRoles != 4
        || std::find(seen.begin(), seen.end(), false) != seen.end())
        return false;
    for (const auto& role : roles)
    {
        if (role.name.isEmpty()) return false;
        for (int section = 0; section < reportSectionCount; ++section)
            if (!validateNotes(role.notesBySection[static_cast<size_t>(section)]))
                return false;
    }
    for (const auto& track : tracks)
        if (track.active && track.locked) return false;

    // Split the full-song proposal into eight independently editable FI sections.
    // Every generated note is stored relative to its own section start.
    auto nextTracks = tracks;
    auto nextHistory = history;
    auto nextSections = sectionNotes;
    auto nextInitialized = sectionInitialized;
    for (int i = 0; i < 4; ++i)
    {
        for (int section = 0; section < sectionCount; ++section)
        {
            const auto sectionIndex = static_cast<size_t>(section);
            auto& versions = nextHistory[sectionIndex][static_cast<size_t>(i)];
            Track previousVersion = tracks[static_cast<size_t>(i)];
            previousVersion.notes = section == activeSection
                ? tracks[static_cast<size_t>(i)].notes
                : sectionNotes[sectionIndex][static_cast<size_t>(i)];
            versions.push_back(std::move(previousVersion));
            if (static_cast<int>(versions.size()) > maximumHistory)
                versions.erase(versions.begin());

            nextSections[sectionIndex][static_cast<size_t>(i)] =
                section < reportSectionCount
                    ? roles[static_cast<size_t>(i)].notesBySection[sectionIndex]
                    : std::vector<NoteEvent> {};
            nextInitialized[sectionIndex] = true;
        }

        Track replacement;
        replacement.id = i;
        replacement.name = roles[static_cast<size_t>(i)].name;
        replacement.instrumentLabel = "Assign in FL Studio";
        replacement.midiChannel = roles[static_cast<size_t>(i)].channel;
        replacement.active = true;
        replacement.notes = nextSections[static_cast<size_t>(activeSection)][static_cast<size_t>(i)];
        nextTracks[static_cast<size_t>(i)] = std::move(replacement);
    }
    for (int i = 4; i < maximumTracks; ++i)
    {
        Track empty;
        empty.id = i;
        nextTracks[static_cast<size_t>(i)] = std::move(empty);
        for (int section = 0; section < sectionCount; ++section)
        {
            nextSections[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            nextHistory[static_cast<size_t>(section)][static_cast<size_t>(i)].clear();
            nextInitialized[static_cast<size_t>(section)] = true;
        }
    }

    const auto previousTracks = tracks;
    const auto previousHistory = history;
    const auto previousSections = sectionNotes;
    const auto previousInitialized = sectionInitialized;
    tracks = std::move(nextTracks);
    history = std::move(nextHistory);
    sectionNotes = std::move(nextSections);
    sectionInitialized = nextInitialized;
    for (int i = 0; i < maximumTracks; ++i)
        tracks[static_cast<size_t>(i)].notes =
            sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(i)];
    for (int i = 0; i < maximumTracks; ++i)
        if (!publishTrackSnapshot(i))
        {
            tracks = previousTracks;
            history = previousHistory;
            sectionNotes = previousSections;
            sectionInitialized = previousInitialized;
            for (int restore = 0; restore < maximumTracks; ++restore)
                publishTrackSnapshot(restore);
            return false;
        }
    requests.erase(std::remove_if(requests.begin(), requests.end(),
        [&taskId](const WorkRequest& request) { return request.taskId == taskId; }), requests.end());
    consumedApprovalTaskIds.push_back(taskId);
    return true;
}

bool FITrackOffice::exportTrackMidiFile(int id, const juce::File& destination) const
{
    if (!isValidTrack(id) || destination == juce::File() || destination.exists()) return false;
    const auto& track = tracks[static_cast<size_t>(id)];
    if (track.notes.size() > FINoteSnapshot::maximumNotesPerTrack) return false;
    juce::MidiMessageSequence sequence;
    constexpr int ppq = 960;
    auto trackNameEvent = juce::MidiMessage::textMetaEvent(0x03, track.name);
    trackNameEvent.setTimeStamp(0.0);
    sequence.addEvent(trackNameEvent);
    if (track.instrumentLabel.isNotEmpty())
    {
        auto instrumentEvent = juce::MidiMessage::textMetaEvent(0x04, track.instrumentLabel);
        instrumentEvent.setTimeStamp(0.0);
        sequence.addEvent(instrumentEvent);
    }
    for (const auto& note : track.notes)
    {
        if (note.note < 0 || note.note > 127 || note.velocity < 1 || note.velocity > 127
            || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
            || note.startBeat < 0.0 || note.lengthBeats <= 0.0) return false;
        auto on = juce::MidiMessage::noteOn(track.midiChannel, note.note, static_cast<juce::uint8>(note.velocity));
        auto off = juce::MidiMessage::noteOff(track.midiChannel, note.note);
        on.setTimeStamp(note.startBeat * ppq);
        off.setTimeStamp((note.startBeat + note.lengthBeats) * ppq);
        sequence.addEvent(on); sequence.addEvent(off);
    }
    sequence.updateMatchedPairs();
    juce::MidiFile midi; midi.setTicksPerQuarterNote(ppq); midi.addTrack(sequence);
    auto output = destination.createOutputStream();
    if (output == nullptr || !midi.writeTo(*output, 1)) return false;
    output->flush();
    return output->getStatus().wasOk();
}

bool FITrackOffice::exportAllTracksMidiFile(const juce::File& destination) const
{
    if (destination == juce::File() || destination.exists()) return false;
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(960);
    int exportedTracks = 0;
    for (const auto& track : tracks)
    {
        if (!track.active) continue;
        if (track.notes.size() > FINoteSnapshot::maximumNotesPerTrack) return false;
        juce::MidiMessageSequence sequence;
        auto trackNameEvent = juce::MidiMessage::textMetaEvent(0x03, track.name);
        trackNameEvent.setTimeStamp(0.0);
        sequence.addEvent(trackNameEvent);
        if (track.instrumentLabel.isNotEmpty())
        {
            auto instrumentEvent = juce::MidiMessage::textMetaEvent(0x04, track.instrumentLabel);
            instrumentEvent.setTimeStamp(0.0);
            sequence.addEvent(instrumentEvent);
        }
        for (const auto& note : track.notes)
        {
            if (note.note < 0 || note.note > 127 || note.velocity < 1 || note.velocity > 127
                || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
                || note.startBeat < 0.0 || note.lengthBeats <= 0.0) return false;
            auto on = juce::MidiMessage::noteOn(track.midiChannel, note.note,
                static_cast<juce::uint8>(note.velocity));
            auto off = juce::MidiMessage::noteOff(track.midiChannel, note.note);
            on.setTimeStamp(note.startBeat * 960.0);
            off.setTimeStamp((note.startBeat + note.lengthBeats) * 960.0);
            sequence.addEvent(on);
            sequence.addEvent(off);
        }
        sequence.updateMatchedPairs();
        midi.addTrack(sequence);
        ++exportedTracks;
    }

    // The 40 dedicated FI pads map in order to the General MIDI percussion note range
    // 36..75 on channel 10. Each 16-step mask represents one 4/4 bar (sixteenth notes).
    juce::MidiMessageSequence percussionSequence;
    for (int padIndex = 0; padIndex < percussionPadCount; ++padIndex)
    {
        const auto& pad = pads[static_cast<size_t>(padIndex)];
        if (!pad.enabled) continue;
        const int midiNote = 36 + padIndex;
        for (int step = 0; step < 16; ++step)
        {
            if ((pad.stepMask & static_cast<std::uint16_t>(1u << step)) == 0)
                continue;
            const double startTick = step * 240.0;
            auto on = juce::MidiMessage::noteOn(10, midiNote,
                static_cast<juce::uint8>(juce::jlimit(1, 127, pad.velocity)));
            auto off = juce::MidiMessage::noteOff(10, midiNote);
            on.setTimeStamp(startTick);
            off.setTimeStamp(startTick + 120.0);
            percussionSequence.addEvent(on);
            percussionSequence.addEvent(off);
        }
    }
    if (percussionSequence.getNumEvents() > 0)
    {
        auto percussionNameEvent = juce::MidiMessage::textMetaEvent(0x03, "FI Percussion (GM Channel 10)");
        percussionNameEvent.setTimeStamp(0.0);
        percussionSequence.addEvent(percussionNameEvent);
        percussionSequence.updateMatchedPairs();
        midi.addTrack(percussionSequence);
        ++exportedTracks;
    }

    if (exportedTracks == 0) return false;
    auto output = destination.createOutputStream();
    if (output == nullptr || !midi.writeTo(*output, 1)) return false;
    output->flush();
    return output->getStatus().wasOk();
}

bool FITrackOffice::exportAllTracksAsMidiFiles(const juce::File& destinationDirectory) const
{
    if (destinationDirectory == juce::File())
        return false;

    struct ExportItem
    {
        juce::File destination;
        int trackId = -1;
        bool percussion = false;
    };

    auto safeFileStem = [](juce::String value)
    {
        value = value.trim();
        juce::String safe;
        for (int i = 0; i < value.length(); ++i)
        {
            const auto c = value[i];
            const bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                || (c >= '0' && c <= '9') || c == '-' || c == '_';
            safe += valid ? juce::String::charToString(c) : "_";
        }
        while (safe.contains("__"))
            safe = safe.replace("__", "_");
        return safe.substring(0, 48).trimCharactersAtEnd("_");
    };

    std::vector<ExportItem> items;
    items.reserve(maximumTracks + 1);
    for (int i = 0; i < maximumTracks; ++i)
    {
        const auto& track = tracks[static_cast<size_t>(i)];
        if (!track.active)
            continue;
        if (track.notes.size() > FINoteSnapshot::maximumNotesPerTrack)
            return false;
        const auto stem = safeFileStem(track.name).isEmpty()
            ? juce::String("Track") : safeFileStem(track.name);
        const auto filename = juce::String(i + 1).paddedLeft('0', 2) + "_"
            + stem + ".mid";
        items.push_back({ destinationDirectory.getChildFile(filename), i, false });
    }

    bool hasPercussion = false;
    for (const auto& pad : pads)
        hasPercussion = hasPercussion || pad.enabled;
    if (hasPercussion)
        items.push_back({ destinationDirectory.getChildFile("21_FI_Percussion_GM_Channel_10.mid"), -1, true });

    if (items.empty())
        return false;
    for (const auto& item : items)
        if (item.destination.exists())
            return false;

    if (!destinationDirectory.isDirectory() && !destinationDirectory.createDirectory())
        return false;

    std::vector<juce::File> createdFiles;
    createdFiles.reserve(items.size());
    for (const auto& item : items)
    {
        bool written = false;
        if (!item.percussion)
            written = exportTrackMidiFile(item.trackId, item.destination);
        else
        {
            juce::MidiMessageSequence sequence;
            for (int padIndex = 0; padIndex < percussionPadCount; ++padIndex)
            {
                const auto& pad = pads[static_cast<size_t>(padIndex)];
                if (!pad.enabled)
                    continue;
                const int midiNote = 36 + padIndex;
                for (int step = 0; step < 16; ++step)
                {
                    if ((pad.stepMask & static_cast<std::uint16_t>(1u << step)) == 0)
                        continue;
                    const double startTick = step * 240.0;
                    auto on = juce::MidiMessage::noteOn(10, midiNote,
                        static_cast<juce::uint8>(juce::jlimit(1, 127, pad.velocity)));
                    auto off = juce::MidiMessage::noteOff(10, midiNote);
                    on.setTimeStamp(startTick);
                    off.setTimeStamp(startTick + 120.0);
                    sequence.addEvent(on);
                    sequence.addEvent(off);
                }
            }
            auto name = juce::MidiMessage::textMetaEvent(0x03, "FI Percussion (GM Channel 10)");
            name.setTimeStamp(0.0);
            sequence.addEvent(name);
            sequence.updateMatchedPairs();
            juce::MidiFile midi;
            midi.setTicksPerQuarterNote(960);
            midi.addTrack(sequence);
            auto output = item.destination.createOutputStream();
            written = output != nullptr && midi.writeTo(*output, 1);
            if (output != nullptr)
            {
                output->flush();
                written = written && output->getStatus().wasOk();
            }
        }

        if (!written)
        {
            for (const auto& file : createdFiles)
                file.deleteFile();
            item.destination.deleteFile();
            return false;
        }
        createdFiles.push_back(item.destination);
    }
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
    auto& versions = history[static_cast<size_t>(activeSection)][static_cast<size_t>(id)];
    if (versions.empty()) return false;
    const auto previousTrack = tracks[static_cast<size_t>(id)];
    const auto previousNotes = sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(id)];
    const auto previousVersions = versions;
    tracks[static_cast<size_t>(id)] = versions.back();
    versions.pop_back();
    sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(id)] = tracks[static_cast<size_t>(id)].notes;
    if (publishTrackSnapshot(id))
        return true;
    tracks[static_cast<size_t>(id)] = previousTrack;
    sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(id)] = previousNotes;
    versions = previousVersions;
    publishTrackSnapshot(id);
    return false;
}

int FITrackOffice::historyDepth(int id) const noexcept
{
    return isValidTrack(id) ? static_cast<int>(history[static_cast<size_t>(activeSection)][static_cast<size_t>(id)].size()) : 0;
}

int FITrackOffice::externalMidiTrackCount() const noexcept
{
    if (reference != ReferenceMode::ExternalMidi || externalMidiPath.isEmpty())
        return 0;
    juce::FileInputStream input { juce::File(externalMidiPath) };
    juce::MidiFile midi;
    return input.openedOk() && midi.readFrom(input) ? midi.getNumTracks() : 0;
}

bool FITrackOffice::setExternalMidiReference(const juce::File& file)
{
    // An external reference occupies one of the twenty shared slots.
    if (activeTrackCount() >= maximumTracks)
        return false;
    if (!file.existsAsFile() || !(file.hasFileExtension(".mid") || file.hasFileExtension(".midi"))
        || file.getSize() <= 0 || file.getSize() > 64 * 1024 * 1024)
    {
        useVocalMainMelodyReference();
        return false;
    }
    juce::FileInputStream input(file);
    juce::MidiFile parsedMidi;
    if (!input.openedOk() || !parsedMidi.readFrom(input) || parsedMidi.getNumTracks() <= 0)
    {
        useVocalMainMelodyReference();
        return false;
    }
    externalMidiPath = file.getFullPathName();
    reference = ReferenceMode::ExternalMidi;
    return true;
}

bool FITrackOffice::importExternalMidiToTrack(int targetTrackId, int sourceMidiTrack, bool replaceExisting, int sourceMidiChannel)
{
    if (!isValidTrack(targetTrackId) || tracks[static_cast<size_t>(targetTrackId)].locked
        || reference != ReferenceMode::ExternalMidi || sourceMidiTrack < 0
        || sourceMidiChannel < 0 || sourceMidiChannel > 16)
        return false;

    const juce::File source(externalMidiPath);
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > 64 * 1024 * 1024)
        return false;

    juce::FileInputStream input(source);
    juce::MidiFile midi;
    if (!input.openedOk() || !midi.readFrom(input) || sourceMidiTrack >= midi.getNumTracks())
        return false;

    // FI stores musical beats, so SMPTE-timed files cannot be converted safely
    // without a tempo map and are rejected rather than misinterpreted.
    const int ticksPerQuarter = midi.getTimeFormat();
    if (ticksPerQuarter <= 0)
        return false;

    const auto* sourceSequence = midi.getTrack(sourceMidiTrack);
    if (sourceSequence == nullptr)
        return false;
    auto sequence = *sourceSequence;
    sequence.updateMatchedPairs();

    std::vector<NoteEvent> imported;
    imported.reserve(std::min(static_cast<size_t>(sequence.getNumEvents()),
                              static_cast<size_t>(FINoteSnapshot::maximumNotesPerTrack)));
    for (int eventIndex = 0; eventIndex < sequence.getNumEvents(); ++eventIndex)
    {
        const auto* event = sequence.getEventPointer(eventIndex);
        if (event == nullptr || !event->message.isNoteOn()
            || (sourceMidiChannel > 0 && event->message.getChannel() != sourceMidiChannel))
            continue;
        const int noteOffIndex = sequence.getIndexOfMatchingKeyUp(eventIndex);
        if (noteOffIndex < 0)
            continue;
        const auto* noteOffEvent = sequence.getEventPointer(noteOffIndex);
        if (noteOffEvent == nullptr)
            continue;
        const double startBeat = event->message.getTimeStamp() / static_cast<double>(ticksPerQuarter);
        const double endBeat = noteOffEvent->message.getTimeStamp() / static_cast<double>(ticksPerQuarter);
        if (!std::isfinite(startBeat) || !std::isfinite(endBeat) || endBeat <= startBeat)
            return false;
        imported.push_back({ event->message.getNoteNumber(), event->message.getVelocity(),
                             startBeat, endBeat - startBeat });
        if (imported.size() > FINoteSnapshot::maximumNotesPerTrack)
            return false;
    }

    if (imported.empty())
        return false;

    auto nextNotes = replaceExisting ? imported : tracks[static_cast<size_t>(targetTrackId)].notes;
    if (!replaceExisting)
    {
        if (nextNotes.size() + imported.size() > FINoteSnapshot::maximumNotesPerTrack)
            return false;
        nextNotes.insert(nextNotes.end(), imported.begin(), imported.end());
        std::stable_sort(nextNotes.begin(), nextNotes.end(),
            [](const NoteEvent& a, const NoteEvent& b) { return a.startBeat < b.startBeat; });
    }
    return setTrackNotes(targetTrackId, nextNotes);
}

bool FITrackOffice::importExternalMidiTracks(std::vector<int>& importedTrackIds, juce::String& report)
{
    importedTrackIds.clear();
    report.clear();
    if (reference != ReferenceMode::ExternalMidi)
    {
        report = "Select an external MIDI reference before importing all tracks.";
        return false;
    }

    const juce::File source(externalMidiPath);
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > 64 * 1024 * 1024)
    {
        report = "The selected MIDI reference is missing or exceeds the 64 MiB import limit.";
        return false;
    }

    juce::FileInputStream input(source);
    juce::MidiFile midi;
    if (!input.openedOk() || !midi.readFrom(input) || midi.getNumTracks() <= 0)
    {
        report = "The selected file is not a readable Standard MIDI file.";
        return false;
    }
    const int ticksPerQuarter = midi.getTimeFormat();
    if (ticksPerQuarter <= 0)
    {
        report = "SMPTE-timed MIDI is not imported because FI currently requires PPQ timing.";
        return false;
    }

    struct SourceTrack
    {
        int index = -1;
        int channel = 1;
        juce::String name;
    };
    std::vector<SourceTrack> noteTracks;
    for (int index = 0; index < midi.getNumTracks(); ++index)
    {
        const auto* sequence = midi.getTrack(index);
        if (sequence == nullptr)
            continue;
        std::array<bool, 17> channelsWithNotes {};
        int noteOns = 0;
        juce::String trackName;
        for (int event = 0; event < sequence->getNumEvents(); ++event)
        {
            const auto* item = sequence->getEventPointer(event);
            if (item == nullptr)
                continue;
            const auto& message = item->message;
            if (message.isTrackNameEvent() && trackName.isEmpty())
                trackName = message.getTextFromTextMetaEvent().trim();
            if (!message.isNoteOn())
                continue;
            ++noteOns;
            channelsWithNotes[static_cast<size_t>(juce::jlimit(1, 16, message.getChannel()))] = true;
        }
        if (noteOns == 0)
            continue; // Tempo/name-only conductor tracks do not consume FI slots.
        const auto baseName = (trackName.isNotEmpty()
            ? trackName : "MIDI Track " + juce::String(index + 1)).substring(0, 44);
        for (int channel = 1; channel <= 16; ++channel)
            if (channelsWithNotes[static_cast<size_t>(channel)])
                noteTracks.push_back({ index, channel,
                    channelsWithNotes[1] && std::count(channelsWithNotes.begin() + 1, channelsWithNotes.end(), true) == 1
                        ? baseName : (baseName + " (Ch " + juce::String(channel) + ")").substring(0, 52) });
    }

    if (noteTracks.empty())
    {
        report = "No note-bearing MIDI tracks were found; conductor/meta tracks were ignored.";
        return false;
    }
    if (static_cast<int>(noteTracks.size()) > availableCompositionTrackCapacity())
    {
        report = "Import needs " + juce::String(static_cast<int>(noteTracks.size()))
            + " FI slots, but only " + juce::String(availableCompositionTrackCapacity())
            + " are available (maximum project capacity is 20 including the external reference).";
        return false;
    }

    // Snapshot the complete mutable FI project state. If any source track fails,
    // restore every section, history stack and slot so the import is all-or-nothing.
    const auto previousTracks = tracks;
    const auto previousSections = sectionNotes;
    const auto previousHistory = history;
    const auto previousSectionInitialisation = sectionInitialized;
    std::vector<int> created;
    for (const auto& sourceTrack : noteTracks)
    {
        const auto id = createTrack(sourceTrack.name, sourceTrack.channel);
        if (id < 0 || !importExternalMidiToTrack(id, sourceTrack.index, true, sourceTrack.channel))
        {
            tracks = previousTracks;
            sectionNotes = previousSections;
            history = previousHistory;
            sectionInitialized = previousSectionInitialisation;
            for (int slot = 0; slot < maximumTracks; ++slot)
                publishTrackSnapshot(slot);
            importedTrackIds.clear();
            report = "Batch import was rolled back because MIDI track "
                + juce::String(sourceTrack.index + 1) + " could not be converted safely.";
            return false;
        }
        created.push_back(id);
    }

    importedTrackIds = std::move(created);
    report = "Imported " + juce::String(static_cast<int>(importedTrackIds.size()))
        + " note-bearing MIDI tracks into separate FI composition slots. "
        + "Source track names, PPQ beat positions, note lengths, velocities and channel-specific routing are retained. "
        + "Mixed-channel source tracks were split into one FI slot per used channel; conductor/meta-only tracks were skipped.";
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
    const int layer = static_cast<int>(value.layer);
    if (layer < static_cast<int>(PadLayer::Low) || layer > static_cast<int>(PadLayer::FX))
        return false;
    auto& pad = pads[static_cast<size_t>(index)];
    if (pad.locked) return false;
    pad.enabled = value.enabled;
    pad.velocity = juce::jlimit(1, 127, value.velocity);
    pad.stepMask = value.stepMask;
    pad.layer = value.layer;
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
    root->setProperty("schemaVersion", 3);
    juce::Array<juce::var> consumedApprovalArray;
    for (const auto& taskId : consumedApprovalTaskIds)
        consumedApprovalArray.add(taskId);
    root->setProperty("consumedApprovalTaskIds", consumedApprovalArray);
    root->setProperty("referenceMode", static_cast<int>(reference));
    root->setProperty("externalMidiPath", externalMidiPath);
    juce::Array<juce::var> trackArray;
    for (int slot = 0; slot < maximumTracks; ++slot)
    {
        const auto& track = tracks[static_cast<size_t>(slot)];
        auto* item = new juce::DynamicObject();
        // Persist the stable slot identity even when the slot is currently empty.
        item->setProperty("id", slot);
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
    auto* sectionRoot = new juce::DynamicObject();
    sectionRoot->setProperty("schemaVersion", 1);
    sectionRoot->setProperty("activeSection", activeSection);
    juce::Array<juce::var> sectionArray;
    for (int section = 0; section < sectionCount; ++section)
    {
        auto* sectionObject = new juce::DynamicObject();
        juce::Array<juce::var> sectionTracks;
        for (int slot = 0; slot < maximumTracks; ++slot)
        {
            // A section not yet visited has no independent arrangement yet.
            // Persist the current arrangement as its initial content so a save/load
            // does not turn untouched sections into empty songs.
            const bool hasExplicitArrangement = section == activeSection
                || sectionInitialized[static_cast<size_t>(section)];
            const auto& notes = hasExplicitArrangement
                ? (section == activeSection ? tracks[static_cast<size_t>(slot)].notes
                    : sectionNotes[static_cast<size_t>(section)][static_cast<size_t>(slot)])
                : tracks[static_cast<size_t>(slot)].notes;
            juce::Array<juce::var> noteArray;
            for (const auto& note : notes)
            {
                auto* n = new juce::DynamicObject();
                n->setProperty("note", note.note); n->setProperty("velocity", note.velocity);
                n->setProperty("start", note.startBeat); n->setProperty("length", note.lengthBeats);
                noteArray.add(juce::var(n));
            }
            sectionTracks.add(juce::var(noteArray));
        }
        sectionObject->setProperty("tracks", sectionTracks);
        sectionArray.add(juce::var(sectionObject));
    }
    sectionRoot->setProperty("sections", sectionArray);
    config.setString("fi.office.sections", juce::JSON::toString(juce::var(sectionRoot), false));
}

bool FITrackOffice::loadFromConfig(const ConfigService& config)
{
    const auto parsed = juce::JSON::parse(config.getString("fi.office.state"));
    if (!parsed.isObject())
        return false;

    const int schemaVersion = static_cast<int>(parsed.getProperty("schemaVersion", 0));
    if (schemaVersion != 1 && schemaVersion != 2 && schemaVersion != 3)
        return false; // Unknown schemas must never be interpreted as the current layout.

    std::vector<juce::String> loadedConsumedApprovalTaskIds;
    if (schemaVersion >= 3)
    {
        const auto consumedArray = parsed.getProperty("consumedApprovalTaskIds", {});
        if (!consumedArray.isArray() || consumedArray.getArray() == nullptr
            || consumedArray.getArray()->size() > 10000)
            return false;
        for (const auto& value : *consumedArray.getArray())
        {
            if (!value.isString()) return false;
            const auto taskId = value.toString().trim();
            if (taskId.isEmpty() || taskId.length() > 256
                || std::find(loadedConsumedApprovalTaskIds.begin(), loadedConsumedApprovalTaskIds.end(), taskId)
                    != loadedConsumedApprovalTaskIds.end())
                return false;
            loadedConsumedApprovalTaskIds.push_back(taskId);
        }
    }

    const auto trackArray = parsed.getProperty("tracks", {});
    const auto padArray = parsed.getProperty("pads", {});
    if (!trackArray.isArray() || trackArray.getArray() == nullptr
        || trackArray.getArray()->size() != maximumTracks
        || !padArray.isArray() || padArray.getArray() == nullptr
        || padArray.getArray()->size() != percussionPadCount)
        return false;

    std::array<Track, maximumTracks> loadedTracks {};
    std::array<bool, maximumTracks> seenTrackIds {};
    const auto firstStored = (*trackArray.getArray())[0];
    const bool legacyPercussionSlot = schemaVersion == 1
        && static_cast<bool>(firstStored.getProperty("percussion", false));

    // Schema 1 could reserve slot 0 for percussion. Schema 2 never does:
    // percussion lives only in the independent 40-pad bank.
    for (int slot = 0; slot < maximumTracks; ++slot)
    {
        const int sourceIndex = legacyPercussionSlot ? slot + 1 : slot;
        Track track;
        track.id = slot;

        if (sourceIndex < maximumTracks)
        {
            const auto item = (*trackArray.getArray())[sourceIndex];
            if (!item.isObject())
                return false;

            const int storedId = static_cast<int>(item.getProperty("id", sourceIndex));
            // Older schema-2 snapshots wrote -1 for inactive Track objects.
            // Accept that one legacy sentinel only for empty slots; all active
            // records must carry their exact stable slot ID.
            const bool legacyEmptySentinel = storedId == -1
                && !static_cast<bool>(item.getProperty("active", false));
            if ((!legacyEmptySentinel && storedId != sourceIndex)
                || (storedId >= 0 && storedId < maximumTracks
                    && seenTrackIds[static_cast<size_t>(storedId)]))
                return false;
            if (!legacyEmptySentinel)
                seenTrackIds[static_cast<size_t>(storedId)] = true;

            track.name = item.getProperty("name", {}).toString().substring(0, 64);
            track.instrumentLabel = item.getProperty("instrument", {}).toString().substring(0, 128);
            track.midiChannel = juce::jlimit(1, 16, static_cast<int>(item.getProperty("channel", 1)));
            track.active = static_cast<bool>(item.getProperty("active", false));
            track.percussion = false;
            track.muted = static_cast<bool>(item.getProperty("muted", false));
            track.solo = static_cast<bool>(item.getProperty("solo", false));
            track.locked = static_cast<bool>(item.getProperty("locked", false));
            const auto volume = static_cast<double>(item.getProperty("volume", 0.8));
            const auto pan = static_cast<double>(item.getProperty("pan", 0.0));
            if (!std::isfinite(volume) || !std::isfinite(pan))
                return false;
            track.volume = juce::jlimit(0.0f, 1.0f, static_cast<float>(volume));
            track.pan = juce::jlimit(-1.0f, 1.0f, static_cast<float>(pan));

            if (track.active && track.name.isEmpty())
                return false;

            const auto noteArray = item.getProperty("notes", {});
            if (!noteArray.isArray() || noteArray.getArray() == nullptr
                || noteArray.getArray()->size() > FINoteSnapshot::maximumNotesPerTrack)
                return false;
            for (const auto& n : *noteArray.getArray())
            {
                if (!n.isObject())
                    return false;
                track.notes.push_back({
                    static_cast<int>(n.getProperty("note", 60)),
                    static_cast<int>(n.getProperty("velocity", 96)),
                    static_cast<double>(n.getProperty("start", 0.0)),
                    static_cast<double>(n.getProperty("length", 1.0)) });
            }
            if (!track.notes.empty() && !validateNotes(track.notes))
                return false;
        }
        loadedTracks[static_cast<size_t>(slot)] = std::move(track);
    }

    std::array<Pad, percussionPadCount> loadedPads {};
    for (int i = 0; i < percussionPadCount; ++i)
    {
        const auto item = (*padArray.getArray())[i];
        if (!item.isObject())
            return false;
        const int layer = static_cast<int>(item.getProperty("layer", 0));
        const int velocity = static_cast<int>(item.getProperty("velocity", 96));
        const int mask = static_cast<int>(item.getProperty("mask", 0x1111));
        if (layer < 0 || layer > 3 || velocity < 1 || velocity > 127
            || mask < 0 || mask > 0xffff)
            return false;
        loadedPads[static_cast<size_t>(i)] = {
            static_cast<bool>(item.getProperty("enabled", false)),
            static_cast<bool>(item.getProperty("locked", false)),
            velocity, static_cast<std::uint16_t>(mask), static_cast<PadLayer>(layer) };
    }

    const int mode = static_cast<int>(parsed.getProperty("referenceMode", 2));
    if (mode < 0 || mode > 2)
        return false;
    const auto loadedCompositionCount = static_cast<int>(std::count_if(
        loadedTracks.begin(), loadedTracks.end(), [](const Track& track) { return track.active; }));
    if (loadedCompositionCount > maximumTracks
        - (mode == static_cast<int>(ReferenceMode::ExternalMidi) ? 1 : 0))
        return false;

    const auto loadedExternalPath = parsed.getProperty("externalMidiPath", {}).toString();
    if (mode == static_cast<int>(ReferenceMode::ExternalMidi))
    {
        const juce::File referenceFile(loadedExternalPath);
        if (!referenceFile.existsAsFile()
            || !(referenceFile.hasFileExtension(".mid") || referenceFile.hasFileExtension(".midi"))
            || referenceFile.getSize() <= 0 || referenceFile.getSize() > 64 * 1024 * 1024)
            return false;
        // A persisted path is only a reference, but it must still resolve to a
        // readable MIDI document when the project is reopened.
        juce::FileInputStream referenceInput(referenceFile);
        juce::MidiFile parsedReference;
        if (!referenceInput.openedOk() || !parsedReference.readFrom(referenceInput)
            || parsedReference.getNumTracks() <= 0)
            return false;
    }

    const auto sectionJson = config.getString("fi.office.sections");
    const auto sectionState = juce::JSON::parse(sectionJson);
    std::array<std::array<std::vector<NoteEvent>, maximumTracks>, sectionCount> loadedSections;
    int loadedActiveSection = 0;
    if (sectionJson.isNotEmpty())
    {
        if (!sectionState.isObject() || static_cast<int>(sectionState.getProperty("schemaVersion", 0)) != 1)
            return false;
        const auto sectionArray = sectionState.getProperty("sections", {});
        if (!sectionArray.isArray() || sectionArray.getArray() == nullptr
            || sectionArray.getArray()->size() != sectionCount) return false;
        for (int section = 0; section < sectionCount; ++section)
        {
            const auto sectionObject = (*sectionArray.getArray())[section];
            if (!sectionObject.isObject()) return false;
            const auto sectionTracks = sectionObject.getProperty("tracks", {});
            if (!sectionTracks.isArray() || sectionTracks.getArray() == nullptr
                || sectionTracks.getArray()->size() != maximumTracks) return false;
            for (int slot = 0; slot < maximumTracks; ++slot)
            {
                const auto noteArray = (*sectionTracks.getArray())[slot];
                if (!noteArray.isArray() || noteArray.getArray() == nullptr
                    || noteArray.getArray()->size() > FINoteSnapshot::maximumNotesPerTrack) return false;
                auto& notes = loadedSections[static_cast<size_t>(section)][static_cast<size_t>(slot)];
                for (const auto& n : *noteArray.getArray())
                {
                    if (!n.isObject()) return false;
                    notes.push_back({ static_cast<int>(n.getProperty("note", 60)),
                        static_cast<int>(n.getProperty("velocity", 96)),
                        static_cast<double>(n.getProperty("start", 0.0)),
                        static_cast<double>(n.getProperty("length", 1.0)) });
                }
                if (!notes.empty() && !validateNotes(notes)) return false;
            }
        }
        loadedActiveSection = static_cast<int>(sectionState.getProperty("activeSection", 0));
        if (loadedActiveSection < 0 || loadedActiveSection >= sectionCount) return false;
    }
    else
    {
        // Migration for schema-1/2 projects: retain their existing arrangement in all sections.
        for (int section = 0; section < sectionCount; ++section)
            for (int slot = 0; slot < maximumTracks; ++slot)
                loadedSections[static_cast<size_t>(section)][static_cast<size_t>(slot)] =
                    loadedTracks[static_cast<size_t>(slot)].notes;
    }

    // Keep a complete rollback image until every realtime snapshot is published.
    // Validation above is side-effect free; publication below is the only fallible commit step.
    const auto previousTracks = tracks;
    const auto previousSections = sectionNotes;
    const auto previousSectionInitialized = sectionInitialized;
    const int previousActiveSection = activeSection;
    const auto previousPads = pads;
    const auto previousReference = reference;
    const auto previousExternalMidiPath = externalMidiPath;
    const auto previousHistory = history;
    const auto previousRequests = requests;
    const auto previousConsumedApprovalTaskIds = consumedApprovalTaskIds;

    tracks = std::move(loadedTracks);
    sectionNotes = std::move(loadedSections);
    sectionInitialized.fill(true);
    activeSection = loadedActiveSection;
    for (int slot = 0; slot < maximumTracks; ++slot)
        tracks[static_cast<size_t>(slot)].notes =
            sectionNotes[static_cast<size_t>(activeSection)][static_cast<size_t>(slot)];
    pads = std::move(loadedPads);
    reference = static_cast<ReferenceMode>(mode);
    externalMidiPath = loadedExternalPath;
    consumedApprovalTaskIds = std::move(loadedConsumedApprovalTaskIds);
    for (auto& section : history)
        for (auto& versions : section) versions.clear();
    requests.clear();

    for (int i = 0; i < maximumTracks; ++i)
        if (!publishTrackSnapshot(i))
        {
            tracks = previousTracks;
            sectionNotes = previousSections;
            sectionInitialized = previousSectionInitialized;
            activeSection = previousActiveSection;
            pads = previousPads;
            reference = previousReference;
            externalMidiPath = previousExternalMidiPath;
            history = previousHistory;
            requests = previousRequests;
            consumedApprovalTaskIds = previousConsumedApprovalTaskIds;
            for (int restore = 0; restore < maximumTracks; ++restore)
                publishTrackSnapshot(restore);
            return false;
        }
    return true;
}
}
