#include "FINoteSnapshot.h"
#include <cmath>
#include <memory>

namespace mbp::fi
{
FINoteSnapshot::FINoteSnapshot()
    : buffers(std::make_unique<std::array<Snapshot, 3>>())
{
}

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

    const int current = publishedIndex.load(std::memory_order_seq_cst);
    int target = -1;
    for (int i = 0; i < 3; ++i)
        if (i != current && readerCounts[static_cast<std::size_t>(i)].load(std::memory_order_seq_cst) == 0)
        {
            target = i;
            break;
        }
    if (target < 0)
        return false;

    auto& snapshots = *buffers;
    snapshots[static_cast<std::size_t>(target)] = snapshots[static_cast<std::size_t>(current)];
    auto& destination = snapshots[static_cast<std::size_t>(target)].tracks[static_cast<std::size_t>(trackId)];
    destination.active = active;
    destination.muted = muted;
    destination.solo = solo;
    destination.midiChannel = channel;
    destination.noteCount = count;
    for (std::size_t i = 0; i < count; ++i)
        destination.notes[i] = notes[i];

    snapshots[static_cast<std::size_t>(target)].generation =
        snapshots[static_cast<std::size_t>(current)].generation + 1;
    publishedIndex.store(target, std::memory_order_seq_cst);
    return true;
}

const FINoteSnapshot::Snapshot* FINoteSnapshot::acquireRead(int& token) noexcept
{
    token = -1;
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        const int candidate = publishedIndex.load(std::memory_order_seq_cst);
        auto& readers = readerCounts[static_cast<std::size_t>(candidate)];
        readers.fetch_add(1, std::memory_order_seq_cst);

        // Do not inspect the candidate until its publication is revalidated.
        // A writer may have started reusing this formerly-published buffer
        // before our lease was registered; the recheck makes that attempt fail.
        if (publishedIndex.load(std::memory_order_seq_cst) == candidate)
        {
            token = candidate;
            return &(*buffers)[static_cast<std::size_t>(candidate)];
        }

        readers.fetch_sub(1, std::memory_order_seq_cst);
    }
    return nullptr;
}

void FINoteSnapshot::releaseRead(int token) noexcept
{
    if (token >= 0 && token < 3)
        readerCounts[static_cast<std::size_t>(token)].fetch_sub(1, std::memory_order_seq_cst);
}
}
