#include <juce_cryptography/juce_cryptography.h>
#include "ResearchEvidenceLedger.h"
#include <memory>
namespace mbp::office {
namespace {
juce::var encode(const ResearchEvidenceRecord& r) {
 auto* o=new juce::DynamicObject(); o->setProperty("recordType","research-evidence");
 o->setProperty("evidenceId",r.evidenceId); o->setProperty("sourcePath",r.sourcePath);
 o->setProperty("sourceType",r.sourceType); o->setProperty("sha256",r.sha256);
 o->setProperty("byteSize",r.byteSize); o->setProperty("capturedAt",r.capturedAt);
 o->setProperty("extractionMethod",r.extractionMethod); o->setProperty("extractedText",r.extractedText);
 o->setProperty("limitations",r.limitations); o->setProperty("reviewStatus",static_cast<int>(r.reviewStatus));
 o->setProperty("reviewNote",r.reviewNote); return juce::var(o);
}
}
ResearchEvidenceLedger::ResearchEvidenceLedger(juce::File f):ledgerFile(std::move(f)){}
bool ResearchEvidenceLedger::isReady() const {
 if(ledgerFile==juce::File()||ledgerFile.isDirectory()) return false;
 auto p=ledgerFile.getParentDirectory(); return p.exists()?p.isDirectory():p.createDirectory().wasOk();
}
bool ResearchEvidenceLedger::setLedgerFile(const juce::File& nextFile) {
 if(nextFile==juce::File()||nextFile.isDirectory()||nextFile.getFileName().isEmpty()) return false;
 const auto parent=nextFile.getParentDirectory();
 if(!parent.exists()&&!parent.createDirectory()) return false;
 if(nextFile==ledgerFile) return true;
 // Preserve accumulated evidence history when the user changes the Chamber root.
 // If both roots already contain records, merge append-only lines exactly once.
 if(ledgerFile.existsAsFile()) {
  if(nextFile.existsAsFile()) {
   juce::StringArray merged;
   merged.addLines(nextFile.loadFileAsString());
   juce::StringArray sourceLines;
   sourceLines.addLines(ledgerFile.loadFileAsString());
   for(const auto& line:sourceLines)
    if(line.trim().isNotEmpty()&&!merged.contains(line))
     merged.add(line);
   if(!nextFile.replaceWithText(merged.joinIntoString("\n")+"\n")) return false;
  } else if(!ledgerFile.copyFileTo(nextFile)) {
   return false;
  }
 }
 ledgerFile=nextFile;
 return true;
}
bool ResearchEvidenceLedger::recordSource(const juce::File& source,const juce::String& type,const juce::String& method,const juce::String& text,const juce::String& limits,ResearchEvidenceRecord* output) {
 if(!isReady()||!source.existsAsFile()||source.getSize()<=0||source.getSize()>64*1024*1024||type.trim().isEmpty()||method.trim().isEmpty()) return false;
 juce::MemoryBlock data; if(!source.loadFileAsData(data)) return false;
 ResearchEvidenceRecord r; r.evidenceId=juce::Uuid().toString(); r.sourcePath=source.getFullPathName();
 r.sourceType=type.trim(); r.sha256=juce::SHA256(data).toHexString(); r.byteSize=static_cast<juce::int64>(data.getSize());
 r.capturedAt=juce::Time::getCurrentTime().toISO8601(true); r.extractionMethod=method.trim();
 r.extractedText=text.substring(0,24000); r.limitations=limits.substring(0,4000);
 std::unique_ptr<juce::FileOutputStream> s(ledgerFile.createOutputStream());
 if(!s||!s->openedOk()||!s->setPosition(ledgerFile.getSize())) return false;
 if(!s->writeText(juce::JSON::toString(encode(r),true)+"\n",false,false,"\n")) return false;
 s->flush(); if(!s->getStatus().wasOk()) return false; if(output)*output=r; return true;
}
bool ResearchEvidenceLedger::setReviewStatus(const juce::String& id,EvidenceReviewStatus status,const juce::String& note) {
 if(!isReady()||id.trim().isEmpty()||static_cast<int>(status)<0||static_cast<int>(status)>3||note.trim().isEmpty()) return false;
 auto* o=new juce::DynamicObject(); o->setProperty("recordType","evidence-review"); o->setProperty("evidenceId",id);
 o->setProperty("reviewStatus",static_cast<int>(status)); o->setProperty("reviewNote",note.substring(0,4000));
 o->setProperty("reviewedAt",juce::Time::getCurrentTime().toISO8601(true));
 std::unique_ptr<juce::FileOutputStream> s(ledgerFile.createOutputStream());
 if(!s||!s->openedOk()||!s->setPosition(ledgerFile.getSize())) return false;
 if(!s->writeText(juce::JSON::toString(juce::var(o),true)+"\n",false,false,"\n")) return false;
 s->flush(); return s->getStatus().wasOk();
}
juce::Array<juce::var> ResearchEvidenceLedger::loadRecords() const {
 juce::Array<juce::var> out; if(!ledgerFile.existsAsFile()) return out;
 juce::StringArray lines; lines.addLines(ledgerFile.loadFileAsString());
 for(const auto& line:lines){juce::var v;if(juce::JSON::parse(line,v).wasOk()&&v.isObject())out.add(v);} return out;
}
}
