#include "Boss3ResearchEngine.h"
namespace mbp::office {
Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office) noexcept : OfficeWorker(office,MemberId::Boss3Research) {}
ResearchFinding Boss3ResearchEngine::prepareResearch(const juce::String& question) {
 ResearchFinding f; f.question=question.trim();
 f.methodology="Define the decision question; split it into atomic claims; identify primary evidence; compare alternatives; record test conditions and reproducible outcomes.";
 f.evidenceNeeded="Primary documentation, source code or original datasets, controlled test results, dated references and uncertainty notes.";
 f.limitation="This local engine structures research and verification; it does not browse the web, run external experiments or invent citations.";
 juce::StringArray parts; parts.addTokens(f.question,".!?;\n",""); parts.trim(); parts.removeEmptyStrings();
 for(const auto& p:parts) if(p.length()>8) f.claimsToVerify.add(p.trim());
 if(f.claimsToVerify.isEmpty() && f.question.isNotEmpty()) f.claimsToVerify.add(f.question);
 return f;
}
juce::String Boss3ResearchEngine::buildResearchPlan(const ResearchFinding& f) {
 juce::String r; r<<"BOSS-3 RESEARCH WORKSHEET\nQuestion: "<<f.question<<"\nVerification steps:\n";
 for(int i=0;i<f.claimsToVerify.size();++i) r<<juce::String(i+1)<<". Verify claim: "<<f.claimsToVerify[i]<<" | Evidence: primary source + independent cross-check | Status: NOT VERIFIED\n";
 r<<"Method: "<<f.methodology<<"\nEvidence register: "<<f.evidenceNeeded<<"\nLimitations: "<<f.limitation
 <<"\nFinal report must include findings, source/date, test method, confidence, contradictions and open questions.";
 return r;
}
juce::String Boss3ResearchEngine::handleCommand(const OfficeMessage& c) { return buildResearchPlan(prepareResearch(c.payload)); }
juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& c) const { return "Research verification worksheet: "+c.subject; }
}
