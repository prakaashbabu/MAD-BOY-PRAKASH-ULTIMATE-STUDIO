#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace mbp::fi
{
/**
    Fixed-capacity, immutable-while-read publication channel for FI note data.

    Control/message thread: publishTrack().
    Audio thread: acquireRead(), consume the returned snapshot, releaseRead().

    The audio thread never touches FITrackOffice vectors, allocates memory, or
    takes a mutex. A single writer and a single reader are supported.
*/
class FINoteSnapshot final
{
public:
    static constexpr int maximumTracks = 20;
    static constexpr std::size_t maximumNotesPerTrack = 2048;

    struct Note
    {
        int note = 60;
        int velocity = 96;
        double startBeat = 0.0;
        double lengthBeats = 1.0;
    };

    struct Track
    {
        bool active = false;
        bool muted = false;
        bool solo = false;
        int midiChannel = 1;
        std::size_t noteCount = 0;
        std::array<Note, maximumNotesPerTrack> notes {};
    };

    struct Snapshot
    {
        std::uint64_t generation = 0;
        std::array<Track, maximumTracks> tracks {};
    };

    FINoteSnapshot() noexcept = default;

    // Returns false for invalid track data or when no spare publication buffer
    // is available. Existing published data remains unchanged on failure.
    bool publishTrack(int trackId, const Note* notes, std::size_t noteCount,
                      int midiChannel, bool active, bool muted, bool solo) noexcept;

    // Returns nullptr only if a concurrent publication invalidated the first
    // read attempt. The caller must releaseRead(token) after a successful read.
    const Snapshot* acquireRead(int& token) noexcept;
    void releaseRead(int token) noexcept;

private:
    std::array<Snapshot, 3> buffers {};
    std::atomic<int> publishedIndex { 0 };
    std::atomic<int> readerIndex { -1 };
};
}
