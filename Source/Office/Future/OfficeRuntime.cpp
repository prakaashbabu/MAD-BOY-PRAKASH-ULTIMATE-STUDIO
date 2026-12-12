#include "OfficeRuntime.h"

namespace mbp::office
{
namespace
{
juce::var makeDecisionEvent(const OfficeDecisionRecord& decision)
{
    auto* event = new juce::DynamicObject();
    event->setProperty("recordType", "office-decision");
    event->setProperty("sequence", static_cast<juce::int64>(decision.sequence));
    event->setProperty("timestamp", decision.timestamp);
    event->setProperty("taskId", decision.taskId);
    event->setProperty("actor", static_cast<int>(decision.actor));
    event->setProperty("event", static_cast<int>(decision.event));
    event->setProperty("note", decision.note);
    return juce::var(event);
}
}

OfficeRuntime::OfficeRuntime(juce::File assistantRoot, juce::File persistenceFile)
    : evidence(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
          .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio")
          .getChildFile("Office").getChildFile("research-evidence.jsonl")),
      intelligentCore(office, &knowledge),
      workers(office, std::move(assistantRoot), &knowledge),
      store(std::move(persistenceFile)),
      learning(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
          .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio")
          .getChildFile("Office").getChildFile("Music Vidya"))
{
    intelligentCore.setResearchEvidenceLedger(&evidence);
    juce::String learningError;
    if (!learning.initialise(learningError))
        juce::Logger::writeToLog("Music Vidya initialisation failed: " + learningError);

    intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& decision)
    {
        if (!store.appendEvent(makeDecisionEvent(decision)))
            juce::Logger::writeToLog("Office decision journal append failed.");
    });

    // Restore before workers accept new work. A missing snapshot is a clean
    // first launch; a corrupt snapshot is reported without blocking plug-in load.
    startupRestoreOk = restoreOfficeSnapshot();
}

int OfficeRuntime::tick()
{
    const auto completedCommands = workers.tick();
    const auto collectedReports = intelligentCore.collectReports();
    ++ticksSinceSnapshot;

    // Persist immediately after worker/report activity and otherwise checkpoint
    // active tasks every two seconds at the editor's normal 4 Hz service rate.
    const bool checkpointDue = intelligentCore.taskCount() > 0 && ticksSinceSnapshot >= 8;
    if (completedCommands > 0 || collectedReports > 0 || checkpointDue)
    {
        if (saveOfficeSnapshot())
            ticksSinceSnapshot = 0;
        else
            juce::Logger::writeToLog("Office autosave failed; the previous snapshot was retained.");
    }
    return completedCommands;
}

bool OfficeRuntime::saveOfficeSnapshot()
{
    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> tasks;
    for (const auto& task : intelligentCore.tasks())
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("taskId", task.taskId);
        item->setProperty("assignee", static_cast<int>(task.assignee));
        item->setProperty("title", task.title);
        item->setProperty("instructions", task.instructions);
        item->setProperty("prerequisiteTaskId", task.prerequisiteTaskId);
        item->setProperty("status", static_cast<int>(task.status));
        item->setProperty("priority", static_cast<int>(task.priority));
        item->setProperty("latestReport", task.latestReport);
        item->setProperty("latestStatusUpdate", task.latestStatusUpdate);
        item->setProperty("reviewNote", task.reviewNote);
        item->setProperty("failureReason", task.failureReason);
        item->setProperty("researchEvidenceId", task.researchEvidenceId);
        item->setProperty("learningMaterialId", task.learningMaterialId);
        tasks.add(juce::var(item));
    }

    juce::Array<juce::var> decisions;
    for (const auto& decision : intelligentCore.decisionLog())
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("sequence", static_cast<juce::int64>(decision.sequence));
        item->setProperty("timestamp", decision.timestamp);
        item->setProperty("taskId", decision.taskId);
        item->setProperty("actor", static_cast<int>(decision.actor));
        item->setProperty("event", static_cast<int>(decision.event));
        item->setProperty("note", decision.note);
        decisions.add(juce::var(item));
    }

    root->setProperty("schemaVersion", 1);
    root->setProperty("savedAt", juce::Time::getCurrentTime().toISO8601(true));
    root->setProperty("tasks", tasks);
    root->setProperty("decisions", decisions);

    const bool saved = store.saveSnapshot(juce::var(root));
    if (saved)
    {
        auto* event = new juce::DynamicObject();
        event->setProperty("recordType", "office-snapshot");
        event->setProperty("timestamp", juce::Time::getCurrentTime().toISO8601(true));
        event->setProperty("taskCount", static_cast<int>(intelligentCore.taskCount()));
        event->setProperty("decisionCount", static_cast<juce::int64>(intelligentCore.decisionCount()));
        store.appendEvent(juce::var(event));
    }
    return saved;
}

bool OfficeRuntime::restoreOfficeSnapshot()
{
    if (!store.isReady())
        return false;
    const auto snapshot = store.loadSnapshot();
    if (snapshot.isVoid())
        return true;
    if (!intelligentCore.restoreFromSnapshot(snapshot))
        return false;
    intelligentCore.resumeOutstandingTasks();
    return true;
}

bool OfficeRuntime::isPersistenceReady() const
{
    return store.isReady();
}
}
