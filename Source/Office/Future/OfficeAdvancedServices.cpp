#include "OfficeAdvancedServices.h"
#include "Boss2MusicRuleEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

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
    if (activeStart >= 0) append(activeStart, count, segments.empty() ? 0.35 : 0.85);
    if (segments.empty()) { AudioSongSegment s; s.index = 1; s.startSeconds = 0.0; s.endSeconds = totalDuration; s.confidence = 0.30; segments.push_back(s); }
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
    const int segmentationFrameSamples = juce::jmax(1, static_cast<int>(std::round(reader->sampleRate * 0.1)));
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
    result.rms = std::sqrt(weightedRmsSquares / totalDuration);
    result.peak = maximumPeak;
    if (tempoWeight > 0.0)
    {
        result.estimatedTempoBpm = tempoWeighted / tempoWeight;
        result.tempoConfidence = juce::jlimit(0.0, 1.0, tempoWeight / juce::jmax(1, windowIndex));
    }
    std::sort(result.noteEvents.begin(), result.noteEvents.end(),
        [](const AudioNoteEvent& a, const AudioNoteEvent& b) { return a.startSeconds < b.startSeconds; });

    report << "\nDetected song/programme segments (silence-gap based; continuous medleys may remain combined):";
    for (const auto& segment : result.songSegments)
        report << "\nAUDIO_SONG: " << segment.index << ", " << juce::String(segment.startSeconds, 2)
               << ", " << juce::String(segment.endSeconds, 2) << ", " << juce::String(segment.confidence, 2);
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
