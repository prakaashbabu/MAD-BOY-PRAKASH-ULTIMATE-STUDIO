#pragma once
#include "OfficeCoordinator.h"
#include "OfficePersistenceStore.h"
#include "Boss1MidiComposer.h"
#include "Boss2WorkflowDashboard.h"
#include "Boss3EvidenceRegister.h"
#include "ChamberProjectService.h"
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

    // Phase 2 services are exposed through the same runtime facade.
    Boss3EvidenceRegister& evidenceRegister() noexcept { return evidence; }
    const Boss3EvidenceRegister& evidenceRegister() const noexcept { return evidence; }
    ChamberProjectService& chamberFiles() noexcept { return projectFiles; }
    const ChamberProjectService& chamberFiles() const noexcept { return projectFiles; }
    juce::String workflowReport() const;
    bool exportCompositionMidi(const CompositionBrief& brief,
                               const juce::File& destination,
                               const Boss1MidiComposer::Options& options = {},
                               juce::String* error = nullptr) const;

    int tick();
    bool saveOfficeSnapshot();
    bool restoreOfficeSnapshot();
    bool isPersistenceReady() const;

private:
    OfficeCore office;
    Boss2IntelligentCore intelligentCore;
    OfficeCoordinator workers;
    OfficePersistenceStore store;
    Boss3EvidenceRegister evidence;
    ChamberProjectService projectFiles;
};
}
