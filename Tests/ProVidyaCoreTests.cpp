#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3Core.h"
#include "../Source/Office/Future/OfflineEvidenceExtractionProvider.h"
class ProVidyaCoreTests final : public juce::UnitTest {
public:
 ProVidyaCoreTests() : UnitTest("PRO VIDYA Core Foundation", "Office-BOSS3") {}
 void runTest() override {
  using namespace mbp::office;
  beginTest("Model catalog registers the planned research families without enabling weights");
  Boss3ModelRegistry registry; registry.addRecommendedCatalog();
  expectEquals(registry.all().size(), 5);
  const auto* mert=registry.find("MERT"); expect(mert!=nullptr);
  if(mert!=nullptr){expect(!mert->enabled);expect(mert->state == Boss3ModelState::CatalogOnly);}
  beginTest("Model registry rejects incomplete metadata and unverified local weights");
  Boss3ModelDescriptor invalid; juce::String error; expect(!registry.registerModel(invalid,error));
  Boss3ModelDescriptor model; model.modelId="TestModel";model.family="Test";model.purpose="Test purpose";model.licenseId="Apache-2.0";
  expect(registry.registerModel(model,error));
  const auto temp=juce::File::createTempFile(".bin"); expect(temp.replaceWithText("placeholder weights"));
  expect(!registry.setLocalWeights("TestModel",temp,"",error));
  const auto* blocked=registry.find("TestModel"); expect(blocked!=nullptr);
  if(blocked!=nullptr){expect(!blocked->enabled);expect(blocked->state == Boss3ModelState::LicenseUnverified);}
  temp.deleteFile();
  beginTest("Speed controller respects CPU capacity and halves memory-heavy concurrency");
  Boss3HardwareProfile hardware;hardware.logicalCpuCores=8;hardware.recommendedCpuWorkers=7;
  Boss3SpeedController speed;speed.configure(hardware,0);
  expectEquals(speed.maximumWorkers(),7);expectEquals(speed.workerCountForTask(99,false),7);
  expectEquals(speed.workerCountForTask(99,true),3);
  speed.setBackendPreference(Boss3ComputeBackend::Gpu);expect(speed.selectedBackend() == Boss3ComputeBackend::Cpu);
  beginTest("Core configuration defaults to Ultra mode and an 85 percent evidence threshold");
  Boss3Config defaults; expect(defaults.researchMode == Boss3ResearchMode::Ultra); expectEquals(defaults.confidenceThreshold, 0.85);
  beginTest("Core configuration keeps the 400 MiB intake ceiling and offline-first network guard");
  Boss3Config config;config.stagingDirectory=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("pro-vidya-test-staging");
  expect(config.validate(error));config.maximumInputBytes=401LL*1024*1024;expect(!config.validate(error));
  config.maximumInputBytes=400LL*1024*1024;config.confidenceThreshold=1.01;expect(!config.validate(error));
  config.confidenceThreshold=0.85;config.allowNetworkModelDownloads=true;config.offlineFirst=true;expect(!config.validate(error));
  beginTest("Live settings update validates, persists and restores atomically");
  const auto updateRoot=juce::File::createTempFile("pro-vidya-update").getSiblingFile("pro-vidya-update-"+juce::Uuid().toString().removeCharacters("{}-"));
  Boss3Core live(updateRoot); expect(live.initialise(error));
  auto updated=live.config(); updated.researchMode=Boss3ResearchMode::Balanced;
  updated.confidenceThreshold=0.92; updated.maximumInputBytes=256LL*1024*1024;
  updated.maximumCpuWorkers=2; updated.offlineFirst=true; updated.allowNetworkModelDownloads=false;
  expect(live.updateConfig(updated,error));
  expectEquals(live.config().confidenceThreshold,0.92);
  expectEquals(live.config().maximumInputBytes,256LL*1024*1024);
  expect(live.config().researchMode==Boss3ResearchMode::Balanced);
  auto invalidUpdate=live.config(); invalidUpdate.confidenceThreshold=0.2;
  expect(!live.updateConfig(invalidUpdate,error));
  expectEquals(live.config().confidenceThreshold,0.92);
  Boss3Core liveRestored(updateRoot); expect(liveRestored.initialise(error));
  expectEquals(liveRestored.config().confidenceThreshold,0.92);
  expectEquals(liveRestored.config().maximumInputBytes,256LL*1024*1024);
  expect(liveRestored.config().researchMode==Boss3ResearchMode::Balanced);
  updateRoot.deleteRecursively();

  beginTest("PRO VIDYA extraction failures clear stale result metadata");
  OfflineEvidenceExtractionProvider extractor;
  const auto wrongType = juce::File::createTempFile(".txt");
  expect(wrongType.replaceWithText("not a PDF"));
  juce::String extractedText = "stale text", extractionProvider = "stale provider";
  expect(!extractor.extractPdfText(wrongType, extractedText, extractionProvider));
  expect(extractedText.isEmpty());
  expect(extractionProvider.isEmpty());
  wrongType.deleteFile();
  const auto missingAudio = juce::File::getSpecialLocation(juce::File::tempDirectory)
      .getChildFile("mbp-missing-audio-" + juce::Uuid().toString() + ".wav");
  juce::String transcript = "stale transcript", language = "stale language", asrProvider = "stale provider";
  expect(!extractor.transcribeAudio(missingAudio, transcript, language, asrProvider));
  expect(transcript.isEmpty());
  expect(language.isEmpty());
  expect(asrProvider.isEmpty());

  beginTest("Core persists validated offline-first settings and restores them on restart");
  const auto dataRoot=juce::File::createTempFile("pro-vidya-core").getSiblingFile("pro-vidya-core-"+juce::Uuid().toString().removeCharacters("{}-"));
  Boss3Core first(dataRoot); first.config().maximumCpuWorkers=2; first.config().minimumFreeWorkers=1;
  first.config().offlineFirst=true; first.config().gpuRequested=true;
  expect(first.initialise(error));
  expect(dataRoot.getChildFile("boss3-settings.json").existsAsFile());
  Boss3Core restored(dataRoot); expect(restored.initialise(error));
  expectEquals(restored.config().maximumCpuWorkers,2);
  expect(restored.config().offlineFirst); expect(restored.config().gpuRequested);
  expect(restored.config().researchMode == Boss3ResearchMode::Ultra); expectEquals(restored.config().confidenceThreshold, 0.85);
  expectEquals(restored.config().stagingDirectory.getFullPathName(),dataRoot.getChildFile("Staging").getFullPathName());
  dataRoot.deleteRecursively();
 }
};
static ProVidyaCoreTests proVidyaCoreTests;
