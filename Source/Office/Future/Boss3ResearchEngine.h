#pragma once
#include "OfficeWorker.h"

namespace mbp::office
{
class MusicVidyaKnowledgeBase;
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
    explicit Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr) noexcept;
    static ResearchFinding prepareResearch(const juce::String& question);\n    // Performs bounded, local inspection of a Standard MIDI File; no external service is used.\n    static ResearchFinding inspectMidiFile(const juce::File& file);

protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;

private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
};
}
