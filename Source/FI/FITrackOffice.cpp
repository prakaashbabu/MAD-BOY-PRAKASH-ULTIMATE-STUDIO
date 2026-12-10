#include "FITrackOffice.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <iterator>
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
        pad.enabled = false;
        pad.layer = i < 10 ? PadLayer::Low : (i < 20 ? PadLayer::Mid
            : (i < 30 ? PadLayer::High : PadLayer::FX));
        pad.stepMask = static_cast<std::uint16_t>(1u << (i % 16));
    }
    publishRenderState();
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

void FITrackOffice::setTempoBpm(double bpm) noexcept
{
    if (std::isfinite(bpm))
        tempoBpmValue.store(juce::jlimit(20.0, 300.0, bpm), std::memory_order_relaxed);
}

void FITrackOffice::publishRenderState() noexcept
{
    try
    {
    auto next = std::make_shared<RenderState>();
    bool anySolo = false;
    for (const auto& track : tracks)
        anySolo = anySolo || (track.active && track.solo && !track.muted);

    for (const auto& track : tracks)
    {
        if (!track.active || track.muted || (anySolo && !track.solo))
            continue;
        const int channel = juce::jlimit(1, 16, track.midiChannel);
        for (const auto& note : track.notes)
        {
            if (next->notes.size() >= 100000)
                break;
            next->notes.push_back({ note.note, note.velocity, channel,
                                    note.startBeat, note.startBeat + note.lengthBeats });
            next->usedChannels[static_cast<size_t>(channel - 1)] = true;
        }
    }

    std::sort(next->notes.begin(), next->notes.end(),
        [](const RenderNote& a, const RenderNote& b) { return a.startBeat < b.startBeat; });

    next->pads = pads;
    for (const auto& pad : pads)
        if (pad.enabled && pad.stepMask != 0)
        {
            const int channel = juce::jlimit(10, 13, 10 + static_cast<int>(pad.layer));
            next->usedChannels[static_cast<size_t>(channel - 1)] = true;
        }

    std::shared_ptr<const RenderState> immutable = next;
    std::atomic_store_explicit(&renderState, std::move(immutable), std::memory_order_release);

    }
    catch (...)
    {
        // Keep the previous immutable audio snapshot if a UI-side allocation fails.
    }
}

void FITrackOffice::generateMidi(juce::MidiBuffer& midi, int numSamples, double sampleRate,
                                 double hostBpm, bool isPlaying, bool hasHostPpq, double hostPpq)
{
    if (numSamples <= 0 || sampleRate <= 0.0)
        return;

    const auto snapshot = std::atomic_load_explicit(&renderState, std::memory_order_acquire);
    if (!snapshot)
        return;

    auto sendAllNotesOff = [&midi](const std::shared_ptr<const RenderState>& state)
    {
        if (state == nullptr) return;
        for (int channel = 1; channel <= 16; ++channel)
            if (state->usedChannels[static_cast<size_t>(channel - 1)])
                midi.addEvent(juce::MidiMessage::allNotesOff(channel), 0);
    };

    if (!isPlaying)
    {
        if (wasPlaying)
            sendAllNotesOff(audioRenderState != nullptr ? audioRenderState : snapshot);
        wasPlaying = false;
        hasLastPpq = false;
        freeRunPpq = 0.0;
        audioRenderState = snapshot;
        return;
    }

    const double bpm = std::isfinite(hostBpm) && hostBpm >= 20.0 && hostBpm <= 300.0
        ? hostBpm : tempoBpm();
    const double samplesPerBeat = sampleRate * 60.0 / bpm;
    const double blockBeats = static_cast<double>(numSamples) / samplesPerBeat;
    double blockStart = hasHostPpq && std::isfinite(hostPpq) ? hostPpq : freeRunPpq;
    if (!std::isfinite(blockStart)) blockStart = 0.0;
    const double blockEnd = blockStart + blockBeats;

    const bool renderChanged = audioRenderState != nullptr && audioRenderState.get() != snapshot.get();
    const bool transportJump = hasHostPpq && hasLastPpq
        && std::abs(blockStart - lastBlockEndPpq) > juce::jmax(0.5, blockBeats * 1.5);
    if (renderChanged) sendAllNotesOff(audioRenderState);
    if (transportJump) sendAllNotesOff(snapshot);
    const bool retriggerHeldNotes = !wasPlaying || renderChanged || transportJump;

    auto sampleOffset = [numSamples, samplesPerBeat, blockStart](double beat)
    {
        return juce::jlimit(0, numSamples - 1,
            juce::roundToInt((beat - blockStart) * samplesPerBeat));
    };

    const auto firstRelevantNote = std::lower_bound(snapshot->notes.begin(), snapshot->notes.end(),
        blockStart - 64.0,
        [](const RenderNote& note, double beat) { return note.startBeat < beat; });
    for (auto noteIt = firstRelevantNote; noteIt != snapshot->notes.end()
         && noteIt->startBeat < blockEnd; ++noteIt)
    {
        const auto& note = *noteIt;
        if (note.startBeat >= blockStart)
            midi.addEvent(juce::MidiMessage::noteOn(note.channel, note.note,
                static_cast<juce::uint8>(juce::jlimit(1, 127, note.velocity))),
                sampleOffset(note.startBeat));
        else if (retriggerHeldNotes && note.endBeat > blockStart)
            midi.addEvent(juce::MidiMessage::noteOn(note.channel, note.note,
                static_cast<juce::uint8>(juce::jlimit(1, 127, note.velocity))), 0);
        if (note.endBeat >= blockStart && note.endBeat < blockEnd)
            midi.addEvent(juce::MidiMessage::noteOff(note.channel, note.note),
                sampleOffset(note.endBeat));
    }

    // Each enabled pad repeats its 16-step pattern every 4/4 bar.
    const auto firstBar = static_cast<int>(std::floor((blockStart - 0.125) / 4.0));
    const auto lastBar = static_cast<int>(std::floor(blockEnd / 4.0));
    for (int padIndex = 0; padIndex < percussionPadCount; ++padIndex)
    {
        const auto& pad = snapshot->pads[static_cast<size_t>(padIndex)];
        if (!pad.enabled || pad.stepMask == 0)
            continue;
        const int channel = juce::jlimit(10, 13, 10 + static_cast<int>(pad.layer));
        const int noteNumber = 36 + padIndex;
        for (int bar = firstBar; bar <= lastBar; ++bar)
            for (int step = 0; step < 16; ++step)
            {
                if ((pad.stepMask & (1u << step)) == 0)
                    continue;
                const double startBeat = bar * 4.0 + step * 0.25;
                const double endBeat = startBeat + 0.125;
                if (startBeat >= blockStart && startBeat < blockEnd)
                    midi.addEvent(juce::MidiMessage::noteOn(channel, noteNumber,
                        static_cast<juce::uint8>(juce::jlimit(1, 127, pad.velocity))),
                        sampleOffset(startBeat));
                if (endBeat >= blockStart && endBeat < blockEnd)
                    midi.addEvent(juce::MidiMessage::noteOff(channel, noteNumber),
                        sampleOffset(endBeat));
            }
    }

    if (hasHostPpq)
        freeRunPpq = blockEnd;
    else
        freeRunPpq = blockEnd;
    lastBlockEndPpq = blockEnd;
    hasLastPpq = true;
    wasPlaying = true;
    audioRenderState = snapshot;
}

int FITrackOffice::activeTrackCount() const noexcept
{
    return static_cast<int>(std::count_if(tracks.begin(), tracks.end(),
        [](const Track& track) { return track.active; }));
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
        history[static_cast<size_t>(i)].clear();
        Track previous; previous.id = i;
        history[static_cast<size_t>(i)].push_back(std::move(previous));
        publishRenderState();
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
        history[static_cast<size_t>(i)].clear();
        Track previous; previous.id = i;
        history[static_cast<size_t>(i)].push_back(std::move(previous));
        publishRenderState();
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
    publishRenderState();
    return true;
}

bool FITrackOffice::setTrackMute(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].muted = value;
    publishRenderState();
    return true;
}

bool FITrackOffice::setTrackSolo(int id, bool value) noexcept
{
    if (!isValidTrack(id)) return false;
    tracks[static_cast<size_t>(id)].solo = value;
    publishRenderState();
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
    publishRenderState();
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

juce::String FITrackOffice::ReferenceAlignmentResult::summary() const
{
    if (!valid) return "Reference sequence comparison unavailable (both sequences need valid note events).";
    return "Reference sequence-shape similarity " + juce::String(overallSimilarity, 1)
        + "%; contour " + juce::String(contourSimilarity, 1)
        + "%; rhythm/duration " + juce::String(rhythmSimilarity, 1)
        + "%; compared events " + juce::String(comparedEvents)
        + ". Descriptive sequence matching only; not a style, raga or tala classification.";
}

FITrackOffice::ReferenceAlignmentResult FITrackOffice::compareNoteSequences(
    const std::vector<NoteEvent>& candidate, const std::vector<NoteEvent>& reference)
{
    ReferenceAlignmentResult result;
    const auto validSequence = [](const std::vector<NoteEvent>& notes)
    {
        if (notes.empty() || notes.size() > 100000) return false;
        for (const auto& note : notes)
            if (note.note < 0 || note.note > 127 || !std::isfinite(note.startBeat)
                || !std::isfinite(note.lengthBeats) || note.startBeat < 0.0
                || note.lengthBeats <= 0.0 || note.lengthBeats > 64.0)
                return false;
        return true;
    };
    if (!validSequence(candidate) || !validSequence(reference)) return result;

    auto sample = [](const std::vector<NoteEvent>& input)
    {
        auto sorted = input;
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b)
        {
            if (a.startBeat != b.startBeat) return a.startBeat < b.startBeat;
            return a.note < b.note;
        });
        constexpr size_t maximumSamples = 256;
        if (sorted.size() <= maximumSamples) return sorted;
        std::vector<NoteEvent> reduced;
        reduced.reserve(maximumSamples);
        for (size_t i = 0; i < maximumSamples; ++i)
        {
            const size_t index = i * (sorted.size() - 1) / (maximumSamples - 1);
            reduced.push_back(sorted[index]);
        }
        return reduced;
    };
    const auto a = sample(candidate);
    const auto b = sample(reference);
    if (a.empty() || b.empty()) return result;

    struct Feature { double interval = 0.0, onset = 0.0, duration = 1.0; };
    auto features = [](const std::vector<NoteEvent>& notes)
    {
        std::vector<Feature> values(notes.size());
        for (size_t i = 0; i < notes.size(); ++i)
        {
            values[i].duration = notes[i].lengthBeats;
            if (i > 0)
            {
                values[i].interval = static_cast<double>(notes[i].note - notes[i - 1].note);
                values[i].onset = juce::jmax(0.0, notes[i].startBeat - notes[i - 1].startBeat);
            }
        }
        return values;
    };
    const auto af = features(a);
    const auto bf = features(b);

    auto dtwSimilarity = [&](int mode)
    {
        struct Cell { double cost = std::numeric_limits<double>::infinity(); int steps = 0; };
        const size_t rows = af.size() + 1, columns = bf.size() + 1;
        std::vector<Cell> dp(rows * columns);
        dp[0] = { 0.0, 0 };
        auto localCost = [&](size_t i, size_t j)
        {
            const auto& x = af[i - 1];
            const auto& y = bf[j - 1];
            const double pitch = juce::jmin(1.0, std::abs(x.interval - y.interval) / 24.0);
            const double onset = juce::jmin(1.0,
                std::abs(std::log((x.onset + 0.0625) / (y.onset + 0.0625))) / std::log(8.0));
            const double duration = juce::jmin(1.0,
                std::abs(std::log(x.duration / y.duration)) / std::log(8.0));
            if (mode == 0) return pitch;
            if (mode == 1) return 0.5 * onset + 0.5 * duration;
            return 0.45 * pitch + 0.275 * onset + 0.275 * duration;
        };
        for (size_t i = 1; i < rows; ++i)
            for (size_t j = 1; j < columns; ++j)
            {
                const size_t candidates[3] { (i - 1) * columns + (j - 1),
                                             (i - 1) * columns + j,
                                             i * columns + (j - 1) };
                const Cell* best = nullptr;
                double bestAverage = std::numeric_limits<double>::infinity();
                for (const auto index : candidates)
                {
                    const auto& previous = dp[index];
                    if (!std::isfinite(previous.cost)) continue;
                    const double average = previous.steps == 0 ? 0.0 : previous.cost / previous.steps;
                    if (best == nullptr || average < bestAverage)
                    { best = &previous; bestAverage = average; }
                }
                if (best != nullptr)
                    dp[i * columns + j] = { best->cost + localCost(i, j), best->steps + 1 };
            }
        const auto& final = dp.back();
        if (final.steps <= 0 || !std::isfinite(final.cost)) return 0.0;
        return juce::jlimit(0.0, 100.0, (1.0 - final.cost / final.steps) * 100.0);
    };

    result.valid = true;
    result.comparedEvents = static_cast<int>(juce::jmin(a.size(), b.size()));
    result.contourSimilarity = dtwSimilarity(0);
    result.rhythmSimilarity = dtwSimilarity(1);
    result.overallSimilarity = dtwSimilarity(2);
    return result;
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
                 << "Existing note events: " << static_cast<int>(track.notes.size()) << "\n";
    if (reference == ReferenceMode::ExternalMidi)
    {
        std::vector<NoteEvent> referenceNotes;
        double referenceTempo = 120.0;
        juce::String referenceReport;
        if (readExternalReferenceNotes(referenceNotes, referenceTempo, referenceReport))
        {
            int minPitch = 127, maxPitch = 0;
            std::array<int, 12> pitchClassCounts {};
            std::array<int, 16> onsetPositions {};
            std::array<int, 8> durationBuckets {};
            std::vector<int> orderedPitches;
            double totalBeatError = 0.0;
            for (const auto& note : referenceNotes)
            {
                minPitch = juce::jmin(minPitch, note.note);
                maxPitch = juce::jmax(maxPitch, note.note);
                ++pitchClassCounts[static_cast<size_t>(note.note % 12)];
                const double fractionalBeat = note.startBeat - std::floor(note.startBeat);
                const int onsetStep = juce::jlimit(0, 15, juce::roundToInt(fractionalBeat * 16.0));
                ++onsetPositions[static_cast<size_t>(onsetStep)];
                const double nearestGrid = std::round(note.startBeat * 16.0) / 16.0;
                totalBeatError += std::abs(note.startBeat - nearestGrid);
                const int durationBucket = note.lengthBeats <= 0.25 ? 0
                    : (note.lengthBeats <= 0.5 ? 1 : (note.lengthBeats <= 1.0 ? 2
                    : (note.lengthBeats <= 2.0 ? 3 : (note.lengthBeats <= 4.0 ? 4
                    : (note.lengthBeats <= 8.0 ? 5 : (note.lengthBeats <= 16.0 ? 6 : 7))))));
                ++durationBuckets[static_cast<size_t>(durationBucket)];
                orderedPitches.push_back(note.note);
            }
            juce::String pitchClasses, onsets, durations, contour;
            for (int i = 0; i < 12; ++i)
                if (pitchClassCounts[static_cast<size_t>(i)] > 0)
                    pitchClasses << i << ":" << pitchClassCounts[static_cast<size_t>(i)] << " ";
            for (int i = 0; i < 16; ++i)
                if (onsetPositions[static_cast<size_t>(i)] > 0)
                    onsets << i << "/16=" << onsetPositions[static_cast<size_t>(i)] << " ";
            const juce::StringArray durationLabels { "<=0.25", "0.25-0.5", "0.5-1", "1-2", "2-4", "4-8", "8-16", ">16" };
            for (int i = 0; i < 8; ++i)
                if (durationBuckets[static_cast<size_t>(i)] > 0)
                    durations << durationLabels[i] << "beats=" << durationBuckets[static_cast<size_t>(i)] << " ";
            for (size_t i = 1; i < orderedPitches.size() && i <= 16; ++i)
            {
                const int delta = orderedPitches[i] - orderedPitches[i - 1];
                if (contour.isNotEmpty()) contour << ", ";
                contour << (delta > 0 ? "+" : "") << delta;
            }
            if (!track.notes.empty())
            {
                const auto alignment = compareNoteSequences(track.notes, referenceNotes);
                instructions << "Existing track/reference alignment profile: " << alignment.summary() << "\n";
                auto timingPreview = track.notes;
                if (alignPhraseTimingToReference(timingPreview, referenceNotes))
                {
                    instructions << "Reference-timing preview (candidate pitches retained; first 12 events): ";
                    for (size_t previewIndex = 0; previewIndex < timingPreview.size() && previewIndex < 12; ++previewIndex)
                    {
                        const auto& event = timingPreview[previewIndex];
                        instructions << event.note << "@" << juce::String(event.startBeat, 3)
                                     << "+" << juce::String(event.lengthBeats, 3) << " ";
                    }
                    instructions << "\n";
                }
            }
            instructions << "External MIDI parsed notes: " << static_cast<int>(referenceNotes.size())
                         << "; reference tempo: " << juce::String(referenceTempo, 1)
                         << " BPM; pitch span: " << minPitch << "-" << maxPitch << ".\n"
                         << "Reference pitch-class counts (not key detection): " << (pitchClasses.isEmpty() ? "none" : pitchClasses) << "\n"
                         << "Reference onset grid counts (1/16; not tala identification): " << (onsets.isEmpty() ? "none" : onsets) << "\n"
                         << "Reference duration buckets: " << (durations.isEmpty() ? "none" : durations) << "\n"
                         << "Reference interval preview (sequential notes, no voice separation): " << (contour.isEmpty() ? "none" : contour) << "\n"
                         << "Mean onset deviation from 1/16 grid: " << juce::String(totalBeatError / referenceNotes.size(), 4) << " beats.\n"
                         << "Use these objective profiles only as a timing/range/structure reference. Do not copy its melody verbatim or infer tradition/style from the statistics.\n";
        }
        else
            instructions << "External MIDI parser note: " << referenceReport << "\n";
    }
    instructions << "Preserve the track role, reference alignment and all BOSS-2 music rules. "
                 << "Return a proposed plan and a final MBP_NOTES| line with comma-separated pitch,velocity,startBeat,lengthBeats events; "
                 << "do not overwrite the current track until BOSS-2 approves it.\n"
                 << additional.substring(0, 2000);
    const auto taskId = boss2.delegateTask(office::MemberId::Boss1Composer,
        "FI " + operationName(operation) + " — " + track.name, instructions,
        office::TaskPriority::High);
    if (taskId.isNotEmpty())
        requests.push_back({ taskId, id, operation });
    return taskId;
}

bool FITrackOffice::alignPhraseTimingToReference(std::vector<NoteEvent>& candidate,
                                                            const std::vector<NoteEvent>& reference,
                                                            double strength)
{
    const auto valid = [](const std::vector<NoteEvent>& notes)
    {
        if (notes.empty() || notes.size() > 100000) return false;
        for (const auto& note : notes)
            if (note.note < 0 || note.note > 127 || note.velocity < 1 || note.velocity > 127
                || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
                || note.startBeat < 0.0 || note.lengthBeats <= 0.0 || note.lengthBeats > 64.0)
                return false;
        return true;
    };
    if (!valid(candidate) || !valid(reference) || !std::isfinite(strength)) return false;
    strength = juce::jlimit(0.0, 1.0, strength);
    auto orderedCandidate = candidate;
    auto orderedReference = reference;
    const auto byStart = [](const NoteEvent& a, const NoteEvent& b)
    {
        if (a.startBeat != b.startBeat) return a.startBeat < b.startBeat;
        return a.note < b.note;
    };
    std::stable_sort(orderedCandidate.begin(), orderedCandidate.end(), byStart);
    std::stable_sort(orderedReference.begin(), orderedReference.end(), byStart);
    const double candidateStart = orderedCandidate.front().startBeat;
    const double referenceStart = orderedReference.front().startBeat;
    const double candidateEnd = std::max_element(orderedCandidate.begin(), orderedCandidate.end(),
        [](const auto& a, const auto& b) { return a.startBeat + a.lengthBeats < b.startBeat + b.lengthBeats; })
        ->startBeat + std::max_element(orderedCandidate.begin(), orderedCandidate.end(),
        [](const auto& a, const auto& b) { return a.startBeat + a.lengthBeats < b.startBeat + b.lengthBeats; })
        ->lengthBeats;
    const double referenceEnd = std::max_element(orderedReference.begin(), orderedReference.end(),
        [](const auto& a, const auto& b) { return a.startBeat + a.lengthBeats < b.startBeat + b.lengthBeats; })
        ->startBeat + std::max_element(orderedReference.begin(), orderedReference.end(),
        [](const auto& a, const auto& b) { return a.startBeat + a.lengthBeats < b.startBeat + b.lengthBeats; })
        ->lengthBeats;
    const double candidateSpan = candidateEnd - candidateStart;
    const double referenceSpan = referenceEnd - referenceStart;
    if (candidateSpan <= 0.0 || referenceSpan <= 0.0) return false;

    double previousStart = candidateStart;
    for (auto& note : orderedCandidate)
    {
        const double originalPosition = (note.startBeat - candidateStart) / candidateSpan;
        const auto upper = std::lower_bound(orderedReference.begin(), orderedReference.end(),
            originalPosition,
            [referenceStart, referenceSpan](const NoteEvent& note, double position)
            {
                return (note.startBeat - referenceStart) / referenceSpan < position;
            });
        auto nearest = upper;
        if (upper == orderedReference.end())
            nearest = std::prev(orderedReference.end());
        else if (upper != orderedReference.begin())
        {
            const auto lower = std::prev(upper);
            const double lowerPosition = (lower->startBeat - referenceStart) / referenceSpan;
            const double upperPosition = (upper->startBeat - referenceStart) / referenceSpan;
            if (std::abs(lowerPosition - originalPosition) <= std::abs(upperPosition - originalPosition))
                nearest = lower;
        }
        const double referencePosition = (nearest->startBeat - referenceStart) / referenceSpan;
        const double alignedPosition = juce::jlimit(0.0, 1.0,
            originalPosition * (1.0 - strength) + referencePosition * strength);
        const double newStart = juce::jmax(previousStart,
            candidateStart + alignedPosition * candidateSpan);
        const double originalDuration = note.lengthBeats / candidateSpan;
        const double referenceDuration = nearest->lengthBeats / referenceSpan;
        const double duration = juce::jlimit(0.0625, 64.0,
            candidateSpan * (originalDuration * (1.0 - strength) + referenceDuration * strength));
        note.startBeat = newStart;
        note.lengthBeats = duration;
        previousStart = newStart;
    }
    candidate = std::move(orderedCandidate);
    return true;
}

bool FITrackOffice::validateNotes(const std::vector<NoteEvent>& notes) noexcept
{
    if (notes.empty() || notes.size() > 100000)
        return false;
    for (const auto& note : notes)
        if (note.note < 0 || note.note > 127 || note.velocity < 1 || note.velocity > 127
            || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
            || note.startBeat < 0.0 || note.lengthBeats <= 0.0 || note.lengthBeats > 64.0)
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
    redoHistory[static_cast<size_t>(id)].clear();
}

bool FITrackOffice::setTrackNotes(int id, const std::vector<NoteEvent>& notes)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].locked || notes.size() > 100000)
        return false;
    for (const auto& note : notes)
        if (note.note < 0 || note.note > 127 || note.velocity < 1 || note.velocity > 127
            || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
            || note.startBeat < 0.0 || note.lengthBeats <= 0.0 || note.lengthBeats > 64.0)
            return false;
    pushHistory(id);
    tracks[static_cast<size_t>(id)].notes = notes;
    publishRenderState();
    return true;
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

    pushHistory(request->trackId);
    tracks[static_cast<size_t>(request->trackId)].notes = notes;
    requests.erase(request);
    publishRenderState();
    return true;
}

int FITrackOffice::syncApprovedResults()
{
    int applied = 0;
    for (size_t index = 0; index < requests.size();)
    {
        const auto taskId = requests[index].taskId;
        const auto* task = boss2.findTask(taskId);
        if (task == nullptr || task->status != office::TaskStatus::Approved)
        {
            ++index;
            continue;
        }

        const auto marker = task->latestReport.indexOfIgnoreCase("MBP_NOTES|");
        if (marker < 0)
        {
            ++index;
            continue;
        }
        auto encoded = task->latestReport.substring(marker + juce::String("MBP_NOTES|").length());
        const auto lineEnd = encoded.indexOfAnyOf("\r\n");
        if (lineEnd >= 0) encoded = encoded.substring(0, lineEnd);

        juce::StringArray events;
        events.addTokens(encoded, ";", {});
        std::vector<NoteEvent> notes;
        notes.reserve(static_cast<size_t>(events.size()));
        bool valid = !events.isEmpty() && events.size() <= 512;
        for (const auto& event : events)
        {
            juce::StringArray fields;
            fields.addTokens(event, ",", {});
            if (fields.size() != 4) { valid = false; break; }
            notes.push_back({ fields[0].getIntValue(), fields[1].getIntValue(),
                              fields[2].getDoubleValue(), fields[3].getDoubleValue() });
        }
        if (valid && validateNotes(notes) && applyApprovedResult(taskId, notes))
            ++applied;
        else
            ++index;
    }
    return applied;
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
    auto& redo = redoHistory[static_cast<size_t>(id)];
    redo.push_back(tracks[static_cast<size_t>(id)]);
    if (static_cast<int>(redo.size()) > maximumHistory) redo.erase(redo.begin());
    tracks[static_cast<size_t>(id)] = versions.back();
    versions.pop_back();
    publishRenderState();
    return true;
}

bool FITrackOffice::redoTrack(int id)
{
    if (!isValidTrack(id) || tracks[static_cast<size_t>(id)].locked)
        return false;
    auto& redo = redoHistory[static_cast<size_t>(id)];
    if (redo.empty()) return false;
    auto& versions = history[static_cast<size_t>(id)];
    versions.push_back(tracks[static_cast<size_t>(id)]);
    if (static_cast<int>(versions.size()) > maximumHistory) versions.erase(versions.begin());
    tracks[static_cast<size_t>(id)] = redo.back();
    redo.pop_back();
    publishRenderState();
    return true;
}

int FITrackOffice::historyDepth(int id) const noexcept
{
    return isValidTrack(id) ? static_cast<int>(history[static_cast<size_t>(id)].size()) : 0;
}

int FITrackOffice::redoDepth(int id) const noexcept
{
    return isValidTrack(id) ? static_cast<int>(redoHistory[static_cast<size_t>(id)].size()) : 0;
}

bool FITrackOffice::setExternalMidiReference(const juce::File& file)
{
    // An external reference occupies one of the twenty shared slots.
    if (activeTrackCount() >= maximumTracks)
        return false;
    if (!file.existsAsFile() || !(file.hasFileExtension(".mid") || file.hasFileExtension(".midi")))
    {
        useVocalMainMelodyReference();
        return false;
    }
    const auto previousPath = externalMidiPath;
    const auto previousMode = reference;
    externalMidiPath = file.getFullPathName();
    reference = ReferenceMode::ExternalMidi;
    std::vector<NoteEvent> parsedNotes;
    double parsedTempo = 120.0;
    juce::String parseReport;
    if (!readExternalReferenceNotes(parsedNotes, parsedTempo, parseReport))
    {
        externalMidiPath = previousPath;
        reference = previousMode;
        return false;
    }
    return true;
}

bool FITrackOffice::readExternalReferenceNotes(std::vector<NoteEvent>& notes,
                                                    double& tempoBpm,
                                                    juce::String& error) const
{
    notes.clear();
    tempoBpm = 120.0;
    if (reference != ReferenceMode::ExternalMidi || externalMidiPath.isEmpty())
    {
        error = "No external MIDI reference is selected.";
        return false;
    }
    const juce::File source(externalMidiPath);
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > 32 * 1024 * 1024)
    {
        error = "External MIDI reference is missing, empty or larger than 32 MB.";
        return false;
    }

    juce::FileInputStream input(source);
    if (!input.openedOk())
    {
        error = "Could not open the external MIDI reference.";
        return false;
    }
    juce::MidiFile midi;
    if (!midi.readFrom(input) || midi.getNumTracks() <= 0)
    {
        error = "The selected file is not a readable Standard MIDI File.";
        return false;
    }
    // JUCE reads Standard MIDI timestamps in ticks; convert them before
    // interpreting event times as seconds and mapping them onto beats.
    midi.convertTimestampTicksToSeconds();

    bool tempoFound = false;
    for (int trackIndex = 0; trackIndex < midi.getNumTracks() && !tempoFound; ++trackIndex)
    {
        const auto* sequence = midi.getTrack(trackIndex);
        if (sequence == nullptr) continue;
        for (int eventIndex = 0; eventIndex < sequence->getNumEvents(); ++eventIndex)
        {
            const auto* event = sequence->getEventPointer(eventIndex);
            if (event != nullptr && event->message.isTempoMetaEvent())
            {
                const double secondsPerQuarter = event->message.getTempoSecondsPerQuarterNote();
                if (std::isfinite(secondsPerQuarter) && secondsPerQuarter > 0.0)
                {
                    tempoBpm = juce::jlimit(20.0, 300.0, 60.0 / secondsPerQuarter);
                    tempoFound = true;
                    break;
                }
            }
        }
    }

    struct ActiveNote { double start = -1.0; int velocity = 96; };
    const double secondsPerBeat = 60.0 / tempoBpm;
    for (int trackIndex = 0; trackIndex < midi.getNumTracks(); ++trackIndex)
    {
        const auto* sequence = midi.getTrack(trackIndex);
        if (sequence == nullptr) continue;
        std::array<std::array<ActiveNote, 128>, 16> active {};
        for (int eventIndex = 0; eventIndex < sequence->getNumEvents(); ++eventIndex)
        {
            const auto* event = sequence->getEventPointer(eventIndex);
            if (event == nullptr) continue;
            const auto& message = event->message;
            if (!message.isNoteOn() && !message.isNoteOff()) continue;
            const int channel = juce::jlimit(1, 16, message.getChannel()) - 1;
            const int pitch = juce::jlimit(0, 127, message.getNoteNumber());
            auto& activeNote = active[static_cast<size_t>(channel)][static_cast<size_t>(pitch)];
            const double timestamp = event->message.getTimeStamp();
            if (!std::isfinite(timestamp) || timestamp < 0.0) continue;
            if (message.isNoteOn())
            {
                activeNote.start = timestamp;
                activeNote.velocity = juce::jlimit(1, 127, static_cast<int>(message.getVelocity()));
            }
            else if (activeNote.start >= 0.0 && timestamp > activeNote.start)
            {
                const double startBeat = activeNote.start / secondsPerBeat;
                const double lengthBeats = juce::jlimit(0.0625, 64.0,
                    (timestamp - activeNote.start) / secondsPerBeat);
                if (notes.size() >= 100000)
                {
                    error = "External MIDI reference exceeds the 100,000-note analysis limit.";
                    notes.clear();
                    return false;
                }
                notes.push_back({ pitch, activeNote.velocity, startBeat, lengthBeats });
                activeNote.start = -1.0;
            }
        }
    }

    if (notes.empty())
    {
        error = "The MIDI reference contains no complete note-on/note-off pairs.";
        return false;
    }
    std::sort(notes.begin(), notes.end(), [](const NoteEvent& a, const NoteEvent& b)
    {
        if (a.startBeat != b.startBeat) return a.startBeat < b.startBeat;
        return a.note < b.note;
    });
    error = "Parsed " + juce::String(static_cast<int>(notes.size())) + " note events at approximately "
        + juce::String(tempoBpm, 1) + " BPM. Source style and instrument identity still require interpretation.";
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
    pad.enabled = value.enabled;
    pad.velocity = juce::jlimit(1, 127, value.velocity);
    pad.stepMask = value.stepMask;
    pad.layer = value.layer;
    pad.locked = value.locked;
    publishRenderState();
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
    root->setProperty("schemaVersion", 2);
    root->setProperty("referenceMode", static_cast<int>(reference));
    root->setProperty("externalMidiPath", externalMidiPath);
    root->setProperty("tempoBpm", tempoBpmValue.load(std::memory_order_relaxed));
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
    juce::Array<juce::var> requestArray;
    for (const auto& request : requests)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("taskId", request.taskId);
        item->setProperty("trackId", request.trackId);
        item->setProperty("operation", static_cast<int>(request.operation));
        requestArray.add(juce::var(item));
    }
    root->setProperty("requests", requestArray);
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
    const auto storedState = config.getString("fi.office.state").trim();
    const auto parsed = juce::JSON::parse(storedState);
    if (storedState.isEmpty())
    {
        static const char* legacyNames[] = {
            "Bassline", "Pluck", "Synth Lead", "Pad / Chords",
            "Drums / Percussion", "Piano", "Strings", "Vocal Melody"
        };
        std::array<Track, maximumTracks> migrated {};
        bool foundLegacyArrangement = false;
        bool foundSectionMasks = false;
        const int selectedSection = juce::jlimit(0, 7, config.getInt("song.activeSection", 0));
        for (int section = 0; section < 8; ++section)
            for (int trackIndex = 0; trackIndex < 8; ++trackIndex)
                if (config.getInt("song.section." + juce::String(section) + ".track."
                    + juce::String(trackIndex) + ".mask", -1) >= 0)
                    foundSectionMasks = true;
        const int firstSection = foundSectionMasks ? 0 : selectedSection;
        const int lastSection = foundSectionMasks ? 7 : selectedSection;
        for (int trackIndex = 0; trackIndex < 8; ++trackIndex)
        {
            const auto key = "arrangement.track." + juce::String(trackIndex) + ".";
            const int baseMask = config.getInt(key + "mask", -1);
            if (baseMask < 0) continue;
            foundLegacyArrangement = true;
            auto& track = migrated[static_cast<size_t>(trackIndex)];
            track.id = trackIndex;
            track.name = config.getString(key + "name", legacyNames[trackIndex]).substring(0, 64);
            if (track.name.isEmpty()) track.name = legacyNames[trackIndex];
            track.instrumentLabel = config.getString(key + "instrument", "Assign FL Studio VST in Patcher").substring(0, 128);
            track.midiChannel = trackIndex + 1;
            track.active = config.getInt(key + "enabled", 1) != 0;
            track.muted = config.getInt(key + "muted", 0) != 0;
            track.solo = config.getInt(key + "solo", 0) != 0;
            track.locked = config.getInt(key + "locked", 0) != 0;
            track.volume = juce::jlimit(0.0f, 1.0f, config.getInt(key + "volume", 800) / 1000.0f);
            track.pan = juce::jlimit(-1.0f, 1.0f, config.getInt(key + "pan", 0) / 1000.0f);
            const int rootNote = juce::jlimit(0, 127, config.getInt(key + "root", trackIndex == 0 ? 36 : 60));
            const int scale = juce::jlimit(0, 1, config.getInt(key + "scale", 0));
            const int velocity = juce::jlimit(1, 127, config.getInt(key + "velocity", 100));
            const double gate = juce::jlimit(0.10, 1.0, config.getInt(key + "gate", 780) / 1000.0);
            int stepDivision = config.getInt(key + "division", 4);
            if (stepDivision != 1 && stepDivision != 2 && stepDivision != 4) stepDivision = 4;
            const int tempo = config.getInt(key + "tempo", 11000);
            if (trackIndex == 0 && tempo > 0) setTempoBpm(juce::jlimit(30.0, 300.0, tempo / 100.0));
            const int major[] = { 0, 2, 4, 5, 7, 9, 11 };
            const int minor[] = { 0, 2, 3, 5, 7, 8, 10 };
            double sectionStartBeat = 0.0;
            for (int section = firstSection; section <= lastSection; ++section)
            {
                const auto sectionPrefix = "song.section." + juce::String(section) + ".";
                const int bars = juce::jlimit(1, 64, config.getInt(sectionPrefix + "bars", 4));
                const int mask = juce::jlimit(0, 65535, config.getInt(
                    sectionPrefix + "track." + juce::String(trackIndex) + ".mask", baseMask));
                if (track.active)
                {
                    const double sectionBeats = bars * 4.0;
                    const double patternBeats = 16.0 / stepDivision;
                    const int repeats = static_cast<int>(std::ceil(sectionBeats / patternBeats));
                    for (int repeat = 0; repeat < repeats; ++repeat)
                        for (int step = 0; step < 16; ++step)
                            if ((static_cast<unsigned int>(mask) & (1u << step)) != 0u)
                            {
                                const double startBeat = sectionStartBeat + repeat * patternBeats
                                    + static_cast<double>(step) / stepDivision;
                                if (startBeat >= sectionStartBeat + sectionBeats) continue;
                                const int degree = step % 7, octave = step / 7;
                                const int pitch = juce::jlimit(0, 127, rootNote
                                    + (scale == 0 ? major[degree] : minor[degree]) + octave * 12);
                                track.notes.push_back({ pitch, velocity, startBeat,
                                    juce::jmax(0.0625, gate / stepDivision) });
                            }
                }
                sectionStartBeat += bars * 4.0;
            }
            if (track.notes.size() > 100000) return false;
        }
        if (!foundLegacyArrangement) return false;
        tracks = std::move(migrated);
        for (auto& versions : history) versions.clear();
        for (auto& versions : redoHistory) versions.clear();
        requests.clear();
        reference = ReferenceMode::VocalMainMelody;
        externalMidiPath.clear();
        for (int i = 0; i < maximumTracks; ++i)
            if (tracks[static_cast<size_t>(i)].active)
            {
                Track initial; initial.id = i;
                history[static_cast<size_t>(i)].push_back(std::move(initial));
            }
        publishRenderState();
        saveToConfig(config);
        return true;
    }
    if (!parsed.isObject()) return false;
    const auto trackArray = parsed.getProperty("tracks", {});
    const auto padArray = parsed.getProperty("pads", {});
    const auto requestArray = parsed.getProperty("requests", {});
    if (!trackArray.isArray() || trackArray.getArray()->size() != maximumTracks
        || !padArray.isArray() || padArray.getArray()->size() != percussionPadCount
        || (!requestArray.isVoid() && !requestArray.isArray()))
        return false;
    std::array<Track, maximumTracks> loadedTracks {};
    // Version-1 FI state reserved track 0 for percussion. Shift composition tracks 1..19 to 0..18.
    const auto firstStored = (*trackArray.getArray())[0];
    const bool legacyPercussionSlot = static_cast<bool>(firstStored.getProperty("percussion", false));
    for (int i = 0; i < maximumTracks; ++i)
    {
        const int sourceIndex = legacyPercussionSlot ? i + 1 : i;
        if (sourceIndex >= maximumTracks) break;
        const auto item = (*trackArray.getArray())[sourceIndex];
        Track track;
        track.id = i;
        track.name = item.getProperty("name", {}).toString();
        track.instrumentLabel = item.getProperty("instrument", {}).toString();
        track.midiChannel = juce::jlimit(1, 16, static_cast<int>(item.getProperty("channel", 1)));
        track.active = static_cast<bool>(item.getProperty("active", false));
        track.percussion = false;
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
        if (layer < 0 || layer > 3) return false;
        loadedPads[static_cast<size_t>(i)] = {
            static_cast<bool>(item.getProperty("enabled", false)),
            static_cast<bool>(item.getProperty("locked", false)),
            juce::jlimit(1, 127, static_cast<int>(item.getProperty("velocity", 96))),
            static_cast<std::uint16_t>(static_cast<int>(item.getProperty("mask", 0x1111))),
            static_cast<PadLayer>(layer) };
    }
    std::vector<WorkRequest> loadedRequests;
    if (requestArray.isArray())
        for (const auto& item : *requestArray.getArray())
        {
            const auto taskId = item.getProperty("taskId", {}).toString();
            const int trackId = static_cast<int>(item.getProperty("trackId", -1));
            const int operation = static_cast<int>(item.getProperty("operation", 1));
            if (taskId.isNotEmpty() && trackId >= 0 && trackId < maximumTracks
                && loadedTracks[static_cast<size_t>(trackId)].active
                && operation >= 0 && operation <= 1)
                loadedRequests.push_back({ taskId, trackId, static_cast<Operation>(operation) });
        }
    const int schemaVersion = static_cast<int>(parsed.getProperty("schemaVersion", 1));
    if (schemaVersion < 1 || schemaVersion > 2) return false;
    const int mode = static_cast<int>(parsed.getProperty("referenceMode", 2));
    if (mode < 0 || mode > 2) return false;
    const int loadedCompositionCount = static_cast<int>(std::count_if(loadedTracks.begin(), loadedTracks.end(),
        [](const Track& track) { return track.active; }));
    if (loadedCompositionCount > maximumTracks - (mode == static_cast<int>(ReferenceMode::ExternalMidi) ? 1 : 0))
        return false;
    tracks = std::move(loadedTracks);
    pads = std::move(loadedPads);
    for (auto& versions : history) versions.clear();
    for (auto& versions : redoHistory) versions.clear();
    reference = static_cast<ReferenceMode>(mode);
    externalMidiPath = parsed.getProperty("externalMidiPath", {}).toString();
    const double restoredTempo = static_cast<double>(parsed.getProperty("tempoBpm", 100.0));
    tempoBpmValue.store(std::isfinite(restoredTempo) ? juce::jlimit(20.0, 300.0, restoredTempo) : 100.0, std::memory_order_relaxed);
    if (reference == ReferenceMode::ExternalMidi)
    {
        std::vector<NoteEvent> verifiedReference;
        double referenceTempo = 120.0;
        juce::String referenceError;
        if (!juce::File(externalMidiPath).existsAsFile()
            || !readExternalReferenceNotes(verifiedReference, referenceTempo, referenceError))
            useVocalMainMelodyReference();
    }
    for (auto& versions : history) versions.clear();
    requests = std::move(loadedRequests);
    publishRenderState();
    return true;
}
}
