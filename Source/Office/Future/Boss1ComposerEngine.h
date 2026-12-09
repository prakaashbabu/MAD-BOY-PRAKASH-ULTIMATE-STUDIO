#pragma once
#include "OfficeWorker.h"
namespace mbp::office {
struct CompositionBrief {
 juce::String objective, style, constraints, deliverable, tempo, key, meter;
 juce::StringArray arrangementSections;
};
class Boss1ComposerEngine final : public OfficeWorker {
public:
 explicit Boss1ComposerEngine(OfficeCore& office) noexcept;
 static CompositionBrief analyseBrief(const juce::String& instructions);
 static juce::String buildArrangementPlan(const CompositionBrief& brief);
protected:
 juce::String handleCommand(const OfficeMessage& command) override;
 juce::String reportSubject(const OfficeMessage& command) const override;
};
}
