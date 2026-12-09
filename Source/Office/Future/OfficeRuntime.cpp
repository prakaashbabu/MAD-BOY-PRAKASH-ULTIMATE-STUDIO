#include "OfficeRuntime.h"
namespace mbp::office {
OfficeRuntime::OfficeRuntime(juce::File assistantRoot,juce::File persistenceFile)
 :intelligentCore(office),workers(office,assistantRoot),store(std::move(persistenceFile)),projectFiles(assistantRoot)
{
 restoreOfficeSnapshot();
 intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& d){auto*e=new juce::DynamicObject();e->setProperty("sequence",static_cast<juce::int64>(d.sequence));e->setProperty("timestamp",d.timestamp);e->setProperty("taskId",d.taskId);e->setProperty("actor",static_cast<int>(d.actor));e->setProperty("event",static_cast<int>(d.event));e->setProperty("note",d.note);store.appendEvent(juce::var(e));saveOfficeSnapshot();});
}
int OfficeRuntime::tick(){const auto n=workers.tick();intelligentCore.collectReports();return n;}
juce::String OfficeRuntime::workflowReport()const{return Boss2WorkflowDashboard::buildReport(intelligentCore)+"\n\n"+musicKnowledge.buildReport();}
bool OfficeRuntime::exportCompositionMidi(const CompositionBrief&b,const juce::File&f,const Boss1MidiComposer::Options&o,juce::String*e)const{return Boss1MidiComposer::exportMidi(b,f,o,e);}
bool OfficeRuntime::saveOfficeSnapshot(){auto*root=new juce::DynamicObject();juce::Array<juce::var>tasks,decisions;
 for(const auto&t:intelligentCore.tasks()){auto*v=new juce::DynamicObject();v->setProperty("taskId",t.taskId);v->setProperty("assignee",static_cast<int>(t.assignee));v->setProperty("title",t.title);v->setProperty("instructions",t.instructions);v->setProperty("prerequisiteTaskId",t.prerequisiteTaskId);v->setProperty("status",static_cast<int>(t.status));v->setProperty("priority",static_cast<int>(t.priority));v->setProperty("latestReport",t.latestReport);v->setProperty("latestStatusUpdate",t.latestStatusUpdate);v->setProperty("reviewNote",t.reviewNote);v->setProperty("failureReason",t.failureReason);tasks.add(juce::var(v));}
 for(const auto&d:intelligentCore.decisionLog()){auto*v=new juce::DynamicObject();v->setProperty("sequence",static_cast<juce::int64>(d.sequence));v->setProperty("timestamp",d.timestamp);v->setProperty("taskId",d.taskId);v->setProperty("actor",static_cast<int>(d.actor));v->setProperty("event",static_cast<int>(d.event));v->setProperty("note",d.note);decisions.add(juce::var(v));}
 root->setProperty("schemaVersion",1);root->setProperty("savedAt",juce::Time::getCurrentTime().toISO8601(true));root->setProperty("tasks",tasks);root->setProperty("decisions",decisions);return store.saveSnapshot(juce::var(root));}
bool OfficeRuntime::restoreOfficeSnapshot(){if(!store.isReady())return false;const auto s=store.loadSnapshot();if(s.isVoid())return true;return intelligentCore.restoreFromSnapshot(s);}
bool OfficeRuntime::isPersistenceReady()const{return store.isReady();}
}
