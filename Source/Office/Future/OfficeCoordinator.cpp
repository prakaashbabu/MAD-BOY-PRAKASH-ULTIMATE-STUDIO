#include "OfficeCoordinator.h"
#include "MusicVidyaKnowledgeBase.h"
#include <array>
#include <utility>
namespace mbp::office {
OfficeCoordinator::OfficeCoordinator(OfficeCore& office, juce::File assistantRoot,
                                     const MusicVidyaKnowledgeBase* knowledge)
 : composer(office, knowledge),
   evidenceLedgerStore(assistantRoot.getChildFile("BOSS3").getChildFile("research-evidence.jsonl")),
   research(office, knowledge), chamberAssistant(office, std::move(assistantRoot))
{
 research.setEvidenceLedger(&evidenceLedgerStore);
 research.setExtractionProvider(&evidenceExtractionProvider);
}
bool OfficeCoordinator::setAssistantRoot(const juce::File& root) {
 const auto previousRoot = chamberAssistant.permittedRoot();
 if (!chamberAssistant.setPermittedRoot(root)) return false;
 const auto ledgerPath = chamberAssistant.permittedRoot().getChildFile("BOSS3").getChildFile("research-evidence.jsonl");
 if (evidenceLedgerStore.setLedgerFile(ledgerPath)) return true;
 chamberAssistant.setPermittedRoot(previousRoot);
 return false;
}
bool OfficeCoordinator::loadAssistantRootFromSettings(const ConfigService& settings) {
 const auto previousRoot = chamberAssistant.permittedRoot();
 if (!chamberAssistant.loadRootFromSettings(settings)) return false;
 const auto ledgerPath = chamberAssistant.permittedRoot().getChildFile("BOSS3").getChildFile("research-evidence.jsonl");
 if (evidenceLedgerStore.setLedgerFile(ledgerPath)) return true;
 chamberAssistant.setPermittedRoot(previousRoot);
 return false;
}
int OfficeCoordinator::tick(int maximumPerMember) {
 if (maximumPerMember <= 0) return 0;
 std::array<OfficeWorker*, 3> members {{ &composer, &research, &chamberAssistant }};
 int totalProcessed = 0;
 for (std::size_t offset = 0; offset < members.size(); ++offset) {
  const auto index = (nextFirstWorker + offset) % members.size();
  totalProcessed += members[index]->processPendingCommands(maximumPerMember);
 }
 nextFirstWorker = (nextFirstWorker + 1) % members.size();
 return totalProcessed;
}
}
