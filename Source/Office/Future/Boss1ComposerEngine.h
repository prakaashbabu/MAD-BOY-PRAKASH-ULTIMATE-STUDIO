#pragma once
#include "OfficeWorker.h"

namespace mbp::office
{
class MusicVidyaKnowledgeBase;
struct CompositionBrief
{
    juce::String objective;
    juce::String style;
    juce::String constraints;
    juce::String deliverable;
    juce::String language;
    juce::String requestedKey;
    juce::String requestedScale;
    juce::StringArray sectionPlan;
    juce::StringArray instrumentRoles;
    double tempoBpm = 0.0;
    int meterNumerator = 0;
    int meterDenominator = 0;
    bool tempoWasSpecified = false;
    bool meterWasSpecified = false;
};

class Boss1ComposerEngine final : public OfficeWorker
{
public:
    explicit Boss1ComposerEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr) noexcept;
    static CompositionBrief analyseBrief(const juce::String& instructions);
    // Empty input is valid and leaves the meter unspecified.
    static bool parseMeter(const juce::String& text, int& numerator, int& denominator, bool& specified);
    // Builds an editable FI MIDI proposal; the caller still requires BOSS-2 approval.
    static juce::String buildFiTrackMidiProposal(const juce::String& instructions);
    // Serializes all four editable role tracks for the approval-gated FI arrangement apply path.
    static juce::String buildArrangementProposal(const juce::String& instructions);

protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;

private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
};
}
