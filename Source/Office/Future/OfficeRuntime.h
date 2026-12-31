#pragma once
#include "OfficeCoordinator.h"
#include "Boss3Core.h"
#include "Boss3InputManager.h"
#include "Boss3ProcessingEngine.h"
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
    Boss3Core& boss3() noexcept { return boss3Engine; }
    const Boss3Core& boss3() const noexcept { return boss3Engine; }
    Boss3InputManager& boss3Input() noexcept { return boss3Intake; }
    Boss3ProcessingEngine& boss3Processing() noexcept { return boss3Workers; }
    bool boss3PipelineReady() const noexcept { return boss3Ready && boss3IntakeReady && boss3WorkersReady; }
    bool boss3Initialised() const noexcept { return boss3Ready; }
    juce::String boss3InitialisationMessage() const { return boss3Message; }
    OfficeCoordinator& coordinator() noexcept { return workers; }
    OfficePersistenceStore& persistence() noexcept { return store; }
    MusicVidyaKnowledgeBase& musicKnowledge() noexcept { return knowledge; }
    MusicVidyaLearningSystem& learningSystem() noexcept { return learning; }
    ResearchEvidenceLedger& evidenceLedger() noexcept { return evidence; }
    bool setAssistantRoot(const juce::File& root);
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
    Boss3Core boss3Engine;
    Boss3InputManager boss3Intake;
    Boss3ProcessingEngine boss3Workers;
    Boss2IntelligentCore intelligentCore;
    OfficeCoordinator workers;
    OfficePersistenceStore store;
    MusicVidyaLearningSystem learning;
    std::uint64_t lastSavedTransportRevision = 0;
    std::size_t lastSavedDecisionCount = 0;
    bool startupRestoreOk = true;
    bool boss3Ready = false;
    bool boss3IntakeReady = false;
    bool boss3WorkersReady = false;
    juce::String boss3Message;
    bool decisionJournalWriteFailed = false;
    juce::String startupRestoreMessage;
};
}
