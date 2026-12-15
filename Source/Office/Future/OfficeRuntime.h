#pragma once
#include "OfficeCoordinator.h"
#include "OfficePersistenceStore.h"
#include "MusicVidyaKnowledgeBase.h"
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
    int tick();
    bool saveOfficeSnapshot();
    bool restoreOfficeSnapshot();
    bool setAssistantRoot(const juce::File& root);
    bool loadAssistantRootFromSettings(const ConfigService& settings);
    bool startupRestoreSucceeded() const noexcept { return startupRestoreOk; }
    bool isPersistenceReady() const;
    const juce::String& recoveryReport() const noexcept { return recoveryReportText; }
    int recoveredJournalEventCount() const noexcept { return journalEventCount; }
private:
    OfficeCore office;
    MusicVidyaKnowledgeBase knowledge;
    Boss2IntelligentCore intelligentCore;
    OfficeCoordinator workers;
    OfficePersistenceStore store;
    bool startupRestoreOk = true;
    juce::String recoveryReportText;
    int journalEventCount = 0;
};
}
