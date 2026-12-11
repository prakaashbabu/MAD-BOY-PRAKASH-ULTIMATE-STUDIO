#pragma once

#include <JuceHeader.h>

namespace mbp::office
{
enum class EvidenceReviewStatus
{
    Unreviewed = 0,
    Accepted = 1,
    Rejected = 2,
    NeedsFollowUp = 3
};

struct ResearchEvidenceRecord
{
    juce::String evidenceId;
    juce::String taskId;
    juce::String sourcePath;
    juce::String sourceType;
    juce::String sha256;
    juce::String capturedAt;
    juce::String extractionMethod;
    juce::String extractedText;
    juce::String limitations;
    juce::String reviewNote;
    juce::int64 byteSize = 0;
    EvidenceReviewStatus reviewStatus = EvidenceReviewStatus::Unreviewed;
};

class ResearchEvidenceLedger
{
public:
    explicit ResearchEvidenceLedger(juce::File ledgerFile);

    bool isReady() const;
    bool setLedgerFile(const juce::File& newFile, juce::String& error);
    bool importLegacyFile(const juce::File& legacyFile, juce::String& error);
    bool recordSource(const juce::File& source,
                      const juce::String& type,
                      const juce::String& method,
                      const juce::String& extractedText,
                      const juce::String& limitations,
                      ResearchEvidenceRecord* output = nullptr,
                      const juce::String& taskId = {});
    bool setReviewStatus(const juce::String& evidenceId,
                         EvidenceReviewStatus status,
                         const juce::String& note);
    juce::Array<juce::var> loadRecords() const;
    // Confirms that the original source still matches the captured SHA-256 and size.
    bool verifySourceIntegrity(const juce::String& evidenceId, juce::String& report,
                               const juce::String& expectedTaskId = {}) const;
    bool latestEvidenceForTask(const juce::String& taskId, juce::String& evidenceId) const;
    bool latestReviewStatus(const juce::String& evidenceId, EvidenceReviewStatus& status,
                            juce::String& note) const;

private:
    juce::File ledgerFile;
};
}
