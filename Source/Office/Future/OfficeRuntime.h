#pragma once
#include "OfficeCoordinator.h"
#include "../../Core/ConfigService.h"
#include "OfficePersistenceStore.h"
#include "MusicVidyaKnowledgeBase.h"
#include "MusicVidyaLearningSystem.h"
#include "MusicVidyaCreativeLibrary.h"
#include "ResearchEvidenceLedger.h"
#include "../Boss2IntelligentCore.h"
namespace mbp::office {
class OfficeRuntime {
public:
 OfficeRuntime(juce::File assistantRoot, juce::File persistenceFile);
 OfficeCore& transport() noexcept { return office; }
 Boss2IntelligentCore& boss2() noexcept { return intelligentCore; }
 OfficeCoordinator& coordinator() noexcept { return workers; }
 OfficePersistenceStore& persistence() noexcept { return store; }
 MusicVidyaKnowledgeBase& musicKnowledge() noexcept { return knowledge; }
 MusicVidyaLearningSystem& learningSystem() noexcept { return learning; }
 MusicVidyaCreativeLibrary& creativeLibrary() noexcept { return creativeLibraryStore; }
 ResearchEvidenceLedger& evidenceLedger() noexcept { return evidence; }
 int tick();
 bool saveOfficeSnapshot();
 bool restoreOfficeSnapshot();
 void loadAssistantRootFromSettings(const mbp::ConfigService& config);
 bool startupRestoreSucceeded() const noexcept { return startupRestoreOk; }
 bool isPersistenceReady() const;
private:
 OfficeCore office;
 MusicVidyaKnowledgeBase knowledge;
 ResearchEvidenceLedger evidence;
 Boss2IntelligentCore intelligentCore;
 OfficeCoordinator workers;
 OfficePersistenceStore store;
 MusicVidyaLearningSystem learning;
 MusicVidyaCreativeLibrary creativeLibraryStore;
 bool startupRestoreOk = true;
};
}
