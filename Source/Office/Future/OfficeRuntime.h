#pragma once
#include "OfficeCoordinator.h"
#include "OfficePersistenceStore.h"
#include "MusicVidyaKnowledgeBase.h"
#include "MusicVidyaLearningSystem.h"
#include "ResearchEvidenceLedger.h"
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
    MusicVidyaKnowledgeBase& musicKnowledge() noexcept { return knowledge; }
    MusicVidyaLearningSystem& learningSystem() noexcept { return learning; }
    ResearchEvidenceLedger& evidenceLedger() noexcept { return evidence; }
    bool setAssistantRoot(const juce::File& root);
    bool loadAssistantRootFromSettings(const ConfigService& settings);
    juce::File assistantRoot() { return workers.assistant().permittedRoot(); }
    int tick();
    bool saveOfficeSnapshot();
    bool restoreOfficeSnapshot();
    bool startupRestoreSucceeded() const noexcept { return startupRestoreOk; }
    bool retryStartupRecovery();
    juce::String startupRecoveryMessage() const { return startupRestoreMessage; }
    bool isPersistenceReady() const;
    juce::String persistenceHealthMessage() const;
private:
    OfficeCore office;
    MusicVidyaKnowledgeBase knowledge;
    ResearchEvidenceLedger evidence;
    Boss2IntelligentCore intelligentCore;
    OfficeCoordinator workers;
    OfficePersistenceStore store;
    MusicVidyaLearningSystem learning;
    std::uint64_t lastSavedTransportRevision = 0;
    std::size_t lastSavedDecisionCount = 0;
    bool startupRestoreOk = true;
    bool decisionJournalWriteFailed = false;
    juce::String startupRestoreMessage;
};
}
