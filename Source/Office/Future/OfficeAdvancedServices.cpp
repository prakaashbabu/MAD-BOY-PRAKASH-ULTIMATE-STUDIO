#include "OfficeAdvancedServices.h"
#include <BinaryData.h>
#include "Boss2MusicRuleEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <random>

namespace mbp::office
{
namespace
{
bool runTool(const juce::StringArray& arguments, int timeoutMs, juce::String& output, int& exitCode)
{
    juce::ChildProcess process;
    if (arguments.isEmpty() || !process.start(arguments))
    {
        output = "Could not start the configured local executable.";
        return false;
    }
    if (!process.waitForProcessToFinish(timeoutMs))
    {
        process.kill();
        process.waitForProcessToFinish(2000);
        output = process.readAllProcessOutput();
        output << "\nProcess timed out and was terminated.";
        return false;
    }
    output = process.readAllProcessOutput();
    exitCode = process.getExitCode();
    return exitCode == 0;
}

int midiNoteForKey(juce::String key)
{
    key = key.trim().toUpperCase();
    if (key.endsWith("MAJOR")) key = key.dropLastCharacters(5).trim();
    if (key.endsWith("MINOR")) key = key.dropLastCharacters(5).trim();
    if (key.endsWith("M") && key.length() > 1) key = key.dropLastCharacters(1);
    static const juce::StringArray names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const juce::StringArray flats { "DB", "EB", "GB", "AB", "BB" };
    static const int flatNotes[] { 1, 3, 6, 8, 10 };
    for (int i = 0; i < names.size(); ++i)
        if (key == names[i]) return 60 + i;
    for (int i = 0; i < flats.size(); ++i)
        if (key == flats[i]) return 60 + flatNotes[i];
    return -1;
}

juce::Array<int> scaleIntervals(const juce::String& scale)
{
    const auto s = scale.toLowerCase();
    if (s.startsWith("custom:"))
    {
        juce::StringArray tokens;
        tokens.addTokens(s.fromFirstOccurrenceOf("custom:", false, false), ",; \t", {});
        juce::Array<int> custom;
        int previous = -1;
        for (const auto& token : tokens)
        {
            const auto value = token.trim().getIntValue();
            if (token.trim().isEmpty() || !token.trim().containsOnly("0123456789")
                || value < 0 || value > 11 || value <= previous)
                return {};
            custom.add(value);
            previous = value;
        }
        return custom.size() >= 5 ? custom : juce::Array<int>();
    }
    if (s.contains("minor pentatonic")) return { 0, 3, 5, 7, 10 };
    if (s.contains("pentatonic")) return { 0, 2, 4, 7, 9 };
    if (s.contains("natural minor") || s == "minor" || s == "aeolian") return { 0, 2, 3, 5, 7, 8, 10 };
    if (s.contains("harmonic minor")) return { 0, 2, 3, 5, 7, 8, 11 };
    if (s.contains("melodic minor")) return { 0, 2, 3, 5, 7, 9, 11 };
    if (s.contains("hungarian") || s.contains("gypsy minor")) return { 0, 2, 3, 6, 7, 8, 11 };
    if (s.contains("spanish") || s.contains("phrygian dominant")) return { 0, 1, 4, 5, 7, 8, 10 };
    if (s.contains("double harmonic")) return { 0, 1, 4, 5, 7, 8, 11 };
    if (s.contains("hindu")) return { 0, 2, 4, 5, 7, 8, 10 };
    if (s.contains("arabic")) return { 0, 1, 4, 5, 6, 8, 10 };
    if (s.contains("gregorian dorian") || s == "dorian") return { 0, 2, 3, 5, 7, 9, 10 };
    if (s.contains("gregorian phrygian") || s == "phrygian") return { 0, 1, 3, 5, 7, 8, 10 };
    if (s.contains("gregorian mixolydian") || s == "mixolydian") return { 0, 2, 4, 5, 7, 9, 10 };
    if (s.contains("jazz")) return { 0, 2, 4, 5, 7, 8, 9, 11 };
    if (s.contains("blues")) return { 0, 3, 5, 6, 7, 10 };
    if (s == "major" || s.contains("ionian")) return { 0, 2, 4, 5, 7, 9, 11 };
    return {};
}

bool hasValidCompositionTiming(const CompositionBrief& brief) noexcept
{
    return brief.tempoWasSpecified && std::isfinite(brief.tempoBpm)
        && brief.tempoBpm >= 20.0 && brief.tempoBpm <= 300.0
        && brief.meterWasSpecified && brief.meterNumerator >= 1
        && brief.meterNumerator <= 32
        && (brief.meterDenominator == 4 || brief.meterDenominator == 8);
}

void addNote(juce::MidiMessageSequence& sequence, int note, int velocity,
             double startBeat, double durationBeat, int channel)
{
    const auto start = startBeat * 960.0;
    const auto end = (startBeat + durationBeat) * 960.0;
    sequence.addEvent(juce::MidiMessage::noteOn(channel, note, (juce::uint8) juce::jlimit(1, 127, velocity)), start);
    sequence.addEvent(juce::MidiMessage::noteOff(channel, note), end);
}
}

juce::String AudioAnalysisResult::summary() const
{
    return "Duration " + juce::String(durationSeconds, 2) + " s; RMS " + juce::String(rms, 4)
        + "; peak " + juce::String(peak, 4) + "; pitch "
        + (estimatedPitchHz > 0.0 ? juce::String(estimatedPitchHz, 1) + " Hz" : "not confidently detected")
        + "; polyphonic candidates " + [&]() { juce::String s; for (auto hz : prominentPitchHz) s << juce::String(hz, 1) << " Hz "; return s.isEmpty() ? juce::String("none") : s; }()
        + " (confidence " + juce::String(pitchConfidence, 2) + "); tempo "
        + (estimatedTempoBpm > 0.0 ? juce::String(estimatedTempoBpm, 1) + " BPM" : "not confidently detected")
        + " (confidence " + juce::String(tempoConfidence, 2) + "); spectral note-event candidates "
        + juce::String(static_cast<int>(noteEvents.size())) + ".";
}

std::vector<AudioSongSegment> OfficeAudioAnalyzer::segmentBySilence(
    const std::vector<double>& frameRms, double frameSeconds, double totalDuration)
{
    std::vector<AudioSongSegment> segments;
    if (frameRms.empty() || !std::isfinite(frameSeconds) || frameSeconds <= 0.0
        || !std::isfinite(totalDuration) || totalDuration <= 0.0) return segments;
    double maximumRms = 0.0;
    for (const auto value : frameRms) if (std::isfinite(value)) maximumRms = juce::jmax(maximumRms, value);
    if (maximumRms <= 1.0e-8) return segments;
    const double threshold = juce::jmax(0.00001, maximumRms * 0.065);
    const int silenceFrames = juce::jmax(1, static_cast<int>(std::ceil(1.5 / frameSeconds)));
    const int minimumFrames = juce::jmax(1, static_cast<int>(std::ceil(8.0 / frameSeconds)));
    int activeStart = -1, quietStart = -1;
    const int count = static_cast<int>(frameRms.size());
    auto append = [&](int first, int last, double confidence)
    {
        if (first < 0 || last - first < minimumFrames) return;
        AudioSongSegment s;
        s.index = static_cast<int>(segments.size()) + 1;
        s.startSeconds = juce::jlimit(0.0, totalDuration, first * frameSeconds);
        s.endSeconds = juce::jlimit(s.startSeconds, totalDuration, last * frameSeconds);
        s.confidence = confidence;
        if (s.endSeconds - s.startSeconds >= 8.0) segments.push_back(s);
    };
    for (int i = 0; i < count; ++i)
    {
        const double rms = std::isfinite(frameRms[static_cast<size_t>(i)]) ? frameRms[static_cast<size_t>(i)] : 0.0;
        if (rms > threshold) { if (activeStart < 0) activeStart = i; quietStart = -1; }
        else if (activeStart >= 0)
        {
            if (quietStart < 0) quietStart = i;
            if (i - quietStart + 1 >= silenceFrames)
            { append(activeStart, quietStart, 0.85); activeStart = -1; quietStart = -1; }
        }
    }
    if (activeStart >= 0) append(activeStart, count, segments.empty() ? 0.30 : 0.85);
    if (segments.empty()) { AudioSongSegment s; s.index = 1; s.startSeconds = 0.0; s.endSeconds = totalDuration; s.confidence = 0.30; segments.push_back(s); }
    return segments;
}



std::vector<AudioSongSegment> OfficeAudioAnalyzer::segmentByMusicalChange(
    const std::vector<std::array<double, 12>>& chromaFrames,
    double frameSeconds, double totalDuration)
{
    std::vector<AudioMusicFingerprint> frames(chromaFrames.size());
    for (size_t i = 0; i < chromaFrames.size(); ++i)
        frames[i].chroma = chromaFrames[i];
    return segmentByMusicalStructure(frames, frameSeconds, totalDuration);
}

std::vector<AudioSongSegment> OfficeAudioAnalyzer::segmentByMusicalStructure(
    const std::vector<AudioMusicFingerprint>& frames,
    double frameSeconds, double totalDuration)
{
    std::vector<AudioSongSegment> segments;
    if (frames.size() < 40 || !std::isfinite(frameSeconds) || frameSeconds <= 0.0
        || !std::isfinite(totalDuration) || totalDuration < 40.0)
        return segments;

    // Multi-cue music structure analysis: harmonic (chroma), timbral spectrum,
    // rhythmic envelope and loudness. Context averaging reduces ordinary note
    // and chord changes; this remains a transparent heuristic, not a trained net.
    const int contextFrames = juce::jmax(6, static_cast<int>(std::ceil(6.0 / frameSeconds)));
    const int minimumFrames = juce::jmax(1, static_cast<int>(std::ceil(20.0 / frameSeconds)));
    const int count = static_cast<int>(frames.size());
    struct Candidate { int frame; double score; };
    std::vector<Candidate> candidates;

    auto cosineDistance = [](const auto& a, const auto& b)
    {
        double dot = 0.0, na = 0.0, nb = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        { dot += a[i] * b[i]; na += a[i] * a[i]; nb += b[i] * b[i]; }
        if (na <= 1.0e-12 || nb <= 1.0e-12) return 0.0;
        return juce::jlimit(0.0, 1.0, 1.0 - dot / std::sqrt(na * nb));
    };
    auto distanceAt = [&](int boundary)
    {
        std::array<double, 12> chromaA {}, chromaB {};
        std::array<double, 8> timbreA {}, timbreB {};
        std::array<double, 4> rhythmA {}, rhythmB {};
        double loudA = 0.0, loudB = 0.0;
        for (int i = boundary - contextFrames; i < boundary; ++i)
        {
            const auto& f = frames[static_cast<size_t>(i)];
            for (size_t k = 0; k < chromaA.size(); ++k) chromaA[k] += f.chroma[k];
            for (size_t k = 0; k < timbreA.size(); ++k) timbreA[k] += f.timbre[k];
            for (size_t k = 0; k < rhythmA.size(); ++k) rhythmA[k] += f.rhythm[k];
            loudA += std::log1p(100.0 * juce::jmax(0.0, f.loudness));
        }
        for (int i = boundary; i < boundary + contextFrames; ++i)
        {
            const auto& f = frames[static_cast<size_t>(i)];
            for (size_t k = 0; k < chromaB.size(); ++k) chromaB[k] += f.chroma[k];
            for (size_t k = 0; k < timbreB.size(); ++k) timbreB[k] += f.timbre[k];
            for (size_t k = 0; k < rhythmB.size(); ++k) rhythmB[k] += f.rhythm[k];
            loudB += std::log1p(100.0 * juce::jmax(0.0, f.loudness));
        }
        const double inv = 1.0 / contextFrames;
        for (auto& v : chromaA) v *= inv;
        for (auto& v : chromaB) v *= inv;
        for (auto& v : timbreA) v *= inv;
        for (auto& v : timbreB) v *= inv;
        for (auto& v : rhythmA) v *= inv;
        for (auto& v : rhythmB) v *= inv;
        const double harmonic = cosineDistance(chromaA, chromaB);
        const double timbral = cosineDistance(timbreA, timbreB);
        const double rhythmic = cosineDistance(rhythmA, rhythmB);
        const double dynamic = juce::jlimit(0.0, 1.0,
            std::abs(loudA - loudB) * inv * 0.8);
        return 0.38 * harmonic + 0.32 * timbral + 0.20 * rhythmic + 0.10 * dynamic;
    };

    for (int boundary = contextFrames; boundary + contextFrames < count; ++boundary)
    {
        const double score = distanceAt(boundary);
        if (score < 0.045) continue;
        bool localMaximum = true;
        for (int neighbour = juce::jmax(contextFrames, boundary - 2);
             neighbour <= juce::jmin(count - contextFrames - 1, boundary + 2); ++neighbour)
            if (distanceAt(neighbour) > score + 1.0e-9) { localMaximum = false; break; }
        if (localMaximum) candidates.push_back({ boundary, score });
    }

    std::sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    std::vector<Candidate> selected;
    for (const auto& candidate : candidates)
    {
        bool separated = true;
        for (const auto& existing : selected)
            if (std::abs(existing.frame - candidate.frame) < minimumFrames) { separated = false; break; }
        if (separated) selected.push_back(candidate);
    }
    std::sort(selected.begin(), selected.end(),
        [](const Candidate& a, const Candidate& b) { return a.frame < b.frame; });

    int startFrame = 0;
    auto append = [&](int first, int last, double confidence)
    {
        if (last - first < minimumFrames) return;
        AudioSongSegment segment;
        segment.index = static_cast<int>(segments.size()) + 1;
        segment.startSeconds = juce::jlimit(0.0, totalDuration, first * frameSeconds);
        segment.endSeconds = juce::jlimit(segment.startSeconds, totalDuration, last * frameSeconds);
        segment.confidence = confidence;
        if (segment.endSeconds - segment.startSeconds >= 20.0) segments.push_back(segment);
    };
    for (const auto& candidate : selected)
    {
        const size_t previousCount = segments.size();
        append(startFrame, candidate.frame, juce::jlimit(0.30, 0.82, 0.30 + candidate.score * 0.52));
        if (segments.size() > previousCount) startFrame = candidate.frame;
    }
    append(startFrame, count, 0.35);
    if (segments.size() < 2) segments.clear();
    for (size_t i = 0; i < segments.size(); ++i) segments[i].index = static_cast<int>(i) + 1;
    return segments;
}

AudioAnalysisResult OfficeAudioAnalyzer::analyse(const juce::AudioBuffer<float>& audio,
                                                  double sampleRate,
                                                  double minTempoBpm,
                                                  double maxTempoBpm)
{
    AudioAnalysisResult result;
    if (audio.getNumSamples() < 2048 || audio.getNumChannels() < 1
        || !std::isfinite(sampleRate) || sampleRate <= 0.0
        || !std::isfinite(minTempoBpm) || !std::isfinite(maxTempoBpm)
        || minTempoBpm <= 0.0 || maxTempoBpm <= minTempoBpm)
        return result;
    result.durationSeconds = audio.getNumSamples() / sampleRate;
    double sumSquares = 0.0;
    double peak = 0.0;

    // Analyse a stable mono downmix rather than silently ignoring every channel
    // except channel zero. This keeps stereo recordings representative.
    std::vector<float> monoSamples(static_cast<size_t>(audio.getNumSamples()), 0.0f);
    const float channelGain = 1.0f / static_cast<float>(audio.getNumChannels());
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
    {
        const auto* channelData = audio.getReadPointer(channel);
        for (int i = 0; i < audio.getNumSamples(); ++i)
            monoSamples[static_cast<size_t>(i)] += channelData[i] * channelGain;
    }
    const auto* data = monoSamples.data();
    // Measure level across all channels before downmixing. The mono analysis
    // signal is useful for pitch tracking, but averaging channels here would
    // under-report the RMS of independent stereo content.
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
    {
        const auto* channelData = audio.getReadPointer(channel);
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const double value = std::isfinite(channelData[i]) ? channelData[i] : 0.0;
            sumSquares += value * value;
            peak = juce::jmax(peak, std::abs(value));
        }
    }
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const double value = std::isfinite(data[i]) ? data[i] : 0.0;
        monoSamples[static_cast<size_t>(i)] = static_cast<float>(value);
    }
    result.rms = std::sqrt(sumSquares / (audio.getNumSamples() * audio.getNumChannels()));
    result.peak = peak;

    // Autocorrelation pitch estimate on a bounded, downsampled analysis window.
    const int stride = juce::jmax(1, audio.getNumSamples() / 8192);
    const int count = audio.getNumSamples() / stride;
    const double analysisRate = sampleRate / stride;
    const int minLag = juce::jmax(2, (int) (analysisRate / 1000.0));
    const int maxLag = juce::jmin(count / 2, (int) (analysisRate / 65.0));
    // Select the first strong periodic peak; the global maximum can be a subharmonic.
    std::vector<double> correlations(static_cast<size_t>(maxLag + 2), 0.0);
    double bestCorrelation = 0.0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double cross = 0.0, left = 0.0, right = 0.0;
        for (int i = 0; i < count - lag; ++i)
        {
            const double a = data[i * stride], b = data[(i + lag) * stride];
            cross += a * b; left += a * a; right += b * b;
        }
        const double norm = cross / std::sqrt(juce::jmax(1.0e-18, left * right));
        correlations[static_cast<size_t>(lag)] = norm;
        bestCorrelation = juce::jmax(bestCorrelation, norm);
    }

    int bestLag = 0;
    if (bestCorrelation > 0.35)
    {
        const double threshold = bestCorrelation * 0.85;
        for (int lag = minLag + 1; lag < maxLag; ++lag)
        {
            const auto current = correlations[static_cast<size_t>(lag)];
            if (current >= threshold
                && current >= correlations[static_cast<size_t>(lag - 1)]
                && current > correlations[static_cast<size_t>(lag + 1)])
            {
                bestLag = lag;
                break;
            }
        }
    }

    if (bestLag > 0)
    {
        const double left = correlations[static_cast<size_t>(bestLag - 1)];
        const double centre = correlations[static_cast<size_t>(bestLag)];
        const double right = correlations[static_cast<size_t>(bestLag + 1)];
        const double denominator = left - 2.0 * centre + right;
        const double correction = std::abs(denominator) > 1.0e-12
            ? juce::jlimit(-0.5, 0.5, 0.5 * (left - right) / denominator) : 0.0;
        const double refinedLag = static_cast<double>(bestLag) + correction;
        result.estimatedPitchHz = analysisRate / refinedLag;
        result.pitchConfidence = juce::jlimit(0.0, 1.0, centre);
    }

    // Spectral peak candidates expose multiple simultaneous tonal components.
    constexpr int fftOrder = 13;
    constexpr int fftSize = 1 << fftOrder;
    if (audio.getNumSamples() >= fftSize)
    {
        juce::dsp::FFT fft(fftOrder);
        const int offset = juce::jmax(0, (audio.getNumSamples() - fftSize) / 2);

        // Detect spectral peaks per channel. A mono downmix can cancel or mask
        // independent stereo parts, so preserve each channel's tonal candidates.
        for (int channel = 0; channel < audio.getNumChannels()
             && result.prominentPitchHz.size() < 6; ++channel)
        {
            std::vector<float> fftData((size_t) fftSize * 2, 0.0f);
            const auto* channelData = audio.getReadPointer(channel);
            for (int i = 0; i < fftSize; ++i)
            {
                const double window = 0.5 - 0.5 * std::cos(
                    juce::MathConstants<double>::twoPi * i / (fftSize - 1));
                fftData[(size_t) i] = (float) (channelData[offset + i] * window);
            }
            fft.performFrequencyOnlyForwardTransform(fftData.data());
            std::vector<std::pair<float, int>> peaks;
            for (int bin = 2; bin < fftSize / 2 - 1; ++bin)
            {
                const float magnitude = fftData[(size_t) bin];
                if (magnitude > fftData[(size_t) bin - 1]
                    && magnitude >= fftData[(size_t) bin + 1])
                    peaks.emplace_back(magnitude, bin);
            }
            std::sort(peaks.begin(), peaks.end(),
                [](const auto& a, const auto& b) { return a.first > b.first; });
            for (const auto& peak : peaks)
            {
                const double hz = (double) peak.second * sampleRate / fftSize;
                if (hz < 55.0 || hz > 2000.0) continue;
                bool duplicate = false;
                for (auto existing : result.prominentPitchHz)
                    if (std::abs(existing - hz) < 18.0) { duplicate = true; break; }
                if (!duplicate) result.prominentPitchHz.add(hz);
                if (result.prominentPitchHz.size() >= 6) break;
            }
        }
    }

    // Frame-based spectral note candidates. This is not source separation or expert transcription.
    constexpr int noteFftOrder = 12, noteFftSize = 1 << noteFftOrder, noteHop = noteFftSize / 4;
    constexpr int firstMidi = 33, lastMidi = 90;
    const int noteFrames = audio.getNumSamples() >= noteFftSize
        ? 1 + (audio.getNumSamples() - noteFftSize) / noteHop : 0;
    std::array<int, 128> activeStart {};
    std::array<double, 128> activeConfidence {};
    std::array<int, 128> activeFrames {};
    activeStart.fill(-1);
    juce::dsp::FFT noteFft(noteFftOrder);
    std::vector<float> noteFftData(static_cast<size_t>(noteFftSize) * 2, 0.0f);
    for (int frame = 0; frame < noteFrames; ++frame)
    {
        std::fill(noteFftData.begin(), noteFftData.end(), 0.0f);
        const int offset = frame * noteHop;
        for (int i = 0; i < noteFftSize; ++i)
        {
            const double window = 0.5 - 0.5 * std::cos(
                juce::MathConstants<double>::twoPi * i / (noteFftSize - 1));
            noteFftData[static_cast<size_t>(i)] = static_cast<float>(data[offset + i] * window);
        }
        noteFft.performFrequencyOnlyForwardTransform(noteFftData.data());
        std::array<double, 128> magnitudes {};
        double frameMaximum = 0.0;
        for (int bin = 2; bin < noteFftSize / 2 - 1; ++bin)
        {
            const double magnitude = noteFftData[static_cast<size_t>(bin)];
            if (magnitude <= noteFftData[static_cast<size_t>(bin - 1)]
                || magnitude < noteFftData[static_cast<size_t>(bin + 1)]) continue;
            const double hz = static_cast<double>(bin) * sampleRate / noteFftSize;
            if (hz < 55.0 || hz > 1500.0) continue;
            const int midi = juce::jlimit(0, 127,
                static_cast<int>(std::round(69.0 + 12.0 * std::log2(hz / 440.0))));
            if (midi < firstMidi || midi > lastMidi) continue;
            magnitudes[static_cast<size_t>(midi)] =
                juce::jmax(magnitudes[static_cast<size_t>(midi)], magnitude);
            frameMaximum = juce::jmax(frameMaximum, magnitude);
        }
        const double threshold = frameMaximum * 0.20;
        for (int midi = firstMidi; midi <= lastMidi; ++midi)
        {
            const double magnitude = magnitudes[static_cast<size_t>(midi)];
            const bool present = frameMaximum > 1.0e-5 && magnitude >= threshold && magnitude > 1.0e-4;
            if (present)
            {
                if (activeStart[static_cast<size_t>(midi)] < 0)
                    activeStart[static_cast<size_t>(midi)] = frame;
                activeConfidence[static_cast<size_t>(midi)] += magnitude / frameMaximum;
                ++activeFrames[static_cast<size_t>(midi)];
            }
            else if (activeStart[static_cast<size_t>(midi)] >= 0)
            {
                const int length = frame - activeStart[static_cast<size_t>(midi)];
                if (length >= 3)
                    result.noteEvents.push_back({ midi, activeStart[static_cast<size_t>(midi)] * noteHop / sampleRate,
                        length * noteHop / sampleRate,
                        activeConfidence[static_cast<size_t>(midi)] / juce::jmax(1, activeFrames[static_cast<size_t>(midi)]) });
                activeStart[static_cast<size_t>(midi)] = -1;
                activeConfidence[static_cast<size_t>(midi)] = 0.0;
                activeFrames[static_cast<size_t>(midi)] = 0;
            }
        }
    }
    for (int midi = firstMidi; midi <= lastMidi; ++midi)
    {
        if (activeStart[static_cast<size_t>(midi)] < 0) continue;
        const int length = noteFrames - activeStart[static_cast<size_t>(midi)];
        if (length >= 3)
            result.noteEvents.push_back({ midi, activeStart[static_cast<size_t>(midi)] * noteHop / sampleRate,
                length * noteHop / sampleRate,
                activeConfidence[static_cast<size_t>(midi)] / juce::jmax(1, activeFrames[static_cast<size_t>(midi)]) });
    }
    std::sort(result.noteEvents.begin(), result.noteEvents.end(),
        [](const AudioNoteEvent& a, const AudioNoteEvent& b) { return a.startSeconds < b.startSeconds; });

    // Envelope-onset autocorrelation gives a practical pulse estimate, not a beat tracker.
    const int hop = juce::jmax(1, (int) (sampleRate * 0.01));
    const int frames = audio.getNumSamples() / hop;
    juce::Array<double> envelope;
    envelope.ensureStorageAllocated(frames);
    for (int frame = 0; frame < frames; ++frame)
    {
        double energy = 0.0;
        for (int i = frame * hop; i < juce::jmin(audio.getNumSamples(), (frame + 1) * hop); ++i)
            energy += std::abs(data[i]);
        envelope.add(energy);
    }
    juce::Array<double> novelty;
    for (int i = 1; i < envelope.size(); ++i)
        novelty.add(juce::jmax(0.0, envelope[i] - envelope[i - 1]));
    const int minBeatLag = juce::jmax(1, (int) std::floor(60.0 / maxTempoBpm / 0.01));
    const int maxBeatLag = juce::jmin(novelty.size() / 2, (int) std::ceil(60.0 / minTempoBpm / 0.01));
    double bestBeat = 0.0;
    int bestBeatLag = 0;
    for (int lag = minBeatLag; lag <= maxBeatLag; ++lag)
    {
        double corr = 0.0, normA = 0.0, normB = 0.0;
        for (int i = 0; i < novelty.size() - lag; ++i)
        {
            corr += novelty[i] * novelty[i + lag];
            normA += novelty[i] * novelty[i];
            normB += novelty[i + lag] * novelty[i + lag];
        }
        const double norm = corr / std::sqrt(juce::jmax(1.0e-18, normA * normB));
        if (norm > bestBeat) { bestBeat = norm; bestBeatLag = lag; }
    }
    if (bestBeatLag > 0 && bestBeat > 0.05)
    {
        result.estimatedTempoBpm = 60.0 / (bestBeatLag * 0.01);
        result.tempoConfidence = juce::jlimit(0.0, 1.0, bestBeat);
    }
    return result;
}

bool OfficeAudioAnalyzer::analyseAudioFile(const juce::File& audioFile,
                                                AudioAnalysisResult& result,
                                                juce::String& report)
{
    result = {};
    if (!audioFile.existsAsFile())
    {
        report = "Audio file does not exist.";
        return false;
    }
    constexpr juce::int64 maximumAnalysisFileBytes = 400LL * 1024 * 1024;
    if (audioFile.getSize() <= 0 || audioFile.getSize() > maximumAnalysisFileBytes)
    {
        report = "Audio analysis requires a file between 1 byte and 400 MiB.";
        return false;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(audioFile));
    if (reader == nullptr || reader->numChannels < 1 || reader->numChannels > 2
        || !std::isfinite(reader->sampleRate) || reader->sampleRate < 8000.0
        || reader->sampleRate > 192000.0 || reader->lengthInSamples < 2048)
    {
        report = "Unsupported audio metadata: analysis accepts 1–2 channels, 8–192 kHz and at least 2048 samples.";
        return false;
    }

    // Stream the complete recording through bounded 60-second analysis windows.
    // This avoids allocating the decoded half-hour recording in RAM at once.
    const juce::int64 totalSamples = reader->lengthInSamples;
    const juce::int64 windowSamples = juce::jmax<juce::int64>(2048,
        static_cast<juce::int64>(reader->sampleRate * 60.0));
    const int channelsCount = static_cast<int>(reader->numChannels);
    double weightedRmsSquares = 0.0;
    double totalDuration = 0.0;
    double bestPitchConfidence = 0.0;
    double tempoWeighted = 0.0, tempoWeight = 0.0;
    double maximumPeak = 0.0;
    std::vector<double> segmentationFrameRms;
    std::vector<AudioMusicFingerprint> segmentationMusicFrames;
    const int segmentationFrameSamples = juce::jmax(1, static_cast<int>(std::round(reader->sampleRate * 0.1)));
    const int chromaFrameSamples = juce::jmax(4096, static_cast<int>(std::round(reader->sampleRate)));
    constexpr int chromaFftOrder = 12, chromaFftSize = 1 << chromaFftOrder;
    juce::dsp::FFT chromaFft(chromaFftOrder);
    std::vector<float> chromaFftData(static_cast<size_t>(chromaFftSize) * 2, 0.0f);
    int windowIndex = 0;
    report = "Full-file streamed analysis; 60-second windows:";
    for (juce::int64 offset = 0; offset < totalSamples; offset += windowSamples)
    {
        const int count = static_cast<int>(juce::jmin(windowSamples, totalSamples - offset));
        if (count < 2048) break;
        juce::AudioBuffer<float> decoded(channelsCount, count);
        if (!reader->read(&decoded, 0, count, offset, true, true))
        {
            report << "\nDecode failed at " << juce::String(static_cast<double>(offset) / reader->sampleRate, 1)
                   << " seconds; analysis stopped.";
            return false;
        }
        juce::AudioBuffer<float> mono(1, count);
        mono.clear();
        for (int channel = 0; channel < channelsCount; ++channel)
            mono.addFrom(0, 0, decoded, channel, 0, count, 1.0f / channelsCount);

        for (int frameStart = 0; frameStart < count; frameStart += segmentationFrameSamples)
        {
            const int frameCount = juce::jmin(segmentationFrameSamples, count - frameStart);
            double energy = 0.0;
            for (int i = frameStart; i < frameStart + frameCount; ++i)
            { const double sample = mono.getSample(0, i); energy += sample * sample; }
            segmentationFrameRms.push_back(std::sqrt(energy / juce::jmax(1, frameCount)));
        }
        // One-second harmonic fingerprints provide a music-aware signal for
        // transitions that have no silence (including some crossfades/medleys).
        for (int frameStart = 0; frameStart < count; frameStart += chromaFrameSamples)
        {
            const int available = juce::jmin(chromaFrameSamples, count - frameStart);
            AudioMusicFingerprint fingerprint;
            double quarterEnergy[4] = {};
            for (int quarter = 0; quarter < 4; ++quarter)
            {
                const int qStart = frameStart + (available * quarter) / 4;
                const int qEnd = frameStart + (available * (quarter + 1)) / 4;
                for (int sample = qStart; sample < qEnd; ++sample)
                { const double v = mono.getSample(0, sample); quarterEnergy[quarter] += v * v; }
                const int qCount = juce::jmax(1, qEnd - qStart);
                fingerprint.rhythm[static_cast<size_t>(quarter)] = std::sqrt(quarterEnergy[quarter] / qCount);
            }
            double rhythmTotal = 0.0;
            for (const auto v : fingerprint.rhythm) rhythmTotal += v;
            if (rhythmTotal > 1.0e-9) for (auto& v : fingerprint.rhythm) v /= rhythmTotal;
            double frameEnergy = 0.0;
            for (int sample = frameStart; sample < frameStart + available; ++sample)
            { const double v = mono.getSample(0, sample); frameEnergy += v * v; }
            fingerprint.loudness = std::sqrt(frameEnergy / juce::jmax(1, available));
            if (available >= chromaFftSize)
            {
                std::fill(chromaFftData.begin(), chromaFftData.end(), 0.0f);
                const int offsetInFrame = (available - chromaFftSize) / 2;
                for (int i = 0; i < chromaFftSize; ++i)
                {
                    const double window = 0.5 - 0.5 * std::cos(
                        juce::MathConstants<double>::twoPi * i / (chromaFftSize - 1));
                    chromaFftData[static_cast<size_t>(i)] =
                        mono.getSample(0, frameStart + offsetInFrame + i) * static_cast<float>(window);
                }
                chromaFft.performFrequencyOnlyForwardTransform(chromaFftData.data());
                for (int bin = 2; bin < chromaFftSize / 2; ++bin)
                {
                    const double hz = static_cast<double>(bin) * reader->sampleRate / chromaFftSize;
                    if (hz < 55.0 || hz > 2200.0) continue;
                    const int midi = static_cast<int>(std::round(69.0 + 12.0 * std::log2(hz / 440.0)));
                    const double magnitude = chromaFftData[static_cast<size_t>(bin)];
                    fingerprint.chroma[static_cast<size_t>((midi % 12 + 12) % 12)] += magnitude;
                    const int band = juce::jlimit(0, 7, static_cast<int>(
                        std::floor(8.0 * std::log(hz / 55.0) / std::log(2200.0 / 55.0))));
                    fingerprint.timbre[static_cast<size_t>(band)] += magnitude;
                }
                double chromaTotal = 0.0, timbreTotal = 0.0;
                for (const auto value : fingerprint.chroma) chromaTotal += value;
                for (const auto value : fingerprint.timbre) timbreTotal += value;
                if (chromaTotal > 1.0e-9) for (auto& value : fingerprint.chroma) value /= chromaTotal;
                if (timbreTotal > 1.0e-9) for (auto& value : fingerprint.timbre) value /= timbreTotal;
            }
            segmentationMusicFrames.push_back(fingerprint);
        }
        auto windowResult = analyse(mono, reader->sampleRate);
        const double windowDuration = static_cast<double>(count) / reader->sampleRate;
        const double windowStart = static_cast<double>(offset) / reader->sampleRate;
        if (windowResult.durationSeconds <= 0.0)
            continue;
        weightedRmsSquares += windowResult.rms * windowResult.rms * windowDuration;
        totalDuration += windowDuration;
        maximumPeak = juce::jmax(maximumPeak, windowResult.peak);
        if (windowResult.pitchConfidence > bestPitchConfidence)
        {
            bestPitchConfidence = windowResult.pitchConfidence;
            result.estimatedPitchHz = windowResult.estimatedPitchHz;
        }
        result.pitchConfidence = juce::jmax(result.pitchConfidence, windowResult.pitchConfidence);
        if (windowResult.estimatedTempoBpm > 0.0 && windowResult.tempoConfidence > 0.0)
        {
            tempoWeighted += windowResult.estimatedTempoBpm * windowResult.tempoConfidence;
            tempoWeight += windowResult.tempoConfidence;
        }
        for (auto hz : windowResult.prominentPitchHz)
        {
            bool duplicate = false;
            for (auto existing : result.prominentPitchHz)
                if (std::abs(existing - hz) < 18.0) { duplicate = true; break; }
            if (!duplicate && result.prominentPitchHz.size() < 6)
                result.prominentPitchHz.add(hz);
        }
        for (auto note : windowResult.noteEvents)
        {
            note.startSeconds += windowStart;
            result.noteEvents.push_back(note);
        }
        report << "\nAUDIO_WINDOW: " << windowIndex++ << ", "
               << juce::String(windowStart, 1) << "–"
               << juce::String(windowStart + windowDuration, 1) << " s; "
               << juce::String(windowResult.noteEvents.size()) << " note candidates; "
               << (windowResult.estimatedTempoBpm > 0.0
                    ? juce::String(windowResult.estimatedTempoBpm, 1) + " BPM" : "tempo unclear");
    }

    if (totalDuration <= 0.0)
    {
        report << "\nNo decodable analysis window was available.";
        return false;
    }
    result.durationSeconds = totalDuration;
    result.songSegments = segmentBySilence(segmentationFrameRms, static_cast<double>(segmentationFrameSamples) / reader->sampleRate, totalDuration);
    const auto musicalSegments = segmentByMusicalStructure(segmentationMusicFrames,
        static_cast<double>(chromaFrameSamples) / reader->sampleRate, totalDuration);
    // Silence remains the stronger boundary cue. Use harmonic novelty when the
    // recording is otherwise one continuous programme with no detected gaps.
    if (result.songSegments.size() <= 1 && musicalSegments.size() > 1)
        result.songSegments = musicalSegments;
    result.rms = std::sqrt(weightedRmsSquares / totalDuration);
    result.peak = maximumPeak;
    if (tempoWeight > 0.0)
    {
        result.estimatedTempoBpm = tempoWeighted / tempoWeight;
        result.tempoConfidence = juce::jlimit(0.0, 1.0, tempoWeight / juce::jmax(1, windowIndex));
    }
    std::sort(result.noteEvents.begin(), result.noteEvents.end(),
        [](const AudioNoteEvent& a, const AudioNoteEvent& b) { return a.startSeconds < b.startSeconds; });

    report << "\nDetected song/programme segments (silence gaps plus harmonic-change candidates; heuristic, not a trained boundary model):";
    for (const auto& segment : result.songSegments)
        report << "\nAUDIO_SONG: " << segment.index << ", " << juce::String(segment.startSeconds, 2)
               << ", " << juce::String(segment.endSeconds, 2) << ", " << juce::String(segment.confidence, 2);
    report << "\nMusical-boundary analysis: fused harmonic, timbral-spectrum, rhythmic-envelope and loudness fingerprints compared across 6-second contexts; boundaries are candidates, not guaranteed song identities.";
    report << "\nAnalysed full recording: " << juce::String(result.durationSeconds, 1)
           << " seconds across " << windowIndex << " windows. " << result.summary();
    report << "\nSpectral note-event candidates (MIDI pitch, absolute start seconds, duration seconds, confidence):";
    const auto reportCount = juce::jmin(4096, static_cast<int>(result.noteEvents.size()));
    for (int i = 0; i < reportCount; ++i)
    {
        const auto& note = result.noteEvents[static_cast<size_t>(i)];
        report << "\nAUDIO_NOTE: " << note.midiNote << ", " << juce::String(note.startSeconds, 3)
               << ", " << juce::String(note.durationSeconds, 3)
               << ", " << juce::String(note.confidence, 2);
    }
    if (result.noteEvents.size() > reportCount)
        report << "\nAdditional note events retained in result but omitted from text report: "
               << (static_cast<int>(result.noteEvents.size()) - reportCount);
    if (result.noteEvents.empty())
        report << "\nNo stable spectral note candidates; audio may be percussive, noisy or masked.";
    return true;
}

bool Boss1MidiComposer::render(const CompositionBrief& brief, const juce::File& destination,
                               juce::String& error)
{
    const int root = midiNoteForKey(brief.requestedKey);
    const auto intervals = scaleIntervals(brief.requestedScale);
    if (root < 0 || intervals.isEmpty() || !hasValidCompositionTiming(brief)
        || destination == juce::File())
    {
        error = "MIDI render needs an explicit supported key, scale, BPM and meter. Supported scales: major, natural minor, harmonic minor, major pentatonic, minor pentatonic.";
        return false;
    }
    if (brief.meterDenominator != 4 && brief.meterDenominator != 8)
    {
        error = "MIDI render currently supports quarter-note or eighth-note denominator meters.";
        return false;
    }
    const int beatsPerBar = (brief.meterNumerator * 4) / brief.meterDenominator;
    const int bars = juce::jlimit(4, 64, juce::jmax(4, brief.sectionPlan.size() * 4));
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(960);
    juce::MidiMessageSequence conductor;
    conductor.addEvent(juce::MidiMessage::tempoMetaEvent((int) std::round(60000000.0 / brief.tempoBpm)), 0.0);
    conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(brief.meterNumerator, brief.meterDenominator), 0.0);
    if (brief.constraints.containsIgnoreCase("MUSIC VIDYA APPROVED KNOWLEDGE"))
        conductor.addEvent(juce::MidiMessage::textMetaEvent(0x01,
            "Generated from approved Music Vidya knowledge; see exported brief for source provenance."), 0.0);
    midi.addTrack(conductor);

    juce::MidiMessageSequence melody, bass, harmony, percussion;
    const double totalBeats = bars * beatsPerBar;
    juce::Array<int> approvedAudioPitchClasses;
    if (brief.constraints.containsIgnoreCase("MUSIC VIDYA APPROVED KNOWLEDGE"))
    {
        juce::StringArray evidenceLines;
        evidenceLines.addLines(brief.constraints);
        for (const auto& line : evidenceLines)
        {
            if (!line.trimStart().startsWithIgnoreCase("AUDIO_NOTE:")) continue;
            const auto pitchText = line.fromFirstOccurrenceOf("AUDIO_NOTE:", false, true)
                .upToFirstOccurrenceOf(",", false, false).trim();
            if (!pitchText.containsOnly("0123456789")) continue;
            const int sourcePitch = pitchText.getIntValue();
            if (sourcePitch < 0 || sourcePitch > 127) continue;
            const int pitchClass = sourcePitch % 12;
            if (!approvedAudioPitchClasses.contains(pitchClass))
                approvedAudioPitchClasses.add(pitchClass);
        }
    }
    for (int bar = 0; bar < bars; ++bar)
    {
        const double base = bar * beatsPerBar;
        for (int beat = 0; beat < beatsPerBar; ++beat)
        {
            const int knowledgeOffset = brief.constraints.containsIgnoreCase("MUSIC VIDYA APPROVED KNOWLEDGE")
                ? (juce::uint32) brief.constraints.hashCode() % (juce::uint32) intervals.size() : 0;
            const int phraseTurn = (bar % 4 == 3 ? 1 : 0);
            int degree = (bar * 3 + beat * 2 + (bar % 3) + (int) knowledgeOffset + phraseTurn) % intervals.size();
            if (!approvedAudioPitchClasses.isEmpty())
            {
                const int sourcePitchClass = approvedAudioPitchClasses[
                    (bar * beatsPerBar + beat) % approvedAudioPitchClasses.size()];
                const int relative = (sourcePitchClass - root % 12 + 12) % 12;
                int closestDegree = 0, closestDistance = 13;
                for (int candidate = 0; candidate < intervals.size(); ++candidate)
                {
                    const int distance = juce::jmin((relative - intervals[candidate] + 12) % 12,
                                                    (intervals[candidate] - relative + 12) % 12);
                    if (distance < closestDistance)
                    { closestDistance = distance; closestDegree = candidate; }
                }
                degree = closestDegree;
            }
            const int octave = (bar % 4 == 3 ? 1 : 0);
            const int note = root + intervals[degree] + 12 + octave * 12;
            const double start = base + beat;
            addNote(melody, note, beat == 0 ? 104 : 88, start, 0.82, 1);
            if (beat == 0 || beat == beatsPerBar / 2)
            {
                addNote(bass, root - 12 + intervals[(bar / 2) % intervals.size()], 92, start, 1.6, 2);
                addNote(harmony, root + intervals[(bar / 2) % intervals.size()] + 12, 58, start, 1.8, 3);
                addNote(harmony, root + intervals[(bar / 2 + 2) % intervals.size()] + 16, 54, start, 1.8, 3);
            }
            // General MIDI percussion channel 10: kick/snare pulse and light subdivisions.
            const int drum = (beat == 0 ? 36 : (beat == beatsPerBar / 2 ? 38 : 42));
            addNote(percussion, drum, beat == 0 ? 108 : 76, start, 0.12, 10);
        }
    }
    melody.addEvent(juce::MidiMessage::endOfTrack(), totalBeats * 960.0);
    bass.addEvent(juce::MidiMessage::endOfTrack(), totalBeats * 960.0);
    harmony.addEvent(juce::MidiMessage::endOfTrack(), totalBeats * 960.0);
    percussion.addEvent(juce::MidiMessage::endOfTrack(), totalBeats * 960.0);
    midi.addTrack(melody); midi.addTrack(bass); midi.addTrack(harmony); midi.addTrack(percussion);
    if (!destination.getParentDirectory().createDirectory().wasOk() && !destination.getParentDirectory().isDirectory())
    {
        error = "Could not create the MIDI output folder.";
        return false;
    }
    std::unique_ptr<juce::FileOutputStream> stream(destination.createOutputStream());
    if (stream == nullptr || !stream->openedOk() || !midi.writeTo(*stream))
    {
        error = "Could not write the multitrack MIDI file.";
        return false;
    }
    stream->flush();
    error = "Rendered " + juce::String(bars) + " bars across conductor, melody, bass, harmony and percussion tracks. This is an editable draft generator, not a substitute for a reviewed regional/classical performance model.";
    return true;
}



bool Boss1MidiComposer::renderKnowledgeGuided(const CompositionBrief& brief,
    const juce::String& approvedKnowledge, const juce::File& destination, juce::String& error)
{
    if (approvedKnowledge.trim().isEmpty())
    {
        error = "No approved Music Vidya knowledge is available. Candidate or rejected knowledge cannot drive composition.";
        return false;
    }
    auto guidedBrief = brief;
    guidedBrief.constraints = "MUSIC VIDYA APPROVED KNOWLEDGE\n" + approvedKnowledge.substring(0, 12000);

    // When approved notes contain an explicit ascending scale-degree sequence,
    // use it as a real custom scale rather than merely hashing the text.
    const int scaleMarker = approvedKnowledge.indexOfIgnoreCase("ascending scale degrees");
    if (scaleMarker >= 0)
    {
        auto scaleLine = approvedKnowledge.substring(scaleMarker,
            approvedKnowledge.indexOfChar(scaleMarker, '\n') < 0
                ? approvedKnowledge.length() : approvedKnowledge.indexOfChar(scaleMarker, '\n'));
        scaleLine = scaleLine.fromFirstOccurrenceOf("ascending scale degrees", false, true);
        juce::StringArray tokens;
        tokens.addTokens(scaleLine, ",; \t", {});
        juce::StringArray degrees;
        int previous = -1;
        for (const auto& token : tokens)
        {
            const auto value = token.trim().getIntValue();
            if (token.trim().containsOnly("0123456789") && value >= 0 && value <= 11 && value > previous)
            {
                degrees.add(juce::String(value));
                previous = value;
            }
        }
        if (degrees.size() >= 5 && degrees[0] == "0")
            guidedBrief.requestedScale = "custom:" + degrees.joinIntoString(",");
    }
    if (!render(guidedBrief, destination, error)) return false;
    error << "\nKnowledge-guided variation seed applied. Approved source references remain in the exported composition brief; human review of raga grammar and regional authenticity is still required.";
    return true;
}

namespace
{
int estimateSyllables(const juce::String& word)
{
    std::vector<juce_wchar> codepoints;
    juce::CharPointer_UTF8 pointer(word.toRawUTF8());
    while (!pointer.isEmpty())
    {
        codepoints.push_back(*pointer);
        ++pointer;
    }
    int indicNuclei = 0;
    int viramas = 0;
    bool hasIndic = false;
    for (const auto cp : codepoints)
    {
        if ((cp >= 0x0900 && cp <= 0x097f) || (cp >= 0x0b00 && cp <= 0x0b7f))
            hasIndic = true;
        if ((cp >= 0x0915 && cp <= 0x0939) || (cp >= 0x0b15 && cp <= 0x0b39))
            ++indicNuclei;
        if ((cp >= 0x0904 && cp <= 0x0914) || (cp >= 0x0b05 && cp <= 0x0b14))
            ++indicNuclei;
        if (cp == 0x094d || cp == 0x0b4d)
            ++viramas;
    }
    if (hasIndic)
        return juce::jmax(1, indicNuclei - viramas);

    const auto lower = word.toLowerCase();
    int syllables = 0;
    bool previousVowel = false;
    for (int i = 0; i < lower.length(); ++i)
    {
        const auto ch = lower[i];
        const bool vowel = ch == 'a' || ch == 'e' || ch == 'i' || ch == 'o' || ch == 'u' || ch == 'y';
        if (vowel && !previousVowel) ++syllables;
        previousVowel = vowel;
    }
    return juce::jmax(1, syllables);
}
}



bool Boss1MidiComposer::renderFullSong(const CompositionBrief& brief,
                                       const SunoLikeSongSettings& settings,
                                       const juce::File& destination,
                                       juce::String& report, int* actualSeed)
{
    const int root = midiNoteForKey(brief.requestedKey);
    const auto intervals = scaleIntervals(brief.requestedScale);
    if (root < 0 || intervals.size() < 5 || !hasValidCompositionTiming(brief)
        || destination == juce::File())
    {
        report = "Full-song composer needs a supported key/scale, explicit BPM and meter.";
        return false;
    }
    if (brief.meterNumerator < 2 || brief.meterNumerator > 12
        || (brief.meterDenominator != 4 && brief.meterDenominator != 8)
        || settings.verseBars < 4 || settings.verseBars > 16
        || settings.chorusBars < 4 || settings.chorusBars > 16
        || settings.bridgeBars < 4 || settings.bridgeBars > 16)
    {
        report = "Song meter or section length is outside the supported range.";
        return false;
    }

    int seed = settings.randomSeed != 0 ? settings.randomSeed
        : juce::Random::getSystemRandom().nextInt();
    if (seed == 0) seed = 1;
    if (actualSeed != nullptr) *actualSeed = seed;
    std::mt19937 rng(static_cast<std::mt19937::result_type>(seed));
    auto randomInt = [&](int low, int high)
    {
        return std::uniform_int_distribution<int>(low, high)(rng);
    };

    struct Section { juce::String name; int bars; int energy; int variation; };
    std::vector<Section> sections;
    sections.push_back({ "Intro", 4, 25, 0 });
    sections.push_back({ "Verse 1", settings.verseBars, 42, 0 });
    if (settings.usePreChorus) sections.push_back({ "Pre-Chorus 1", 4, 62, 1 });
    sections.push_back({ "Chorus 1", settings.chorusBars, 88, 0 });
    sections.push_back({ "Verse 2", settings.verseBars, 48, 2 });
    if (settings.usePreChorus) sections.push_back({ "Pre-Chorus 2", 4, 66, 1 });
    sections.push_back({ "Chorus 2", settings.chorusBars, 90, 0 });
    if (settings.useBridge) sections.push_back({ "Bridge", settings.bridgeBars, 55, 3 });
    sections.push_back({ "Final Chorus", settings.chorusBars, 100, 0 });
    sections.push_back({ "Outro", 4, 28, 4 });

    const int slotsPerBar = brief.meterNumerator;
    const double noteUnit = 4.0 / brief.meterDenominator;
    const double beatsPerBar = slotsPerBar * noteUnit;
    const int scaleSize = intervals.size();
    const auto promptLower = settings.prompt.toLowerCase();
    const auto promptProfile = analyseSongPrompt(settings.prompt);
    const bool moodMinor = promptProfile.minorMood || promptLower.contains("sad")
        || promptLower.contains("melancholic") || promptLower.contains("dark")
        || promptLower.contains("heartbreak");
    const bool minor = brief.requestedScale.containsIgnoreCase("minor")
        || brief.requestedScale.containsIgnoreCase("dorian") || moodMinor;
    const bool upbeat = promptLower.contains("upbeat") || promptLower.contains("happy")
        || promptLower.contains("anthem") || promptLower.contains("celebration");
    const bool ballad = promptLower.contains("ballad") || promptLower.contains("slow");
    const bool edm = promptLower.contains("edm") || promptLower.contains("electronic");
    const bool rock = promptLower.contains("rock") || promptLower.contains("punk");
    const bool reggae = promptLower.contains("reggae") || promptLower.contains("ska");
    for (auto& section : sections)
    {
        section.energy = juce::jlimit(15, 100,
            juce::roundToInt(section.energy * promptProfile.energy / 58.0));
        if (moodMinor || ballad) section.energy = juce::jmax(18, section.energy - 6);
        if (upbeat) section.energy = juce::jmin(100, section.energy + 4);
    }
    const int majorProgression[] = { 0, 4, 5, 3 };
    const int minorProgression[] = { 0, 5, 2, 6 };
    const int spanishProgression[] = { 0, 6, 5, 4 };
    const int folkProgression[] = { 0, 3, 4, 0 };
    const int jazzProgression[] = { 0, 3, 4, 5 };
    const int electronicProgression[] = { 0, 5, 0, 5 };
    // If the user leaves the style at General, apply the prompt classifier's
    // inferred genre to the harmonic plan instead of merely displaying it.
    const auto effectiveStyle = brief.style.isEmpty() || brief.style.equalsIgnoreCase("General")
        ? promptProfile.inferredStyle : brief.style;
    const int* progression = minor ? minorProgression : majorProgression;
    if (effectiveStyle.containsIgnoreCase("spanish") || settings.prompt.containsIgnoreCase("flamenco"))
        progression = spanishProgression;
    else if (effectiveStyle.containsIgnoreCase("folk") || effectiveStyle.containsIgnoreCase("sambalpuri")
             || effectiveStyle.containsIgnoreCase("odia") || settings.prompt.containsIgnoreCase("acoustic"))
        progression = folkProgression;
    else if (effectiveStyle.containsIgnoreCase("jazz") || settings.prompt.containsIgnoreCase("swing")
             || settings.prompt.containsIgnoreCase("bossa"))
        progression = jazzProgression;
    else if (effectiveStyle.containsIgnoreCase("electronic") || settings.prompt.containsIgnoreCase("edm"))
        progression = electronicProgression;

    // Generate one persistent motif identity for the song; section-specific transforms
    // create contrast while chorus returns preserve recognition.
    std::array<int, 8> motif {};
    int degree = 0;
    for (size_t n = 0; n < motif.size(); ++n)
    {
        if (n == 0) degree = randomInt(0, scaleSize - 1);
        else degree = (degree + randomInt(-2, 2) + scaleSize * 2) % scaleSize;
        motif[n] = degree;
    }

    juce::StringArray lyricLines;
    lyricLines.addLines(settings.lyrics.replace("\r", ""));
    std::vector<juce::StringArray> lyricsBySection(sections.size());
    int activeSection = -1, untaggedGroup = 0, untaggedInGroup = 0;
    for (auto rawLine : lyricLines)
    {
        const auto line = rawLine.trim();
        if (line.isEmpty()) continue;
        if (line.startsWith("[") && line.endsWith("]"))
        {
            const auto tag = line.substring(1, line.length() - 1).toLowerCase();
            activeSection = -1;
            for (size_t n = 0; n < sections.size(); ++n)
            {
                const auto name = sections[n].name.toLowerCase();
                if (tag.contains("intro") && name == "intro") activeSection = static_cast<int>(n);
                else if (tag.contains("bridge") && name == "bridge") activeSection = static_cast<int>(n);
                else if (tag.contains("outro") && name == "outro") activeSection = static_cast<int>(n);
                else if (tag.contains("pre") && name.startsWith("pre-chorus") && activeSection < 0) activeSection = static_cast<int>(n);
                else if (tag.contains("verse 2") && name == "verse 2") activeSection = static_cast<int>(n);
                else if (tag.contains("verse") && name == "verse 1") activeSection = static_cast<int>(n);
                else if (tag.contains("final") && name == "final chorus") activeSection = static_cast<int>(n);
                else if (tag.contains("chorus") && name.startsWith("chorus") && activeSection < 0) activeSection = static_cast<int>(n);
            }
            if (activeSection < 0) activeSection = static_cast<int>(sections.size()) - 2;
            continue;
        }
        if (activeSection < 0)
        {
            static const int groupTargets[] = { 1, 3, 4, 6, 7, 8 };
            activeSection = groupTargets[juce::jmin(5, untaggedGroup)];
            if (++untaggedInGroup >= 4) { untaggedInGroup = 0; ++untaggedGroup; activeSection = -1; }
        }
        if (activeSection >= 0 && activeSection < static_cast<int>(lyricsBySection.size()))
            lyricsBySection[static_cast<size_t>(activeSection)].add(line);
    }

    // Repeated chorus and pre-chorus sections reuse the same supplied words by default.
    int firstChorus = -1, firstPreChorus = -1;
    for (size_t n = 0; n < sections.size(); ++n)
    {
        if (sections[n].name == "Chorus 1") firstChorus = static_cast<int>(n);
        if (sections[n].name == "Pre-Chorus 1") firstPreChorus = static_cast<int>(n);
    }
    for (size_t n = 0; n < sections.size(); ++n)
    {
        if (sections[n].name == "Chorus 2" || sections[n].name == "Final Chorus")
            if (lyricsBySection[n].isEmpty() && firstChorus >= 0)
                lyricsBySection[n] = lyricsBySection[static_cast<size_t>(firstChorus)];
        if (sections[n].name == "Pre-Chorus 2")
            if (lyricsBySection[n].isEmpty() && firstPreChorus >= 0)
                lyricsBySection[n] = lyricsBySection[static_cast<size_t>(firstPreChorus)];
    }

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(960);
    juce::MidiMessageSequence conductor, vocal, hook, bass, harmony, drums, texture;
    // Select an editable GM patch from explicit instrument words first, then
    // from the prompt profile's inferred style/instrument recommendation.
    int hookProgram = 81; // lead 2 (saw)
    if (promptLower.contains("piano") || promptLower.contains("keys")) hookProgram = 0;
    else if (promptLower.contains("sitar")) hookProgram = 104;
    else if (promptLower.contains("saxophone") || promptLower.contains("sax")) hookProgram = 65;
    else if (promptLower.contains("guitar") || promptLower.contains("acoustic")) hookProgram = 25;
    else if (promptLower.contains("violin") || promptLower.contains("strings")) hookProgram = 40;
    else if (promptLower.contains("flute") || promptLower.contains("bansuri")) hookProgram = 73;
    else if (promptLower.contains("organ")) hookProgram = 19;
    else if (promptProfile.instruments.contains("Piano")) hookProgram = 0;
    else if (promptProfile.instruments.contains("Acoustic guitar")) hookProgram = 25;
    else if (promptProfile.instruments.contains("Strings")) hookProgram = 48;
    else if (promptProfile.instruments.contains("Flute") || promptProfile.instruments.contains("Bansuri")) hookProgram = 73;
    else if (promptProfile.instruments.contains("Sitar")) hookProgram = 104;
    const int harmonyProgram = promptLower.contains("cinematic") || promptLower.contains("orchestra") ? 48 : 0;
    vocal.addEvent(juce::MidiMessage::programChange(1, 53), 0.0);
    hook.addEvent(juce::MidiMessage::programChange(2, hookProgram), 0.0);
    bass.addEvent(juce::MidiMessage::programChange(3, 32), 0.0);
    harmony.addEvent(juce::MidiMessage::programChange(4, harmonyProgram), 0.0);
    texture.addEvent(juce::MidiMessage::programChange(5, 89), 0.0);
    conductor.addEvent(juce::MidiMessage::tempoMetaEvent(
        static_cast<int>(std::round(60000000.0 / brief.tempoBpm))), 0.0);
    conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(
        brief.meterNumerator, brief.meterDenominator), 0.0);
    conductor.addEvent(juce::MidiMessage::textMetaEvent(0x01,
        "MAD BOY BOSS-1 Song Program; seed=" + juce::String(seed)
        + "; title=" + settings.title + "; style=" + brief.style
        + "; prompt=" + settings.prompt), 0.0);
    vocal.addEvent(juce::MidiMessage::textMetaEvent(0x03,
        settings.instrumentalOnly ? "Lead melody guide (instrumental)" : "Vocal melody / lyric guide"), 0.0);
    hook.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Recurring song hook"), 0.0);
    bass.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Bass line"), 0.0);
    harmony.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Chordal harmony"), 0.0);
    drums.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Drum groove (GM channel 10)"), 0.0);
    texture.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Atmosphere / transitions"), 0.0);

    double songBeat = 0.0;
    for (size_t sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex)
    {
        const auto& section = sections[sectionIndex];
        const double sectionStart = songBeat;
        const double sectionBeats = section.bars * beatsPerBar;
        int progressionOffset = 0;
        if (section.name.contains("Verse")) progressionOffset = 1;
        else if (section.name.contains("Pre-Chorus")) progressionOffset = 2;
        else if (section.name == "Bridge") progressionOffset = 3;
        conductor.addEvent(juce::MidiMessage::textMetaEvent(0x06,
            section.name + " | bars=" + juce::String(section.bars)
            + " | energy=" + juce::String(section.energy)), sectionStart * 960.0);

        for (int bar = 0; bar < section.bars; ++bar)
        {
            const double barStart = sectionStart + bar * beatsPerBar;
            int chordDegree = progression[(bar + progressionOffset) % 4] % scaleSize;
            if (section.name.contains("Chorus") && bar % 4 == 3) chordDegree = progression[0] % scaleSize;
            if (section.name == "Outro" && bar == section.bars - 1) chordDegree = 0;
            const int thirdDegree = (chordDegree + 2) % scaleSize;
            const int fifthDegree = (chordDegree + 4) % scaleSize;
            const int seventhDegree = (chordDegree + 6) % scaleSize;
            const int rootNote = root + intervals[chordDegree];
            const int bassRoot = juce::jlimit(28, 60, rootNote - 12);
            const int bassFifth = juce::jlimit(28, 60, root + intervals[fifthDegree] - 12);
            addNote(bass, bassRoot, 70 + section.energy / 3, barStart, beatsPerBar * 0.72, 3);
            if (section.energy >= 60)
                addNote(bass, bassFifth, 58 + section.energy / 4,
                    barStart + beatsPerBar * 0.5, beatsPerBar * 0.35, 3);

            const int chordVelocity = 42 + section.energy / 2;
            const double chordDuration = beatsPerBar * (section.energy < 35 ? 0.95 : 0.82);
            addNote(harmony, juce::jlimit(48, 88, rootNote + 12), chordVelocity, barStart, chordDuration, 4);
            addNote(harmony, juce::jlimit(48, 88, root + intervals[thirdDegree] + 12), chordVelocity - 4, barStart, chordDuration, 4);
            addNote(harmony, juce::jlimit(48, 88, root + intervals[fifthDegree] + 12), chordVelocity - 8, barStart, chordDuration, 4);
            if (brief.style.containsIgnoreCase("jazz") || promptLower.contains("jazz"))
                addNote(harmony, juce::jlimit(48, 88, root + intervals[seventhDegree] + 12),
                    chordVelocity - 12, barStart, chordDuration, 4);
            if (reggae)
                addNote(harmony, juce::jlimit(48, 88, root + intervals[thirdDegree] + 12),
                    chordVelocity + 8, barStart + beatsPerBar * 0.5, noteUnit * 0.28, 4);

            // The numerator defines beat slots; denominator controls each slot's duration.
            for (int slot = 0; slot < slotsPerBar; ++slot)
            {
                const double beatAt = barStart + slot * noteUnit;
                const bool strong = (slot == 0 || (slotsPerBar >= 4 && slot == slotsPerBar / 2));
                if (section.energy >= 35 && (strong || (edm && (brief.meterDenominator != 8 || slot % 2 == 0))))
                    addNote(drums, 36, 48 + section.energy / 2, beatAt, noteUnit * 0.32, 10);
                if (section.energy >= 55 && (slot == slotsPerBar / 2
                    || (rock && slotsPerBar >= 4 && (slot == 1 || slot == 3))))
                    addNote(drums, 38, 42 + section.energy / 2, beatAt, noteUnit * 0.32, 10);
                if (section.energy >= 40)
                    addNote(drums, 42, 30 + section.energy / 2, beatAt, noteUnit * 0.20, 10);
                if (section.energy >= 82)
                    addNote(drums, 42, 34, beatAt + noteUnit * 0.5, noteUnit * 0.16, 10);
            }

            for (int slot = 0; slot < slotsPerBar; ++slot)
            {
                if (section.energy < 40 && slot % 2 != 0) continue;
                const int motifIndex = (bar * slotsPerBar + slot) % static_cast<int>(motif.size());
                int melodyDegree = motif[static_cast<size_t>(motifIndex)];
                if (section.variation == 1) melodyDegree = (melodyDegree + 1) % scaleSize;
                else if (section.variation == 2) melodyDegree = (scaleSize - melodyDegree + 2) % scaleSize;
                else if (section.variation == 3) melodyDegree = motif[static_cast<size_t>(motif.size() - 1 - motifIndex)];
                else if (section.variation == 4) melodyDegree = 0;
                int octave = section.energy >= 85 ? 24 : (section.energy < 45 ? 12 : 18);
                if (section.name == "Final Chorus" && settings.finalChorusLift) octave += 12;
                const int note = juce::jlimit(48, 96, root + intervals[melodyDegree] + octave);
                addNote(hook, note, 56 + section.energy / 2,
                    barStart + slot * noteUnit, noteUnit * (section.energy >= 80 ? 0.72 : 0.88), 2);
            }

            if (bar == 0 || section.energy < 40)
                addNote(texture, juce::jlimit(48, 84, rootNote + 24), 30 + section.energy / 3,
                    barStart, beatsPerBar * 0.95, 5);
        }

        const auto& sectionLines = lyricsBySection[sectionIndex];
        if (!settings.instrumentalOnly && !sectionLines.isEmpty())
        {
            for (int lineIndex = 0; lineIndex < sectionLines.size(); ++lineIndex)
            {
                const auto line = sectionLines[lineIndex];
                juce::StringArray words;
                words.addTokens(line, " \t,.;:!?—-", "\"");
                const int syllables = juce::jlimit(1, 16, words.size()); // word-density proxy; not phoneme-level syllabification
                const double lineStart = sectionStart + sectionBeats * lineIndex / juce::jmax(1, sectionLines.size());
                const double lineLength = sectionBeats / juce::jmax(1, sectionLines.size());
                vocal.addEvent(juce::MidiMessage::textMetaEvent(0x05, line), lineStart * 960.0);
                for (int syllable = 0; syllable < syllables; ++syllable)
                {
                    const int noteDegree = motif[static_cast<size_t>(syllable % motif.size())];
                    const int note = juce::jlimit(48, 88, root + intervals[noteDegree] + 12
                        + (section.energy >= 85 ? 12 : 0));
                    const double start = lineStart + lineLength * syllable / syllables;
                    addNote(vocal, note, 72 + section.energy / 4, start,
                        juce::jmax(0.12, lineLength / syllables * 0.82), 1);
                }
            }
        }
        if (section.energy >= 80)
            addNote(drums, 49, 82, sectionStart + sectionBeats - noteUnit, noteUnit * 0.5, 10);
        songBeat += sectionBeats;
    }

    const double endTick = songBeat * 960.0;
    for (auto* track : { &vocal, &hook, &bass, &harmony, &drums, &texture })
        track->addEvent(juce::MidiMessage::endOfTrack(), endTick);
    conductor.addEvent(juce::MidiMessage::endOfTrack(), endTick);
    midi.addTrack(conductor); midi.addTrack(vocal); midi.addTrack(hook);
    midi.addTrack(bass); midi.addTrack(harmony); midi.addTrack(drums); midi.addTrack(texture);

    if (!destination.getParentDirectory().createDirectory().wasOk()
        && !destination.getParentDirectory().isDirectory())
    {
        report = "Could not create the full-song output folder.";
        return false;
    }
    std::unique_ptr<juce::FileOutputStream> stream(destination.createOutputStream());
    if (stream == nullptr || !stream->openedOk() || !midi.writeTo(*stream))
    {
        report = "Could not write the full-song MIDI arrangement.";
        return false;
    }
    stream->flush();
    const double durationSeconds = songBeat * 60.0 / brief.tempoBpm;
    report = "Created " + juce::String(sections.size()) + " song sections ("
        + juce::String(songBeat / beatsPerBar, 0) + " bars, "
        + juce::String(durationSeconds, 1) + " seconds) with motif memory, harmonic plan, "
        "energy-shaped drums, bass, chordal harmony, texture and "
        + juce::String(settings.instrumentalOnly ? "instrumental lead guide." : "lyric/vocal guide.");
    return true;
}


SongPromptProfile Boss1MidiComposer::analyseSongPrompt(const juce::String& prompt)
{
    const auto p = prompt.toLowerCase();
    SongPromptProfile profile;
    auto hasAny = [&p](std::initializer_list<const char*> words)
    { for (const auto* word : words) if (p.contains(word)) return true; return false; };
    if (hasAny({ "jazz", "swing", "bebop", "bossa" })) profile.inferredStyle = "Jazz";
    else if (hasAny({ "flamenco", "spanish", "rumba" })) profile.inferredStyle = "Spanish";
    else if (hasAny({ "folk", "acoustic", "country", "bluegrass", "sambalpuri", "odia folk" })) profile.inferredStyle = "Folk";
    else if (hasAny({ "classical", "orchestral", "cinematic", "symphonic" })) profile.inferredStyle = "Classical";
    else if (hasAny({ "edm", "electronic", "techno", "house", "trance", "synthwave", "dance" })) profile.inferredStyle = "Electronic";
    else if (hasAny({ "gypsy", "hungarian", "klezmer" })) profile.inferredStyle = "Gypsy";
    if (hasAny({ "sad", "melancholic", "heartbreak", "lonely", "dark", "minor", "tragic" }))
    { profile.mood = "melancholic"; profile.minorMood = true; profile.energy = 38; }
    if (hasAny({ "dreamy", "ambient", "ethereal", "floating", "meditative" }))
    { profile.mood = "dreamy"; profile.energy = 28; }
    if (hasAny({ "happy", "joyful", "upbeat", "celebration", "sunny", "hopeful" }))
    { profile.mood = "uplifting"; profile.minorMood = false; profile.energy = 82; }
    if (hasAny({ "aggressive", "heavy", "angry", "intense", "metal", "punk" }))
    { profile.mood = "aggressive"; profile.energy = 94; }
    if (hasAny({ "epic", "anthem", "triumphant", "heroic" }))
    { profile.mood = "epic"; profile.energy = 96; }
    if (hasAny({ "ballad", "slow", "intimate", "tender" }))
    { profile.groove = "ballad"; profile.suggestedTempoBpm = 72.0; profile.energy = juce::jmin(profile.energy, 48); }
    else if (hasAny({ "fast", "uptempo", "driving", "high energy" }))
    { profile.groove = "driving"; profile.suggestedTempoBpm = 132.0; }
    else if (hasAny({ "waltz", "three quarter", "3/4" }))
    { profile.groove = "waltz"; profile.suggestedTempoBpm = 96.0; }
    else if (hasAny({ "reggae", "ska", "offbeat" }))
    { profile.groove = "offbeat"; profile.suggestedTempoBpm = 88.0; }
    else if (hasAny({ "trap", "hip hop", "hip-hop", "drill" }))
    { profile.groove = "half-time"; profile.suggestedTempoBpm = 140.0; }
    const auto bpmPosition = p.indexOf("bpm");
    if (bpmPosition > 0)
    {
        int numberEnd = bpmPosition;
        while (numberEnd > 0 && (p[numberEnd - 1] == ' ' || p[numberEnd - 1] == '\\t')) --numberEnd;
        int firstDigit = numberEnd - 1;
        while (firstDigit >= 0
               && ((p[firstDigit] >= '0' && p[firstDigit] <= '9') || p[firstDigit] == '.'))
            --firstDigit;
        const auto number = p.substring(firstDigit + 1, numberEnd).trim();
        const double value = number.getDoubleValue();
        if (number.isNotEmpty() && value >= 20.0 && value <= 300.0)
        { profile.suggestedTempoBpm = value; profile.hasTempoSuggestion = true; }
    }
    auto addInstrument = [&profile, &hasAny](const char* word, const char* name)
    { if (hasAny({ word }) && !profile.instruments.contains(name)) profile.instruments.add(name); };
    addInstrument("piano", "Piano"); addInstrument("guitar", "Guitar");
    addInstrument("acoustic", "Acoustic guitar"); addInstrument("electric guitar", "Electric guitar");
    addInstrument("violin", "Violin"); addInstrument("strings", "Strings");
    addInstrument("flute", "Flute"); addInstrument("saxophone", "Saxophone");
    addInstrument("tabla", "Tabla"); addInstrument("sitar", "Sitar");
    addInstrument("bansuri", "Bansuri"); addInstrument("synth", "Synth");
    addInstrument("808", "808 bass"); addInstrument("organ", "Organ");
    addInstrument("choir", "Choir pad");
    if (profile.instruments.isEmpty())
    {
        if (profile.inferredStyle == "Classical") profile.instruments.add("Strings");
        else if (profile.inferredStyle == "Electronic") profile.instruments.add("Synth");
        else if (profile.inferredStyle == "Folk" || profile.inferredStyle == "Spanish")
            profile.instruments.add("Acoustic guitar");
        else if (profile.inferredStyle == "Gypsy") profile.instruments.add("Violin");
        else profile.instruments.add("Piano");
    }
    return profile;
}

bool Boss1MidiComposer::renderInstrumentalWave(const juce::File& midiFile, const juce::File& destination,
                                                juce::String& report, double sampleRate)
{
    if (!midiFile.existsAsFile() || destination == juce::File()
        || !std::isfinite(sampleRate) || sampleRate < 22050.0 || sampleRate > 96000.0)
    { report = "Choose a valid MIDI file and sample rate between 22.05 and 96 kHz."; return false; }
    juce::FileInputStream input(midiFile); juce::MidiFile midi;
    if (!input.openedOk() || !midi.readFrom(input))
    { report = "The selected MIDI file could not be parsed."; return false; }
    midi.convertTimestampTicksToSeconds();
    const double duration = midi.getLastTimestamp() + 0.8;
    if (!std::isfinite(duration) || duration <= 0.0 || duration > 300.0)
    { report = "Instrumental preview duration must be between 0 and 300 seconds."; return false; }
    struct Event { int sample; juce::MidiMessage message; };
    std::vector<Event> events;
    for (int trackIndex = 0; trackIndex < midi.getNumTracks(); ++trackIndex)
    {
        if (trackIndex == 1) continue;
        const auto* track = midi.getTrack(trackIndex);
        if (track == nullptr) continue;
        for (int n = 0; n < track->getNumEvents(); ++n)
        {
            const auto* event = track->getEventPointer(n);
            if (event != nullptr && !event->message.isMetaEvent()
                && std::isfinite(event->message.getTimeStamp()))
                events.push_back({ juce::jlimit(0, static_cast<int>(duration * sampleRate),
                    juce::roundToInt(event->message.getTimeStamp() * sampleRate)), event->message });
        }
    }
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.sample < b.sample; });
    const int totalSamples = static_cast<int>(std::ceil(duration * sampleRate));
    juce::AudioBuffer<float> rendered(2, totalSamples); rendered.clear();
    struct Voice { int note, channel, program, velocity; double phase, age, release; bool active, drum; };
    std::vector<Voice> voices; voices.reserve(128);
    std::array<int, 16> programs {};
    std::mt19937 noiseRng(0x4d425031u);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    size_t nextEvent = 0; const double twoPi = juce::MathConstants<double>::twoPi;
    for (int sample = 0; sample < totalSamples; ++sample)
    {
        while (nextEvent < events.size() && events[nextEvent].sample <= sample)
        {
            const auto& msg = events[nextEvent++].message;
            const int channelIndex = juce::jlimit(0, 15, msg.getChannel() - 1);
            if (msg.isProgramChange()) programs[static_cast<size_t>(channelIndex)] = msg.getProgramChangeNumber();
            else if (msg.isNoteOn())
            {
                if (voices.size() >= 256)
                {
                    auto dead = std::find_if(voices.begin(), voices.end(), [](const Voice& v) { return !v.active; });
                    if (dead != voices.end()) voices.erase(dead); else voices.erase(voices.begin());
                }
                voices.push_back({ msg.getNoteNumber(), msg.getChannel(), programs[static_cast<size_t>(channelIndex)],
                    msg.getVelocity(), 0.0, 0.0, 0.0, true, msg.getChannel() == 10 });
            }
            else if (msg.isNoteOff())
                for (auto it = voices.rbegin(); it != voices.rend(); ++it)
                    if (it->active && it->channel == msg.getChannel() && it->note == msg.getNoteNumber()
                        && it->release <= 0.0) { it->release = 1.0; break; }
        }
        double left = 0.0, right = 0.0;
        for (auto& voice : voices)
        {
            if (!voice.active) continue;
            const double frequency = 440.0 * std::pow(2.0, (voice.note - 69) / 12.0);
            double wave = 0.0, envelope = 1.0;
            if (voice.drum)
            {
                const double decay = std::exp(-voice.age * (voice.note == 36 ? 10.0 : 18.0));
                if (voice.note == 36) wave = std::sin(voice.phase) * decay;
                else if (voice.note == 38 || voice.note == 49) wave = noise(noiseRng) * decay;
                else wave = noise(noiseRng) * std::exp(-voice.age * 34.0);
                envelope = decay;
            }
            else
            {
                const bool pluck = voice.program >= 24 && voice.program <= 39;
                const bool strings = voice.program >= 40 && voice.program <= 51;
                const bool synth = voice.program >= 80;
                envelope = juce::jlimit(0.0, 1.0, voice.age / (strings ? 0.16 : 0.012));
                if (pluck) envelope *= std::exp(-voice.age * 2.2);
                else if (voice.program <= 7) envelope *= std::exp(-voice.age * 0.9);
                if (voice.release > 0.0)
                {
                    voice.release -= 1.0 / sampleRate;
                    envelope *= juce::jlimit(0.0, 1.0, voice.release / 0.20);
                    if (voice.release <= 0.0) voice.active = false;
                }
                if (synth || strings) wave = 0.58 * std::sin(voice.phase) + 0.24 * std::sin(voice.phase * 2.0) + 0.12 * std::sin(voice.phase * 3.0);
                else if (pluck) wave = 0.78 * std::sin(voice.phase) + 0.16 * std::sin(voice.phase * 2.0);
                else wave = 0.88 * std::sin(voice.phase) + 0.10 * std::sin(voice.phase * 2.0);
            }
            const double amp = wave * envelope * (voice.velocity / 127.0) * (voice.drum ? 0.17 : 0.115);
            const double pan = voice.channel == 2 ? 0.58 : (voice.channel == 4 ? 0.42 : 0.5);
            left += amp * std::sqrt(1.0 - pan); right += amp * std::sqrt(pan);
            voice.phase += twoPi * (voice.drum && voice.note == 36 ? 72.0 : frequency) / sampleRate;
            if (voice.phase > twoPi) voice.phase = std::fmod(voice.phase, twoPi);
            voice.age += 1.0 / sampleRate;
            if (voice.drum && voice.age > 1.2) voice.active = false;
        }
        rendered.setSample(0, sample, static_cast<float>(std::tanh(left * 1.8)));
        rendered.setSample(1, sample, static_cast<float>(std::tanh(right * 1.8)));
        if (voices.size() > 64)
            voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice& v) { return !v.active; }), voices.end());
    }
    if (!destination.getParentDirectory().createDirectory().wasOk() && !destination.getParentDirectory().isDirectory())
    { report = "Could not create WAV output folder."; return false; }
    destination.deleteFile(); auto stream = destination.createOutputStream();
    if (stream == nullptr || !stream->openedOk()) { report = "Could not create WAV output."; return false; }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.release(), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(rendered, 0, totalSamples))
    { report = "WAV encoding failed."; destination.deleteFile(); return false; }
    writer.reset();
    report = "Rendered instrumental WAV (" + juce::String(duration, 1) + " s); vocal-guide track excluded.";
    return true;
}

bool Boss1MidiComposer::replaceAudioSection(const juce::File& sourceAudio, const juce::File& replacementAudio,
                                             double startSeconds, double endSeconds, const juce::File& destination,
                                             double crossfadeMilliseconds, juce::String& report)
{
    if (!sourceAudio.existsAsFile() || !replacementAudio.existsAsFile() || destination == juce::File()
        || !std::isfinite(startSeconds) || !std::isfinite(endSeconds) || !std::isfinite(crossfadeMilliseconds)
        || startSeconds < 0.0 || endSeconds <= startSeconds || crossfadeMilliseconds < 0.0 || crossfadeMilliseconds > 5000.0)
    { report = "Invalid source, replacement, section range or crossfade."; return false; }
    juce::AudioFormatManager manager; manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> source(manager.createReaderFor(sourceAudio));
    std::unique_ptr<juce::AudioFormatReader> replacement(manager.createReaderFor(replacementAudio));
    if (source == nullptr || replacement == nullptr || source->sampleRate <= 0.0 || replacement->sampleRate <= 0.0
        || source->lengthInSamples <= 0 || replacement->lengthInSamples <= 0
        || source->lengthInSamples > 300.0 * source->sampleRate || replacement->lengthInSamples > 300.0 * replacement->sampleRate)
    { report = "Audio files could not be decoded or exceed the 5-minute edit limit."; return false; }
    const int channels = juce::jlimit(1, 2, static_cast<int>(source->numChannels));
    const int sourceSamples = static_cast<int>(source->lengthInSamples);
    const int first = juce::jlimit(0, sourceSamples, juce::roundToInt(startSeconds * source->sampleRate));
    const int last = juce::jlimit(0, sourceSamples, juce::roundToInt(endSeconds * source->sampleRate));
    if (last <= first || last - first < static_cast<int>(source->sampleRate * 0.02))
    { report = "Selected range must be at least 20 ms."; return false; }
    juce::AudioBuffer<float> original(channels, sourceSamples);
    juce::AudioBuffer<float> repl(juce::jlimit(1, 2, static_cast<int>(replacement->numChannels)), static_cast<int>(replacement->lengthInSamples));
    original.clear(); repl.clear();
    if (!source->read(&original, 0, sourceSamples, 0, true, channels > 1)
        || !replacement->read(&repl, 0, repl.getNumSamples(), 0, true, repl.getNumChannels() > 1))
    { report = "Could not decode selected audio."; return false; }
    const int length = last - first, fadeSamples = juce::jmin(length / 2,
        juce::roundToInt(crossfadeMilliseconds * 0.001 * source->sampleRate));
    for (int i = 0; i < length; ++i)
    {
        const double position = length <= 1 ? 0.0 : static_cast<double>(i) * (repl.getNumSamples() - 1) / (length - 1);
        const int a = juce::jlimit(0, repl.getNumSamples() - 1, static_cast<int>(position));
        const int b = juce::jmin(a + 1, repl.getNumSamples() - 1);
        const float frac = static_cast<float>(position - a);
        float fade = 1.0f;
        if (fadeSamples > 0 && i < fadeSamples) fade = static_cast<float>(i) / fadeSamples;
        if (fadeSamples > 0 && i >= length - fadeSamples) fade = juce::jmin(fade, static_cast<float>(length - 1 - i) / fadeSamples);
        for (int ch = 0; ch < channels; ++ch)
        {
            const int rc = juce::jmin(ch, repl.getNumChannels() - 1);
            const float x = repl.getSample(rc, a) * (1.0f - frac) + repl.getSample(rc, b) * frac;
            original.setSample(ch, first + i, original.getSample(ch, first + i) * (1.0f - fade) + x * fade);
        }
    }
    if (!destination.getParentDirectory().createDirectory().wasOk() && !destination.getParentDirectory().isDirectory())
    { report = "Could not create edited-audio output folder."; return false; }
    destination.deleteFile(); auto stream = destination.createOutputStream();
    if (stream == nullptr || !stream->openedOk()) { report = "Could not create edited audio output."; return false; }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.release(), source->sampleRate,
        static_cast<unsigned int>(channels), 24, {}, 0));
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(original, 0, sourceSamples))
    { report = "Could not encode edited audio."; destination.deleteFile(); return false; }
    writer.reset();
    report = "Replaced " + juce::String(startSeconds, 2) + "–" + juce::String(endSeconds, 2)
        + " s with " + juce::String(crossfadeMilliseconds, 0) + " ms crossfade; source duration preserved.";
    return true;
}

bool Boss1MidiComposer::separateAudioStems(const juce::File& audioFile, const juce::String& pythonExecutable,
                                            const juce::File& outputDirectory, const juce::String& model,
                                            juce::String& report, int timeoutMs)
{
    if (!audioFile.existsAsFile() || pythonExecutable.trim().isEmpty() || outputDirectory == juce::File()
        || model.trim().isEmpty() || !model.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
        || timeoutMs < 1000)
    { report = "Select valid audio, Python executable, output folder and Demucs model."; return false; }
    if (!outputDirectory.createDirectory().wasOk() && !outputDirectory.isDirectory())
    { report = "Could not create Demucs output directory."; return false; }
    juce::StringArray args { pythonExecutable, "-m", "demucs", "-n", model, "--out",
        outputDirectory.getFullPathName(), audioFile.getFullPathName() };
    juce::String output; int exitCode = -1;
    if (!runTool(args, timeoutMs, output, exitCode))
    { report = "Demucs failed (exit " + juce::String(exitCode) + "). Install Demucs in this Python environment. " + output.substring(0, 1800); return false; }
    const auto folder = outputDirectory.getChildFile(model).getChildFile(audioFile.getFileNameWithoutExtension());
    const juce::StringArray stems { "vocals.wav", "drums.wav", "bass.wav", "other.wav" };
    for (const auto& stem : stems)
        if (!folder.getChildFile(stem).existsAsFile())
        { report = "Demucs finished but expected stem is missing: " + stem; return false; }
    report = "Separated vocals, drums, bass and other into " + folder.getFullPathName();
    return true;
}


bool Boss1MidiComposer::generateMusicGenInstrumental(const juce::String& prompt,
                                                       const juce::String& pythonExecutable,
                                                       const juce::File& destination,
                                                       const juce::String& model,
                                                       double durationSeconds,
                                                       juce::String& report, int timeoutMs)
{
    const juce::StringArray models { "facebook/musicgen-small", "facebook/musicgen-medium",
        "facebook/musicgen-large" };
    if (prompt.trim().isEmpty() || prompt.length() > 2000 || pythonExecutable.trim().isEmpty()
        || destination == juce::File() || !models.contains(model)
        || !std::isfinite(durationSeconds) || durationSeconds < 5.0 || durationSeconds > 30.0
        || timeoutMs < 1000)
    { report = "MusicGen needs a prompt, Python, supported model and 5–30 second duration."; return false; }
    const auto toolsDirectory = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("MAD BOY PRAKASH").getChildFile("Tools");
    if (!toolsDirectory.createDirectory().wasOk() && !toolsDirectory.isDirectory())
    { report = "Could not create the local AI tools folder."; return false; }
    const auto script = toolsDirectory.getChildFile("musicgen_instrumental.py");
    if (!script.existsAsFile() || script.getSize() < 100)
    {
        auto output = script.createOutputStream();
        if (output == nullptr || !output->openedOk()
            || !output->write(BinaryData::musicgen_instrumental_py, static_cast<std::size_t>(BinaryData::musicgen_instrumental_pySize)))
        { report = "Could not install the bundled MusicGen runner script."; return false; }
        output->flush();
    }
    if (!destination.getParentDirectory().createDirectory().wasOk() && !destination.getParentDirectory().isDirectory())
    { report = "Could not create the AI instrumental output folder."; return false; }
    juce::StringArray args { pythonExecutable, script.getFullPathName(), "--prompt", prompt.trim(),
        "--model", model, "--duration", juce::String(durationSeconds, 2), "--output", destination.getFullPathName() };
    juce::String output; int exitCode = -1;
    if (!runTool(args, timeoutMs, output, exitCode))
    {
        report = "MusicGen failed (exit " + juce::String(exitCode)
            + "). Install PyTorch, Hugging Face Transformers and soundfile in this Python environment. "
            + output.substring(0, 1800);
        return false;
    }
    juce::AudioFormatManager manager; manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(manager.createReaderFor(destination));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
    { report = "MusicGen process ended without a readable audio file."; return false; }
    report = "Generated " + juce::String(reader->lengthInSamples / reader->sampleRate, 1)
        + " seconds of AI instrumental audio using " + model
        + ". No vocal track was requested. IMPORTANT: the published MusicGen model weights are CC-BY-NC-4.0; commercial use requires separate permission.";
    return true;
}

bool Boss1MidiComposer::renderVirtualMotifSession(const CompositionBrief& brief,
                                                   const VirtualComposerSettings& settings,
                                                   const juce::File& destination,
                                                   juce::String& report,
                                                   int* actualSeed)
{
    const int root = midiNoteForKey(brief.requestedKey);
    const auto intervals = scaleIntervals(brief.requestedScale);
    if (root < 0 || intervals.size() < 5 || !hasValidCompositionTiming(brief)
        || destination == juce::File())
    {
        report = "Virtual composer needs a supported key/scale, explicit BPM and meter.";
        return false;
    }
    if (settings.phraseCount < 5 || settings.phraseCount > 95)
    {
        report = "Virtual composer phrase count must be between 5 and 95.";
        return false;
    }
    if (brief.meterNumerator < 2 || brief.meterNumerator > 12
        || (brief.meterDenominator != 4 && brief.meterDenominator != 8))
    {
        report = "Virtual composer supports 2–12 beats per bar with quarter/eighth denominator.";
        return false;
    }

    int seed = settings.randomSeed != 0 ? settings.randomSeed
        : juce::Random::getSystemRandom().nextInt();
    if (seed == 0) seed = 1;
    if (actualSeed != nullptr) *actualSeed = seed;
    std::mt19937 rng(static_cast<std::mt19937::result_type>(seed));
    auto randomInt = [&](int low, int high)
    {
        return std::uniform_int_distribution<int>(low, high)(rng);
    };
    const int slotsPerBar = brief.meterNumerator;
    const double noteUnitBeats = 4.0 / brief.meterDenominator;
    const double quarterBeatsPerBar = slotsPerBar * noteUnitBeats;
    const int barsPerPhrase = settings.motifMode == VirtualComposerMotifMode::Full ? 8 : 4;
    const int motifSlots = slotsPerBar * 2;
    const int scaleSize = intervals.size();
    const double totalBeats = barsPerPhrase * quarterBeatsPerBar;

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(960);
    juce::MidiMessageSequence conductor;
    conductor.addEvent(juce::MidiMessage::tempoMetaEvent(
        static_cast<int>(std::round(60000000.0 / brief.tempoBpm))), 0.0);
    conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(
        brief.meterNumerator, brief.meterDenominator), 0.0);
    conductor.addEvent(juce::MidiMessage::textMetaEvent(0x01,
        "MAD BOY BOSS-1 Virtual Motif Composer; independent procedural generation; seed="
        + juce::String(seed) + "; scale=" + brief.requestedScale
        + "; style=" + juce::String(static_cast<int>(settings.style))
        + "; arc=" + juce::String(static_cast<int>(settings.arcMode))
        + "; pitch=" + juce::String(static_cast<int>(settings.pitchMode))), 0.0);
    midi.addTrack(conductor);

    const int phraseCount = settings.phraseCount;
    for (int phrase = 0; phrase < phraseCount; ++phrase)
    {
        // A fresh random motif per phrase: no pre-authored loop or fixed phrase bank.
        std::vector<int> motif(static_cast<size_t>(motifSlots), 0);
        int degree = randomInt(0, scaleSize - 1);
        for (int slot = 0; slot < motifSlots; ++slot)
        {
            if (slot > 0)
            {
                int step = 0;
                switch (settings.arcMode)
                {
                    case VirtualComposerArcMode::Balanced:
                        step = randomInt(-2, 2);
                        if (randomInt(0, 4) == 0) step = randomInt(-4, 4);
                        break;
                    case VirtualComposerArcMode::Random:
                        degree = randomInt(0, scaleSize - 1);
                        break;
                    case VirtualComposerArcMode::Algorithm:
                        step = (slot % 4 == 0 ? 2 : (slot % 3 == 0 ? -1 : 1));
                        break;
                    case VirtualComposerArcMode::Variable:
                        step = randomInt(-1 - (slot / juce::jmax(1, slotsPerBar)),
                                          1 + (slot / juce::jmax(1, slotsPerBar)));
                        break;
                }
                if (settings.arcMode != VirtualComposerArcMode::Random)
                    degree = (degree + step + scaleSize * 4) % scaleSize;
            }
            if (slot > 0)
            {
                if (settings.style == VirtualComposerStyle::Folk && slot % 4 == 0)
                    degree = motif[static_cast<size_t>(slot - 1)];
                else if (settings.style == VirtualComposerStyle::Jazz && slot % 3 == 0)
                    degree = (degree + randomInt(-1, 1) + scaleSize * 2) % scaleSize;
                else if (settings.style == VirtualComposerStyle::Gypsy && randomInt(0, 5) == 0)
                    degree = (degree + randomInt(-2, 2) + scaleSize * 2) % scaleSize;
                else if (settings.style == VirtualComposerStyle::Electronic && slot % 2 == 1)
                    degree = motif[static_cast<size_t>(slot - 1)];
            }
            motif[static_cast<size_t>(slot)] = degree;
        }

        juce::MidiMessageSequence melody, arrangement;
        const auto phraseLabel = "Phrase " + juce::String(phrase + 1);
        melody.addEvent(juce::MidiMessage::textMetaEvent(0x03, phraseLabel + " — Original Motif"), 0.0);
        arrangement.addEvent(juce::MidiMessage::textMetaEvent(0x03, phraseLabel + " — Harmony-linked Arrangement"), 0.0);

        for (int bar = 0; bar < barsPerPhrase; ++bar)
        {
            const int development = settings.advancedPhraseDevelopment ? (bar / 2) : 0;
            for (int beat = 0; beat < slotsPerBar; ++beat)
            {
                const int slot = (bar % 2) * slotsPerBar + beat;
                int motifDegree = motif[static_cast<size_t>(slot)];
                if (settings.advancedPhraseDevelopment)
                {
                    if (development == 1) motifDegree = (motifDegree + 1) % scaleSize;
                    else if (development == 2) motifDegree = (scaleSize - motifDegree + 2) % scaleSize;
                    else if (development == 3) motifDegree = motif[static_cast<size_t>(motifSlots - 1 - slot)];
                }
                if (bar == barsPerPhrase - 1 && beat == slotsPerBar - 1)
                    motifDegree = 0; // clear tonal cadence

                int note = root + intervals[motifDegree] + 12
                    + (bar >= barsPerPhrase / 2 && motifDegree >= scaleSize / 2 ? 12 : 0);
                if (settings.pitchMode == VirtualComposerPitchMode::Free
                    && randomInt(0, 7) == 0 && !(bar == barsPerPhrase - 1 && beat == slotsPerBar - 1))
                    note += (randomInt(0, 1) == 0 ? -1 : 1);
                note = juce::jlimit(36, 96, note);

                const double beatStart = bar * quarterBeatsPerBar + beat * noteUnitBeats;
                const bool complex = settings.melodyMode == VirtualComposerMelodyMode::Complex;
                const double duration = noteUnitBeats * (complex ? (randomInt(0, 3) == 0 ? 0.5 : 0.75) : 0.9);
                const int velocity = (beat == 0 ? 104 : randomInt(76, 96));
                addNote(melody, note, velocity, beatStart, duration, 1);

                if (complex && randomInt(0, 2) == 0)
                {
                    const int passingDegree = (motifDegree + (randomInt(0, 1) == 0 ? 1 : scaleSize - 1)) % scaleSize;
                    int passingNote = root + intervals[passingDegree] + 12;
                    if (settings.pitchMode == VirtualComposerPitchMode::Free && randomInt(0, 2) == 0)
                        passingNote += 1;
                    addNote(melody, juce::jlimit(36, 96, passingNote), randomInt(62, 82),
                            beatStart + noteUnitBeats * 0.5, noteUnitBeats * 0.35, 1);
                }
            }

            if (settings.includeAccompaniment)
            {
                static const int generalProgression[] = { 0, 3, 4, 5, 0, 2, 4, 0 };
                static const int jazzProgression[] = { 0, 3, 4, 5, 0, 2, 4, 0 };
                static const int spanishProgression[] = { 0, 6, 5, 4, 0, 6, 5, 0 };
                static const int gypsyProgression[] = { 0, 4, 5, 3, 0, 4, 5, 0 };
                static const int folkProgression[] = { 0, 3, 4, 0, 0, 3, 4, 0 };
                static const int classicalProgression[] = { 0, 3, 4, 0, 5, 2, 4, 0 };
                static const int electronicProgression[] = { 0, 0, 5, 5, 0, 0, 5, 5 };
                const int* progression = generalProgression;
                if (settings.style == VirtualComposerStyle::Jazz) progression = jazzProgression;
                else if (settings.style == VirtualComposerStyle::Spanish) progression = spanishProgression;
                else if (settings.style == VirtualComposerStyle::Gypsy) progression = gypsyProgression;
                else if (settings.style == VirtualComposerStyle::Folk) progression = folkProgression;
                else if (settings.style == VirtualComposerStyle::Classical) progression = classicalProgression;
                else if (settings.style == VirtualComposerStyle::Electronic) progression = electronicProgression;
                const int chordRoot = progression[bar % 8] % scaleSize;
                const int third = (chordRoot + 2) % scaleSize;
                const int fifth = (chordRoot + 4) % scaleSize;
                const double barStart = bar * quarterBeatsPerBar;
                const int bassNote = juce::jlimit(28, 60, root - 12 + intervals[chordRoot]);
                addNote(arrangement, bassNote, 88, barStart, quarterBeatsPerBar * 0.72, 2);
                addNote(arrangement, juce::jlimit(28, 60, root - 12 + intervals[fifth]),
                        72, barStart + quarterBeatsPerBar / 2.0, quarterBeatsPerBar * 0.35, 2);
                addNote(arrangement, juce::jlimit(48, 88, root + intervals[chordRoot] + 12),
                        64, barStart, quarterBeatsPerBar * 0.85, 3);
                addNote(arrangement, juce::jlimit(48, 88, root + intervals[third] + 12),
                        60, barStart, quarterBeatsPerBar * 0.85, 3);
                addNote(arrangement, juce::jlimit(48, 88, root + intervals[fifth] + 12),
                        58, barStart, quarterBeatsPerBar * 0.85, 3);
                if (settings.style == VirtualComposerStyle::Jazz)
                {
                    const int seventh = (chordRoot + 6) % scaleSize;
                    addNote(arrangement, juce::jlimit(48, 88, root + intervals[seventh] + 12),
                            48, barStart, quarterBeatsPerBar * 0.75, 3);
                }
            }
        }
        melody.addEvent(juce::MidiMessage::endOfTrack(), totalBeats * 960.0);
        midi.addTrack(melody);
        if (settings.includeAccompaniment)
        {
            arrangement.addEvent(juce::MidiMessage::endOfTrack(), totalBeats * 960.0);
            midi.addTrack(arrangement);
        }
    }

    if (!destination.getParentDirectory().createDirectory().wasOk()
        && !destination.getParentDirectory().isDirectory())
    {
        report = "Could not create the virtual composer output folder.";
        return false;
    }
    std::unique_ptr<juce::FileOutputStream> stream(destination.createOutputStream());
    if (stream == nullptr || !stream->openedOk() || !midi.writeTo(*stream))
    {
        report = "Could not write the virtual motif MIDI session.";
        return false;
    }
    stream->flush();
    report = "Generated " + juce::String(phraseCount) + " original motif/phrase candidates; "
        + juce::String(barsPerPhrase) + " bars each at " + juce::String(brief.tempoBpm, 1)
        + " BPM, " + juce::String(brief.meterNumerator) + "/"
        + juce::String(brief.meterDenominator) + ". Each phrase has an independently generated melody"
        + (settings.includeAccompaniment ? " and harmony-linked accompaniment." : ".")
        + " Export is editable multitrack MIDI; select a phrase and arrange it with your own instruments.";
    return true;
}

bool Boss1MidiComposer::renderLyrics(const CompositionBrief& brief, const juce::String& lyrics,
                                     const juce::String& style, const juce::File& destination,
                                     juce::String& error)
{
    const int root = midiNoteForKey(brief.requestedKey);
    const auto intervals = scaleIntervals(brief.requestedScale);
    if (root < 0 || intervals.isEmpty() || !hasValidCompositionTiming(brief)
        || lyrics.trim().isEmpty() || lyrics.getNumBytesAsUTF8() > 1024 * 1024)
    {
        error = "Lyrics MIDI needs lyrics plus explicit supported key, scale, BPM and meter.";
        return false;
    }
    if (brief.meterDenominator != 4 && brief.meterDenominator != 8)
    {
        error = "Lyrics MIDI currently supports denominator 4 or 8.";
        return false;
    }
    const int beatsPerBar = (brief.meterNumerator * 4) / brief.meterDenominator;
    juce::StringArray lines;
    lines.addLines(lyrics);
    lines.trim();
    lines.removeEmptyStrings();
    if (lines.isEmpty()) { error = "No non-empty lyric lines were found."; return false; }
    if (lines.size() > 512)
    {
        error = "Lyrics MIDI is limited to 512 non-empty lines per draft.";
        return false;
    }
    for (const auto& line : lines)
        if (line.length() > 4096)
        {
            error = "A lyric line exceeds the 4096-character safety limit.";
            return false;
        }

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(960);
    juce::MidiMessageSequence conductor, vocal, bass, harmony, percussion;
    std::vector<MusicNoteEvent> generatedMelodyEvents;
    conductor.addEvent(juce::MidiMessage::tempoMetaEvent((int) std::round(60000000.0 / brief.tempoBpm)), 0.0);
    conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(brief.meterNumerator, brief.meterDenominator), 0.0);
    vocal.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Lyrics-led vocal melody"), 0.0);
    bass.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Bass support"), 0.0);
    harmony.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Harmony support"), 0.0);
    percussion.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Editable provisional percussion"), 0.0);

    double cursor = beatsPerBar * 2.0; // two-bar intro
    const bool sambalpuri = style.containsIgnoreCase("sambalpuri") || style.containsIgnoreCase("kosli");
    const bool odia = style.containsIgnoreCase("odia");
    const int barsPerLine = 2;
    for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex)
    {
        juce::StringArray words;
        words.addTokens(lines[lineIndex], " \t", {});
        int totalSyllables = 0;
        juce::Array<int> wordSyllables;
        for (const auto& word : words)
        {
            const int count = estimateSyllables(word);
            wordSyllables.add(count);
            totalSyllables += count;
        }
        if (totalSyllables == 0) continue;
        const double phraseBeats = barsPerLine * beatsPerBar;
        const double syllableBeats = phraseBeats / totalSyllables;
        int syllableIndex = 0;
        for (int wordIndex = 0; wordIndex < words.size(); ++wordIndex)
        {
            for (int local = 0; local < wordSyllables[wordIndex]; ++local)
            {
                const int contour = (syllableIndex == 0 ? 2
                    : (syllableIndex == totalSyllables - 1 ? 0
                    : ((syllableIndex + lineIndex) % 4 == 1 ? 4
                    : ((syllableIndex + lineIndex) % 4 == 3 ? 1 : 3))));
                const int degree = contour % intervals.size();
                const int octave = (lineIndex % 2 == 0 ? 1 : 0);
                const int note = juce::jlimit(48, 88, root + intervals[degree] + 12 + octave * 12);
                const int velocity = (local == 0 ? 96 : 78);
                addNote(vocal, note, velocity, cursor, syllableBeats * 0.88, 1);
                generatedMelodyEvents.push_back({ note, cursor, syllableBeats * 0.88, velocity });
                ++syllableIndex;
                cursor += syllableBeats;
            }
        }
        for (int beat = 0; beat < phraseBeats; ++beat)
        {
            const double at = (lineIndex * phraseBeats) + beatsPerBar * 2.0 + beat;
            const int phase = beat % beatsPerBar;
            if (phase == 0)
            {
                addNote(bass, root - 12, 88, at, 0.8, 2);
                addNote(harmony, root + intervals[2 % intervals.size()] + 12, 62, at, 1.7, 3);
            }
            // These are editable GM surrogate grooves, not asserted transcriptions
            // of a specific village/performer tradition.
            const int drum = sambalpuri
                ? (phase == 0 ? 36 : (phase == beatsPerBar / 2 ? 43 : (beat % 2 ? 42 : 54)))
                : (odia ? (phase == 0 ? 45 : (phase == beatsPerBar / 2 ? 47 : 54))
                        : (phase == 0 ? 36 : (phase == beatsPerBar / 2 ? 38 : 42)));
            addNote(percussion, drum, phase == 0 ? 100 : 72, at, 0.1, 10);
        }
    }
    const double endBeat = cursor + beatsPerBar * 2.0;
    for (auto* sequence : { &vocal, &bass, &harmony, &percussion })
        sequence->addEvent(juce::MidiMessage::endOfTrack(), endBeat * 960.0);
    midi.addTrack(conductor); midi.addTrack(vocal); midi.addTrack(bass);
    midi.addTrack(harmony); midi.addTrack(percussion);

    if (!destination.getParentDirectory().createDirectory().wasOk()
        && !destination.getParentDirectory().isDirectory())
    {
        error = "Could not create the lyrics MIDI output folder.";
        return false;
    }
    std::unique_ptr<juce::FileOutputStream> stream(destination.createOutputStream());
    if (stream == nullptr || !stream->openedOk() || !midi.writeTo(*stream))
    {
        error = "Could not write lyrics MIDI.";
        return false;
    }
    stream->flush();

    Boss2MusicRuleEngine reviewedRules;
    MusicPresetRequest request;
    request.style = sambalpuri ? MusicStyleId::Sambalpuri
        : (odia ? MusicStyleId::Odia : MusicStyleId::Custom);
    request.rootPitchClass = ((root - 60) % 12 + 12) % 12;
    request.numerator = brief.meterNumerator;
    request.denominator = brief.meterDenominator;
    request.targetBpm = brief.tempoBpm;
    auto profile = reviewedRules.buildPreset(request);
    profile.scalePitchClasses.clear();
    for (const auto interval : intervals) profile.scalePitchClasses.add(interval);
    const auto evaluation = reviewedRules.evaluateMelody(generatedMelodyEvents, profile);
    if (evaluation.hardViolation)
    {
        destination.deleteFile();
        error = "BOSS-2 music-rule validation rejected the generated melody: "
            + reviewedRules.buildRuleReport(evaluation);
        return false;
    }
    error = "Lyrics-aligned draft rendered with " + juce::String(lines.size())
        + " lyric phrases. BOSS-2 generic rule compliance: "
        + juce::String(evaluation.compliance, 1)
        + "%. Syllable counts are heuristic; regional groove is a provisional GM surrogate requiring performer review.";
    return true;
}

bool Boss3IngestionService::extractPdfText(const juce::File& pdf, const juce::File& outputText,
                                           juce::String& report)
{
    constexpr juce::int64 maximumInputBytes = 400ll * 1024ll * 1024ll;
    constexpr juce::int64 maximumExtractedBytes = 16ll * 1024ll * 1024ll;
    if (!pdf.existsAsFile() || !pdf.hasFileExtension(".pdf")
        || pdf.getSize() <= 0 || pdf.getSize() > maximumInputBytes)
    { report = "Select an existing PDF no larger than 400 MiB."; return false; }
    outputText.deleteFile();
#if JUCE_WINDOWS
    const juce::String tool = "pdftotext.exe";
#else
    const juce::String tool = "pdftotext";
#endif
    juce::StringArray args { tool, "-layout", "-enc", "UTF-8", pdf.getFullPathName(), outputText.getFullPathName() };
    juce::String output; int code = -1;
    const bool ran = runTool(args, 600000, output, code);
    const bool ok = ran && outputText.existsAsFile() && outputText.getSize() > 0
        && outputText.getSize() <= maximumExtractedBytes;
    if (!ok) outputText.deleteFile();
    report = ok ? "PDF text extraction completed: " + outputText.getFullPathName()
                : "Poppler extraction failed, produced no text, or exceeded the 16 MiB text-output limit (exit "
                    + juce::String(code) + "): " + output;
    return ok;
}

bool Boss3IngestionService::runImageOcr(const juce::File& image, const juce::File& outputText,
                                        juce::String& report)
{
    constexpr juce::int64 maximumImageBytes = 100ll * 1024ll * 1024ll;
    constexpr juce::int64 maximumExtractedBytes = 16ll * 1024ll * 1024ll;
    const auto extension = image.getFileExtension().toLowerCase();
    if (!image.existsAsFile() || image.getSize() <= 0 || image.getSize() > maximumImageBytes
        || (extension != ".png" && extension != ".jpg" && extension != ".jpeg"
            && extension != ".tif" && extension != ".tiff" && extension != ".bmp"))
    { report = "Select a supported image (PNG/JPEG/TIFF/BMP) no larger than 100 MiB."; return false; }
    outputText.deleteFile();
    const auto outputBase = outputText.getSiblingFile(outputText.getFileNameWithoutExtension());
    const auto generated = juce::File(outputBase.getFullPathName() + ".txt");
    generated.deleteFile();
#if JUCE_WINDOWS
    const juce::String tool = "tesseract.exe";
#else
    const juce::String tool = "tesseract";
#endif
    juce::StringArray args { tool, image.getFullPathName(), outputBase.getFullPathName(), "-l", "eng+hin+ori", "txt" };
    juce::String output; int code = -1;
    const bool ran = runTool(args, 600000, output, code);
    const bool generatedOk = ran && generated.existsAsFile() && generated.getSize() > 0
        && generated.getSize() <= maximumExtractedBytes;
    const bool ok = generatedOk && (generated == outputText || generated.copyFileTo(outputText));
    if (!ok) { generated.deleteFile(); outputText.deleteFile(); }
    report = ok ? "OCR completed: " + outputText.getFullPathName()
                : "Tesseract OCR failed, produced no text, or exceeded the 16 MiB output limit (exit "
                    + juce::String(code) + "): " + output;
    return ok;
}

bool Boss3IngestionService::transcribeAudio(const juce::File& audio, const juce::File& whisperModel,
                                           const juce::File& outputText, juce::String& report)
{
    constexpr juce::int64 maximumAudioBytes = 400ll * 1024ll * 1024ll;
    constexpr juce::int64 maximumModelBytes = 8ll * 1024ll * 1024ll * 1024ll;
    constexpr juce::int64 maximumTranscriptBytes = 16ll * 1024ll * 1024ll;
    if (!audio.existsAsFile() || audio.getSize() <= 0 || audio.getSize() > maximumAudioBytes
        || !whisperModel.existsAsFile() || whisperModel.getSize() <= 0
        || whisperModel.getSize() > maximumModelBytes)
    { report = "Select audio no larger than 400 MiB and a local Whisper model no larger than 8 GiB."; return false; }
    outputText.deleteFile();
#if JUCE_WINDOWS
    const juce::String tool = "whisper-cli.exe";
#else
    const juce::String tool = "whisper-cli";
#endif
    const auto outputBase = outputText.getSiblingFile(outputText.getFileNameWithoutExtension());
    const auto generated = juce::File(outputBase.getFullPathName() + ".txt");
    generated.deleteFile();
    juce::StringArray args { tool, "-m", whisperModel.getFullPathName(), "-f", audio.getFullPathName(), "-otxt", "-of", outputBase.getFullPathName() };
    juce::String output; int code = -1;
    const bool ran = runTool(args, 1800000, output, code);
    const bool generatedOk = ran && generated.existsAsFile() && generated.getSize() > 0
        && generated.getSize() <= maximumTranscriptBytes;
    const bool ok = generatedOk && (generated == outputText || generated.copyFileTo(outputText));
    if (!ok) { generated.deleteFile(); outputText.deleteFile(); }
    report = ok ? "Audio transcription completed: " + outputText.getFullPathName()
                : "whisper.cpp failed, produced no transcript, or exceeded the 16 MiB output limit (exit "
                    + juce::String(code) + "). Verify whisper-cli and model compatibility. " + output;
    return ok;
}

namespace
{
juce::String fileDigest(const juce::File& file)
{
    return juce::SHA256(file).toHexString();
}

bool safeRelative(const juce::String& path)
{
    if (path.isEmpty() || path.length() > 4096 || path.containsChar(':')
        || juce::File::isAbsolutePath(path))
        return false;
    juce::StringArray parts;
    parts.addTokens(path.replaceCharacter('\\', '/'), "/", "");
    for (const auto& part : parts)
        if (part.isEmpty() || part == "." || part == "..")
            return false;
    return true;
}

juce::Array<juce::var> scanFiles(const juce::File& root)
{
    juce::Array<juce::var> entries;
    juce::Array<juce::File> files;
    root.findChildFiles(files, juce::File::findFiles, true);
    for (const auto& file : files)
    {
        auto* row = new juce::DynamicObject();
        row->setProperty("path", file.getRelativePathFrom(root).replaceCharacter('\\', '/'));
        row->setProperty("sha256", fileDigest(file));
        entries.add(juce::var(row));
    }
    return entries;
}

juce::var loadManifest(const juce::File& backup)
{
    constexpr juce::int64 maximumManifestBytes = 16LL * 1024 * 1024;
    const auto file = backup.getChildFile("manifest.json");
    if (!file.existsAsFile() || file.getSize() <= 0
        || file.getSize() > maximumManifestBytes)
        return {};
    return juce::JSON::parse(file.loadFileAsString());
}

bool saveManifest(const juce::File& backup, const juce::String& base,
                  const juce::Array<juce::var>& changed,
                  const juce::Array<juce::var>& deleted)
{
    auto* root = new juce::DynamicObject();
    root->setProperty("formatVersion", 1);
    root->setProperty("baseBackup", base);
    root->setProperty("files", changed);
    root->setProperty("deleted", deleted);
    const auto serialized = juce::JSON::toString(juce::var(root), true);
    constexpr int maximumManifestBytes = 16 * 1024 * 1024;
    return serialized.getNumBytesAsUTF8() <= maximumManifestBytes
        && backup.getChildFile("manifest.json").replaceWithText(serialized);
}

bool collectEffectiveHashes(const juce::File& backup,
                           std::map<juce::String, juce::String>& hashes,
                           int depth, juce::StringArray& visited)
{
    if (depth > 16 || !backup.isDirectory() || visited.contains(backup.getFullPathName()))
        return false;
    visited.add(backup.getFullPathName());
    const auto manifest = loadManifest(backup);
    auto* object = manifest.getDynamicObject();
    if (object == nullptr || (int) object->getProperty("formatVersion") != 1)
        return false;
    const auto basePath = object->getProperty("baseBackup").toString();
    if (basePath.isNotEmpty()
        && !collectEffectiveHashes(juce::File(basePath), hashes, depth + 1, visited))
        return false;
    const auto deleted = object->getProperty("deleted");
    if (auto* rows = deleted.getArray())
        for (const auto& value : *rows)
        {
            const auto path = value.toString();
            if (!safeRelative(path)) return false;
            hashes.erase(path);
        }
    const auto files = object->getProperty("files");
    auto* rows = files.getArray();
    if (rows == nullptr || rows->size() > 100000) return false;
    for (const auto& value : *rows)
    {
        auto* row = value.getDynamicObject();
        if (row == nullptr) return false;
        const auto path = row->getProperty("path").toString();
        const auto digest = row->getProperty("sha256").toString();
        if (!safeRelative(path) || digest.length() != 64
            || !digest.containsOnly("0123456789abcdefABCDEF")) return false;
        hashes[path] = digest;
    }
    return true;
}

bool restoreChain(const juce::File& backup, const juce::File& destination,
                  juce::String& report, int depth, juce::StringArray& visited)
{
    if (depth > 16 || !backup.isDirectory() || visited.contains(backup.getFullPathName()))
    {
        report = "Backup chain is missing, cyclic or deeper than 16 snapshots.";
        return false;
    }
    visited.add(backup.getFullPathName());
    const auto manifest = loadManifest(backup);
    auto* object = manifest.getDynamicObject();
    if (object == nullptr || (int) object->getProperty("formatVersion") != 1)
    {
        report = "Backup manifest is missing or has an unsupported format.";
        return false;
    }
    const auto basePath = object->getProperty("baseBackup").toString();
    if (basePath.isNotEmpty())
    {
        const juce::File base(basePath);
        if (base == backup || !restoreChain(base, destination, report, depth + 1, visited))
            return false;
    }
    else if (!destination.createDirectory().wasOk() && !destination.isDirectory())
    {
        report = "Could not create restore destination.";
        return false;
    }

    const auto deleted = object->getProperty("deleted");
    if (auto* list = deleted.getArray())
    {
        for (const auto& value : *list)
        {
            const auto relative = value.toString();
            if (!safeRelative(relative))
            {
                report = "Backup contains an unsafe deletion path.";
                return false;
            }
            const auto target = destination.getChildFile(relative);
            if (target.isAChildOf(destination) && target.exists())
                target.deleteFile();
        }
    }

    const auto files = object->getProperty("files");
    auto* list = files.getArray();
    if (list == nullptr)
    {
        report = "Backup manifest file list is invalid.";
        return false;
    }
    for (const auto& value : *list)
    {
        auto* row = value.getDynamicObject();
        if (row == nullptr)
        {
            report = "Backup manifest contains an invalid file record.";
            return false;
        }
        const auto relative = row->getProperty("path").toString();
        const auto expected = row->getProperty("sha256").toString();
        if (!safeRelative(relative) || expected.length() != 64
            || !expected.containsOnly("0123456789abcdefABCDEF"))
        {
            report = "Backup manifest contains an unsafe path or missing checksum.";
            return false;
        }
        const auto source = backup.getChildFile(relative);
        const auto target = destination.getChildFile(relative);
        if (!source.existsAsFile() || !target.isAChildOf(destination))
        {
            report = "A file referenced by the backup is missing or unsafe: " + relative;
            return false;
        }
        if (fileDigest(source) != expected)
        {
            report = "Checksum mismatch; restore stopped at: " + relative;
            return false;
        }
        if (!target.getParentDirectory().createDirectory().wasOk()
            && !target.getParentDirectory().isDirectory())
        {
            report = "Could not create restore subfolder for: " + relative;
            return false;
        }
        if (!source.copyFileTo(target))
        {
            report = "Could not restore file: " + relative;
            return false;
        }
    }
    return true;
}
}

bool OfficeWorkspaceBackup::create(const juce::File& workspace, const juce::File& backupDirectory,
                                    juce::String& report)
{
    if (!workspace.isDirectory() || backupDirectory.exists()
        || backupDirectory.isAChildOf(workspace) || workspace.isAChildOf(backupDirectory))
    {
        report = "Workspace must exist; backup path must be new and separate.";
        return false;
    }
    if (!workspace.copyDirectoryTo(backupDirectory))
    {
        report = "Workspace snapshot failed.";
        return false;
    }
    const auto manifest = scanFiles(backupDirectory);
    if (!saveManifest(backupDirectory, {}, manifest, {}))
    {
        backupDirectory.deleteRecursively();
        report = "Could not write checksum manifest; incomplete snapshot was removed.";
        return false;
    }
    report = "Verified full snapshot created with SHA-256 checksums: " + backupDirectory.getFullPathName();
    return true;
}

bool OfficeWorkspaceBackup::createIncremental(const juce::File& workspace,
                                               const juce::File& backupDirectory,
                                               const juce::File& previousBackup,
                                               juce::String& report)
{
    if (!workspace.isDirectory() || backupDirectory.exists() || !previousBackup.isDirectory()
        || backupDirectory.isAChildOf(workspace) || workspace.isAChildOf(backupDirectory))
    {
        report = "Workspace and previous snapshot must exist; new backup path must be separate and unused.";
        return false;
    }
    const auto previousManifest = loadManifest(previousBackup);
    auto* previousObject = previousManifest.getDynamicObject();
    if (previousObject == nullptr || (int) previousObject->getProperty("formatVersion") != 1)
    {
        report = "Previous backup has no valid manifest; create a full snapshot first.";
        return false;
    }

    std::map<juce::String, juce::String> previousHashes;
    juce::StringArray visited;
    if (!collectEffectiveHashes(previousBackup, previousHashes, 0, visited))
    {
        report = "Previous backup chain failed manifest validation.";
        return false;
    }

    juce::Array<juce::File> currentFiles;
    workspace.findChildFiles(currentFiles, juce::File::findFiles, true);
    std::map<juce::String, juce::String> currentHashes;
    juce::Array<juce::var> changed;
    for (const auto& file : currentFiles)
    {
        const auto relative = file.getRelativePathFrom(workspace).replaceCharacter('\\', '/');
        const auto digest = fileDigest(file);
        currentHashes[relative] = digest;
        if (!previousHashes.count(relative) || previousHashes[relative] != digest)
        {
            const auto target = backupDirectory.getChildFile(relative);
            if ((!target.getParentDirectory().createDirectory().wasOk()
                 && !target.getParentDirectory().isDirectory()) || !file.copyFileTo(target))
            {
                backupDirectory.deleteRecursively();
                report = "Could not copy changed file; incremental snapshot was rolled back.";
                return false;
            }
            auto* row = new juce::DynamicObject();
            row->setProperty("path", relative);
            row->setProperty("sha256", digest);
            changed.add(juce::var(row));
        }
    }
    juce::Array<juce::var> deleted;
    for (const auto& old : previousHashes)
        if (!currentHashes.count(old.first))
            deleted.add(old.first);

    if (!backupDirectory.createDirectory().wasOk() && !backupDirectory.isDirectory())
    {
        report = "Could not create incremental backup directory.";
        return false;
    }
    if (!saveManifest(backupDirectory, previousBackup.getFullPathName(), changed, deleted))
    {
        backupDirectory.deleteRecursively();
        report = "Could not write incremental manifest; snapshot was removed.";
        return false;
    }
    report = "Incremental snapshot created: " + juce::String(changed.size())
        + " changed/new files, " + juce::String(deleted.size())
        + " deletions. Base snapshot: " + previousBackup.getFullPathName();
    return true;
}

bool OfficeWorkspaceBackup::restore(const juce::File& backupDirectory, const juce::File& destination,
                                    juce::String& report)
{
    if (!backupDirectory.isDirectory())
    {
        report = "Backup directory does not exist.";
        return false;
    }
    if (destination.exists() && (!destination.isDirectory()
        || destination.getNumberOfChildFiles(juce::File::findFilesAndDirectories) != 0))
    {
        report = "Restore destination must be missing or an empty directory; existing files are never overwritten.";
        return false;
    }
    if (backupDirectory.isAChildOf(destination) || destination.isAChildOf(backupDirectory))
    {
        report = "Backup and restore directories must not contain one another.";
        return false;
    }
    const auto staging = destination.getSiblingFile(destination.getFileName() + ".restore-staging");
    if (staging.exists())
    {
        report = "A restore staging directory already exists; inspect it before retrying.";
        return false;
    }
    juce::StringArray visited;
    const bool restored = restoreChain(backupDirectory, staging, report, 0, visited);
    if (!restored)
    {
        staging.deleteRecursively();
        return false;
    }
    if (destination.exists() && !destination.deleteFile())
    {
        staging.deleteRecursively();
        report = "Could not replace the empty restore destination.";
        return false;
    }
    if (!staging.moveFileTo(destination))
    {
        staging.deleteRecursively();
        report = "Verified data was staged, but final rename to destination failed.";
        return false;
    }
    report = "Checksum-verified workspace restored transactionally from snapshot chain to " + destination.getFullPathName();
    return true;
}
}
