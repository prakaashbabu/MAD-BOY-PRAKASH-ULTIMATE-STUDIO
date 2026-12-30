#pragma once

#include <JuceHeader.h>
#include <mutex>

namespace mbp::office
{
enum class EvidenceReviewStatus
{
    Unreviewed = 0,
    Accepted = 1,
    Rejected = 2,
    NeedsFollowUp = 3
};

struct ResearchEvidenceLedgerDiagnostics
{
    bool readable = true;
    int validRecordCount = 0;
    int malformedLineNumber = 0; // One-based; zero means no malformed line.
    juce::String malformedLinePreview;
};

struct ResearchEvidenceRecord
{
    juce::String evidenceId;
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
    static constexpr juce::int64 maximumEvidenceBytes = 400LL * 1024LL * 1024LL;
    explicit ResearchEvidenceLedger(juce::File ledgerFile);

    bool isReady() const;
    // Fail closed if any non-empty JSONL line is malformed or not an object.
    bool hasCorruptRecords() const;
    // Read-only diagnostics; never repairs, truncates, or modifies the ledger.
    ResearchEvidenceLedgerDiagnostics inspectIntegrity() const;
    bool recordSource(const juce::File& source,
                      const juce::String& type,
                      const juce::String& method,
                      const juce::String& extractedText,
                      const juce::String& limitations,
                      ResearchEvidenceRecord* output = nullptr);
    // Records a BOSS-2 human review grouping evidence by genuinely distinct source origins.
    bool setSourceProvenanceReview(const juce::StringArray& evidenceIds,
                                   const juce::StringArray& sourceGroupIds,
                                   const juce::String& reviewerId,
                                   const juce::String& reviewNote);
    juce::String reviewedSourceGroup(const juce::String& evidenceId) const;
    bool setReviewStatus(const juce::String& evidenceId,
                         EvidenceReviewStatus status,
                         const juce::String& note);
    // Appends one review-batch event so a multi-source decision cannot be partially
    // represented as several independent Accepted lines.
    bool setReviewStatuses(const juce::StringArray& evidenceIds,
                           EvidenceReviewStatus status,
                           const juce::String& note);
    bool setReviewStatusesForTask(const juce::StringArray& evidenceIds,
                                  EvidenceReviewStatus status, const juce::String& note,
                                  const juce::String& taskId, const juce::String& reviewerId,
                                  const juce::String& transactionId);
    juce::Array<juce::var> findReviewTransactionsForTask(const juce::String& taskId) const;
    juce::Array<juce::var> loadRecords() const;
    // Confirms that the original source still matches the captured SHA-256 and size.
    bool verifySourceIntegrity(const juce::String& evidenceId, juce::String& report) const;
    bool latestReviewStatus(const juce::String& evidenceId, EvidenceReviewStatus& status,
                            juce::String& note) const;

private:
    juce::File ledgerFile;
    // Serializes JSONL validation and append operations across Office workers.
    // Recursive because public operations intentionally compose other public checks.
    mutable std::recursive_mutex ledgerMutex;
};
}
