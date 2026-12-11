#pragma once
#include <JuceHeader.h>
#include "Boss1ComposerEngine.h"

namespace mbp::office
{
struct AudioAnalysisResult
{
    double durationSeconds = 0.0;
    int analysisWindows = 0;
    double analysisSampledSeconds = 0.0;
    double rms = 0.0;
    double peak = 0.0;
    double estimatedPitchHz = 0.0;
    juce::Array<double> prominentPitchHz;
    double pitchConfidence = 0.0;
    double estimatedTempoBpm = 0.0;
    double tempoConfidence = 0.0;
    int cycleLengthCandidate = 0;
    double cycleConfidence = 0.0;
    int subdivisionCandidate = 0;
    double subdivisionConfidence = 0.0;
    int samBeatCandidate = 0;       // 1-based beat position; signal hypothesis only.
    int khaliBeatCandidate = 0;     // 1-based beat position; signal hypothesis only.
    double samKhaliContrast = 0.0;
    juce::Array<double> beatAccentProfile;
    juce::String talaAnalysisSummary;
    juce::String summary() const;
};

class OfficeAudioAnalyzer
{
public:
    static AudioAnalysisResult analyse(const juce::AudioBuffer<float>& audio,
                                       double sampleRate,
                                       double minTempoBpm = 55.0,
                                       double maxTempoBpm = 220.0);
    static bool analyseAudioFile(const juce::File& audioFile, AudioAnalysisResult& result,
                                 juce::String& report);
};

class Boss1MidiComposer
{
public:
    // Renders editable multitrack MIDI. Key, scale, tempo and meter must be explicit.
    static bool render(const CompositionBrief& brief, const juce::File& destination,
                       juce::String& error);
    static bool renderLyrics(const CompositionBrief& brief, const juce::String& lyrics,
                             const juce::String& style, const juce::File& destination,
                             juce::String& error);
};

class Boss3IngestionService
{
public:
    static bool extractPdfText(const juce::File& pdf, const juce::File& outputText,
                               juce::String& report);
    static bool runImageOcr(const juce::File& image, const juce::File& outputText,
                            juce::String& report);
    static bool transcribeAudio(const juce::File& audio, const juce::File& whisperModel,
                                const juce::File& outputText, juce::String& report);
};

class OfficeWorkspaceBackup
{
public:
    // Creates a complete directory snapshot; never overwrites an existing backup.
    static bool create(const juce::File& workspace, const juce::File& backupDirectory,
                       juce::String& report);
    static bool createIncremental(const juce::File& workspace, const juce::File& backupDirectory,
                                  const juce::File& previousBackup, juce::String& report);
    // Restores only into a missing or empty destination to avoid destructive merges.
    static bool restore(const juce::File& backupDirectory, const juce::File& destination,
                        juce::String& report);
};
}
