#pragma once
#include "OfficeCoordinator.h"
#include "OfficePersistenceStore.h"
#include "../Boss2IntelligentCore.h"

namespace mbp::office
{
class OfficeRuntime
{
public:
    OfficeRuntime(juce::File assistantRoot, juce::File persistenceFile);
    OfficeCore& transport() noexcept { return office; }
    Boss2IntelligentCore& boss2() noexcept { return intelligentCore; }
    OfficeCoordinator& coordinator() noexcept { return workers; }
    OfficePersistenceStore& persistence() noexcept { return store; }
    int tick();
    bool saveOfficeSnapshot();
    bool restoreOfficeSnapshot();
    bool isPersistenceReady() const;

private:
    OfficeCore office;
    Boss2IntelligentCore intelligentCore;
    OfficeCoordinator workers;
    OfficePersistenceStore store;
};
}
