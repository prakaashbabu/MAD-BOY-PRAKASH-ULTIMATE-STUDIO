#include "Boss3EvidenceRegister.h"
namespace mbp::office {
bool Boss3EvidenceRegister::add(EvidenceEntry e){
 int c=static_cast<int>(e.confidence);
 if(e.claim.trim().isEmpty()||e.source.trim().isEmpty()||e.method.trim().isEmpty()||c<0||c>3)return false;
 if(e.accessedAt.isEmpty())e.accessedAt=juce::Time::getCurrentTime().toISO8601(true);
 data.push_back(std::move(e));return true;
}
bool Boss3EvidenceRegister::remove(std::size_t i){if(i>=data.size())return false;data.erase(data.begin()+static_cast<std::ptrdiff_t>(i));return true;}
juce::var Boss3EvidenceRegister::toJson() const{
 auto* root=new juce::DynamicObject();root->setProperty("schemaVersion",1);juce::Array<juce::var> a;
 for(const auto& e:data){auto* v=new juce::DynamicObject();v->setProperty("claim",e.claim);v->setProperty("source",e.source);
 v->setProperty("accessedAt",e.accessedAt);v->setProperty("method",e.method);v->setProperty("notes",e.notes);
 v->setProperty("confidence",static_cast<int>(e.confidence));a.add(juce::var(v));}
 root->setProperty("entries",a);return juce::var(root);
}
bool Boss3EvidenceRegister::save(const juce::File& f) const{
 if(f==juce::File())return false;auto p=f.getParentDirectory();if(!p.exists()&&!p.createDirectory().wasOk())return false;
 return f.replaceWithText(juce::JSON::toString(toJson(),true));
}
bool Boss3EvidenceRegister::load(const juce::File& f){
 if(!f.existsAsFile()||f.getSize()>4*1024*1024)return false;juce::var v;
 if(juce::JSON::parse(f.loadFileAsString(),v).failed())return false;auto* r=v.getDynamicObject();
 if(!r||static_cast<int>(r->getProperty("schemaVersion"))!=1)return false;auto a=r->getProperty("entries");if(!a.isArray())return false;
 std::vector<EvidenceEntry> candidate;
 for(const auto& item:*a.getArray()){auto* o=item.getDynamicObject();if(!o)return false;int c=static_cast<int>(o->getProperty("confidence"));
 EvidenceEntry e;e.claim=o->getProperty("claim").toString();e.source=o->getProperty("source").toString();
 e.accessedAt=o->getProperty("accessedAt").toString();e.method=o->getProperty("method").toString();e.notes=o->getProperty("notes").toString();
 if(c<0||c>3||e.claim.isEmpty()||e.source.isEmpty()||e.method.isEmpty())return false;e.confidence=static_cast<EvidenceConfidence>(c);candidate.push_back(std::move(e));}
 data.swap(candidate);return true;
}
juce::String Boss3EvidenceRegister::makeReport() const{
 juce::String s="BOSS-3 EVIDENCE REGISTER\n";
 for(std::size_t i=0;i<data.size();++i){const auto& e=data[i];s<<juce::String(static_cast<int>(i+1))<<". "<<e.claim
 <<"\nSOURCE: "<<e.source<<"\nDATE: "<<e.accessedAt<<"\nMETHOD: "<<e.method<<"\nCONFIDENCE: "
 <<juce::String(static_cast<int>(e.confidence))<<"\nNOTES: "<<e.notes<<"\nSTATUS: PENDING HUMAN REVIEW\n\n";}
 return s;
}
}