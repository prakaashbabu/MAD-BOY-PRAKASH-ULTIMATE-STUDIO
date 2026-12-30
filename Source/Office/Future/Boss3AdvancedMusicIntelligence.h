#pragma once
#include <JuceHeader.h>

namespace mbp::office {
struct HarmonyEvent {
    double startSeconds = 0.0;
    double durationSeconds = 0.0;
    int rootPitchClass = -1;
    juce::String chordName;
    double confidence = 0.0;
};
struct MotifOccurrence {
    double startSeconds = 0.0;
    juce::String intervalFingerprint;
};
struct ArrangementRegion {
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    double rms = 0.0;
    double novelty = 0.0;
    juce::String interpretation;
};
struct RhythmAnalysis {
    double tempoBpm = 0.0;
    double beatPeriodSeconds = 0.0;
    double pulseConfidence = 0.0;
    int onsetCount = 0;
};
struct AdvancedMusicAnalysis {
    juce::Array<HarmonyEvent> harmony;
    juce::Array<MotifOccurrence> repeatedMotifs;
    juce::Array<ArrangementRegion> arrangement;
    RhythmAnalysis rhythm;
    juce::String summary() const;
};

/** CPU-only, heuristic analysis. Outputs are candidates, not ground-truth labels. */
class Boss3AdvancedMusicIntelligence {
public:
    static AdvancedMusicAnalysis analyse(const juce::AudioBuffer<float>& audio, double sampleRate,
                                         double regionSeconds = 8.0);
    static bool exportAudioToMidi(const juce::AudioBuffer<float>& audio, double sampleRate,
                                  const juce::File& destination, juce::String& report,
                                  int maximumSimultaneousNotes = 5);
    // Runs only an explicitly supplied local executable and arguments; no download/network path.
    static bool runLocalSourceSeparation(const juce::File& executable,
                                         const juce::StringArray& arguments,
                                         const juce::Array<juce::File>& expectedOutputs,
                                         int timeoutMs, juce::String& report);
};
}
