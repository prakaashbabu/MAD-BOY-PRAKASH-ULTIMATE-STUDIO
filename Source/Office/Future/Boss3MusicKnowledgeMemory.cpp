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
 o->setProperty("boss2Approved",f.boss2Approved);return juce::var(o);
}
Boss3KnowledgeFact decode(const juce::var& v) {
 Boss3KnowledgeFact f;f.factId=v.getProperty("factId",{}).toString();f.topic=v.getProperty("topic",{}).toString();
 f.content=v.getProperty("content",{}).toString();f.sourceHash=v.getProperty("sourceHash",{}).toString();
 f.sourceRef=v.getProperty("sourceRef",{}).toString();f.method=v.getProperty("method",{}).toString();
 f.capturedAt=v.getProperty("capturedAt",{}).toString();f.approvedBy=v.getProperty("approvedBy",{}).toString();
 f.version=(int)v.getProperty("version",1);f.evidenceScore=(double)v.getProperty("evidenceScore",0.0);
 f.boss2Approved=false;f.approvedBy.clear();f.approvalTaskId.clear();f.approvalNote.clear();return f;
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
    ||input.method.trim().isEmpty()||!std::isfinite(input.evidenceScore)||input.evidenceScore<0.0||input.evidenceScore>1.0) {
  report="Fact requires topic, content, 64-character source SHA-256, method and evidence score in [0,1].";return false;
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
 const juce::String& approvalTaskId,juce::String& report) {
 const juce::ScopedLock lock(memoryLock);
 if(!isReady(report)||factId.trim().isEmpty()||approverId.trim().isEmpty()||reviewNote.trim().isEmpty()
    ||approvalTaskId.trim().isEmpty()) {
  report="A valid fact ID, BOSS-2 approver ID, review note and originating approved research task ID are required.";return false;
 }
 bool found=false;for(const auto& f:search({},10000))if(f.factId==factId){found=true;break;}
 if(!found){report="Knowledge fact ID was not found; approval event was not appended.";return false;}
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
       +row.getProperty("approvedBy",{}).toString()+"#"
       +row.getProperty("approvalTaskId",{}).toString());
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
    ||!std::isfinite(f.evidenceScore)||f.evidenceScore<0||f.evidenceScore>1){++rejected;continue;}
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