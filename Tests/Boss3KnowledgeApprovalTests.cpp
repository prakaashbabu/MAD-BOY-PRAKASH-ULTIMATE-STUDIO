#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3MusicKnowledgeMemory.h"
class Boss3KnowledgeApprovalTests final:public juce::UnitTest {
public:
 Boss3KnowledgeApprovalTests():UnitTest("BOSS-3 Knowledge Approval","Office-BOSS3"){}
 void runTest() override {
  using namespace mbp::office;
  auto root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MBP_Boss3KnowledgeApprovalTest");
  root.deleteRecursively();expect(root.createDirectory().wasOk());
  Boss3MusicKnowledgeMemory memory(root);juce::String report;
  Boss3KnowledgeFact fact;fact.factId="fact-approval-1";fact.topic="tala";
  fact.content="Reviewed rhythmic reference";fact.sourceHash="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  fact.method="reviewed-profile";fact.evidenceScore=0.91;
  expect(memory.addFact(fact,report));
  auto rows=memory.search("tala");expectEquals(rows.size(),1);expect(!rows.getReference(0).boss2Approved);
  expect(!memory.approveFact(fact.factId,{},"note","research-task-1",report));
  expect(!memory.approveFact(fact.factId,"BOSS-2-reviewer","note",{},report));
  expect(memory.approveFact(fact.factId,"BOSS-2-reviewer","Source and method reviewed.","research-task-1",report));
  rows=memory.search("tala");expect(rows.getReference(0).boss2Approved);
  expectEquals(rows.getReference(0).approvedBy,juce::String("BOSS-2-reviewer"));
  expectEquals(rows.getReference(0).approvalTaskId,juce::String("research-task-1"));
  expectEquals(rows.getReference(0).approvalNote,juce::String("Source and method reviewed."));
  const auto snapshot=root.getChildFile("snapshot.json");
  expect(memory.exportSnapshot(snapshot,report));
  auto otherRoot=root.getChildFile("restored");expect(otherRoot.createDirectory().wasOk());
  Boss3MusicKnowledgeMemory restored(otherRoot);
  expect(restored.importSnapshot(snapshot,report));
  rows=restored.search("tala");expectEquals(rows.size(),1);
  expect(rows.getReference(0).boss2Approved);
  root.deleteRecursively();
 }
};
static Boss3KnowledgeApprovalTests boss3KnowledgeApprovalTests;
