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
};

class Boss1ComposerEngine final : public OfficeWorker
{
public:
    explicit Boss1ComposerEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr) noexcept;
    static CompositionBrief analyseBrief(const juce::String& instructions);

protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;

private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
};
}
