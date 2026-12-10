#include "FIPianoRollTools.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace mbp::fi
{
namespace
{
constexpr double epsilon = 1.0e-9;
int boundedPitch(int value) noexcept { return juce::jlimit(0, 127, value); }
int boundedVelocity(int value) noexcept { return juce::jlimit(1, 127, value); }
bool valid(const FITrackOffice::NoteEvent& n) noexcept
{
    return n.note >= 0 && n.note <= 127 && std::isfinite(n.startBeat)
        && std::isfinite(n.lengthBeats) && n.startBeat >= 0.0 && n.lengthBeats > 0.0;
}
}

double FIPianoRollTools::snapInterval(Snap snap) noexcept
{
    switch (snap)
    {
        case Snap::None: return 0.0;
        case Snap::Bar: return 4.0;
        case Snap::Beat: return 1.0;
        case Snap::HalfBeat: return 0.5;
        case Snap::QuarterBeat: return 0.25;
        case Snap::EighthBeat: return 0.125;
        case Snap::SixteenthBeat: return 0.0625;
        case Snap::ThirtySecondBeat: return 0.03125;
        case Snap::Triplet: return 1.0 / 3.0;
    }
    return 0.5;
}

double FIPianoRollTools::snapBeat(double beat, Snap snap) noexcept
{
    if (!std::isfinite(beat) || snap == Snap::None) return std::max(0.0, std::isfinite(beat) ? beat : 0.0);
    const double interval = snapInterval(snap);
    return std::max(0.0, std::round(beat / interval) * interval);
}

void FIPianoRollTools::quantize(std::vector<FITrackOffice::NoteEvent>& notes, Snap snap, double strength) noexcept
{
    quantizeToInterval(notes, snapInterval(snap), strength);
}

void FIPianoRollTools::quantizeToInterval(std::vector<FITrackOffice::NoteEvent>& notes,
                                           double interval, double strength) noexcept
{
    if (!std::isfinite(interval) || interval <= 0.0) return;
    const double amount = juce::jlimit(0.0, 1.0, std::isfinite(strength) ? strength : 1.0);
    for (auto& note : notes)
        if (valid(note))
        {
            const double target = std::round(note.startBeat / interval) * interval;
            note.startBeat = std::max(0.0, note.startBeat + (target - note.startBeat) * amount);
        }
    sort(notes);
}

void FIPianoRollTools::transpose(std::vector<FITrackOffice::NoteEvent>& notes, int semitones) noexcept
{
    for (auto& note : notes) if (valid(note)) note.note = boundedPitch(note.note + semitones);
}

void FIPianoRollTools::strum(std::vector<FITrackOffice::NoteEvent>& notes, double spacing) noexcept
{
    if (!std::isfinite(spacing) || spacing <= 0.0) return;
    std::vector<std::size_t> order(notes.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return notes[a].note < notes[b].note; });
    double previousStart = -1.0;
    double offset = 0.0;
    for (auto index : order)
    {
        auto& note = notes[index];
        if (!valid(note)) continue;
        if (previousStart < 0.0 || std::abs(note.startBeat - previousStart) > epsilon)
        { previousStart = note.startBeat; offset = 0.0; }
        note.startBeat += offset;
        offset += spacing;
    }
    sort(notes);
}

void FIPianoRollTools::arpeggiate(std::vector<FITrackOffice::NoteEvent>& notes, double spacing, Arpeggio direction) noexcept
{
    if (!std::isfinite(spacing) || spacing <= 0.0 || notes.size() < 2) return;
    std::vector<std::size_t> order(notes.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return notes[a].note < notes[b].note; });
    if (direction == Arpeggio::Down || direction == Arpeggio::DownUp) std::reverse(order.begin(), order.end());
    const auto originalStart = std::min_element(notes.begin(), notes.end(),
        [](const auto& a, const auto& b) { return a.startBeat < b.startBeat; })->startBeat;
    for (std::size_t i = 0; i < order.size(); ++i)
        if (valid(notes[order[i]]))
            notes[order[i]].startBeat = originalStart + static_cast<double>(i) * spacing;
    sort(notes);
}

void FIPianoRollTools::randomize(std::vector<FITrackOffice::NoteEvent>& notes, int velocityRange,
                                  double timingRange, std::uint32_t seed) noexcept
{
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> velocity(-juce::jlimit(0, 63, velocityRange),
                                                  juce::jlimit(0, 63, velocityRange));
    const double range = std::isfinite(timingRange) ? juce::jlimit(0.0, 0.5, timingRange) : 0.0;
    std::uniform_real_distribution<double> timing(-range, range);
    for (auto& note : notes)
        if (valid(note))
        {
            note.velocity = boundedVelocity(note.velocity + velocity(rng));
            note.startBeat = std::max(0.0, note.startBeat + timing(rng));
        }
    sort(notes);
}

std::vector<FITrackOffice::NoteEvent> FIPianoRollTools::makeChord(int root, Chord chord,
    double start, double length, int velocity)
{
    std::vector<int> intervals;
    switch (chord)
    {
        case Chord::Major: intervals = { 0, 4, 7 }; break;
        case Chord::Minor: intervals = { 0, 3, 7 }; break;
        case Chord::Diminished: intervals = { 0, 3, 6 }; break;
        case Chord::Augmented: intervals = { 0, 4, 8 }; break;
        case Chord::Sus2: intervals = { 0, 2, 7 }; break;
        case Chord::Sus4: intervals = { 0, 5, 7 }; break;
        case Chord::Major7: intervals = { 0, 4, 7, 11 }; break;
        case Chord::Minor7: intervals = { 0, 3, 7, 10 }; break;
        case Chord::Dominant7: intervals = { 0, 4, 7, 10 }; break;
    }
    return makeScale(root, intervals, start, length, velocity);
}

std::vector<FITrackOffice::NoteEvent> FIPianoRollTools::makeScale(int root, const std::vector<int>& intervals,
    double start, double length, int velocity)
{
    std::vector<FITrackOffice::NoteEvent> result;
    if (!std::isfinite(start) || !std::isfinite(length) || start < 0.0 || length <= 0.0) return result;
    for (int interval : intervals)
        if (interval >= 0 && interval <= 24 && root + interval <= 127)
            result.push_back({ boundedPitch(root + interval), boundedVelocity(velocity), start, length });
    return result;
}

std::vector<FITrackOffice::NoteEvent> FIPianoRollTools::makeScalePattern(int root,
    const std::vector<int>& intervals, double start, double noteLength, int velocity)
{
    std::vector<FITrackOffice::NoteEvent> result;
    if (!std::isfinite(start) || !std::isfinite(noteLength) || start < 0.0 || noteLength <= 0.0)
        return result;
    double beat = start;
    for (int interval : intervals)
    {
        if (interval >= 0 && interval <= 24 && root + interval <= 127)
        {
            result.push_back({ boundedPitch(root + interval), boundedVelocity(velocity), beat, noteLength });
            beat += noteLength;
        }
    }
    return result;
}

bool FIPianoRollTools::slice(std::vector<FITrackOffice::NoteEvent>& notes, double beat) noexcept
{
    if (!std::isfinite(beat) || beat <= 0.0) return false;
    bool changed = false;
    const auto original = notes;
    for (std::size_t i = 0; i < original.size(); ++i)
    {
        const auto& note = original[i];
        const double end = note.startBeat + note.lengthBeats;
        if (!valid(note) || beat <= note.startBeat + epsilon || beat >= end - epsilon) continue;
        notes[i].lengthBeats = beat - note.startBeat;
        auto second = note;
        second.startBeat = beat;
        second.lengthBeats = end - beat;
        notes.push_back(second);
        changed = true;
    }
    sort(notes);
    return changed;
}

bool FIPianoRollTools::glue(std::vector<FITrackOffice::NoteEvent>& notes, int pitch, double tolerance) noexcept
{
    if (!std::isfinite(tolerance) || tolerance < 0.0) return false;
    sort(notes);
    bool changed = false;
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        if (!valid(notes[i]) || notes[i].note != pitch) continue;
        for (std::size_t j = i + 1; j < notes.size();)
        {
            auto& a = notes[i];
            const auto& b = notes[j];
            if (valid(b) && b.note == pitch && b.startBeat <= a.startBeat + a.lengthBeats + tolerance)
            {
                const double end = std::max(a.startBeat + a.lengthBeats, b.startBeat + b.lengthBeats);
                a.lengthBeats = end - a.startBeat;
                a.velocity = juce::jmax(a.velocity, b.velocity);
                notes.erase(notes.begin() + static_cast<std::ptrdiff_t>(j));
                changed = true;
            }
            else ++j;
        }
    }
    return changed;
}

void FIPianoRollTools::sort(std::vector<FITrackOffice::NoteEvent>& notes) noexcept
{
    std::stable_sort(notes.begin(), notes.end(), [](const auto& a, const auto& b)
    {
        if (a.startBeat != b.startBeat) return a.startBeat < b.startBeat;
        return a.note < b.note;
    });
}

void FIPianoRollTools::accumulateWaveformPeaks(std::vector<float>& peaks,
    const juce::AudioBuffer<float>& block, int sampleCount, juce::int64 absoluteOffset,
    juce::int64 totalSamples) noexcept
{
    if (peaks.empty() || block.getNumChannels() <= 0 || totalSamples <= 0 || absoluteOffset < 0)
        return;
    const int count = juce::jlimit(0, block.getNumSamples(), sampleCount);
    const int channels = block.getNumChannels();
    const auto peakCount = static_cast<juce::int64>(peaks.size());
    for (int sample = 0; sample < count; ++sample)
    {
        float magnitude = 0.0f;
        for (int channel = 0; channel < channels; ++channel)
            magnitude = juce::jmax(magnitude, std::abs(block.getSample(channel, sample)));
        const auto absoluteSample = absoluteOffset + sample;
        const auto index = juce::jlimit<juce::int64>(0, peakCount - 1,
            static_cast<juce::int64>(static_cast<long double>(absoluteSample)
                * static_cast<long double>(peakCount) / static_cast<long double>(totalSamples)));
        auto& peak = peaks[static_cast<size_t>(index)];
        peak = juce::jmax(peak, juce::jlimit(0.0f, 1.0f, magnitude));
    }
}

int FIPianoRollTools::waveformPeakIndex(double beat, double bpm, double durationSeconds,
                                         int peakCount) noexcept
{
    if (peakCount <= 1 || !std::isfinite(beat) || !std::isfinite(bpm)
        || !std::isfinite(durationSeconds) || bpm <= 0.0 || durationSeconds <= 0.0)
        return 0;
    const double seconds = juce::jmax(0.0, beat) * 60.0 / bpm;
    const double normalized = seconds / durationSeconds;
    if (!std::isfinite(normalized) || normalized <= 0.0) return 0;
    if (normalized >= 1.0) return peakCount - 1;
    return juce::jlimit(0, peakCount - 1, static_cast<int>(normalized * peakCount));
}
}
