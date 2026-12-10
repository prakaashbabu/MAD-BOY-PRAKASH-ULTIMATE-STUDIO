#pragma once
#include "FITrackOffice.h"
#include <cstdint>
#include <vector>

namespace mbp::fi
{
// Deterministic, host-independent editing operations used by the Piano Roll UI.
// Time is expressed in quarter-note beats; MIDI pitches and velocities are bounded.
class FIPianoRollTools final
{
public:
    enum class Snap { None, Bar, Beat, HalfBeat, QuarterBeat, EighthBeat, SixteenthBeat, ThirtySecondBeat, Triplet };
    enum class Chord { Major, Minor, Diminished, Augmented, Sus2, Sus4, Major7, Minor7, Dominant7 };
    enum class Arpeggio { Up, Down, UpDown, DownUp };

    static double snapInterval(Snap snap) noexcept;
    static double snapBeat(double beat, Snap snap) noexcept;
    static void quantize(std::vector<FITrackOffice::NoteEvent>& notes, Snap snap, double strength = 1.0) noexcept;
    static void quantizeToInterval(std::vector<FITrackOffice::NoteEvent>& notes, double intervalBeats, double strength = 1.0) noexcept;
    static void transpose(std::vector<FITrackOffice::NoteEvent>& notes, int semitones) noexcept;
    static void strum(std::vector<FITrackOffice::NoteEvent>& notes, double spacingBeats) noexcept;
    static void arpeggiate(std::vector<FITrackOffice::NoteEvent>& notes, double spacingBeats,
                           Arpeggio direction = Arpeggio::Up) noexcept;
    static void randomize(std::vector<FITrackOffice::NoteEvent>& notes, int velocityRange,
                          double timingRangeBeats, std::uint32_t seed) noexcept;
    static std::vector<FITrackOffice::NoteEvent> makeChord(int root, Chord chord,
        double startBeat, double lengthBeats, int velocity = 96);
    static std::vector<FITrackOffice::NoteEvent> makeScale(int root, const std::vector<int>& intervals,
        double startBeat, double lengthBeats, int velocity = 88);
    static std::vector<FITrackOffice::NoteEvent> makeScalePattern(int root, const std::vector<int>& intervals,
        double startBeat, double noteLengthBeats, int velocity = 88);
    static bool slice(std::vector<FITrackOffice::NoteEvent>& notes, double beat) noexcept;
    static bool glue(std::vector<FITrackOffice::NoteEvent>& notes, int pitch, double toleranceBeats = 0.001) noexcept;
    static void sort(std::vector<FITrackOffice::NoteEvent>& notes) noexcept;
    static void accumulateWaveformPeaks(std::vector<float>& peaks, const juce::AudioBuffer<float>& block,
                                        int sampleCount, juce::int64 absoluteOffset,
                                        juce::int64 totalSamples) noexcept;
    static int waveformPeakIndex(double beat, double bpm, double durationSeconds, int peakCount) noexcept;
};
}
