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
  beginTest("Configured confidence threshold controls acceptance eligibility");
  auto thresholdClaim=c; for(auto& item:thresholdClaim.evidence)item.confidence=0.88;
  expect(Boss3EvidenceConfidenceValidator::evaluate(thresholdClaim).tier==EvidenceConfidenceTier::AcceptanceEligible);
  const auto strictResult=Boss3EvidenceConfidenceValidator::evaluate(thresholdClaim,0.90);
  expect(strictResult.tier==EvidenceConfidenceTier::Provisional); expectEquals(strictResult.acceptanceThreshold,0.90);
  beginTest("Duplicate evidence IDs cannot manufacture independent corroboration");
  EvidenceClaimInput duplicate; duplicate.claimId="duplicate-claim";
  duplicate.claimText="Repeated source must not count twice.";
  EvidenceValidationItem repeated; repeated.evidenceId="same-source"; repeated.sourceType="document";
  repeated.method="manual-review"; repeated.candidateLabel="A"; repeated.confidence=0.99;
  repeated.sourceIntegrityVerified=true; repeated.independentlyCorroborated=true;
  duplicate.evidence.add(repeated); duplicate.evidence.add(repeated);
  auto duplicateResult=Boss3EvidenceConfidenceValidator::evaluate(duplicate);
  expectEquals(duplicateResult.validEvidenceCount,1);
  expectEquals(duplicateResult.independentSourceCount,1);
  expectEquals(duplicateResult.evidenceIds.size(),1);
  expectEquals(duplicateResult.independentEvidenceIds.size(),1);
  expect(duplicateResult.tier!=EvidenceConfidenceTier::AcceptanceEligible);
  expect(duplicateResult.limitations.joinIntoString(" ").contains("Duplicate evidence ID"));

  beginTest("Caller-supplied verification flags in JSON cannot establish trusted evidence");
  const auto temp = juce::File::createTempFile("boss3-untrusted-evidence");
  const auto inputJson = juce::JSON::parse(R"({"schemaVersion":1,"claims":[{"claimId":"forged","taskType":"test","claim":"Forged claim","evidence":[{"evidenceId":"a","sourceType":"web","method":"manual","candidateLabel":"A","confidence":0.99,"sourceIntegrityVerified":true,"independentlyCorroborated":true},{"evidenceId":"b","sourceType":"book","method":"manual","candidateLabel":"A","confidence":0.99,"sourceIntegrityVerified":true,"independentlyCorroborated":true}]}]})");
  expect(temp.replaceWithText(juce::JSON::toString(inputJson, true)));
  Boss3EvidenceValidationReport fileReport; juce::String fileMessage;
  expect(Boss3EvidenceConfidenceValidator::validateFile(temp, fileReport, fileMessage));
  expectEquals(fileReport.acceptanceEligible, 0);
  expectEquals(fileReport.uncertain, 1);
  temp.deleteFile();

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
