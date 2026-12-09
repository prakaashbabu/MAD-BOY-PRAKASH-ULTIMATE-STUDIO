#include "Boss2WorkflowDashboard.h"
namespace mbp::office {
juce::String Boss2WorkflowDashboard::buildReport(const Boss2IntelligentCore& c){
 juce::String s="BOSS-2 WORKFLOW DASHBOARD\nTotal tasks: "+juce::String(static_cast<int>(c.taskCount()))+"\n";
 const TaskStatus states[]={TaskStatus::Dispatched,TaskStatus::Blocked,TaskStatus::AwaitingReview,TaskStatus::Approved,TaskStatus::NeedsRevision,TaskStatus::Failed,TaskStatus::Cancelled};
 const char* labels[]={"In progress","Blocked","Awaiting review","Approved","Needs revision","Failed","Cancelled"};
 for(int i=0;i<7;++i)s<<labels[i]<<": "<<juce::String(static_cast<int>(c.taskCountByStatus(states[i])))<<"\n";
 const auto* next=c.nextTaskForAttention();s<<"\nNEXT ATTENTION: ";
 if(!next)s<<"No active task.\n";else s<<next->title<<" | "<<next->taskId<<" | priority "<<juce::String(static_cast<int>(next->priority))<<"\n";
 s<<"\nWORKLOAD\nBOSS-1: "<<juce::String(static_cast<int>(c.taskCountForMember(MemberId::Boss1Composer)))
 <<"\nBOSS-3: "<<juce::String(static_cast<int>(c.taskCountForMember(MemberId::Boss3Research)))
 <<"\nChamber: "<<juce::String(static_cast<int>(c.taskCountForMember(MemberId::ChamberAssistant)))
 <<"\nRead-only report; no task state is modified.\n";return s;
}
}