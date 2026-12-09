#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office {

enum class MusicRuleDomain { Pitch, Melody, Rhythm, Tala, Ornament, Harmony, Form, Style, Arrangement, Mix };
enum class MusicRuleStrength { Hard, Strong, Soft, Creative };
enum class MusicStyleId { Hindustani, Odia, Sambalpuri, HindiFilm, Bhajan, Ghazal, Custom };
enum class PresetFamily { FolkAcoustic, FolkDance, Devotional, Classical, Ghazal, Cinematic, Hybrid };

struct MusicRule {
    juce::String id, name, description, appliesTo, rationale;
    MusicRuleDomain domain = MusicRuleDomain::Melody;
    MusicRuleStrength strength = MusicRuleStrength::Soft;
    double weight = 0.5;
    bool enabled = true;
};

struct MusicNoteEvent {
    int midiNote = 60;
    double beat = 0.0;
    double durationBeats = 1.0;
    int velocity = 90;
};

struct MusicRuleFinding {
    juce::String ruleId, message, recommendation;
    MusicRuleStrength strength = MusicRuleStrength::Soft;
    double penalty = 0.0;
};

struct MusicPresetProfile {
    juce::String id, displayName, style, family, description;
    double bpmMin = 90.0, bpmMax = 120.0, defaultBpm = 105.0;
    int numerator = 4, denominator = 4;
    int rootPitchClass = 0;
    juce::Array<int> scalePitchClasses;
    juce::StringArray leadRoles, rhythmRoles, supportRoles, ornamentTags;
    double grooveAmount = 0.5, ornamentDensity = 0.35, humanizeAmount = 0.2;
    double lowEndWeight = 0.5, acousticWeight = 0.5, reverbAmount = 0.25;
    juce::String generationPolicy;
    juce::var toVar() const;
};

struct MusicEvaluation {
    double compliance = 100.0;
    double creativityRoom = 1.0;
    bool hardViolation = false;
    juce::Array<MusicRuleFinding> findings;
};

struct MusicPresetRequest {
    MusicStyleId style = MusicStyleId::Sambalpuri;
    PresetFamily family = PresetFamily::FolkDance;
    double targetBpm = 105.0;
    int rootPitchClass = 0;
    int numerator = 4, denominator = 4;
    bool allowCreativePassingNotes = true;
};

class Boss2MusicRuleEngine {
public:
    Boss2MusicRuleEngine();
    const std::vector<MusicRule>& rules() const noexcept { return ruleCatalog; }
    std::vector<MusicRule> rulesFor(MusicRuleDomain) const;
    MusicEvaluation evaluateMelody(const std::vector<MusicNoteEvent>&,
                                   const MusicPresetProfile&) const;
    MusicPresetProfile buildPreset(const MusicPresetRequest&) const;
    juce::var exportRuleCatalog() const;
    juce::var exportPreset(const MusicPresetProfile&) const;
    juce::String buildRuleReport(const MusicEvaluation&) const;
private:
    void buildRules();
    std::vector<MusicRule> ruleCatalog;
};

} // namespace mbp::office
