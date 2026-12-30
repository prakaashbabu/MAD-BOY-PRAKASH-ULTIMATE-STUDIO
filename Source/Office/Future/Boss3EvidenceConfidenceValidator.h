#pragma once
#include <JuceHeader.h>
namespace mbp::office {
enum class EvidenceConfidenceTier { Uncertain = 0, Provisional = 1, AcceptanceEligible = 2 };
struct EvidenceValidationItem {
 juce::String evidenceId, sourceType, method, candidateLabel;
 double confidence = 0.0;
 bool sourceIntegrityVerified = false;
 bool independentlyCorroborated = false;
};
struct EvidenceClaimInput {
 juce::String claimId, taskType, claimText;
 juce::Array<EvidenceValidationItem> evidence;
};
struct EvidenceClaimResult {
 juce::String claimId, taskType, claimText;
 double confidence = 0.0;
 double acceptanceThreshold = 0.85;
 EvidenceConfidenceTier tier = EvidenceConfidenceTier::Uncertain;
 int validEvidenceCount = 0, independentSourceCount = 0;
 bool conflictDetected = false;
 juce::StringArray conflictingLabels, limitations, evidenceIds, independentEvidenceIds;
 juce::String decision;
};
struct Boss3EvidenceValidationReport {
 juce::Array<EvidenceClaimResult> claims;
 int acceptanceEligible = 0, provisional = 0, uncertain = 0, conflicts = 0;
 double acceptanceThreshold = 0.85;
 juce::String summary() const;
};
/** Deterministic evidence gate. Acceptance-eligible means BOSS-2 review only, never auto-approval. */
class Boss3EvidenceConfidenceValidator final {
public:
 static EvidenceClaimResult evaluate(const EvidenceClaimInput& claim, double acceptanceThreshold = 0.85);
 static bool validateFile(const juce::File& input, Boss3EvidenceValidationReport& result,
                          juce::String& report, double acceptanceThreshold = 0.85);
 static bool writeReport(const Boss3EvidenceValidationReport& result,
                         const juce::File& output, juce::String& report);
};
}
