#include "OfficeCoordinator.h"

namespace mbp::office
{
OfficeCoordinator::OfficeCoordinator(OfficeCore& office, juce::File assistantRoot)
    : composer(office), research(office), chamberAssistant(office, std::move(assistantRoot))
{
}

int OfficeCoordinator::tick(int maximumPerMember)
{
    return composer.processPendingCommands(maximumPerMember)
         + research.processPendingCommands(maximumPerMember)
         + chamberAssistant.processPendingCommands(maximumPerMember);
}
}
