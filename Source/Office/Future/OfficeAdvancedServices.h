#pragma once
#include <JuceHeader.h>
#include "Boss1ComposerEngine.h"
#include "Boss3AdvancedMusicIntelligence.h"
#include "Boss3IndianClassicalIntelligence.h"
#include "Boss3RegionalMusicIntelligence.h"

namespace mbp::office
{
struct AudioAnalysisResult
{
    double durationSeconds = 0.0;
    double rms = 0.0;
    double peak = 0.0;
    double estimatedPitchHz = 0.0;
    juce::Array<double> prominentPitchHz;
    double pitchConfidence = 0.0;
    double estimatedTempoBpm = 0.0;
    double tempoConfidence = 0.0;
    double onsetRatePerSecond = 0.0;
    double rhythmRegularity = 0.0;
    double spectralCentroidHz = 0.0;
    double zeroCrossingRate = 0.0;
    juce::Array<double> chromaProfile; // C, C#, ... B
    juce::String estimatedKey;
    double keyConfidence = 0.0;
    juce::Array<double> sectionEnergyRms; // coarse 10-second windows
    AdvancedMusicAnalysis advancedMusic; // harmony, motifs, arrangement and pulse candidates
    IndianClassicalResult indianClassical; // tonic/swara candidates; named raga/tala require reviewed profiles
    RegionalMusicResult regionalMusic; // descriptor-only unless reviewed regional profiles are supplied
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
