#pragma once
#include "OfficeWorker.h"

namespace mbp::office
{
struct ResearchFinding
{
    juce::String question;
    juce::String methodology;
    juce::String evidenceNeeded;
    juce::String limitation;
};

class Boss3ResearchEngine final : public OfficeWorker
{
public:
    explicit Boss3ResearchEngine(OfficeCore& office) noexcept;
    static ResearchFinding prepareResearch(const juce::String& question);

protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;
};
}
