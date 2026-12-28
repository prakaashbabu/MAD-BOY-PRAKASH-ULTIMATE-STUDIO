#pragma once
#include <JuceHeader.h>

namespace mbp::office {
struct IndianRagaProfile {
    juce::String name;
    juce::Array<int> allowedSwaraSemitones; // Relative to Sa: 0..11, supplied by a reviewed source.
    juce::Array<int> aroha;
    juce::Array<int> avaroha;
};
struct IndianTalaProfile {
    juce::String name;
    juce::Array<double> matraAccentWeights; // One normalized accent weight per matra.
    juce::Array<juce::String> bols;          // Optional, source-verified bol label per matra.
};
struct IndianClassicalResult {
    int tonicMidi = -1;
    int tonicPitchClass = -1;
    double tonicConfidence = 0.0;
    juce::StringArray swaraSequence;
    juce::String observedSwaraSet;
    juce::String ragaCandidate;
    double ragaConfidence = 0.0;
    juce::String talaCandidate;
    double talaConfidence = 0.0;
    double estimatedBeatBpm = 0.0;
    juce::StringArray bolHints;
    juce::String summary() const;
};

/** Heuristic audio analysis. Named raga/tala results require caller-supplied reviewed profiles. */
class Boss3IndianClassicalIntelligence {
public:
    static IndianClassicalResult analyse(const juce::AudioBuffer<float>& audio, double sampleRate,
        int tonicMidiHint, const juce::Array<IndianRagaProfile>& ragaProfiles,
        const juce::Array<IndianTalaProfile>& talaProfiles);
};
}
