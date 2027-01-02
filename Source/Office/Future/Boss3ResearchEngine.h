#pragma once
#include "OfficeWorker.h"

namespace mbp::office
{
class MusicVidyaKnowledgeBase;
class ResearchEvidenceLedger;
struct ResearchToolchainStatus
{
    bool popplerPdfText = false;
    bool tesseractOcr = false;
    bool whisperCpp = false;
    bool pandocDocument = false;
    bool hasDocumentExtraction() const noexcept { return popplerPdfText || tesseractOcr || pandocDocument; }
    juce::String summary() const;
};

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
    explicit Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr,
                                 ResearchEvidenceLedger* evidenceLedger = nullptr) noexcept;
    static ResearchFinding prepareResearch(const juce::String& question);
    static ResearchToolchainStatus detectLocalToolchain();

protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;

private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
    ResearchEvidenceLedger* evidenceLedger = nullptr;
};
}
