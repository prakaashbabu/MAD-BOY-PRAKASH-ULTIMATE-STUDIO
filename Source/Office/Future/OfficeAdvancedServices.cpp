#include "OfficeAdvancedServices.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <limits>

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
    return "Duration " + juce::String(durationSeconds, 2) + " s; RMS " + juce::String(rms, 4)
        + "; peak " + juce::String(peak, 4) + "; pitch "
        + (estimatedPitchHz > 0.0 ? juce::String(estimatedPitchHz, 1) + " Hz" : "not confidently detected")
        + " (confidence " + juce::String(pitchConfidence, 2) + "); tempo "
        + (estimatedTempoBpm > 0.0 ? juce::String(estimatedTempoBpm, 1) + " BPM" : "not confidently detected")
        + " (confidence " + juce::String(tempoConfidence, 2) + ").";
}

AudioAnalysisResult OfficeAudioAnalyzer::analyse(const juce::AudioBuffer<float>& audio,
                                                  double sampleRate,
                                                  double minTempoBpm,
                                                  double maxTempoBpm)
{
    AudioAnalysisResult result;
    if (audio.getNumSamples() < 2048 || audio.getNumChannels() < 1 || sampleRate <= 0.0)
        return result;
    result.durationSeconds = audio.getNumSamples() / sampleRate;
    double sumSquares = 0.0;
    double peak = 0.0;
    const auto* data = audio.getReadPointer(0);
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const double value = data[i];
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
    double bestCorrelation = 0.0;
    int bestLag = 0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double cross = 0.0, left = 0.0, right = 0.0;
        for (int i = 0; i < count - lag; ++i)
        {
            const double a = data[i * stride], b = data[(i + lag) * stride];
            cross += a * b; left += a * a; right += b * b;
        }
        const double norm = cross / std::sqrt(juce::jmax(1.0e-18, left * right));
        if (norm > bestCorrelation) { bestCorrelation = norm; bestLag = lag; }
    }
    if (bestLag > 0 && bestCorrelation > 0.35)
    {
        result.estimatedPitchHz = analysisRate / bestLag;
        result.pitchConfidence = juce::jlimit(0.0, 1.0, bestCorrelation);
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
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples < 2048)
    {
        report = "Unsupported audio format or audio is too short for analysis.";
        return false;
    }
    const auto sampleCount = (int) juce::jmin<juce::int64>(reader->lengthInSamples,
                                      (juce::int64) (reader->sampleRate * 60.0));
    juce::AudioBuffer<float> audio(1, sampleCount);
    if (!reader->read(&audio, 0, sampleCount, 0, true, false))
    {
        report = "Could not decode audio samples.";
        return false;
    }
    result = analyse(audio, reader->sampleRate);
    report = "Analysed first " + juce::String(result.durationSeconds, 1)
        + " seconds. " + result.summary()
        + (reader->lengthInSamples > sampleCount ? " Analysis window limited to 60 seconds." : "");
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

bool Boss3IngestionService::extractPdfText(const juce::File& pdf, const juce::File& outputText,
                                           juce::String& report)
{
    if (!pdf.existsAsFile() || !pdf.hasFileExtension(".pdf")) { report = "Select an existing PDF file."; return false; }
#if JUCE_WINDOWS
    const juce::String tool = "pdftotext.exe";
#else
    const juce::String tool = "pdftotext";
#endif
    juce::StringArray args { tool, "-layout", pdf.getFullPathName(), outputText.getFullPathName() };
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
    const juce::String tool = "tesseract.exe";
#else
    const juce::String tool = "tesseract";
#endif
    juce::StringArray args { tool, image.getFullPathName(), outputText.getSiblingFile(outputText.getFileNameWithoutExtension()).getFullPathName(), "txt" };
    juce::String output; int code = -1;
    const bool ok = runTool(args, 120000, output, code) && outputText.existsAsFile();
    report = ok ? "OCR completed: " + outputText.getFullPathName()
                : "Tesseract OCR failed (exit " + juce::String(code) + "): " + output;
    return ok;
}

bool Boss3IngestionService::transcribeAudio(const juce::File& audio, const juce::File& whisperModel,
                                           const juce::File& outputText, juce::String& report)
{
    if (!audio.existsAsFile() || !whisperModel.existsAsFile()) { report = "Select an existing audio file and a compatible local Whisper model."; return false; }
#if JUCE_WINDOWS
    const juce::String tool = "whisper-cli.exe";
#else
    const juce::String tool = "whisper-cli";
#endif
    const auto outputBase = outputText.getSiblingFile(outputText.getFileNameWithoutExtension());
    juce::StringArray args { tool, "-m", whisperModel.getFullPathName(), "-f", audio.getFullPathName(), "-otxt", "-of", outputBase.getFullPathName() };
    juce::String output; int code = -1;
    const bool ran = runTool(args, 600000, output, code);
    const auto generated = juce::File(outputBase.getFullPathName() + ".txt");
    const bool ok = ran && generated.existsAsFile()
        && (generated == outputText || generated.copyFileTo(outputText));
    report = ok ? "Audio transcription completed: " + outputText.getFullPathName()
                : "whisper.cpp transcription failed (exit " + juce::String(code) + "). Verify whisper-cli and model compatibility. " + output;
    return ok;
}

bool OfficeWorkspaceBackup::create(const juce::File& workspace, const juce::File& backupDirectory,
                                    juce::String& report)
{
    if (!workspace.isDirectory() || backupDirectory.exists())
    { report = "Workspace must exist and backup destination must not already exist."; return false; }
    if (backupDirectory.isAChildOf(workspace) || workspace.isAChildOf(backupDirectory))
    { report = "Backup and workspace directories must not contain one another."; return false; }
    const bool ok = workspace.copyDirectoryTo(backupDirectory);
    report = ok ? "Complete workspace directory snapshot created at " + backupDirectory.getFullPathName()
                : "Workspace snapshot failed; source workspace was not modified.";
    return ok;
}

bool OfficeWorkspaceBackup::restore(const juce::File& backupDirectory, const juce::File& destination,
                                    juce::String& report)
{
    if (!backupDirectory.isDirectory()) { report = "Backup directory does not exist."; return false; }
    if (destination.exists() && (!destination.isDirectory() || destination.getNumberOfChildFiles(juce::File::findFilesAndDirectories) != 0))
    { report = "Restore destination must be missing or an empty directory; existing files are never overwritten."; return false; }
    if (backupDirectory.isAChildOf(destination) || destination.isAChildOf(backupDirectory))
    { report = "Backup and restore directories must not contain one another."; return false; }
    if (destination.exists()) destination.deleteFile();
    const bool ok = backupDirectory.copyDirectoryTo(destination);
    report = ok ? "Workspace restored to " + destination.getFullPathName()
                : "Restore failed; the backup directory was left unchanged.";
    return ok;
}
}
