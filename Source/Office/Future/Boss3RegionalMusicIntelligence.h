#pragma once
#include <JuceHeader.h>

namespace mbp::office {
struct RegionalMusicProfile {
    juce::String profileId;
    juce::String tradition;       // e.g. Odia or Sambalpuri; supplied by a reviewed source.
    juce::String styleName;       // Traditional/modern sub-style name, source-authored.
    juce::String eraLabel;
    juce::StringArray languageTags;
    juce::StringArray formTags;
    juce::StringArray instrumentTags;
    juce::StringArray referenceTerms;
    double tempoMinBpm = 0.0;
    double tempoMaxBpm = 0.0;
    double spectralCentroidMeanHz = 0.0;
    double spectralCentroidToleranceHz = 0.0;
    double onsetRateMean = 0.0;
    double onsetRateTolerance = 0.0;
    juce::String sourceTitle;
    juce::String sourceCreator;
    juce::String sourceLocation;
    juce::String sourceUrl;      // Canonical HTTP(S) URL for independent source verification.
    juce::String sourceDate;
    juce::String sourceSha256;
    juce::String reviewStatus; // Only "reviewed" profiles are eligible for matching.
};
struct RegionalRhythmEvent {
    double timeSeconds = 0.0;
    int beatIndex = 0;
    int vibhagIndex = 0;
    juce::String bol;
    bool isSam = false;
};
struct RegionalSampleAnnotation {
    juce::String sampleId;
    juce::String tradition;
    juce::String formName;
    juce::String talaName;
    juce::String audioRelativePath;
    juce::String audioSha256;
    double durationSeconds = 0.0;
    juce::String sourceTitle;
    juce::String sourceCreator;
    juce::String sourceLocation;
    juce::String sourceUrl;
    juce::String rightsStatus; // granted, public_domain or licensed
    juce::String reviewer;
    juce::String reviewStatus; // only reviewed annotations are eligible
    juce::Array<RegionalRhythmEvent> events;
};
struct RegionalAudioDescriptor {
    double durationSeconds = 0.0;
    double rms = 0.0;
    double spectralCentroidHz = 0.0;
    double onsetRatePerSecond = 0.0;
    double lowBandEnergy = 0.0;
    double midBandEnergy = 0.0;
    double highBandEnergy = 0.0;
    double estimatedTempoBpm = 0.0;
};
struct RegionalProfileMatch {
    juce::String profileId;
    juce::String tradition;
    juce::String styleName;
    double confidence = 0.0;
    juce::String evidence;
};
struct RegionalMusicResult {
    RegionalAudioDescriptor audio;
    juce::Array<RegionalProfileMatch> matches;
    juce::String summary() const;
};
struct RegionalTextReview {
    int utf8Bytes = 0;
    int codePointCount = 0;
    int odiaScriptCount = 0;
    int devanagariScriptCount = 0;
    int latinLetterCount = 0;
    juce::String summary() const;
};

class Boss3RegionalMusicIntelligence {
public:
    static bool validateProfile(const RegionalMusicProfile& profile, juce::String& reason);
    static bool validateSampleAnnotation(const RegionalSampleAnnotation& annotation, juce::String& reason);
    static bool loadSampleAnnotations(const juce::File& jsonFile, juce::Array<RegionalSampleAnnotation>& annotations, juce::String& report);
    static bool resolveAndVerifySampleAsset(const juce::File& corpusRoot, const RegionalSampleAnnotation& annotation, juce::File& resolvedAudioFile, juce::String& report);
    static RegionalMusicResult analyseAudio(const juce::AudioBuffer<float>& audio, double sampleRate,
        const juce::Array<RegionalMusicProfile>& reviewedProfiles);
    static RegionalTextReview reviewText(const juce::String& text);
    static bool loadProfiles(const juce::File& jsonFile, juce::Array<RegionalMusicProfile>& profiles,
        juce::String& report);
};
}
