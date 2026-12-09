#include "FINoteSnapshot.h"
#include <cmath>

namespace mbp::fi
{
bool FINoteSnapshot::publishTrack(int trackId, const Note* notes, std::size_t count,
                                  int channel, bool active, bool muted, bool solo) noexcept
{
    if (trackId < 0 || trackId >= maximumTracks || count > maximumNotesPerTrack
        || (count > 0 && notes == nullptr) || channel < 1 || channel > 16)
        return false;

    for (std::size_t i = 0; i < count; ++i)
        if (notes[i].note < 0 || notes[i].note > 127
            || notes[i].velocity < 1 || notes[i].velocity > 127
            || !std::isfinite(notes[i].startBeat) || notes[i].startBeat < 0.0
            || !std::isfinite(notes[i].lengthBeats) || notes[i].lengthBeats <= 0.0)
            return false;

    const int current = publishedIndex.load(std::memory_order_acquire);
    const int reading = readerIndex.load(std::memory_order_acquire);
    int target = -1;
    for (int i = 0; i < 3; ++i)
        if (i != current && i != reading) { target = i; break; }
    if (target < 0)
        return false;

    // Copy the last complete project snapshot, then replace only this track.
    buffers[static_cast<std::size_t>(target)] = buffers[static_cast<std::size_t>(current)];
    auto& destination = buffers[static_cast<std::size_t>(target)].tracks[static_cast<std::size_t>(trackId)];
    destination.active = active;
    destination.muted = muted;
    destination.solo = solo;
    destination.midiChannel = channel;
    destination.noteCount = count;
    for (std::size_t i = 0; i < count; ++i)
        destination.notes[i] = notes[i];

    buffers[static_cast<std::size_t>(target)].generation =
        buffers[static_cast<std::size_t>(current)].generation + 1;
    publishedIndex.store(target, std::memory_order_release);
    return true;
}

const FINoteSnapshot::Snapshot* FINoteSnapshot::acquireRead(int& token) noexcept
{
    token = -1;
    const int candidate = publishedIndex.load(std::memory_order_acquire);
    readerIndex.store(candidate, std::memory_order_release);

    // A writer may have published a different buffer between our first load
    // and reader announcement. In that case do not touch the stale buffer.
    if (publishedIndex.load(std::memory_order_acquire) != candidate)
    {
        readerIndex.store(-1, std::memory_order_release);
        return nullptr;
    }

    token = candidate;
    return &buffers[static_cast<std::size_t>(candidate)];
}

void FINoteSnapshot::releaseRead(int token) noexcept
{
    if (token >= 0 && token < 3)
        readerIndex.store(-1, std::memory_order_release);
}
}
