#pragma once
#include <JuceHeader.h>
#include "Boss1ComposerEngine.h"
#include <vector>
#include <array>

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

// Beat/phrase-scale fingerprint used for music-structure analysis. Features are
// normalized independently so no single loudness or frequency band dominates.
struct AudioMusicFingerprint
{
    std::array<double, 12> chroma {};
    std::array<double, 8> timbre {};
    std::array<double, 4> rhythm {};
    double loudness = 0.0;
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
    static std::vector<AudioSongSegment> segmentByMusicalChange(
        const std::vector<std::array<double, 12>>& chromaFrames,
        double frameSeconds, double totalDuration);
    static std::vector<AudioSongSegment> segmentByMusicalStructure(
        const std::vector<AudioMusicFingerprint>& frames,
        double frameSeconds, double totalDuration);
};

enum class VirtualComposerStyle { General, Jazz, Spanish, Gypsy, Folk, Classical, Electronic };
enum class VirtualComposerArcMode { Balanced, Random, Algorithm, Variable };
enum class VirtualComposerPitchMode { Regular, Free };
enum class VirtualComposerMelodyMode { Simple, Complex };
enum class VirtualComposerMotifMode { Basic, Full };

// Human-readable song program between a creative brief and MIDI rendering.
// This is a symbolic planner, not a neural audio or singing-voice model.
struct SongPromptProfile
{
    juce::String inferredStyle = "General", mood = "neutral", groove = "straight";
    juce::StringArray instruments;
    int energy = 58;
    double suggestedTempoBpm = 100.0;
    bool minorMood = false, hasTempoSuggestion = false;
};

struct SunoLikeSongSettings
{
    juce::String title = "Untitled Song";
    juce::String prompt;
    juce::String lyrics;
    juce::String language = "User supplied";
    int randomSeed = 0;
    bool instrumentalOnly = false;
    bool usePreChorus = true;
    bool useBridge = true;
    bool finalChorusLift = true;
    int verseBars = 8;
    int chorusBars = 8;
    int bridgeBars = 8;
};

struct VirtualComposerSettings
{
    int phraseCount = 12;                 // 5–95 independently generated ideas
    int randomSeed = 0;                   // zero requests a fresh seed
    VirtualComposerStyle style = VirtualComposerStyle::General;
    VirtualComposerArcMode arcMode = VirtualComposerArcMode::Balanced;
    VirtualComposerPitchMode pitchMode = VirtualComposerPitchMode::Regular;
    VirtualComposerMelodyMode melodyMode = VirtualComposerMelodyMode::Simple;
    VirtualComposerMotifMode motifMode = VirtualComposerMotifMode::Full;
    bool advancedPhraseDevelopment = true;
    bool includeAccompaniment = true;
};

class Boss1MidiComposer
{
public:
    // Virtual-band workflow: generate many original motif/phrase candidates,
    // each with a distinct melody and harmony-linked accompaniment, into one
    // editable MIDI session. Select/edit the preferred phrase in the DAW.
    static SongPromptProfile analyseSongPrompt(const juce::String& prompt);
    static bool renderFullSong(const CompositionBrief& brief, const SunoLikeSongSettings& settings,
                               const juce::File& destination, juce::String& report,
                               int* actualSeed = nullptr);
    static bool renderInstrumentalWave(const juce::File& midiFile, const juce::File& destination,
                                       juce::String& report, double sampleRate = 44100.0);
    static bool replaceAudioSection(const juce::File& sourceAudio, const juce::File& replacementAudio,
                                    double startSeconds, double endSeconds, const juce::File& destination,
                                    double crossfadeMilliseconds, juce::String& report);
    static bool separateAudioStems(const juce::File& audioFile, const juce::String& pythonExecutable,
                                   const juce::File& outputDirectory, const juce::String& model,
                                   juce::String& report, int timeoutMs = 1800000);
    static bool generateMusicGenInstrumental(const juce::String& prompt, const juce::String& pythonExecutable,
                                             const juce::File& destination, const juce::String& model,
                                             double durationSeconds, juce::String& report,
                                             int timeoutMs = 1800000);
    static bool renderVirtualMotifSession(const CompositionBrief& brief,
                                          const VirtualComposerSettings& settings,
                                          const juce::File& destination,
                                          juce::String& report,
                                          int* actualSeed = nullptr);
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
