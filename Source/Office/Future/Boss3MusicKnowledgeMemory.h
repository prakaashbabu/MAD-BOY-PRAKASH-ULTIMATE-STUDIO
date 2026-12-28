#pragma once
#include <JuceHeader.h>
namespace mbp::office {
struct Boss3KnowledgeFact {
 juce::String factId, topic, content, sourceHash, sourceRef, method, capturedAt, approvedBy, approvalTaskId, approvalNote;
 juce::String evidenceReportHash, evidenceClaimId, evidenceTier;
 juce::StringArray evidenceIds, independentEvidenceIds;
 int version = 1;
 double evidenceScore = 0.0;
 bool boss2Approved = false;
};
struct Boss3KnowledgeMemoryStatus {
 int events = 0, activeFacts = 0, duplicateSources = 0, supersededFacts = 0, rejectedImports = 0;
 juce::String storageWarning;
 juce::String summary() const;
};
/** Append-only BOSS-3 knowledge event log. BOSS-2 approval is explicit metadata, never inferred. */
class Boss3MusicKnowledgeMemory final {
public:
 explicit Boss3MusicKnowledgeMemory(juce::File rootDirectory);
 bool isReady(juce::String& report) const;
 bool addFact(const Boss3KnowledgeFact& fact, juce::String& report);
 bool addFactFromEvidence(const Boss3KnowledgeFact& fact, const juce::File& evidenceReport,
                          const juce::String& claimId, juce::String& report);
 bool approveFact(const juce::String& factId, const juce::String& approverId, const juce::String& reviewNote, const juce::String& approvalTaskId, const juce::File& evidenceReport, juce::String& report);
 juce::Array<Boss3KnowledgeFact> search(const juce::String& topic, int maximum = 50) const;
 Boss3KnowledgeMemoryStatus status() const;
 bool exportSnapshot(const juce::File& destination, juce::String& report) const;
 bool importSnapshot(const juce::File& source, juce::String& report);
 static bool fingerprintFile(const juce::File& source, juce::String& sha256, juce::String& report);
private:
 static constexpr juce::int64 maximumLogBytes = 64LL * 1024LL * 1024LL;
 static constexpr int maximumEventRows = 100000;
 static constexpr int maximumEventLineBytes = 256 * 1024;
 mutable juce::CriticalSection memoryLock;
 juce::Array<juce::var> loadEvents(juce::String* warning = nullptr) const;
 juce::File root, eventLog;
};
}
