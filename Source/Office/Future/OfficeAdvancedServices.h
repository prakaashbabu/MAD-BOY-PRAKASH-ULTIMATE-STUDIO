#pragma once
#include <JuceHeader.h>
#include "Boss1ComposerEngine.h"
#include <vector>

namespace mbp::office
{
struct AudioNoteEvent
{
    int midiNote = 0;
    double startSeconds = 0.0;
    double durationSeconds = 0.0;
    double confidence = 0.0;
};

struct AudioSongSegment
{
    int index = 0;
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    double confidence = 0.0;
};

struct AudioAnalysisResult
{
    double durationSeconds = 0.0;
    double rms = 0.0;
    double peak = 0.0;
    double estimatedPitchHz = 0.0;
    juce::Array<double> prominentPitchHz;
    std::vector<AudioNoteEvent> noteEvents;
    std::vector<AudioSongSegment> songSegments;
    double pitchConfidence = 0.0;
    double estimatedTempoBpm = 0.0;
    double tempoConfidence = 0.0;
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
    static std::vector<AudioSongSegment> segmentBySilence(const std::vector<double>& frameRms,
                                                           double frameSeconds, double totalDuration);
};

class Boss1MidiComposer
{
public:
    // Renders editable multitrack MIDI. Key, scale, tempo and meter must be explicit.
    static bool render(const CompositionBrief& brief, const juce::File& destination,
                       juce::String& error);
    static bool renderKnowledgeGuided(const CompositionBrief& brief, const juce::String& approvedKnowledge,
                                      const juce::File& destination, juce::String& error);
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
