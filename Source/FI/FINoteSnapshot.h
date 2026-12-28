#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace mbp::fi
{
/**
    Fixed-capacity, immutable-while-read publication channel for FI note data.

    The three fixed-capacity snapshots are allocated once when the channel is
    constructed. This keeps large buffers off the plug-in/test thread stack;
    publishTrack() and the audio-thread read path remain allocation-free.
    A single writer and multiple concurrent readers are supported.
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

    FINoteSnapshot();

    bool publishTrack(int trackId, const Note* notes, std::size_t noteCount,
                      int midiChannel, bool active, bool muted, bool solo) noexcept;

    const Snapshot* acquireRead(int& token) noexcept;
    void releaseRead(int token) noexcept;

private:
    std::unique_ptr<std::array<Snapshot, 3>> buffers;
    std::atomic<int> publishedIndex { 0 };
    std::array<std::atomic<unsigned int>, 3> readerCounts { std::atomic<unsigned int>{0}, std::atomic<unsigned int>{0}, std::atomic<unsigned int>{0} };
};
}
