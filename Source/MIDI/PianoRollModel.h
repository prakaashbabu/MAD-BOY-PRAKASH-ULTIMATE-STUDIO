#pragma once

#include <JuceHeader.h>
#include <array>
#include <cstdint>
#include <vector>

namespace mbp
{
/**
    Tick-based, UI-independent source of truth for the integrated Piano Roll.
    Pixel coordinates never enter this model. One quarter note is 960 ticks.
*/
class PianoRollModel
{
public:
    static constexpr int trackCount = 20;
    static constexpr int ticksPerQuarter = 960;
    static constexpr int defaultVelocity = 96;

    struct Note
    {
        std::uint64_t id = 0;
        int key = 60;
        std::int64_t startTick = 0;
        std::int64_t lengthTicks = 480;
        int velocity = defaultVelocity;
        int pan = 0;
        int release = 64;
        int modulation = 0;
        int expression = 127;
        int pitchBend = 0;

        bool isValid() const noexcept;
    };

    struct Track
    {
        juce::String name;
        int midiChannel = 1;
        bool muted = false;
        bool solo = false;
        std::vector<Note> notes;
    };

    PianoRollModel();

    const Track& getTrack(int index) const noexcept;
    Track getTrackSnapshot(int index) const;
    int importMidiFileToTracks(const juce::File& file, int firstTrack);
    bool setTrackName(int index, const juce::String& name);
    bool setTrackMuted(int index, bool muted);
    bool setTrackSolo(int index, bool solo);

    std::uint64_t addNote(int track, int key, std::int64_t startTick,
                          std::int64_t lengthTicks, int velocity = defaultVelocity);
    bool moveNote(int track, std::uint64_t noteId, std::int64_t newStartTick, int newKey);
    bool resizeNote(int track, std::uint64_t noteId, std::int64_t newLengthTicks);
    bool setNoteVelocity(int track, std::uint64_t noteId, int velocity);
    bool deleteNote(int track, std::uint64_t noteId);
    void clearTrack(int track);

    int quantizeTrack(int track, std::int64_t gridTicks, float strength = 1.0f);
    int transposeTrack(int track, int semitones);
    int humanizeTrack(int track, std::uint32_t seed, int timingRangeTicks,
                      int velocityRange);

    juce::ValueTree toValueTree() const;
    bool fromValueTree(const juce::ValueTree& state);

private:
    static bool validTrack(int index) noexcept;
    static std::int64_t quantized(std::int64_t tick, std::int64_t grid) noexcept;
    std::array<Track, trackCount> tracks;
    std::uint64_t nextNoteId = 1;
};
}
