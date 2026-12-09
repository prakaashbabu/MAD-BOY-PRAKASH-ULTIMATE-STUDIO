#pragma once
#include "OfficeWorker.h"
namespace mbp::office
{
class MusicVidyaKnowledgeBase;
struct ResearchFinding
{
    juce::String question, methodology, evidenceNeeded, limitation;
};
class Boss3ResearchEngine final : public OfficeWorker
{
public:
    explicit Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr) noexcept;
    static ResearchFinding prepareResearch(const juce::String& question);
    static ResearchFinding inspectMidiFile(const juce::File& file);
    static ResearchFinding ingestTextFile(const juce::File& file);
    static ResearchFinding inspectPdfFile(const juce::File& file);
    static ResearchFinding inspectAudioLecture(const juce::File& file);
protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;
private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
};
}
