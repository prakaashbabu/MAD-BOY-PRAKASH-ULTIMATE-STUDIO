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
    // Empty means the request did not specify a pitch-class scale.
    juce::Array<int> scalePitchClasses;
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

class Boss2MusicRuleEngine final
{
public:
    Boss2MusicRuleEngine();

    std::vector<MusicRule> rulesFor(MusicRuleDomain domain) const;
    MusicPresetProfile buildPreset(const MusicPresetRequest& request) const;
    MusicEvaluation evaluateMelody(const std::vector<MusicNoteEvent>& notes,
                                   const MusicPresetProfile& preset) const;
    juce::var exportRuleCatalog() const;
    juce::var exportPreset(const MusicPresetProfile& preset) const;
    juce::String buildRuleReport(const MusicEvaluation& evaluation) const;

private:
    void buildRules();
    std::vector<MusicRule> ruleCatalog;
};
} // namespace mbp::office
