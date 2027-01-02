#pragma once

#include <JuceHeader.h>
#include <vector>

namespace mbp::office
{
enum class MusicRuleDomain
{
    Pitch, Melody, Rhythm, Tala, Ornament, Harmony, Form, Style, Arrangement, Mix
};

enum class MusicRuleStrength
{
    Hard, Strong, Soft, Creative
};

enum class MusicStyleId
{
    Hindustani, Odia, Sambalpuri, HindiFilm, Bhajan, Ghazal, Custom
};

enum class PresetFamily
{
    FolkAcoustic, FolkDance, Devotional, Classical, Ghazal, Cinematic, Hybrid
};

struct MusicRule
{
    juce::String id;
    juce::String name;
    juce::String description;
    juce::String appliesTo;
    juce::String rationale;
    MusicRuleDomain domain = MusicRuleDomain::Melody;
    MusicRuleStrength strength = MusicRuleStrength::Soft;
    double weight = 0.5;
    bool enabled = true;
};

struct MusicPresetRequest
{
    MusicStyleId style = MusicStyleId::Custom;
    PresetFamily family = PresetFamily::FolkAcoustic;
    int rootPitchClass = 0;
    int numerator = 4;
    int denominator = 4;
    double targetBpm = 100.0;
};

struct MusicPresetProfile
{
    juce::String id;
    juce::String displayName;
    juce::String style;
    juce::String family;
    juce::String description;
    double bpmMin = 40.0;
    double bpmMax = 200.0;
    double defaultBpm = 100.0;
    int numerator = 4;
    int denominator = 4;
    int rootPitchClass = 0;
    juce::Array<int> scalePitchClasses;
    juce::StringArray leadRoles;
    juce::StringArray rhythmRoles;
    juce::StringArray supportRoles;
    juce::StringArray ornamentTags;
    double grooveAmount = 0.5;
    double ornamentDensity = 0.3;
    double humanizeAmount = 0.2;
    double lowEndWeight = 0.5;
    double acousticWeight = 0.7;
    double reverbAmount = 0.2;
    juce::String generationPolicy;

    juce::var toVar() const;
};

struct MusicNoteEvent
{
    int midiNote = 60;
    double beat = 0.0;
    double durationBeats = 1.0;
    int velocity = 100;
};

struct MusicEvaluationFinding
{
    juce::String ruleId;
    juce::String message;
    juce::String recommendation;
    MusicRuleStrength strength = MusicRuleStrength::Soft;
    double penalty = 0.0;
};

struct MusicEvaluation
{
    juce::Array<MusicEvaluationFinding> findings;
    double compliance = 100.0;
    double creativityRoom = 0.0;
    bool hardViolation = false;
};
struct RagaScaleCandidateResult
{
    juce::String candidateName;
    int tonicPitchClass = -1;
    juce::Array<int> scalePitchClasses;
    juce::Array<double> pitchClassWeights;
    double inScaleRatio = 0.0;
    double confidence = 0.0;
    double runnerUpGap = 0.0;
    bool candidateAvailable = false;
    juce::String evidenceTitle;
    juce::String evidenceUrl;
    juce::String evidenceScope;
    juce::String limitation;
};

struct TalaRecognitionResult
{
    juce::String talaName;
    int matras = 0;
    juce::Array<int> vibhagStarts;
    juce::Array<int> taaliMatras;
    int khaliMatra = -1;
    double confidence = 0.0;
    bool recognized = false;
    juce::String evidenceTitle;
    juce::String evidenceUrl;
    juce::String limitation;
};

enum class LayakariKind { Unknown, Barabar, Dugun, Tigun, Chaugun };

struct LayakariRecognitionResult
{
    LayakariKind kind = LayakariKind::Unknown;
    int subdivisionRatio = 0;
    int observedSubdivisions = 0;
    double confidence = 0.0;
    bool recognized = false;
    juce::String limitation;
};

struct RagaGrammarCandidateResult
{
    juce::String candidateName;
    int tonicPitchClass = -1;
    double scaleCompatibility = 0.0;
    double arohaCoverage = 0.0;
    double avarohaCoverage = 0.0;
    double pakadMatch = 0.0;
    double vadiProminence = 0.0;
    double confidence = 0.0;
    bool candidateAvailable = false;
    juce::String evidenceTitle;
    juce::String evidenceUrl;
    juce::String limitation;
};

class Boss2MusicRuleEngine final
{
public:
    Boss2MusicRuleEngine();

    std::vector<MusicRule> rulesFor(MusicRuleDomain domain) const;
    MusicPresetProfile buildPreset(const MusicPresetRequest& request) const;
    MusicEvaluation evaluateMelody(const std::vector<MusicNoteEvent>& notes,
                                   const MusicPresetProfile& preset) const;
    // Candidate recognition for a percussion-only MIDI event list. beatZero is the
    // caller's proposed sam alignment; output is evidence-linked and never a raga claim.
    TalaRecognitionResult recognizeTalaFromPercussion(
        const std::vector<MusicNoteEvent>& percussionEvents, double beatZero = 0.0) const;
    // Raga-scale candidate only: requires an explicit tonic; it does not infer raga grammar.
    RagaScaleCandidateResult recognizeRagaScaleCandidate(
        const std::vector<MusicNoteEvent>& melodicEvents, int tonicPitchClass) const;
    // Sequence-aware grammar candidate: directional swara movement, pakad and
    // note hierarchy are scored independently from a scale-only fingerprint.
    RagaGrammarCandidateResult recognizeRagaGrammar(
        const std::vector<MusicNoteEvent>& melodicEvents, int tonicPitchClass) const;
    // Detects barabar/dugun/tigun/chaugun onset grids from beat-positioned events.
    LayakariRecognitionResult recognizeLayakari(
        const std::vector<MusicNoteEvent>& events, double beatZero = 0.0) const;
    juce::var exportRuleCatalog() const;
    juce::var exportPreset(const MusicPresetProfile& preset) const;
    juce::String buildRuleReport(const MusicEvaluation& evaluation) const;

private:
    void buildRules();
    std::vector<MusicRule> ruleCatalog;
};
} // namespace mbp::office
