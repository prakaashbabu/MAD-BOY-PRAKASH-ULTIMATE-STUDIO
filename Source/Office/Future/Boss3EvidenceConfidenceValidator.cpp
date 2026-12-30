#include "Boss3EvidenceConfidenceValidator.h"
#include <cmath>
namespace mbp::office {
namespace {
juce::String tierName(EvidenceConfidenceTier t) {
 switch(t){case EvidenceConfidenceTier::AcceptanceEligible:return "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW";
 case EvidenceConfidenceTier::Provisional:return "PROVISIONAL";default:return "UNCERTAIN";}
}
juce::var encodeClaim(const EvidenceClaimResult& c) {
 auto* o=new juce::DynamicObject(); o->setProperty("claimId",c.claimId);
 o->setProperty("taskType",c.taskType); o->setProperty("claim",c.claimText);
 o->setProperty("confidence",c.confidence); o->setProperty("acceptanceThreshold",c.acceptanceThreshold); o->setProperty("tier",tierName(c.tier));
 o->setProperty("validEvidenceCount",c.validEvidenceCount);
 o->setProperty("independentSourceCount",c.independentSourceCount);
 o->setProperty("conflictDetected",c.conflictDetected);
 juce::Array<juce::var> labels, limits;
 for(const auto& label:c.conflictingLabels) labels.add(label);
 for(const auto& limitation:c.limitations) limits.add(limitation);
 juce::Array<juce::var> evidenceIds, independentEvidenceIds;
 for(const auto& id:c.evidenceIds) evidenceIds.add(id);
 for(const auto& id:c.independentEvidenceIds) independentEvidenceIds.add(id);
 o->setProperty("evidenceIds",evidenceIds);
 o->setProperty("independentEvidenceIds",independentEvidenceIds);
 o->setProperty("conflictingLabels",labels);
 o->setProperty("limitations",limits); o->setProperty("decision",c.decision);
 return juce::var(o);
}
}
EvidenceClaimResult Boss3EvidenceConfidenceValidator::evaluate(const EvidenceClaimInput& claim, double acceptanceThreshold) {
 EvidenceClaimResult r; r.claimId=claim.claimId; r.taskType=claim.taskType; r.claimText=claim.claimText;
 if (!std::isfinite(acceptanceThreshold) || acceptanceThreshold < 0.50 || acceptanceThreshold > 1.0) {
  r.limitations.add("Acceptance threshold must be between 0.50 and 1.00.");
  r.decision="BLOCKED: invalid acceptance threshold."; return r;
 }
 r.acceptanceThreshold=acceptanceThreshold;
 if(claim.claimId.trim().isEmpty()||claim.claimText.trim().isEmpty()||claim.evidence.isEmpty()) {
  r.limitations.add("Claim ID, claim text and at least one evidence item are required.");
  r.decision="BLOCKED: insufficient claim/evidence input."; return r;
 }
 double weighted=0.0,totalWeight=0.0;
 juce::StringArray labels, seenEvidenceIds;
 for(const auto& e:claim.evidence) {
  if(e.evidenceId.trim().isEmpty()||e.sourceType.trim().isEmpty()||e.method.trim().isEmpty()
     ||!std::isfinite(e.confidence)||e.confidence<0.0||e.confidence>1.0) {
   r.limitations.add("An evidence item has missing identity/method/source or confidence outside [0,1].");
   continue;
  }
  if(seenEvidenceIds.contains(e.evidenceId)) {
   r.limitations.add("Duplicate evidence ID "+e.evidenceId+" was ignored; repeated entries cannot increase corroboration.");
   continue;
  }
  seenEvidenceIds.add(e.evidenceId);
  if(!e.sourceIntegrityVerified) { r.limitations.add("Evidence "+e.evidenceId+" source integrity is not verified."); continue; }
  r.evidenceIds.add(e.evidenceId);
  ++r.validEvidenceCount;
  const double weight=e.independentlyCorroborated?1.0:0.75;
  weighted+=e.confidence*weight; totalWeight+=weight;
  const auto label=e.candidateLabel.trim().toLowerCase();
  if(label.isNotEmpty()&&!labels.contains(label)) labels.add(label);
  if(e.independentlyCorroborated) {
   ++r.independentSourceCount;
   r.independentEvidenceIds.add(e.evidenceId);
  }
 }
 if(totalWeight>0.0) r.confidence=weighted/totalWeight;
 r.conflictDetected=labels.size()>1;
 for(const auto& label:labels) r.conflictingLabels.add(label);
 if(r.conflictDetected) {
  r.confidence*=0.70;
  r.limitations.add("Evidence items disagree on candidate labels; confidence reduced and conflict flagged.");
 }
 if(r.validEvidenceCount==0) {
  r.tier=EvidenceConfidenceTier::Uncertain;
  r.decision="BLOCKED: no evidence item passed source-integrity and metadata checks.";
 } else if(r.confidence>=acceptanceThreshold && !r.conflictDetected && r.independentSourceCount>=2) {
  r.tier=EvidenceConfidenceTier::AcceptanceEligible;
  r.decision="Eligible for BOSS-2 review only; never automatically approved.";
 } else if(r.confidence>=0.70) {
  r.tier=EvidenceConfidenceTier::Provisional;
  r.decision="Provisional; request corroboration or human review before use.";
 } else {
  r.tier=EvidenceConfidenceTier::Uncertain;
  r.decision="Uncertain; blocked from automatic approval and downstream authoritative use.";
 }
 if(r.independentSourceCount<2) r.limitations.add("Fewer than two independently corroborated evidence items.");
 if(r.confidence<acceptanceThreshold) r.limitations.add("Confidence is below the configured acceptance-eligible threshold.");
 if(r.limitations.isEmpty()) r.limitations.add("No structural validation limitation detected; domain truth still requires BOSS-2 review.");
 return r;
}
juce::String Boss3EvidenceValidationReport::summary() const {
 return "Claims: "+juce::String(claims.size())+"; acceptance-eligible for BOSS-2 review: "
  +juce::String(acceptanceEligible)+"; provisional: "+juce::String(provisional)
  +"; uncertain: "+juce::String(uncertain)+"; conflicts: "+juce::String(conflicts)
  +"; acceptance threshold: "+juce::String(acceptanceThreshold*100.0,0)+"%. Confidence is a deterministic evidence score, not a calibrated probability.";
}
bool Boss3EvidenceConfidenceValidator::validateFile(const juce::File& input,
 Boss3EvidenceValidationReport& result,juce::String& report, double acceptanceThreshold) {
 result={};
 if (!std::isfinite(acceptanceThreshold) || acceptanceThreshold < 0.50 || acceptanceThreshold > 1.0) {
  report="Acceptance threshold must be between 0.50 and 1.00."; return false;
 }
 result.acceptanceThreshold=acceptanceThreshold;
 if(!input.existsAsFile()||input.getSize()<=0||input.getSize()>4*1024*1024) {
  report="Evidence input JSON must exist and be between 1 byte and 4 MiB."; return false;
 }
 const auto parsed=juce::JSON::parse(input.loadFileAsString());
 auto* root=parsed.getDynamicObject();
 if(root==nullptr||(int)root->getProperty("schemaVersion")!=1) {
  report="Invalid evidence JSON or unsupported schemaVersion."; return false;
 }
 const auto claimsValue=root->getProperty("claims"); const auto* claims=claimsValue.getArray();
 if(claims==nullptr||claims->isEmpty()||claims->size()>500) {
  report="Input must contain 1–500 claims."; return false;
 }
 for(const auto& item:*claims) {
  auto* o=item.getDynamicObject(); if(o==nullptr) continue;
  EvidenceClaimInput c; c.claimId=o->getProperty("claimId").toString();
  c.taskType=o->getProperty("taskType").toString(); c.claimText=o->getProperty("claim").toString();
  const auto evidenceValue=o->getProperty("evidence"); const auto* evidence=evidenceValue.getArray();
  if(evidence!=nullptr) for(const auto& ev:*evidence) {
   auto* e=ev.getDynamicObject(); if(e==nullptr) continue;
   EvidenceValidationItem x; x.evidenceId=e->getProperty("evidenceId").toString();
   x.sourceType=e->getProperty("sourceType").toString(); x.method=e->getProperty("method").toString();
   x.candidateLabel=e->getProperty("candidateLabel").toString();
   x.confidence=(double)e->getProperty("confidence");
   // These flags are assertions supplied by the input file, not verifiable facts.
   // Until a trusted source resolver exists, external JSON cannot establish integrity
   // or independent corroboration. Fail closed rather than promote caller claims.
   x.sourceIntegrityVerified=false;
   x.independentlyCorroborated=false;
   c.evidence.add(x);
  }
  auto r=evaluate(c, acceptanceThreshold);
  switch(r.tier){case EvidenceConfidenceTier::AcceptanceEligible:++result.acceptanceEligible;break;
   case EvidenceConfidenceTier::Provisional:++result.provisional;break;default:++result.uncertain;break;}
  if(r.conflictDetected)++result.conflicts;
  result.claims.add(r);
 }
 if(result.claims.isEmpty()){report="No structurally valid claim objects were found.";return false;}
 report=result.summary(); return true;
}
bool Boss3EvidenceConfidenceValidator::writeReport(const Boss3EvidenceValidationReport& result,
 const juce::File& output,juce::String& report) {
 if(output==juce::File()||output.isDirectory()){report="A valid output JSON file is required.";return false;}
 auto* root=new juce::DynamicObject(); root->setProperty("schemaVersion",1);
 root->setProperty("summary",result.summary());
 root->setProperty("acceptanceThreshold", result.acceptanceThreshold);
 root->setProperty("policy",">=" + juce::String(result.acceptanceThreshold, 2) + " plus at least two independent integrity-verified evidence items and no label conflict: eligible for BOSS-2 review; 0.70 to threshold: provisional; below 0.70: uncertain.");
 root->setProperty("automaticApproval",false);
 juce::Array<juce::var> claims; for(const auto& c:result.claims) claims.add(encodeClaim(c));
 root->setProperty("claims",claims);
 if(!output.getParentDirectory().createDirectory()||!output.replaceWithText(juce::JSON::toString(juce::var(root),true))) {
  report="Could not write evidence validation JSON."; return false;
 }
 report="Evidence confidence report saved. "+result.summary(); return true;
}
}
