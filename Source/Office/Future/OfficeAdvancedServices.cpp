#include "OfficeAdvancedServices.h"
#include "Boss2MusicRuleEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <cstdlib>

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

juce::File findExecutableOnPath(const juce::StringArray& names)
{
    const auto* rawPath = std::getenv("PATH");
    if (rawPath == nullptr || *rawPath == 0) return {};
#if JUCE_WINDOWS
    constexpr auto separator = ";";
#else
    constexpr auto separator = ":";
#endif
    juce::StringArray folders;
    folders.addTokens(juce::String(rawPath), separator, {});
    for (const auto& folder : folders)
        for (const auto& name : names)
        {
            const auto candidate = juce::File(folder).getChildFile(name);
            if (candidate.existsAsFile()) return candidate;
        }
    return {};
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
    if (s.contains("minor pentatonic")) return { 0, 3, 5, 7, 10 };
    if (s.contains("pentatonic")) return { 0, 2, 4, 7, 9 };
    if (s.contains("natural minor") || s == "minor" || s == "aeolian") return { 0, 2, 3, 5, 7, 8, 10 };
    if (s.contains("harmonic minor")) return { 0, 2, 3, 5, 7, 8, 11 };
    if (s == "major" || s.contains("ionian")) return { 0, 2, 4, 5, 7, 9, 11 };
    return {};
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
    return "Duration " + juce::String(durationSeconds, 2) + " s; sampled windows " + juce::String(analysisWindows)
        + " sampled total " + juce::String(analysisSampledSeconds, 1) + " s; RMS " + juce::String(rms, 4)
        + "; peak " + juce::String(peak, 4) + "; pitch "
        + (estimatedPitchHz > 0.0 ? juce::String(estimatedPitchHz, 1) + " Hz" : "not confidently detected")
        + "; prominent spectral peaks (may include harmonics; not note transcription) " + [&]() { juce::String s; for (auto hz : prominentPitchHz) s << juce::String(hz, 1) << " Hz "; return s.isEmpty() ? juce::String("none") : s; }()
        + " (confidence " + juce::String(pitchConfidence, 2) + "); tempo "
        + (estimatedTempoBpm > 0.0 ? juce::String(estimatedTempoBpm, 1) + " BPM" : "not confidently detected")
        + " (confidence " + juce::String(tempoConfidence, 2) + ")."
        + " Cycle candidate " + (cycleLengthCandidate > 0 ? juce::String(cycleLengthCandidate) + " beats" : "undetermined")
        + " (confidence " + juce::String(cycleConfidence, 2) + "); subdivision candidate "
        + (subdivisionCandidate > 0 ? juce::String(subdivisionCandidate) + " parts/beat" : "undetermined")
        + " (confidence " + juce::String(subdivisionConfidence, 2) + "); sam/accent peak beat "
        + (samBeatCandidate > 0 ? juce::String(samBeatCandidate) : "undetermined")
        + "; khali/weak-accent beat " + (khaliBeatCandidate > 0 ? juce::String(khaliBeatCandidate) : "undetermined")
        + " (contrast " + juce::String(samKhaliContrast, 2) + "). " + talaAnalysisSummary;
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
    result.analysisWindows = 1;
    result.analysisSampledSeconds = result.durationSeconds;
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
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const double value = std::isfinite(data[i]) ? data[i] : 0.0;
        monoSamples[static_cast<size_t>(i)] = static_cast<float>(value);
        sumSquares += value * value;
        peak = juce::jmax(peak, std::abs(value));
    }
    result.rms = std::sqrt(sumSquares / audio.getNumSamples());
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

    // Analyse each channel independently: a mono downmix can cancel
    // out-of-phase content or hide a quieter channel behind a louder one.
    constexpr int fftOrder = 13;
    constexpr int fftSize = 1 << fftOrder;
    if (audio.getNumSamples() >= fftSize)
    {
        juce::dsp::FFT fft(fftOrder);
        std::vector<std::pair<float, int>> peaks;
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        {
            std::vector<float> fftData((size_t) fftSize * 2, 0.0f);
            const auto* channelData = audio.getReadPointer(channel);
            const int offset = juce::jmax(0, (audio.getNumSamples() - fftSize) / 2);
            for (int i = 0; i < fftSize; ++i)
            {
                const double window = 0.5 - 0.5 * std::cos(
                    juce::MathConstants<double>::twoPi * i / (fftSize - 1));
                fftData[(size_t) i] = std::isfinite(channelData[offset + i])
                    ? static_cast<float>(channelData[offset + i] * window) : 0.0f;
            }
            fft.performFrequencyOnlyForwardTransform(fftData.data());
            for (int bin = 2; bin < fftSize / 2 - 1; ++bin)
            {
                const float magnitude = fftData[(size_t) bin];
                if (magnitude > fftData[(size_t) bin - 1]
                    && magnitude >= fftData[(size_t) bin + 1])
                    peaks.emplace_back(magnitude, bin);
            }
        }
        std::sort(peaks.begin(), peaks.end(),
            [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& peakCandidate : peaks)
        {
            const double hz = (double) peakCandidate.second * sampleRate / fftSize;
            if (hz < 55.0 || hz > 2000.0) continue;
            bool duplicate = false;
            for (auto existing : result.prominentPitchHz)
                if (std::abs(existing - hz) < 18.0) { duplicate = true; break; }
            if (!duplicate) result.prominentPitchHz.add(hz);
            if (result.prominentPitchHz.size() >= 6) break;
        }
    }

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

        // Estimate a beat phase, then fold onset strengths into a beat-accent profile.
        // This is descriptive signal analysis, not automatic identification of a named tala.
        double strongestPhaseEnergy = -1.0;
        int beatPhase = 0;
        for (int phase = 0; phase < bestBeatLag; ++phase)
        {
            double energy = 0.0;
            for (int frame = phase; frame < novelty.size(); frame += bestBeatLag)
                energy += novelty[frame];
            if (energy > strongestPhaseEnergy) { strongestPhaseEnergy = energy; beatPhase = phase; }
        }
        std::vector<double> beatStrengths;
        for (int frame = beatPhase; frame < novelty.size(); frame += bestBeatLag)
        {
            double local = 0.0;
            for (int offset = -1; offset <= 1; ++offset)
            {
                const int index = frame + offset;
                if (index >= 0 && index < novelty.size()) local += novelty[index];
            }
            beatStrengths.push_back(local);
        }
        if (!beatStrengths.empty())
        {
            const int profileSize = juce::jmin(16, static_cast<int>(beatStrengths.size()));
            double maximum = *std::max_element(beatStrengths.begin(), beatStrengths.end());
            for (int i = 0; i < profileSize; ++i)
            {
                double strength = 0.0;
                int countAtPhase = 0;
                for (size_t j = static_cast<size_t>(i); j < beatStrengths.size(); j += static_cast<size_t>(profileSize))
                { strength += beatStrengths[j]; ++countAtPhase; }
                result.beatAccentProfile.add(maximum > 0.0 && countAtPhase > 0
                    ? strength / countAtPhase / maximum : 0.0);
            }

            const int cycleCandidates[] = { 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 16 };
            double bestCycleScore = 0.0;
            int bestCycleLength = 0;
            for (const int cycle : cycleCandidates)
            {
                if (beatStrengths.size() < static_cast<size_t>(cycle * 2)) continue;
                double mean = 0.0;
                for (const auto value : beatStrengths) mean += value;
                mean /= beatStrengths.size();
                double total = 0.0, between = 0.0;
                for (int phase = 0; phase < cycle; ++phase)
                {
                    double phaseMean = 0.0; int count = 0;
                    for (size_t j = static_cast<size_t>(phase); j < beatStrengths.size(); j += static_cast<size_t>(cycle))
                    { phaseMean += beatStrengths[j]; ++count; }
                    if (count > 0)
                    {
                        phaseMean /= count;
                        between += count * (phaseMean - mean) * (phaseMean - mean);
                    }
                }
                for (const auto value : beatStrengths) total += (value - mean) * (value - mean);
                const double score = total > 1.0e-12 ? juce::jlimit(0.0, 1.0, between / total) : 0.0;
                if (score > bestCycleScore) { bestCycleScore = score; bestCycleLength = cycle; }
            }
            result.cycleLengthCandidate = bestCycleLength;
            result.cycleConfidence = bestCycleScore;

            // A repeated-cycle accent profile can suggest the strongest (sam-like)
            // and weakest (khali-like) beat positions. This is deliberately a
            // descriptive hypothesis, not a named-tala or tabla-bol classifier.
            if (bestCycleLength > 0 && beatStrengths.size() >= static_cast<size_t>(bestCycleLength * 2))
            {
                std::vector<double> phaseMeans(static_cast<size_t>(bestCycleLength), 0.0);
                std::vector<int> phaseCounts(static_cast<size_t>(bestCycleLength), 0);
                for (size_t i = 0; i < beatStrengths.size(); ++i)
                {
                    const auto phase = i % static_cast<size_t>(bestCycleLength);
                    phaseMeans[phase] += beatStrengths[i];
                    ++phaseCounts[phase];
                }
                for (size_t phase = 0; phase < phaseMeans.size(); ++phase)
                    if (phaseCounts[phase] > 0)
                        phaseMeans[phase] /= phaseCounts[phase];
                const auto strongest = std::max_element(phaseMeans.begin(), phaseMeans.end());
                const auto weakest = std::min_element(phaseMeans.begin(), phaseMeans.end());
                const double high = strongest != phaseMeans.end() ? *strongest : 0.0;
                const double low = weakest != phaseMeans.end() ? *weakest : 0.0;
                if (strongest != phaseMeans.end() && weakest != phaseMeans.end() && high > 1.0e-12)
                {
                    result.samBeatCandidate = static_cast<int>(std::distance(phaseMeans.begin(), strongest)) + 1;
                    result.khaliBeatCandidate = static_cast<int>(std::distance(phaseMeans.begin(), weakest)) + 1;
                    result.samKhaliContrast = juce::jlimit(0.0, 1.0, (high - low) / high);
                }
            }

            // Compare beat-grid subdivisions using novelty energy at 2, 3, 4 and 6
            // evenly spaced positions per beat. A candidate is only a grid hypothesis.
            const int subdivisionCandidates[] = { 2, 3, 4, 6 };
            double bestSubdivisionScore = 0.0;
            int bestSubdivision = 0;
            for (const int divisions : subdivisionCandidates)
            {
                double onGrid = 0.0, offGrid = 0.0;
                int onCount = 0, offCount = 0;
                const int spacing = juce::jmax(1, bestBeatLag / divisions);
                for (int beat = 0; beat < static_cast<int>(beatStrengths.size()); ++beat)
                    for (int part = 1; part < divisions; ++part)
                    {
                        const int frame = beatPhase + beat * bestBeatLag + part * spacing;
                        if (frame >= 0 && frame < novelty.size())
                        { onGrid += novelty[frame]; ++onCount; }
                    }
                for (int frame = 0; frame < novelty.size(); ++frame)
                    if ((frame - beatPhase + bestBeatLag) % bestBeatLag != 0
                        && ((frame - beatPhase + bestBeatLag) % spacing) != 0)
                    { offGrid += novelty[frame]; ++offCount; }
                const double gridMean = onCount > 0 ? onGrid / onCount : 0.0;
                const double offMean = offCount > 0 ? offGrid / offCount : 0.0;
                const double score = gridMean + offMean > 1.0e-12
                    ? juce::jlimit(0.0, 1.0, gridMean / (gridMean + offMean)) : 0.0;
                if (score > bestSubdivisionScore)
                { bestSubdivisionScore = score; bestSubdivision = divisions; }
            }
            result.subdivisionCandidate = bestSubdivision;
            result.subdivisionConfidence = bestSubdivisionScore;
            result.talaAnalysisSummary = "Detected beat-accent contour and candidate cycle/subdivision. Sam-like and khali-like positions are signal-derived accent hypotheses only; named tala identity and tabla bol transcription are not claimed.";
        }
    }
    return result;
}

bool OfficeAudioAnalyzer::analyseAudioFile(const juce::File& audioFile,
                                                AudioAnalysisResult& result,
                                                juce::String& report)
{
    if (!audioFile.existsAsFile())
    {
        report = "Audio file does not exist.";
        return false;
    }
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(audioFile));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples < 2048
        || reader->numChannels == 0 || reader->numChannels > 8)
    {
        report = "Unsupported audio format, channel layout or audio is too short for analysis.";
        return false;
    }

    constexpr double windowSeconds = 30.0;
    constexpr double fullShortFileSeconds = 60.0;
    constexpr int maximumWindows = 8;
    const bool shortRecording = reader->lengthInSamples
        <= static_cast<juce::int64>(reader->sampleRate * fullShortFileSeconds);
    const auto windowSamples = shortRecording ? reader->lengthInSamples
        : juce::jmin<juce::int64>(reader->lengthInSamples,
            juce::jmax<juce::int64>(2048, static_cast<juce::int64>(reader->sampleRate * windowSeconds)));
    const int windowCount = shortRecording ? 1 : juce::jlimit(1, maximumWindows,
        static_cast<int>((reader->lengthInSamples + windowSamples - 1) / windowSamples));

    result = {};
    result.durationSeconds = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
    result.analysisWindows = windowCount;
    result.analysisSampledSeconds = static_cast<double>(windowSamples * windowCount) / reader->sampleRate;
    double rmsSquareSum = 0.0;
    double strongestPitchConfidence = 0.0;
    std::vector<double> confidentTempos;
    std::vector<int> cycleCandidates, subdivisionCandidates, samCandidates, khaliCandidates;
    std::vector<double> accentProfiles;
    double cycleConfidence = 0.0, subdivisionConfidence = 0.0;
    juce::String windowErrors;
    int decodedWindows = 0;

    for (int window = 0; window < windowCount; ++window)
    {
        const auto startSample = windowCount == 1 ? juce::int64(0)
            : (reader->lengthInSamples - windowSamples) * window / (windowCount - 1);
        const int samples = static_cast<int>(windowSamples);
        juce::AudioBuffer<float> channels(static_cast<int>(reader->numChannels), samples);
        if (!reader->read(&channels, 0, samples, startSample, true, true))
        {
            windowErrors << "Window " << (window + 1) << " could not be decoded. ";
            continue;
        }

        juce::AudioBuffer<float> mono(1, samples);
        mono.clear();
        const float gain = 1.0f / static_cast<float>(channels.getNumChannels());
        for (int channel = 0; channel < channels.getNumChannels(); ++channel)
            mono.addFrom(0, 0, channels, channel, 0, samples, gain);

        const auto segment = analyse(mono, reader->sampleRate);
        if (segment.durationSeconds <= 0.0)
            continue;
        ++decodedWindows;
        rmsSquareSum += segment.rms * segment.rms;
        result.peak = juce::jmax(result.peak, segment.peak);
        if (segment.pitchConfidence > strongestPitchConfidence)
        {
            strongestPitchConfidence = segment.pitchConfidence;
            result.pitchConfidence = segment.pitchConfidence;
            result.estimatedPitchHz = segment.estimatedPitchHz;
        }
        for (const auto hz : segment.prominentPitchHz)
        {
            bool duplicate = false;
            for (const auto existing : result.prominentPitchHz)
                if (std::abs(existing - hz) < 18.0) { duplicate = true; break; }
            if (!duplicate && result.prominentPitchHz.size() < 12)
                result.prominentPitchHz.add(hz);
        }
        if (segment.estimatedTempoBpm > 0.0 && segment.tempoConfidence > 0.05)
            confidentTempos.push_back(segment.estimatedTempoBpm);
        if (segment.cycleLengthCandidate > 0) cycleCandidates.push_back(segment.cycleLengthCandidate);
        if (segment.subdivisionCandidate > 0) subdivisionCandidates.push_back(segment.subdivisionCandidate);
        if (segment.samBeatCandidate > 0) samCandidates.push_back(segment.samBeatCandidate);
        if (segment.khaliBeatCandidate > 0) khaliCandidates.push_back(segment.khaliBeatCandidate);
        result.samKhaliContrast = juce::jmax(result.samKhaliContrast, segment.samKhaliContrast);
        cycleConfidence = juce::jmax(cycleConfidence, segment.cycleConfidence);
        subdivisionConfidence = juce::jmax(subdivisionConfidence, segment.subdivisionConfidence);
        for (int i = 0; i < segment.beatAccentProfile.size(); ++i)
            accentProfiles.push_back(segment.beatAccentProfile[i]);
        if (segment.talaAnalysisSummary.isNotEmpty())
            result.talaAnalysisSummary = segment.talaAnalysisSummary;
        result.tempoConfidence = juce::jmax(result.tempoConfidence, segment.tempoConfidence);
    }

    if (decodedWindows == 0)
    {
        report = "No usable audio analysis windows could be decoded. " + windowErrors;
        return false;
    }

    // Use the median pulse estimate to reduce the effect of local fills and breaks.
    if (!confidentTempos.empty())
    {
        std::sort(confidentTempos.begin(), confidentTempos.end());
        const auto middle = confidentTempos.size() / 2;
        result.estimatedTempoBpm = confidentTempos.size() % 2 == 0
            ? 0.5 * (confidentTempos[middle - 1] + confidentTempos[middle])
            : confidentTempos[middle];
    }
    if (!cycleCandidates.empty())
    {
        std::sort(cycleCandidates.begin(), cycleCandidates.end());
        result.cycleLengthCandidate = cycleCandidates[cycleCandidates.size() / 2];
        result.cycleConfidence = cycleConfidence;
    }
    if (!subdivisionCandidates.empty())
    {
        std::sort(subdivisionCandidates.begin(), subdivisionCandidates.end());
        result.subdivisionCandidate = subdivisionCandidates[subdivisionCandidates.size() / 2];
        result.subdivisionConfidence = subdivisionConfidence;
    }
    if (!samCandidates.empty())
    {
        std::sort(samCandidates.begin(), samCandidates.end());
        result.samBeatCandidate = samCandidates[samCandidates.size() / 2];
    }
    if (!khaliCandidates.empty())
    {
        std::sort(khaliCandidates.begin(), khaliCandidates.end());
        result.khaliBeatCandidate = khaliCandidates[khaliCandidates.size() / 2];
    }
    if (!accentProfiles.empty())
    {
        const auto count = juce::jmin<size_t>(16, accentProfiles.size());
        for (size_t i = 0; i < count; ++i)
        {
            double sum = 0.0; size_t samples = 0;
            for (size_t j = i; j < accentProfiles.size(); j += count)
            { sum += accentProfiles[j]; ++samples; }
            result.beatAccentProfile.add(samples > 0 ? sum / samples : 0.0);
        }
    }
    if (result.talaAnalysisSummary.isEmpty())
        result.talaAnalysisSummary = "Insufficient repeated beat cycles for a useful cycle hypothesis; named tala remains unclassified.";
    result.rms = std::sqrt(rmsSquareSum / decodedWindows);
    result.analysisWindows = decodedWindows;
    result.analysisSampledSeconds = static_cast<double>(windowSamples * decodedWindows) / reader->sampleRate;
    report = "Analysed " + juce::String(decodedWindows) + " distributed 30-second windows across "
        + juce::String(result.durationSeconds, 1) + " seconds of audio; sampled total "
        + juce::String(result.analysisSampledSeconds, 1) + " seconds. " + result.summary()
        + " This is a tonal, pulse, accent-cycle and subdivision hypothesis estimator, not polyphonic transcription, source separation "
          "or verified named-tala recognition. " + windowErrors;
    return true;
}

bool Boss1MidiComposer::render(const CompositionBrief& brief, const juce::File& destination,
                               juce::String& error)
{
    const int root = midiNoteForKey(brief.requestedKey);
    const auto intervals = scaleIntervals(brief.requestedScale);
    if (root < 0 || intervals.isEmpty() || !brief.tempoWasSpecified
        || !brief.meterWasSpecified || destination == juce::File())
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
    midi.addTrack(conductor);

    juce::MidiMessageSequence melody, bass, harmony, percussion;
    const double totalBeats = bars * beatsPerBar;
    for (int bar = 0; bar < bars; ++bar)
    {
        const double base = bar * beatsPerBar;
        for (int beat = 0; beat < beatsPerBar; ++beat)
        {
            const int degree = (bar * 3 + beat * 2 + (bar % 3)) % intervals.size();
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
    if (root < 0 || intervals.isEmpty() || !brief.tempoWasSpecified
        || !brief.meterWasSpecified || lyrics.trim().isEmpty())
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
    if (!pdf.existsAsFile() || !pdf.hasFileExtension(".pdf")) { report = "Select an existing PDF file."; return false; }
#if JUCE_WINDOWS
    const juce::StringArray names { "pdftotext.exe" };
#else
    const juce::StringArray names { "pdftotext" };
#endif
    const auto tool = findExecutableOnPath(names);
    if (tool == juce::File()) { report = "Poppler pdftotext was not found on PATH."; return false; }
    if (!outputText.getParentDirectory().createDirectory().wasOk() && !outputText.getParentDirectory().isDirectory())
    { report = "Could not create the PDF extraction output folder."; return false; }
    juce::StringArray args { tool.getFullPathName(), "-layout", pdf.getFullPathName(), outputText.getFullPathName() };
    juce::String output; int code = -1;
    const bool ok = runTool(args, 120000, output, code) && outputText.existsAsFile();
    report = ok ? "PDF text extraction completed: " + outputText.getFullPathName()
                : "Poppler pdftotext failed (exit " + juce::String(code) + "): " + output;
    return ok;
}

bool Boss3IngestionService::runImageOcr(const juce::File& image, const juce::File& outputText,
                                        juce::String& report)
{
    if (!image.existsAsFile()) { report = "Select an existing image file."; return false; }
#if JUCE_WINDOWS
    const juce::StringArray names { "tesseract.exe" };
#else
    const juce::StringArray names { "tesseract" };
#endif
    const auto tool = findExecutableOnPath(names);
    if (tool == juce::File()) { report = "Tesseract was not found on PATH."; return false; }
    juce::String languageOutput; int languageExit = -1;
    if (!runTool({ tool.getFullPathName(), "--list-langs" }, 30000, languageOutput, languageExit))
    { report = "Tesseract could not list installed language packs: " + languageOutput; return false; }
    juce::StringArray installed;
    installed.addLines(languageOutput);
    installed.trim();
    juce::StringArray selected;
    for (const auto& language : { juce::String("eng"), juce::String("hin"), juce::String("ori") })
        if (installed.contains(language)) selected.add(language);
    if (selected.isEmpty())
    { report = "No supported OCR language pack found. Install at least eng, hin or ori."; return false; }
    const auto outputBase = outputText.getSiblingFile(outputText.getFileNameWithoutExtension());
    juce::StringArray args { tool.getFullPathName(), image.getFullPathName(), outputBase.getFullPathName(),
                             "-l", selected.joinIntoString("+"), "txt" };
    juce::String output; int code = -1;
    const bool ran = runTool(args, 120000, output, code);
    const auto generated = juce::File(outputBase.getFullPathName() + ".txt");
    const bool ok = ran && generated.existsAsFile() && generated.getSize() > 0
        && (generated == outputText || generated.copyFileTo(outputText));
    juce::String missing;
    for (const auto& language : { juce::String("eng"), juce::String("hin"), juce::String("ori") })
        if (!installed.contains(language)) missing << language << " ";
    report = ok ? "OCR completed using language packs " + selected.joinIntoString("+")
                    + (missing.isNotEmpty() ? "; unavailable packs: " + missing : juce::String())
                    + ". Output: " + outputText.getFullPathName()
                : "Tesseract OCR failed (exit " + juce::String(code) + "): " + output;
    return ok;
}

bool Boss3IngestionService::transcribeAudio(const juce::File& audio, const juce::File& whisperModel,
                                           const juce::File& outputText, juce::String& report)
{
    if (!audio.existsAsFile() || !whisperModel.existsAsFile()) { report = "Select an existing audio file and a compatible local Whisper model."; return false; }
#if JUCE_WINDOWS
    const juce::StringArray names { "whisper-cli.exe", "whisper-cpp.exe", "main.exe" };
#else
    const juce::StringArray names { "whisper-cli", "whisper-cpp", "main" };
#endif
    const auto tool = findExecutableOnPath(names);
    if (tool == juce::File()) { report = "whisper.cpp CLI was not found on PATH."; return false; }
    const auto outputBase = outputText.getSiblingFile(outputText.getFileNameWithoutExtension());
    if (!outputText.getParentDirectory().createDirectory().wasOk() && !outputText.getParentDirectory().isDirectory())
    { report = "Could not create the transcription output folder."; return false; }
    const auto generated = juce::File(outputBase.getFullPathName() + ".txt");
    generated.deleteFile();
    juce::StringArray args { tool.getFullPathName(), "-m", whisperModel.getFullPathName(), "-f", audio.getFullPathName(), "-otxt", "-of", outputBase.getFullPathName() };
    juce::String output; int code = -1;
    const bool ran = runTool(args, 600000, output, code);
    const bool ok = ran && generated.existsAsFile() && generated.getSize() > 0
        && (generated == outputText || generated.copyFileTo(outputText));
    report = ok ? "Audio transcription completed: " + outputText.getFullPathName()
                : "whisper.cpp transcription failed (exit " + juce::String(code) + "). Verify whisper-cli and model compatibility. " + output;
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
    if (path.isEmpty() || juce::File::isAbsolutePath(path))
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
    const auto file = backup.getChildFile("manifest.json");
    if (!file.existsAsFile())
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
    return backup.getChildFile("manifest.json").replaceWithText(juce::JSON::toString(juce::var(root), true));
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
    if (rows == nullptr) return false;
    for (const auto& value : *rows)
    {
        auto* row = value.getDynamicObject();
        if (row == nullptr) return false;
        const auto path = row->getProperty("path").toString();
        const auto digest = row->getProperty("sha256").toString();
        if (!safeRelative(path) || digest.isEmpty()) return false;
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
        if (!safeRelative(relative) || expected.isEmpty())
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
