#pragma once
#include "OfficeWorker.h"
namespace mbp::office {
struct ResearchFinding {
 juce::String question, methodology, evidenceNeeded, limitation;
 juce::StringArray claimsToVerify;
};
class Boss3ResearchEngine final : public OfficeWorker {
public:
 explicit Boss3ResearchEngine(OfficeCore& office) noexcept;
 static ResearchFinding prepareResearch(const juce::String& question);
 static juce::String buildResearchPlan(const ResearchFinding& finding);
protected:
 juce::String handleCommand(const OfficeMessage& command) override;
 juce::String reportSubject(const OfficeMessage& command) const override;
};
}
