#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"
#include "../Source/Office/Future/ChamberAssistantService.h"
class OfficeWorkflowTests final:public juce::UnitTest {
public:
 OfficeWorkflowTests():UnitTest("Office Phase 1-4 Workflow","Office"){}
 void runTest() override {
  using namespace mbp::office;
  beginTest("All workers process delegated tasks and report to BOSS-2");
  const auto base=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MBP_OfficeWorkflowTests");
  base.deleteRecursively();const auto root=base.getChildFile("assistant");expect(root.createDirectory().wasOk());
  const auto persistence=base.getChildFile("office-events.jsonl");
  const auto note=root.getChildFile("welcome.txt");expect(note.replaceWithText("Chamber assistant test file."));
  juce::String cTask,rTask,aTask;
  {
   OfficeRuntime runtime(root,persistence);expect(runtime.isPersistenceReady());
   cTask=runtime.boss2().delegateTask(MemberId::Boss1Composer,"Arrange Sambalpuri song","Create a Sambalpuri folk arrangement at 108 BPM, key D minor, meter 4/4.");
   rTask=runtime.boss2().delegateTask(MemberId::Boss3Research,"Verify engine design","Check whether the audio callback performs file I/O. Verify thread-safety claims.");
   aTask=runtime.boss2().delegateTask(MemberId::ChamberAssistant,"Inspect assistant folder","LIST");
   expect(cTask.isNotEmpty()&&rTask.isNotEmpty()&&aTask.isNotEmpty());expectEquals(runtime.tick(),3);
   expectEquals(static_cast<int>(runtime.boss2().taskCountByStatus(TaskStatus::AwaitingReview)),3);
   expect(runtime.boss2().findTask(cTask)->latestReport.contains("108 BPM"));
   expect(runtime.boss2().findTask(rTask)->latestReport.contains("NOT VERIFIED"));
   expect(runtime.boss2().findTask(aTask)->latestReport.contains("welcome.txt"));
   expect(runtime.persistence().loadEvents().size()>=6);expect(runtime.saveOfficeSnapshot());
  }
  beginTest("Runtime restores task and decision history automatically");
  {
   OfficeRuntime restored(root,persistence);expectEquals(static_cast<int>(restored.boss2().taskCount()),3);
   expect(restored.boss2().findTask(cTask)!=nullptr);expect(restored.boss2().findTask(rTask)!=nullptr);
   expect(restored.boss2().findTask(aTask)!=nullptr);expect(restored.boss2().decisionCount()>=6);
   const auto next=restored.boss2().delegateTask(MemberId::Boss1Composer,"Follow-up arrangement","Prepare an alternate chorus.");
   expect(next.isNotEmpty());expect(restored.boss2().findDecision(restored.boss2().decisionCount())!=nullptr);
  }
  beginTest("Chamber Assistant rejects parent traversal");
  {
   OfficeCore office;ChamberAssistantService assistant(office,root);
   expect(office.send(MemberId::Boss2IntelligentCore,MemberId::ChamberAssistant,MessageKind::Command,"Escape attempt","READ:../outside.txt","escape-test"));
   expectEquals(assistant.processPendingCommands(),1);OfficeMessage report;expect(office.tryReceive(MemberId::Boss2IntelligentCore,report));
   expect(report.payload.contains("Rejected"));
  }
  base.deleteRecursively();
 }
};
static OfficeWorkflowTests officeWorkflowTests;
