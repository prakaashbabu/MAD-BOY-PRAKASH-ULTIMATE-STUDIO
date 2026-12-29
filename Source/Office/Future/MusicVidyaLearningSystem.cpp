#include "MusicVidyaLearningSystem.h"
#include <juce_cryptography/juce_cryptography.h>
#include "Boss3InputManager.h"
namespace mbp::office {
namespace {
juce::String kindName(LearningMaterialKind k) {
 switch(k) { case LearningMaterialKind::Pdf:return "pdf"; case LearningMaterialKind::Audio:return "audio"; case LearningMaterialKind::Midi:return "midi"; case LearningMaterialKind::Text:return "text"; case LearningMaterialKind::Document:return "document"; case LearningMaterialKind::Image:return "image"; default:return "unknown"; }
}
juce::String queueName(ResearchQueueState s) { return s==ResearchQueueState::Running ? "running" : (s==ResearchQueueState::Paused ? "paused" : "off"); }
juce::String reviewStateName(LearningReviewState state) {
 switch(state) {
  case LearningReviewState::Uploaded:return "uploaded";
  case LearningReviewState::Classified:return "classified";
  case LearningReviewState::AwaitingResearch:return "awaiting-research";
  case LearningReviewState::Researched:return "researched";
  case LearningReviewState::Validated:return "validated";
  case LearningReviewState::Approved:return "approved";
  case LearningReviewState::Rejected:return "rejected";
 }
 return "classified";
}
LearningReviewState parseReviewState(const juce::String& value, bool confirmed, bool researched) {
 if(value=="uploaded")return LearningReviewState::Uploaded;
 if(value=="classified")return LearningReviewState::Classified;
 if(value=="awaiting-research")return LearningReviewState::AwaitingResearch;
 if(value=="researched")return LearningReviewState::Researched;
 if(value=="validated")return LearningReviewState::Validated;
 if(value=="approved")return LearningReviewState::Approved;
 if(value=="rejected")return LearningReviewState::Rejected;
 return researched?LearningReviewState::Researched:(confirmed?LearningReviewState::AwaitingResearch:LearningReviewState::Classified);
}
juce::String safeName(juce::String s) { return s.replaceCharacters("/\\:*?<>|", "________"); }
}
MusicVidyaLearningSystem::MusicVidyaLearningSystem(const juce::File& dir)
 : root(dir), materialDirectory(root.getChildFile("materials")), reportsDirectory(root.getChildFile("research-reports")), stateFile(root.getChildFile("learning-state.json")) {
 const char* ids[]={"indian-classical","odia-folk","sambalpuri-folk","instrument-techniques","rhythm-percussion","melody-raga","arrangement-orchestration","professional-instrumental","vocal-lyrics","music-theory"};
 const char* labels[]={"Indian Classical","Odia Folk","Sambalpuri Folk","Instrument Techniques","Rhythm & Percussion","Melody, Raga & Scale","Arrangement & Orchestration","Professional Instrumental","Vocal & Lyrics","Music Theory & Textbooks"};
 for(int i=0;i<10;++i) categoryItems.add({ids[i],labels[i],false});
}
juce::String MusicVidyaLearningSystem::makeId(){return juce::Uuid().toString().removeCharacters("{}-").substring(0,20);}
LearningMaterialKind MusicVidyaLearningSystem::kindFromExtension(const juce::String& x) {
 auto e=x.toLowerCase(); if(e=="pdf")return LearningMaterialKind::Pdf;
 if(e=="mp3"||e=="wav"||e=="flac"||e=="ogg"||e=="m4a"||e=="aiff")return LearningMaterialKind::Audio;
 if(e=="mid"||e=="midi")return LearningMaterialKind::Midi;
 if(e=="txt"||e=="md"||e=="csv")return LearningMaterialKind::Text;
 if(e=="doc"||e=="docx"||e=="rtf"||e=="odt")return LearningMaterialKind::Document;
 if(e=="png"||e=="jpg"||e=="jpeg"||e=="tif"||e=="tiff"||e=="bmp")return LearningMaterialKind::Image;
 return LearningMaterialKind::Unknown;
}
juce::String MusicVidyaLearningSystem::categoryFor(const juce::String& ext,const juce::String& file) {
 auto n=file.toLowerCase();
 if(n.contains("sambalpuri")||n.contains("dalkhai")||n.contains("dulduli"))return "sambalpuri-folk";
 if(n.contains("odia")||n.contains("odissi")||n.contains("mahari"))return "odia-folk";
 if(n.contains("tabla")||n.contains("dhol")||n.contains("mridang")||n.contains("percussion"))return "rhythm-percussion";
 if(n.contains("flute")||n.contains("bansuri")||n.contains("sitar")||n.contains("instrument"))return "instrument-techniques";
 if(n.contains("raga")||n.contains("raag")||n.contains("scale")||n.contains("melody"))return "melody-raga";
 if(n.contains("orchestra")||n.contains("arrangement")||n.contains("score"))return "arrangement-orchestration";
 if(ext=="mid"||ext=="midi"||ext=="mp3"||ext=="wav"||ext=="flac")return "professional-instrumental";
 return "music-theory";
}
bool MusicVidyaLearningSystem::initialise(juce::String& error) {
 if(!root.createDirectory()||!materialDirectory.createDirectory()||!reportsDirectory.createDirectory()){error="Could not create Music Vidya library directories.";return false;}
 return stateFile.existsAsFile()?loadState(error):saveState(error);
}
juce::Array<LearningCategory> MusicVidyaLearningSystem::categories()const{return categoryItems;}
juce::Array<LearningMaterial> MusicVidyaLearningSystem::materials()const{return materialItems;}
juce::Array<PresetProposal> MusicVidyaLearningSystem::proposals()const{return presetItems;}
bool MusicVidyaLearningSystem::ingest(const juce::File& src,const juce::String& chosen,LearningMaterial& out,juce::String& error) {
 if(!src.existsAsFile()){error="Selected material does not exist.";return false;}
 if(src.getSize()<=0 || src.getSize()>Boss3InputManager::maximumInputBytes){error="Material must be between 1 byte and 400 MiB.";return false;}
 auto ext=src.getFileExtension().trimCharactersAtStart(".").toLowerCase(); auto kind=kindFromExtension(ext);
 if(kind==LearningMaterialKind::Unknown){error="Unsupported file type.";return false;}
 if(chosen.isNotEmpty()) {
  bool categoryExists=false;
  for(const auto& category:categoryItems) if(category.id==chosen) categoryExists=true;
  if(!categoryExists){error="Selected category does not exist.";return false;}
 }
 out.id=makeId(); auto dst=materialDirectory.getChildFile(out.id+"_"+safeName(src.getFileName()));
 if(!src.copyFileTo(dst)){error="Could not copy material into managed library.";return false;}
 out.path=dst.getFullPathName();out.fileName=src.getFileName();out.extension=ext;out.kind=kind;out.fileSize=dst.getSize();
 out.checksum=juce::SHA256(dst).toHexString();out.suggestedCategoryId=categoryFor(ext,out.fileName);
 out.categoryId=chosen.isNotEmpty()?chosen:out.suggestedCategoryId;out.categoryConfirmed=chosen.isNotEmpty();
 out.contentKind=kindName(kind);out.state=out.categoryConfirmed?LearningReviewState::AwaitingResearch:LearningReviewState::Classified;
 for(const auto& existing:materialItems) if(existing.checksum==out.checksum) {
  dst.deleteFile(); error="This exact material is already in the Music Vidya library."; return false;
 }
 materialItems.add(out);
 if(!saveState(error)){materialItems.removeLast();dst.deleteFile();return false;}
 return true;
}
bool MusicVidyaLearningSystem::createCategory(const juce::String& label,LearningCategory& out,juce::String& error) {
 auto s=label.trim();if(s.isEmpty()||s.length()>80){error="Category name must be 1–80 characters.";return false;}
 for(const auto& c:categoryItems)if(c.label.equalsIgnoreCase(s)){error="Category already exists.";return false;}
 out={makeId(),s,true};categoryItems.add(out);
 if(!saveState(error)){categoryItems.removeLast();out={};return false;}
 return true;
}
bool MusicVidyaLearningSystem::setCategory(const juce::String& mid,const juce::String& cid,bool confirmed,juce::String& error) {
 int i=materialIndex(mid);if(i<0){error="Material not found.";return false;}bool found=false;
 for(const auto& c:categoryItems)if(c.id==cid)found=true;if(!found){error="Category not found.";return false;}
 auto& m=materialItems.getReference(i);
 const auto previous=m;
 const auto previousPresets=presetItems;
 const auto previousActiveId=activeResearchId;
 const bool categoryChanged = m.categoryId != cid || m.categoryConfirmed != confirmed;
 m.categoryId=cid;m.categoryConfirmed=confirmed;
 if(categoryChanged)
 {
  // Reclassification invalidates an in-flight research claim as well as its
  // previous result. The worker may finish, but the UI's active-claim check
  // will reject that stale report instead of attaching it to the new category.
  if (activeResearchId == mid) activeResearchId.clear();
  m.deepResearchComplete=false;
  for(auto& proposal:presetItems)
   if(proposal.sourceMaterialIds.contains(mid))
   {
    proposal.validatedByBoss2=false;
    proposal.approvedByUser=false;
   }
 }
 m.state=!confirmed?LearningReviewState::Classified
     :(m.deepResearchComplete?LearningReviewState::Researched:LearningReviewState::AwaitingResearch);
 if(!saveState(error)){m=previous;presetItems=previousPresets;activeResearchId=previousActiveId;return false;}
 return true;
}
bool MusicVidyaLearningSystem::setResearchEnabled(bool on, juce::String& error){
 const auto previousState=queueState;
 const auto previousActiveId=activeResearchId;
 queueState=on?ResearchQueueState::Running:ResearchQueueState::Off;
 if(!on) activeResearchId.clear();
 if(!saveState(error)){
  queueState=previousState;
  activeResearchId=previousActiveId;
  return false;
 }
 return true;
}
ResearchQueueState MusicVidyaLearningSystem::researchState()const{return queueState;}
bool MusicVidyaLearningSystem::isActiveResearchItem(const juce::String& id)const{return queueState==ResearchQueueState::Running && activeResearchId==id;}
juce::StringArray MusicVidyaLearningSystem::pendingResearchIds()const {juce::StringArray a;for(const auto& m:materialItems)if(m.categoryConfirmed&&!m.deepResearchComplete&&(m.state==LearningReviewState::AwaitingResearch||m.state==LearningReviewState::Classified))a.add(m.id);return a;}
bool MusicVidyaLearningSystem::claimNextResearchItem(LearningMaterial& out) {
 if(queueState!=ResearchQueueState::Running||activeResearchId.isNotEmpty())return false;
 for(auto& m:materialItems) if(m.categoryConfirmed&&!m.deepResearchComplete
     &&(m.state==LearningReviewState::AwaitingResearch||m.state==LearningReviewState::Classified)) {
  const juce::File source(m.path);
  if(!source.existsAsFile() || source.getSize()!=m.fileSize
      || juce::SHA256(source).toHexString()!=m.checksum) {
   m.state=LearningReviewState::Rejected;
   const auto reason="Research blocked: managed source is missing or its size/SHA-256 no longer matches the ingest record.";
   reportsDirectory.getChildFile(m.id+".error.txt").replaceWithText(reason);
   juce::String persistenceError; saveState(persistenceError);
   continue;
  }
  activeResearchId=m.id; out=m; juce::String error;
  if(!saveState(error)){activeResearchId.clear();return false;}
  return true;
 }
 return false;
}
bool MusicVidyaLearningSystem::completeResearch(const juce::String& id,const juce::String& report,juce::String& error) {
 const int i=materialIndex(id);
 if(i<0||activeResearchId!=id){error="Completion does not match active queue item.";return false;}
 if(report.trim().isEmpty()||report.length()>100000){error="Research report must contain 1–100000 characters.";return false;}

 const auto reportFile=reportsDirectory.getChildFile(id+".txt");
 const bool previousReportExists=reportFile.existsAsFile();
 const auto previousReport=previousReportExists?reportFile.loadFileAsString():juce::String();
 if(!reportFile.replaceWithText(report)){error="Could not save research report.";return false;}

 auto& material=materialItems.getReference(i);
 const auto previousMaterial=material;
 const auto previousActiveId=activeResearchId;
 material.deepResearchComplete=true;
 material.state=LearningReviewState::Researched;
 activeResearchId.clear();
 if(!saveState(error))
 {
  material=previousMaterial;
  activeResearchId=previousActiveId;
  if(previousReportExists) reportFile.replaceWithText(previousReport);
  else reportFile.deleteFile();
  return false;
 }
 return true;
}
bool MusicVidyaLearningSystem::failResearch(const juce::String& id,const juce::String& why,juce::String& error) {
 if(materialIndex(id)<0||activeResearchId!=id){error="Failure does not match active queue item.";return false;}
 if(why.trim().isEmpty()||why.length()>100000){error="Failure reason must contain 1–100000 characters.";return false;}
 const auto reportFile=reportsDirectory.getChildFile(id+".error.txt");
 const bool previousReportExists=reportFile.existsAsFile();
 const auto previousReport=previousReportExists?reportFile.loadFileAsString():juce::String();
 if(!reportFile.replaceWithText(why)){error="Could not persist the research failure report.";return false;}
 const auto previousActiveId=activeResearchId;
 const auto previousQueueState=queueState;
 activeResearchId.clear();
 queueState=ResearchQueueState::Paused;
 if(!saveState(error))
 {
  activeResearchId=previousActiveId;
  queueState=previousQueueState;
  if(previousReportExists) reportFile.replaceWithText(previousReport);
  else reportFile.deleteFile();
  return false;
 }
 return true;
}
bool MusicVidyaLearningSystem::submitPresetProposal(const PresetProposal& p,juce::String& error) {
 if(p.name.trim().isEmpty()||p.sourceMaterialIds.isEmpty()){error="Preset requires a name and source material IDs.";return false;}
 bool categoryExists=false;
 for(const auto& category:categoryItems) if(category.id==p.categoryId) categoryExists=true;
 if(!categoryExists){error="Preset category does not exist.";return false;}
 for(const auto& sourceId:p.sourceMaterialIds) {
  const int index=materialIndex(sourceId);
  if(index<0 || !materialItems.getReference(index).deepResearchComplete) {
   error="Every preset source must exist and have completed research.";return false;
  }
 }
 auto copy=p;if(copy.id.isEmpty())copy.id=makeId();copy.validatedByBoss2=false;copy.approvedByUser=false;presetItems.add(copy);
 if(!saveState(error)){presetItems.removeLast();return false;} return true;
}
bool MusicVidyaLearningSystem::validatePresetProposal(const juce::String& id,bool ok,juce::String& review,juce::String& error) {
 int i=proposalIndex(id);if(i<0){error="Proposal not found.";return false;}
 const auto& proposal=presetItems.getReference(i);
 if(ok) for(const auto& sourceId:proposal.sourceMaterialIds) {
  const int sourceIndex=materialIndex(sourceId);
  if(sourceIndex<0 || !materialItems.getReference(sourceIndex).deepResearchComplete) {
   error="BOSS-2 cannot validate a proposal with missing or unresearched evidence.";return false;
  }
 }
 const bool previousValidated=presetItems.getReference(i).validatedByBoss2;
 const bool previousApproved=presetItems.getReference(i).approvedByUser;
 presetItems.getReference(i).validatedByBoss2=ok;
 if(!ok) presetItems.getReference(i).approvedByUser=false;
 if(!saveState(error))
 {
  presetItems.getReference(i).validatedByBoss2=previousValidated;
  presetItems.getReference(i).approvedByUser=previousApproved;
  return false;
 }
 review=ok?"BOSS-2 validated; awaiting user approval.":"BOSS-2 rejected; revise evidence.";
 return true;
}
bool MusicVidyaLearningSystem::approvePresetProposal(const juce::String& id,bool ok,juce::String& error) {
 int i=proposalIndex(id);if(i<0||!presetItems.getReference(i).validatedByBoss2){error="Only BOSS-2 validated proposals can be approved.";return false;}
 const bool previous=presetItems.getReference(i).approvedByUser;
 presetItems.getReference(i).approvedByUser=ok;
 if(!saveState(error)){presetItems.getReference(i).approvedByUser=previous;return false;}
 return true;
}
int MusicVidyaLearningSystem::materialIndex(const juce::String& id)const{for(int i=0;i<materialItems.size();++i)if(materialItems.getReference(i).id==id)return i;return -1;}
int MusicVidyaLearningSystem::proposalIndex(const juce::String& id)const{for(int i=0;i<presetItems.size();++i)if(presetItems.getReference(i).id==id)return i;return -1;}
bool MusicVidyaLearningSystem::saveState(juce::String& error)const {
 auto* o=new juce::DynamicObject();o->setProperty("schemaVersion",1);o->setProperty("queueState",queueName(queueState));o->setProperty("activeResearchId",activeResearchId);
 juce::Array<juce::var> cats,mats,props;
 for(const auto& c:categoryItems){auto* x=new juce::DynamicObject();x->setProperty("id",c.id);x->setProperty("label",c.label);x->setProperty("userDefined",c.userDefined);cats.add(juce::var(x));}
 for(const auto& m:materialItems){auto* x=new juce::DynamicObject();x->setProperty("id",m.id);x->setProperty("path",m.path);x->setProperty("fileName",m.fileName);x->setProperty("extension",m.extension);x->setProperty("categoryId",m.categoryId);x->setProperty("suggestedCategoryId",m.suggestedCategoryId);x->setProperty("checksum",m.checksum);x->setProperty("kind",kindName(m.kind));x->setProperty("state",reviewStateName(m.state));x->setProperty("categoryConfirmed",m.categoryConfirmed);x->setProperty("deepResearchComplete",m.deepResearchComplete);x->setProperty("fileSize",(double)m.fileSize);x->setProperty("language",m.language);x->setProperty("contentKind",m.contentKind);x->setProperty("durationSeconds",m.durationSeconds);juce::Array<juce::var> tags;for(const auto& tag:m.tags)tags.add(tag);x->setProperty("tags",tags);mats.add(juce::var(x));}
 for(const auto& p:presetItems){auto* x=new juce::DynamicObject();x->setProperty("id",p.id);x->setProperty("name",p.name);x->setProperty("categoryId",p.categoryId);x->setProperty("summary",p.summary);x->setProperty("validatedByBoss2",p.validatedByBoss2);x->setProperty("approvedByUser",p.approvedByUser);juce::Array<juce::var> ids;for(const auto& id:p.sourceMaterialIds)ids.add(id);x->setProperty("sourceMaterialIds",ids);props.add(juce::var(x));}
 o->setProperty("categories",cats);o->setProperty("materials",mats);o->setProperty("presets",props);
 if(!stateFile.replaceWithText(juce::JSON::toString(juce::var(o),true))){error="Could not persist learning state.";return false;}return true;
}
bool MusicVidyaLearningSystem::loadState(juce::String& error) {
 auto parsed=juce::JSON::parse(stateFile.loadFileAsString());auto* o=parsed.getDynamicObject();
 if(!o||(int)o->getProperty("schemaVersion")!=1){error="Invalid learning state schema.";return false;}
 auto ca=o->getProperty("categories");if(auto* a=ca.getArray()){categoryItems.clear();for(const auto& v:*a)if(auto* x=v.getDynamicObject())categoryItems.add({x->getProperty("id").toString(),x->getProperty("label").toString(),(bool)x->getProperty("userDefined")});}
 auto ma=o->getProperty("materials");if(auto* a=ma.getArray()){materialItems.clear();for(const auto& v:*a)if(auto* x=v.getDynamicObject()){LearningMaterial m;m.id=x->getProperty("id").toString();m.path=x->getProperty("path").toString();m.fileName=x->getProperty("fileName").toString();m.extension=x->getProperty("extension").toString();m.categoryId=x->getProperty("categoryId").toString();m.suggestedCategoryId=x->getProperty("suggestedCategoryId").toString();m.checksum=x->getProperty("checksum").toString();m.categoryConfirmed=(bool)x->getProperty("categoryConfirmed");m.deepResearchComplete=(bool)x->getProperty("deepResearchComplete");m.fileSize=(juce::int64)(double)x->getProperty("fileSize");m.kind=kindFromExtension(m.extension);m.language=x->getProperty("language").toString();m.contentKind=x->getProperty("contentKind").toString();m.durationSeconds=(double)x->getProperty("durationSeconds");auto tagValues=x->getProperty("tags");if(auto* tags=tagValues.getArray())for(const auto& tag:*tags)m.tags.add(tag.toString());m.state=parseReviewState(x->getProperty("state").toString(),m.categoryConfirmed,m.deepResearchComplete);materialItems.add(m);}}
 auto pr=o->getProperty("presets");if(auto* a=pr.getArray()){presetItems.clear();for(const auto& v:*a)if(auto* x=v.getDynamicObject()){PresetProposal p;p.id=x->getProperty("id").toString();p.name=x->getProperty("name").toString();p.categoryId=x->getProperty("categoryId").toString();p.summary=x->getProperty("summary").toString();p.validatedByBoss2=(bool)x->getProperty("validatedByBoss2");p.approvedByUser=(bool)x->getProperty("approvedByUser");auto ids=x->getProperty("sourceMaterialIds");if(auto* ia=ids.getArray())for(const auto& id:*ia)p.sourceMaterialIds.add(id.toString());presetItems.add(p);}}
 auto q=o->getProperty("queueState").toString();queueState=q=="running"?ResearchQueueState::Paused:(q=="paused"?ResearchQueueState::Paused:ResearchQueueState::Off);activeResearchId.clear();return true;
}
}
