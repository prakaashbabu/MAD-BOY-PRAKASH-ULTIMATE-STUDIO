#include "OfficeRuntime.h"
namespace mbp::office {
OfficeRuntime::OfficeRuntime(juce::File assistantRoot,juce::File persistenceFile)
 :intelligentCore(office),workers(office,std::move(assistantRoot)),store(std::move(persistenceFile)) {
 restoreOfficeSnapshot();
 intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& d){
  auto* event=new juce::DynamicObject();
  event->setProperty("sequence",static_cast<juce::int64>(d.sequence));
  event->setProperty("timestamp",d.timestamp); event->setProperty("taskId",d.taskId);
  event->setProperty("actor",static_cast<int>(d.actor)); event->setProperty("event",static_cast<int>(d.event));
  event->setProperty("note",d.note); store.appendEvent(juce::var(event)); saveOfficeSnapshot();
 });
}
int OfficeRuntime::tick(){const auto done=workers.tick();intelligentCore.collectReports();return done;}
bool OfficeRuntime::saveOfficeSnapshot(){
 auto* root=new juce::DynamicObject(); juce::Array<juce::var> tasks,decisions;
 for(const auto& t:intelligentCore.tasks()){
  auto* v=new juce::DynamicObject(); v->setProperty("taskId",t.taskId);v->setProperty("assignee",static_cast<int>(t.assignee));
  v->setProperty("title",t.title);v->setProperty("instructions",t.instructions);v->setProperty("prerequisiteTaskId",t.prerequisiteTaskId);
  v->setProperty("status",static_cast<int>(t.status));v->setProperty("priority",static_cast<int>(t.priority));
  v->setProperty("latestReport",t.latestReport);v->setProperty("latestStatusUpdate",t.latestStatusUpdate);
  v->setProperty("reviewNote",t.reviewNote);v->setProperty("failureReason",t.failureReason);tasks.add(juce::var(v));
 }
 for(const auto& d:intelligentCore.decisionLog()){
  auto* v=new juce::DynamicObject();v->setProperty("sequence",static_cast<juce::int64>(d.sequence));
  v->setProperty("timestamp",d.timestamp);v->setProperty("taskId",d.taskId);v->setProperty("actor",static_cast<int>(d.actor));
  v->setProperty("event",static_cast<int>(d.event));v->setProperty("note",d.note);decisions.add(juce::var(v));
 }
 root->setProperty("schemaVersion",1);root->setProperty("savedAt",juce::Time::getCurrentTime().toISO8601(true));
 root->setProperty("tasks",tasks);root->setProperty("decisions",decisions);return store.saveSnapshot(juce::var(root));
}
bool OfficeRuntime::restoreOfficeSnapshot(){if(!store.isReady())return false;const auto snapshot=store.loadSnapshot();if(snapshot.isVoid())return true;return intelligentCore.restoreFromSnapshot(snapshot);}
bool OfficeRuntime::isPersistenceReady() const{return store.isReady();}
}
