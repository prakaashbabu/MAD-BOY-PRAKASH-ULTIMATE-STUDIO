#pragma once
#include "OfficeWorker.h"
namespace mbp::office
{
class MusicVidyaKnowledgeBase;
class ResearchEvidenceLedger;
class EvidenceExtractionProvider { public: virtual ~EvidenceExtractionProvider() = default; virtual bool extractPdfText(const juce::File&, juce::String&, juce::String&) = 0; virtual bool transcribeAudio(const juce::File&, juce::String&, juce::String&, juce::String&) = 0; };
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
    void setExtractionProvider(EvidenceExtractionProvider* provider) noexcept { extractionProvider = provider; }
    void setEvidenceLedger(ResearchEvidenceLedger* ledger) noexcept { evidenceLedger = ledger; }
protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;
private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
    EvidenceExtractionProvider* extractionProvider = nullptr;
    ResearchEvidenceLedger* evidenceLedger = nullptr;
};
}
