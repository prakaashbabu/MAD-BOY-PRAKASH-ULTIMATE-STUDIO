#pragma once
#include "OfficeWorker.h"
#include "Boss3InputManager.h"
#include "Boss3Core.h"
#include "Boss3ProcessingEngine.h"
#include "Boss3MusicKnowledgeMemory.h"

namespace mbp::office
{
class MusicVidyaKnowledgeBase;
class EvidenceExtractionProvider
{
public:
    virtual ~EvidenceExtractionProvider() = default;
    virtual bool extractPdfText(const juce::File&, juce::String&, juce::String&) = 0;
    virtual bool transcribeAudio(const juce::File&, juce::String&, juce::String&, juce::String&) = 0;
};

struct ResearchToolchainStatus
{
    bool popplerPdfText = false;
    bool tesseractOcr = false;
    bool whisperCpp = false;
    bool whisperModel = false;
    bool pandocDocument = false;
    bool hasDocumentExtraction() const noexcept { return popplerPdfText || tesseractOcr || pandocDocument; }
    bool hasAudioTranscription() const noexcept { return whisperCpp && whisperModel; }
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
                                juce::File dataRoot = {}) noexcept;
    static ResearchFinding prepareResearch(const juce::String& question);
    static ResearchToolchainStatus detectLocalToolchain(const juce::File& selectedWhisperModel = {});
    Boss3Core& core() noexcept { return boss3Core; }
    const Boss3Core& core() const noexcept { return boss3Core; }
    Boss3ProcessingEngine& processingEngine() noexcept { return processingPipeline; }

protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;

private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
    Boss3Core boss3Core;
    Boss3InputManager inputManager;
    Boss3ProcessingEngine processingPipeline;
    Boss3MusicKnowledgeMemory knowledgeMemory;
    bool coreReady = false;
    juce::String coreInitialisationError;
};
}
