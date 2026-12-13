#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ModelIntelligenceManager.h"
class Boss3ModelManagerTests final : public juce::UnitTest {
public:
 Boss3ModelManagerTests():UnitTest("PRO VIDYA Model Intelligence Manager","Office-BOSS3"){}
 void runTest() override {
  using namespace mbp::office;
  beginTest("Rejects unsafe or incomplete package manifests");
  Boss3ModelPackageInfo info; juce::String report;
  auto dir=juce::File::getSpecialLocation(juce::File::tempDirectory)
   .getChildFile("MBP-ModelManager-"+juce::Uuid().toString().removeCharacters("{}-"));
  dir.createDirectory();
  auto manifest=dir.getChildFile("model.json");
  manifest.replaceWithText("{\"schemaVersion\":1,\"modelId\":\"bad\",\"weightsPath\":\"../escape.bin\"}");
  expect(!Boss3ModelIntelligenceManager::inspectPackageManifest(manifest,info,report));
  manifest.replaceWithText("{\"schemaVersion\":1,\"modelId\":\"bad\",\"weightsPath\":\"weights/..\"}");
  expect(!Boss3ModelIntelligenceManager::inspectPackageManifest(manifest,info,report));
  manifest.replaceWithText("{\"schemaVersion\":1,\"modelId\":\"bad\",\"weightsPath\":\"weights/./model.bin\"}");
  expect(!Boss3ModelIntelligenceManager::inspectPackageManifest(manifest,info,report));
  beginTest("Catalog reports offline/no-runtime limits without claiming inference");
  Boss3ModelRegistry registry; registry.addRecommendedCatalog();
  Boss3HardwareProfile hardware;
  const auto summary=Boss3ModelIntelligenceManager::catalogSummary(registry,hardware);
  expect(summary.contains("No model inference runtime"));
  expect(summary.contains("Network downloads: disabled"));
  Boss3ModelPackageInfo p; p.runtime="ONNX Runtime"; p.gpuCapable=true;
  expect(Boss3ModelIntelligenceManager::compatibilitySummary(p,hardware).contains("CPU fallback only"));
  beginTest("Activation requires an explicit BOSS-2 reviewed license ID");
  juce::StringArray approved;
  expect(!Boss3ModelIntelligenceManager::activateVerifiedLocalPackage(p,approved,hardware,registry,report));
  beginTest("Activation rechecks weight integrity after manifest inspection");
  auto weights = dir.getChildFile("weights.bin");
  expect(weights.replaceWithText("tampered model weights"));
  p.modelId = "tamper-check";
  p.family = "test";
  p.purpose = "integrity test";
  p.licenseId = "approved-license";
  p.weightsPath = weights.getFullPathName();
  p.weightsBytes = weights.getSize();
  p.weightsSha256 = "0000000000000000000000000000000000000000000000000000000000000000";
  approved.add("approved-license");
  expect(!Boss3ModelIntelligenceManager::activateVerifiedLocalPackage(p,approved,hardware,registry,report));
  expect(report.contains("SHA-256"));
  dir.deleteRecursively();
 }
};
static Boss3ModelManagerTests boss3ModelManagerTests;
