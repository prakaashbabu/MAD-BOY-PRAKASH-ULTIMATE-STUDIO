#pragma once
#include <JuceHeader.h>

namespace mbp::office {
struct IndianRagaProfile {
    juce::String name;
    juce::Array<int> allowedSwaraSemitones; // Relative to Sa: 0..11, supplied by a reviewed source.
    juce::Array<int> aroha;
    juce::Array<int> avaroha;
    juce::String sourceTitle, sourceCreator, sourceLocation, reviewStatus;
};
struct IndianTalaProfile {
    juce::String name;
    juce::Array<double> matraAccentWeights; // One normalized accent weight per matra.
    juce::Array<juce::String> bols;          // Optional source-backed bol labels.
    juce::Array<int> vibhagStarts;
    int samMatraIndex = 0;
    juce::String sourceTitle, sourceCreator, sourceLocation, reviewStatus;
};
struct IndianClassicalResult {
    int tonicMidi = -1;
    int tonicPitchClass = -1;
    double tonicConfidence = 0.0;
    juce::StringArray swaraSequence;
    juce::String observedSwaraSet;
    juce::String ragaCandidate, ragaSource;
    double ragaConfidence = 0.0;
    juce::String talaCandidate, talaSource;
    double talaConfidence = 0.0;
    double ragaPhraseConfidence = 0.0;
    double estimatedBeatBpm = 0.0;
    int cycleMatras = 0;
    int samMatraIndex = -1;
    juce::Array<int> vibhagStarts;
    int layakariRatio = 0;
    juce::String layakariLabel;
    double rhythmConfidence = 0.0;
    juce::StringArray bolHints;
    juce::String summary() const;
};

/** Heuristic audio analysis. Named raga/tala results are candidates against caller-supplied profiles; rhythm structure is estimated independently. */
class Boss3IndianClassicalIntelligence {
public:
    static IndianClassicalResult analyse(const juce::AudioBuffer<float>& audio, double sampleRate,
        int tonicMidiHint, const juce::Array<IndianRagaProfile>& ragaProfiles,
        const juce::Array<IndianTalaProfile>& talaProfiles);
    static bool loadProfiles(const juce::File& jsonFile, juce::Array<IndianRagaProfile>& ragas,
        juce::Array<IndianTalaProfile>& talas, juce::String& report);
};
}
