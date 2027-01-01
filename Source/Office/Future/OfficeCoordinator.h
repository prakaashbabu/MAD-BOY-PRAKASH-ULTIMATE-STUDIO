#pragma once
#include "Boss1ComposerEngine.h"
#include "Boss3ResearchEngine.h"
#include "ChamberAssistantService.h"
#include <cstddef>
namespace mbp::office {
class MusicVidyaKnowledgeBase;
class ResearchEvidenceLedger;
class OfficeCoordinator {
public:
 OfficeCoordinator(OfficeCore& office, juce::File assistantRoot,
                    const MusicVidyaKnowledgeBase* knowledge = nullptr,
                    ResearchEvidenceLedger* evidenceLedger = nullptr);
 int tick(int maximumPerMember = 16);
 Boss1ComposerEngine& boss1() noexcept { return composer; }
 Boss3ResearchEngine& boss3() noexcept { return research; }
 ChamberAssistantService& assistant() noexcept { return chamberAssistant; }
private:
 Boss1ComposerEngine composer;
 Boss3ResearchEngine research;
 ChamberAssistantService chamberAssistant;
 std::size_t nextFirstWorker = 0;
};
}
