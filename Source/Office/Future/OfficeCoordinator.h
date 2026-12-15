#pragma once
#include "Boss1ComposerEngine.h"
#include "Boss3ResearchEngine.h"
#include "ChamberAssistantService.h"
#include "ResearchEvidenceLedger.h"
#include "OfflineEvidenceExtractionProvider.h"
#include <cstddef>
namespace mbp::office {
class MusicVidyaKnowledgeBase;
class OfficeCoordinator {
public:
 OfficeCoordinator(OfficeCore& office, juce::File assistantRoot, const MusicVidyaKnowledgeBase* knowledge = nullptr);
 int tick(int maximumPerMember = 16);
 bool setAssistantRoot(const juce::File& root);
 bool loadAssistantRootFromSettings(const ConfigService& settings);
 Boss1ComposerEngine& boss1() noexcept { return composer; }
 Boss3ResearchEngine& boss3() noexcept { return research; }
 ChamberAssistantService& assistant() noexcept { return chamberAssistant; }
 ResearchEvidenceLedger& evidenceLedger() noexcept { return evidenceLedgerStore; }
private:
 Boss1ComposerEngine composer;
 ResearchEvidenceLedger evidenceLedgerStore;
 OfflineEvidenceExtractionProvider evidenceExtractionProvider;
 Boss3ResearchEngine research;
 ChamberAssistantService chamberAssistant;
 std::size_t nextFirstWorker = 0;
};
}
