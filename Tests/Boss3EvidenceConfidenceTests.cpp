#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3EvidenceConfidenceValidator.h"
class Boss3EvidenceConfidenceTests final:public juce::UnitTest {
public:
 Boss3EvidenceConfidenceTests():UnitTest("BOSS-3 Evidence Confidence Validator","Office-BOSS3"){}
 void runTest() override {
  using namespace mbp::office;
  beginTest("Acceptance eligibility requires high confidence, two verified independent sources and no conflict");
  EvidenceClaimInput c; c.claimId="claim-1"; c.taskType="raga-candidate"; c.claimText="Candidate A";
  for(int i=0;i<2;++i){EvidenceValidationItem e;e.evidenceId="e"+juce::String(i);e.sourceType="reviewed-profile";
   e.method="profile-match";e.candidateLabel="A";e.confidence=0.92;e.sourceIntegrityVerified=true;
   e.independentlyCorroborated=true;c.evidence.add(e);}
  auto r=Boss3EvidenceConfidenceValidator::evaluate(c);
  expect(r.tier==EvidenceConfidenceTier::AcceptanceEligible); expectEquals(r.independentSourceCount,2);
  beginTest("Conflict reduces confidence and blocks acceptance");
  auto conflict=c; auto e=conflict.evidence.getLast(); e.evidenceId="e3";e.candidateLabel="B";
  conflict.evidence.add(e); auto cr=Boss3EvidenceConfidenceValidator::evaluate(conflict);
  expect(cr.conflictDetected); expect(cr.tier!=EvidenceConfidenceTier::AcceptanceEligible);
  beginTest("Unverified sources cannot contribute");
  auto unverified=c; for(auto& item:unverified.evidence)item.sourceIntegrityVerified=false;
  auto ur=Boss3EvidenceConfidenceValidator::evaluate(unverified);
  expect(ur.tier==EvidenceConfidenceTier::Uncertain); expectEquals(ur.validEvidenceCount,0);
  beginTest("70 percent band is provisional; low confidence is uncertain");
  auto mid=c;for(auto& item:mid.evidence){item.confidence=0.76;item.independentlyCorroborated=false;}
  expect(Boss3EvidenceConfidenceValidator::evaluate(mid).tier==EvidenceConfidenceTier::Provisional);
  auto low=c;for(auto& item:low.evidence)item.confidence=0.55;
  expect(Boss3EvidenceConfidenceValidator::evaluate(low).tier==EvidenceConfidenceTier::Uncertain);
 }
};
static Boss3EvidenceConfidenceTests boss3EvidenceConfidenceTests;
