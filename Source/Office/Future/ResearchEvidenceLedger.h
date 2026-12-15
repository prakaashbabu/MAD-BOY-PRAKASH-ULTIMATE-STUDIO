#pragma once
#include <JuceHeader.h>
namespace mbp::office {
enum class EvidenceReviewStatus { Unreviewed=0, Accepted=1, Rejected=2, NeedsFollowUp=3 };
struct ResearchEvidenceRecord {
 juce::String evidenceId, sourcePath, sourceType, sha256, capturedAt, extractionMethod, extractedText, limitations, reviewNote;
 juce::int64 byteSize=0; EvidenceReviewStatus reviewStatus=EvidenceReviewStatus::Unreviewed;
};
class ResearchEvidenceLedger {
public:
 explicit ResearchEvidenceLedger(juce::File ledgerFile);
 bool isReady() const;
 bool setLedgerFile(const juce::File& nextFile);
 juce::File file() const { return ledgerFile; }
 bool recordSource(const juce::File&,const juce::String&,const juce::String&,const juce::String&,const juce::String&,ResearchEvidenceRecord* = nullptr);
 bool setReviewStatus(const juce::String&,EvidenceReviewStatus,const juce::String&);
 juce::Array<juce::var> loadRecords() const;
private: juce::File ledgerFile;
};
}
