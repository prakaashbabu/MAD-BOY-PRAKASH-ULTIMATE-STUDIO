#include "OfficeCoordinator.h"
#include "MusicVidyaKnowledgeBase.h"
#include <array>
#include <utility>
namespace mbp::office {
OfficeCoordinator::OfficeCoordinator(OfficeCore& office, juce::File assistantRoot,
                                     const MusicVidyaKnowledgeBase* knowledge)
 : composer(office, knowledge), research(office, knowledge),
   chamberAssistant(office, std::move(assistantRoot)) {}
int OfficeCoordinator::tick(int maximumPerMember, bool allowResearch) {
 if (maximumPerMember <= 0) return 0;
 std::array<OfficeWorker*, 3> members {{ &composer, &research, &chamberAssistant }};
 int totalProcessed = 0;
 for (std::size_t offset = 0; offset < members.size(); ++offset) {
  const auto index = (nextFirstWorker + offset) % members.size();
  // Research OFF is a hard execution gate: leave BOSS-3 commands queued without
  // preventing BOSS-1 composition or Chamber Assistant file operations.
  if (!allowResearch && members[index] == &research)
   continue;
  totalProcessed += members[index]->processPendingCommands(maximumPerMember);
 }
 nextFirstWorker = (nextFirstWorker + 1) % members.size();
 return totalProcessed;
}
}
