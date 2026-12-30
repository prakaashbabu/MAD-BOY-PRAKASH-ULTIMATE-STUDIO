#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ModelIntelligenceManager.h"
#include "../Source/Office/Future/Boss3Core.h"
#include "../Source/Office/Future/Boss3Core.h"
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
  beginTest("Model registry round-trips active weights only with an existing file and reviewed license");
  auto weightsFile = dir.getChildFile("valid-weights.bin");
  expect(weightsFile.replaceWithText("verified local model weights"));
  Boss3ModelDescriptor active;
  active.modelId = "verified-local";
  active.family = "test";
  active.purpose = "registry integrity";
  active.licenseId = "approved-license";
  active.weightsPath = weightsFile.getFullPathName();
  active.expectedMemoryMegabytes = 128;
  active.state = Boss3ModelState::AvailableLocally;
  active.enabled = true;
  Boss3ModelRegistry sourceRegistry;
  expect(sourceRegistry.registerModel(active, report), report);
  auto registryFile = dir.getChildFile("model-registry.json");
  expect(sourceRegistry.save(registryFile, report), report);
  Boss3ModelRegistry restoredRegistry;
  expect(restoredRegistry.load(registryFile, report), report);
  const auto* restored = restoredRegistry.find("verified-local");
  expect(restored != nullptr);
  if (restored != nullptr) {
   expect(restored->enabled);
   expect(restored->state == Boss3ModelState::AvailableLocally);
   expectEquals(restored->licenseId, juce::String("approved-license"));
  }

  beginTest("Model registry rejects duplicate IDs instead of silently overwriting entries");
  auto duplicateRegistry = dir.getChildFile("duplicate-registry.json");
  duplicateRegistry.replaceWithText(
   "{\"schemaVersion\":1,\"models\":["
   "{\"modelId\":\"same\",\"family\":\"test\",\"purpose\":\"one\",\"state\":\"catalog-only\",\"enabled\":false},"
   "{\"modelId\":\"SAME\",\"family\":\"test\",\"purpose\":\"two\",\"state\":\"catalog-only\",\"enabled\":false}]}");
  Boss3ModelRegistry duplicateTarget;
  expect(!duplicateTarget.load(duplicateRegistry, report));
  expect(report.containsIgnoreCase("duplicate model ID"));

  beginTest("Model registry cannot restore an enabled model with missing weights or unreviewed license");
  auto unsafeRegistry = dir.getChildFile("unsafe-registry.json");
  unsafeRegistry.replaceWithText(
   "{\"schemaVersion\":1,\"models\":["
   "{\"modelId\":\"unsafe\",\"family\":\"test\",\"purpose\":\"invalid activation\","
   "\"licenseId\":\"\",\"weightsPath\":\"missing.bin\",\"state\":\"available-locally\",\"enabled\":true}]}");
  Boss3ModelRegistry unsafeTarget;
  expect(!unsafeTarget.load(unsafeRegistry, report));
  expect(report.containsIgnoreCase("reviewed license"));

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

  beginTest("Selected local Whisper model path persists across BOSS-3 restarts");
  const auto settingsRoot = dir.getChildFile("boss3-settings-persistence");
  Boss3Core settingsCore(settingsRoot);
  expect(settingsCore.initialise(report), report);
  auto selectedSettings = settingsCore.config();
  const auto selectedModelPath = dir.getChildFile("local-whisper-model.bin").getFullPathName();
  selectedSettings.whisperModelPath = selectedModelPath;
  expect(settingsCore.updateConfig(selectedSettings, report), report);
  Boss3Core restoredSettings(settingsRoot);
  expect(restoredSettings.initialise(report), report);
  expectEquals(restoredSettings.config().whisperModelPath, selectedModelPath);

  beginTest("Boss3Core persists a verified model registry across restarts");
  auto persistentWeights = dir.getChildFile("persistent-model.bin");
  expect(persistentWeights.replaceWithText("persisted model weights"));
  Boss3ModelDescriptor persistentModel;
  persistentModel.modelId = "persisted-model";
  persistentModel.family = "test";
  persistentModel.purpose = "core registry persistence";
  persistentModel.licenseId = "reviewed-local-license";
  persistentModel.weightsPath = persistentWeights.getFullPathName();
  persistentModel.expectedMemoryMegabytes = 32;
  persistentModel.state = Boss3ModelState::AvailableLocally;
  persistentModel.enabled = true;
  expect(settingsCore.models().registerModel(persistentModel, report), report);
  expect(settingsCore.persistModels(report), report);
  Boss3Core registryRestart(settingsRoot);
  expect(registryRestart.initialise(report), report);
  const auto* persisted = registryRestart.models().find("persisted-model");
  expect(persisted != nullptr);
  if (persisted != nullptr)
  {
   expect(persisted->enabled);
   expectEquals(persisted->licenseId, juce::String("reviewed-local-license"));
  }

  dir.deleteRecursively();
 }
};
static Boss3ModelManagerTests boss3ModelManagerTests;
