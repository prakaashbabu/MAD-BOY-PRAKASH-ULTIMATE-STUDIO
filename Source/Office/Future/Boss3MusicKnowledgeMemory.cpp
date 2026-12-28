#include "Boss3MusicKnowledgeMemory.h"
#include <juce_cryptography/juce_cryptography.h>
#include <cmath>
#include <memory>
namespace mbp::office {
namespace {
juce::var encode(const Boss3KnowledgeFact& f,const juce::String& eventType) {
 auto* o=new juce::DynamicObject(); o->setProperty("schemaVersion",1);o->setProperty("eventType",eventType);
 o->setProperty("factId",f.factId);o->setProperty("topic",f.topic);o->setProperty("content",f.content);
 o->setProperty("sourceHash",f.sourceHash);o->setProperty("sourceRef",f.sourceRef);o->setProperty("method",f.method);
 o->setProperty("capturedAt",f.capturedAt);o->setProperty("approvedBy",f.approvedBy);
 o->setProperty("version",f.version);o->setProperty("evidenceScore",f.evidenceScore);
 o->setProperty("boss2Approved",f.boss2Approved);
 o->setProperty("evidenceReportHash",f.evidenceReportHash);o->setProperty("evidenceClaimId",f.evidenceClaimId);o->setProperty("evidenceTier",f.evidenceTier);
 juce::Array<juce::var> evidenceIds,independentIds;for(const auto& id:f.evidenceIds)evidenceIds.add(id);for(const auto& id:f.independentEvidenceIds)independentIds.add(id);
 o->setProperty("evidenceIds",evidenceIds);o->setProperty("independentEvidenceIds",independentIds);return juce::var(o);
}
Boss3KnowledgeFact decode(const juce::var& v) {
 Boss3KnowledgeFact f;f.factId=v.getProperty("factId",{}).toString();f.topic=v.getProperty("topic",{}).toString();
 f.content=v.getProperty("content",{}).toString();f.sourceHash=v.getProperty("sourceHash",{}).toString();
 f.sourceRef=v.getProperty("sourceRef",{}).toString();f.method=v.getProperty("method",{}).toString();
 f.capturedAt=v.getProperty("capturedAt",{}).toString();f.approvedBy=v.getProperty("approvedBy",{}).toString();
 f.version=(int)v.getProperty("version",1);f.evidenceScore=(double)v.getProperty("evidenceScore",0.0);
 f.boss2Approved=false;f.approvedBy.clear();f.approvalTaskId.clear();f.approvalNote.clear();
 f.evidenceReportHash=v.getProperty("evidenceReportHash",{}).toString();f.evidenceClaimId=v.getProperty("evidenceClaimId",{}).toString();f.evidenceTier=v.getProperty("evidenceTier",{}).toString();
 const auto evidenceIdsValue=v.getProperty("evidenceIds",{});
 const auto independentEvidenceIdsValue=v.getProperty("independentEvidenceIds",{});
 if(const auto* ids=evidenceIdsValue.getArray())for(const auto& id:*ids)f.evidenceIds.add(id.toString());
 if(const auto* ids=independentEvidenceIdsValue.getArray())for(const auto& id:*ids)f.independentEvidenceIds.add(id.toString());
 return f;
}
}
juce::String Boss3KnowledgeMemoryStatus::summary() const {
 return "Knowledge events: "+juce::String(events)+"; active facts: "+juce::String(activeFacts)
 +"; duplicate source fingerprints: "+juce::String(duplicateSources)+"; superseded facts: "
 +juce::String(supersededFacts)+"; rejected import rows: "+juce::String(rejectedImports)
 + (storageWarning.isNotEmpty() ? "; storage warning: "+storageWarning : juce::String()) + ".";
}
Boss3MusicKnowledgeMemory::Boss3MusicKnowledgeMemory(juce::File directory)
 :root(std::move(directory)),eventLog(root.getChildFile("music-knowledge.jsonl")){}
bool Boss3MusicKnowledgeMemory::isReady(juce::String& report) const {
 const juce::ScopedLock lock(memoryLock);
 if(root==juce::File()||(!root.isDirectory()&&!root.createDirectory().wasOk())){report="Knowledge memory directory is unavailable.";return false;}
 if(eventLog.existsAsFile()&&eventLog.getSize()>maximumLogBytes){report="Knowledge event log exceeds the 64 MiB safety limit; archive/export it before further writes.";return false;}
 juce::String eventWarning;
 loadEvents(&eventWarning);
 if(eventWarning.contains("100,000-event safety limit")){report="Knowledge event log reached the 100,000-event safety limit; archive/export it before further writes.";return false;}
 report="BOSS-3 append-only knowledge memory is ready.";return true;
}
juce::Array<juce::var> Boss3MusicKnowledgeMemory::loadEvents(juce::String* warning) const {
 
 juce::Array<juce::var> rows;
 if(!eventLog.existsAsFile())return rows;
 if(eventLog.getSize()>maximumLogBytes){
  if(warning!=nullptr)*warning="Knowledge event log exceeds the 64 MiB safety limit; reads and writes are blocked.";
  return rows;
 }
 const auto fileText=eventLog.loadFileAsString();
 juce::StringArray lines;lines.addLines(fileText);
 for(int i=0;i<lines.size();++i){
  const auto& line=lines[i];if(line.trim().isEmpty())continue;
  if(line.getNumBytesAsUTF8()>maximumEventLineBytes){
   if(warning!=nullptr)*warning+="Skipped oversized event line "+juce::String(i+1)+". ";
   continue;
  }
  juce::var v;const auto parsed=juce::JSON::parse(line,v);
  if(parsed.wasOk()&&v.isObject()&&(int)v.getProperty("schemaVersion",0)==1){
   rows.add(v);
   if(rows.size()>=maximumEventRows){
    if(warning!=nullptr)*warning+="Stopped at the 100,000-event safety limit. ";
    break;
   }
  } else if(warning!=nullptr)*warning+="Skipped malformed event line "+juce::String(i+1)+". ";
 }
 return rows;
}
bool Boss3MusicKnowledgeMemory::addFact(const Boss3KnowledgeFact& input,juce::String& report) {
 const juce::ScopedLock lock(memoryLock);
 if(!isReady(report))return false;
 if(input.topic.trim().isEmpty()||input.content.trim().isEmpty()||input.sourceHash.trim().length()!=64
    ||input.method.trim().isEmpty()||!std::isfinite(input.evidenceScore)||input.evidenceScore<0.0||input.evidenceScore>1.0
    ||input.evidenceReportHash.length()!=64||input.evidenceClaimId.trim().isEmpty()
    ||input.evidenceTier!="ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW"
    ||input.evidenceIds.size()<2||input.independentEvidenceIds.size()<2) {
  report="Fact requires topic/content, source SHA-256, method, bounded score and a linked acceptance-eligible evidence report with at least two independent evidence IDs.";return false;
 }
 auto facts=search(input.topic,10000);int version=1;
 Boss3KnowledgeFact f=input;f.boss2Approved=false;f.approvedBy.clear();f.approvalTaskId.clear();f.approvalNote.clear();
 f.factId=f.factId.trim().isEmpty()?juce::Uuid().toString():f.factId;
 for(const auto& old:facts) {
  if(old.sourceHash.equalsIgnoreCase(input.sourceHash)&&old.content==input.content) {
   report="Duplicate fact detected: identical topic/content/source fingerprint already exists; no new event appended.";return false;
  }
  if(old.factId==f.factId) version=juce::jmax(version,old.version+1);
 }
 f.version=juce::jmax(1,version);f.capturedAt=juce::Time::getCurrentTime().toISO8601(true);
 if(f.boss2Approved&&f.approvedBy.trim().isEmpty()){report="BOSS-2 approval flag requires an explicit approver identifier.";return false;}
 std::unique_ptr<juce::FileOutputStream> out(eventLog.createOutputStream());
 if(!out||!out->openedOk()||!out->setPosition(eventLog.getSize())
    ||!out->writeText(juce::JSON::toString(encode(f,"fact"),true)+"\n",false,false,"\n")) {
  report="Could not append the knowledge event.";return false;
 }
 out->flush();if(!out->getStatus().wasOk()){report="Knowledge event flush failed.";return false;}
 report="Knowledge fact stored as version "+juce::String(f.version)+". Approval state: "+(f.boss2Approved?"BOSS-2 approved":"unapproved / research only")+".";
 return true;
}
bool Boss3MusicKnowledgeMemory::addFactFromEvidence(const Boss3KnowledgeFact& input,const juce::File& evidenceReport,
 const juce::String& claimId,juce::String& report) {
 const juce::ScopedLock lock(memoryLock);
 if(!evidenceReport.existsAsFile()||evidenceReport.getSize()<=0||evidenceReport.getSize()>4*1024*1024||claimId.trim().isEmpty()){
  report="Evidence report must exist, be non-empty and <=4 MiB; claim ID is required.";return false;
 }
 const auto parsed=juce::JSON::parse(evidenceReport.loadFileAsString());auto* rootObject=parsed.getDynamicObject();
 if(rootObject==nullptr||(int)rootObject->getProperty("schemaVersion")!=1||(bool)rootObject->getProperty("automaticApproval")){
  report="Evidence report schema is invalid or automatic-approval policy is unsafe.";return false;
 }
 const auto claimsValue=rootObject->getProperty("claims");
 const auto* claims=claimsValue.getArray();
 if(claims==nullptr){report="Evidence report has no claims array.";return false;}
 const juce::var* selected=nullptr;
 for(const auto& item:*claims)if(item.getProperty("claimId",{}).toString()==claimId.trim()){selected=&item;break;}
 if(selected==nullptr){report="Requested claim ID is absent from the evidence report.";return false;}
 const auto tier=selected->getProperty("tier",{}).toString();
 const auto confidence=(double)selected->getProperty("confidence",0.0);
 const auto independentCount=(int)selected->getProperty("independentSourceCount",0);
 if(tier!="ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW"||confidence<0.85
    ||(bool)selected->getProperty("conflictDetected",true)||independentCount<2){
  report="Claim is not acceptance-eligible: two independent sources, >=0.85 score and no conflict are required.";return false;
 }
 const auto evidenceValue=selected->getProperty("evidenceIds", {});
 const auto independentValue=selected->getProperty("independentEvidenceIds", {});
 const auto* evidence=evidenceValue.getArray();
 const auto* independent=independentValue.getArray();
 if(evidence==nullptr||independent==nullptr||evidence->size()<2||independent->size()<2){
  report="Evidence report is missing the required evidence ID provenance.";return false;
 }
 juce::StringArray evidenceIds,independentIds;
 for(const auto& id:*evidence)if(id.toString().trim().isNotEmpty())evidenceIds.addIfNotAlreadyThere(id.toString());
 for(const auto& id:*independent)if(id.toString().trim().isNotEmpty()&&evidenceIds.contains(id.toString()))independentIds.addIfNotAlreadyThere(id.toString());
 if(evidenceIds.size()<2||independentIds.size()<2){report="Independent evidence IDs do not match the claim evidence set.";return false;}
 Boss3KnowledgeFact fact=input;fact.evidenceScore=confidence;fact.evidenceClaimId=claimId.trim();fact.evidenceTier=tier;
 fact.evidenceIds=evidenceIds;fact.independentEvidenceIds=independentIds;
 if(!fingerprintFile(evidenceReport,fact.evidenceReportHash,report))return false;
 return addFact(fact,report);
}
juce::Array<Boss3KnowledgeFact> Boss3MusicKnowledgeMemory::search(const juce::String& topic,int maximum) const {
 const juce::ScopedLock lock(memoryLock);
 
 juce::Array<Boss3KnowledgeFact> result;const auto rows=loadEvents();
 
 for(const auto& row:rows)if(row.getProperty("eventType",{}).toString()=="fact") {
  
  auto f=decode(row);
  
  for(const auto& event:rows)if(event.getProperty("eventType",{}).toString()=="approval"
      &&event.getProperty("factId",{}).toString()==f.factId
      &&event.getProperty("approvedBy",{}).toString().trim().isNotEmpty()
      &&event.getProperty("reviewNote",{}).toString().trim().isNotEmpty()
      &&event.getProperty("approvalTaskId",{}).toString().trim().isNotEmpty()) {
   f.boss2Approved=true;f.approvedBy=event.getProperty("approvedBy",{}).toString();
   f.approvalTaskId=event.getProperty("approvalTaskId",{}).toString();
   f.approvalNote=event.getProperty("reviewNote",{}).toString();
  }
  
  if(topic.trim().isEmpty()||f.topic.containsIgnoreCase(topic))result.add(f);
 }
 
 juce::Array<Boss3KnowledgeFact> active;
 for(const auto& f:result){bool superseded=false;for(const auto& later:result)
  if(later.factId==f.factId&&later.version>f.version)superseded=true;
  if(!superseded)active.add(f);}
 const auto limit=juce::jlimit(1,500,maximum);
 if(active.size()>limit)active.removeRange(limit,active.size()-limit);
 
 return active;
}
Boss3KnowledgeMemoryStatus Boss3MusicKnowledgeMemory::status() const {
 const juce::ScopedLock lock(memoryLock);
 Boss3KnowledgeMemoryStatus s;juce::String warning;const auto rows=loadEvents(&warning);s.events=rows.size();s.storageWarning=warning;
 int factEvents=0;for(const auto& row:rows)if(row.getProperty("eventType",{}).toString()=="fact")++factEvents;
 juce::StringArray hashes;const auto all=search({},10000);s.activeFacts=all.size();
 for(const auto& f:all){if(hashes.contains(f.sourceHash))++s.duplicateSources;else hashes.add(f.sourceHash);}
 s.supersededFacts=juce::jmax(0,factEvents-s.activeFacts);return s;
}
bool Boss3MusicKnowledgeMemory::approveFact(const juce::String& factId,
 const juce::String& approverId,const juce::String& reviewNote,
 const juce::String& approvalTaskId,const juce::File& evidenceReport,juce::String& report) {
 const juce::ScopedLock lock(memoryLock);
 if(!isReady(report)||factId.trim().isEmpty()||approverId.trim().isEmpty()||reviewNote.trim().isEmpty()
    ||approvalTaskId.trim().isEmpty()) {
  report="A valid fact ID, BOSS-2 approver ID, review note and originating approved research task ID are required.";return false;
 }
 Boss3KnowledgeFact targetFact;bool found=false;
 for(const auto& f:search({},10000))if(f.factId==factId){targetFact=f;found=true;break;}
 if(!found){report="Knowledge fact ID was not found; approval event was not appended.";return false;}
 if(targetFact.evidenceReportHash.length()!=64||targetFact.evidenceClaimId.trim().isEmpty()
    ||targetFact.evidenceTier!="ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW"
    ||targetFact.evidenceIds.size()<2||targetFact.independentEvidenceIds.size()<2){
  report="Fact has no complete evidence-report provenance; BOSS-2 approval is blocked.";return false;
 }
 if(!evidenceReport.existsAsFile()||evidenceReport.getSize()<=0||evidenceReport.getSize()>4*1024*1024){report="BOSS-2 approval evidence report must exist and be <=4 MiB.";return false;}
 juce::String reportHash;
 if(!fingerprintFile(evidenceReport,reportHash,report)||!reportHash.equalsIgnoreCase(targetFact.evidenceReportHash)){
  report="BOSS-2 approval requires the exact evidence report whose SHA-256 is pinned to this fact.";return false;
 }
 const auto evidenceParsed=juce::JSON::parse(evidenceReport.loadFileAsString());
 auto* evidenceRoot=evidenceParsed.getDynamicObject();
 if(evidenceRoot==nullptr||(int)evidenceRoot->getProperty("schemaVersion")!=1
    ||(bool)evidenceRoot->getProperty("automaticApproval")){
  report="Evidence report is invalid or has an unsafe automatic-approval setting.";return false;
 }
 const auto reportClaimsValue=evidenceRoot->getProperty("claims");
 const auto* reportClaims=reportClaimsValue.getArray();
 const juce::var* selectedClaim=nullptr;
 if(reportClaims!=nullptr)for(const auto& claim:*reportClaims)
  if(claim.getProperty("claimId",{}).toString()==targetFact.evidenceClaimId){selectedClaim=&claim;break;}
 if(selectedClaim==nullptr
    ||selectedClaim->getProperty("tier",{}).toString()!="ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW"
    ||(double)selectedClaim->getProperty("confidence",0.0)<0.85
    ||(bool)selectedClaim->getProperty("conflictDetected",true)
    ||(int)selectedClaim->getProperty("independentSourceCount",0)<2){
  report="Pinned evidence report no longer satisfies the BOSS-2 review eligibility gate.";return false;
 }
 const auto reportIdsValue=selectedClaim->getProperty("evidenceIds", {});
 const auto reportIndependentValue=selectedClaim->getProperty("independentEvidenceIds", {});
 const auto* reportIds=reportIdsValue.getArray();
 const auto* reportIndependent=reportIndependentValue.getArray();
 if(reportIds==nullptr||reportIndependent==nullptr){report="Pinned evidence report has no evidence ID lists.";return false;}
 for(const auto& id:targetFact.evidenceIds)if(!reportIds->contains(id)){report="Pinned evidence ID set does not match the fact.";return false;}
 for(const auto& id:targetFact.independentEvidenceIds)if(!reportIndependent->contains(id)){report="Pinned independent evidence set does not match the fact.";return false;}
 for(const auto& row:loadEvents())
  if(row.getProperty("eventType",{}).toString()=="approval"
     &&row.getProperty("factId",{}).toString()==factId
     &&row.getProperty("approvedBy",{}).toString()==approverId.trim()) {
   report="This fact already has an approval event from this reviewer; duplicate approval was rejected.";return false;
  }
 auto* event=new juce::DynamicObject();event->setProperty("schemaVersion",1);
 event->setProperty("eventType","approval");event->setProperty("factId",factId);
 event->setProperty("approvedBy",approverId.trim());event->setProperty("reviewNote",reviewNote.trim());
 event->setProperty("approvalTaskId",approvalTaskId.trim());
 event->setProperty("capturedAt",juce::Time::getCurrentTime().toISO8601(true));
 std::unique_ptr<juce::FileOutputStream> out(eventLog.createOutputStream());
 if(!out||!out->openedOk()||!out->setPosition(eventLog.getSize())
    ||!out->writeText(juce::JSON::toString(juce::var(event),true)+"\n",false,false,"\n")) {
  report="Could not append BOSS-2 knowledge approval event.";return false;
 }
 out->flush();if(!out->getStatus().wasOk()){report="Knowledge approval event flush failed.";return false;}
 report="BOSS-2 approval event stored for fact "+factId+" by "+approverId+".";return true;
}
bool Boss3MusicKnowledgeMemory::exportSnapshot(const juce::File& destination,juce::String& report) const {
 const juce::ScopedLock lock(memoryLock);
 if(destination==juce::File()||destination.isDirectory()){report="Valid export file path required.";return false;}
 auto* rootObject=new juce::DynamicObject();rootObject->setProperty("schemaVersion",1);
 rootObject->setProperty("exportedAt",juce::Time::getCurrentTime().toISO8601(true));
 juce::String warning;
 juce::Array<juce::var> events;for(const auto& e:loadEvents(&warning))events.add(e);
 if(warning.isNotEmpty()){report="Snapshot export refused because the event log is incomplete: "+warning;return false;}
 rootObject->setProperty("events",events);
 if(!destination.getParentDirectory().createDirectory().wasOk()&&!destination.getParentDirectory().isDirectory()){report="Could not create export directory.";return false;}
 if(!destination.replaceWithText(juce::JSON::toString(juce::var(rootObject),true))){report="Knowledge export write failed.";return false;}
 report="Exported "+juce::String(events.size())+" append-only knowledge events.";return true;
}
bool Boss3MusicKnowledgeMemory::importSnapshot(const juce::File& source,juce::String& report) {
 const juce::ScopedLock lock(memoryLock);
 if(!isReady(report)||!source.existsAsFile()||source.getSize()<=0||source.getSize()>32*1024*1024){report="Import file must exist and be <=32 MiB.";return false;}
 const auto parsed=juce::JSON::parse(source.loadFileAsString());auto* obj=parsed.getDynamicObject();
 if(obj==nullptr||(int)obj->getProperty("schemaVersion")!=1){report="Unsupported knowledge snapshot schema.";return false;}
 const auto eventsValue=obj->getProperty("events");const auto* events=eventsValue.getArray();
 if(events==nullptr||events->size()>100000){report="Knowledge snapshot event list is invalid or too large.";return false;}
 juce::StringArray existingIds, knownFactIds;
 for(const auto& row:loadEvents()) {
  const auto eventType=row.getProperty("eventType",{}).toString();
  if(eventType=="approval")
   existingIds.add(row.getProperty("factId",{}).toString()+"#approval#"
       +row.getProperty("approvedBy",{}).toString());
  else if(eventType=="fact") {
   existingIds.add(row.getProperty("factId",{}).toString()+"#"+row.getProperty("version",1).toString());
   knownFactIds.addIfNotAlreadyThere(row.getProperty("factId",{}).toString());
  }
 }
 int imported=0,rejected=0;
 for(const auto& row:*events) {
  const auto eventType=row.getProperty("eventType",{}).toString();
  if((int)row.getProperty("schemaVersion",0)!=1){++rejected;continue;}
  juce::String eventKey;
  if(eventType=="approval") {
   const auto factId=row.getProperty("factId",{}).toString();
   const auto approver=row.getProperty("approvedBy",{}).toString().trim();
   const auto taskId=row.getProperty("approvalTaskId",{}).toString().trim();
   const auto note=row.getProperty("reviewNote",{}).toString().trim();
   if(factId.isEmpty()||approver.isEmpty()||taskId.isEmpty()||note.isEmpty()
      ||!knownFactIds.contains(factId)){++rejected;continue;}
   eventKey=factId+"#approval#"+approver;
  } else if(eventType=="fact") {
   auto f=decode(row);
   if(f.factId.isEmpty()||f.topic.isEmpty()||f.content.isEmpty()||f.sourceHash.length()!=64||f.method.isEmpty()
    ||!std::isfinite(f.evidenceScore)||f.evidenceScore<0||f.evidenceScore>1
    ||f.evidenceReportHash.length()!=64||f.evidenceClaimId.trim().isEmpty()
    ||f.evidenceTier!="ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW"
    ||f.evidenceIds.size()<2||f.independentEvidenceIds.size()<2){++rejected;continue;}
   eventKey=f.factId+"#"+juce::String(f.version);
   if(f.boss2Approved&&f.approvedBy.trim().isEmpty()){++rejected;continue;}
   knownFactIds.addIfNotAlreadyThere(f.factId);
  } else {++rejected;continue;}
  if(existingIds.contains(eventKey)){continue;}
  juce::var safeEvent=row;
  if(eventType=="fact"){auto safeFact=decode(row);safeFact.boss2Approved=false;safeFact.approvedBy.clear();safeEvent=encode(safeFact,"fact");}
  std::unique_ptr<juce::FileOutputStream> out(eventLog.createOutputStream());
  if(!out||!out->openedOk()||!out->setPosition(eventLog.getSize())||!out->writeText(juce::JSON::toString(safeEvent,true)+"\n",false,false,"\n")){report="Import stopped after "+juce::String(imported)+" events; append failed.";return false;}
  out->flush();if(!out->getStatus().wasOk()){report="Import flush failed.";return false;}
  existingIds.add(eventKey);++imported;
 }
 report="Imported "+juce::String(imported)+" events; rejected "+juce::String(rejected)+". Existing IDs were preserved.";return true;
}
bool Boss3MusicKnowledgeMemory::fingerprintFile(const juce::File& source,juce::String& hash,juce::String& report) {
 if(!source.existsAsFile()||source.getSize()<=0){report="Fingerprint source must be a non-empty file.";return false;}
 hash=juce::SHA256(source).toHexString();report="SHA-256 fingerprint calculated using file streaming.";return hash.length()==64;
}
}