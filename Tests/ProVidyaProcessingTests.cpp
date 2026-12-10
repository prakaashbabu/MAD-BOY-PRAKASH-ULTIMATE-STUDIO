#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ProcessingEngine.h"
#include <atomic>
#include <chrono>
#include <thread>
class ProVidyaProcessingTests final : public juce::UnitTest {
public:
 ProVidyaProcessingTests() : UnitTest("PRO VIDYA Processing Engine", "Office-BOSS3") {}
 void runTest() override {
  using namespace mbp::office;
  beginTest("Rejects incomplete processing jobs");
  Boss3HardwareProfile profile; profile.logicalCpuCores=2;profile.recommendedCpuWorkers=1;
  Boss3SpeedController speed;speed.configure(profile,0);
  Boss3ProcessingEngine engine(speed);juce::String error;
  Boss3ProcessingJob invalid;expect(!engine.submit(invalid,error));
  beginTest("Processes bounded segments and persists a resumable checkpoint");
  const auto checkpoint=juce::File::createTempFile(".json");
  std::atomic<int> completed{0};
  Boss3ProcessingJob job;job.jobId="unit-test-job";job.segmentCount=4;job.checkpointFile=checkpoint;
  job.processSegment=[&completed](int,juce::String&){++completed;return true;};
  expect(engine.submit(job,error));
  for(int i=0;i<500 && completed.load()<4;++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  const auto state=engine.status(job.jobId);
  expectEquals(state.completedSegments,4);expect(state.complete);expect(checkpoint.existsAsFile());
  const auto parsed=juce::JSON::parse(checkpoint.loadFileAsString());expect(parsed.getDynamicObject()!=nullptr);
  checkpoint.deleteFile();engine.stop();
 }
};
static ProVidyaProcessingTests proVidyaProcessingTests;
