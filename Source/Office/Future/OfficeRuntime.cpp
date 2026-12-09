#include "OfficeRuntime.h"

namespace mbp::office
{
OfficeRuntime::OfficeRuntime(juce::File assistantRoot, juce::File persistenceFile)
    : intelligentCore(office),
      workers(office, assistantRoot),
      store(std::move(persistenceFile)),
      projectFiles(assistantRoot)
{
    restoreOfficeSnapshot();
    intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& decision)
    {
        auto* event = new juce::DynamicObject();
        event->setProperty("sequence", static_cast<juce::int64>(decision.sequence));
        event->setProperty("timestamp", decision.timestamp);
        event->setProperty("taskId", decision.taskId);
        event->setProperty("actor", static_cast<int>(decision.actor));
        event->setProperty("event", static_cast<int>(decision.event));
        event->setProperty("note", decision.note);
        store.appendEvent(juce::var(event));
        saveOfficeSnapshot();
    });
}

int OfficeRuntime::tick()
{
    const auto completed = workers.tick();
    intelligentCore.collectReports();
    return completed;
}

juce::String OfficeRuntime::workflowReport() const
{
    return Boss2WorkflowDashboard::buildReport(intelligentCore);
}

bool OfficeRuntime::exportCompositionMidi(const CompositionBrief& brief,
                                          const juce::File& destination,
                                          const Boss1MidiComposer::Options& options,
                                          juce::String* error) const
{
    return Boss1MidiComposer::exportMidi(brief, destination, options, error);
}

bool OfficeRuntime::saveOfficeSnapshot()
{
    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> tasks, decisions;
    for (const auto& task : intelligentCore.tasks())
    {
        auto* value = new juce::DynamicObject();
        value->setProperty("taskId", task.taskId);
        value->setProperty("assignee", static_cast<int>(task.assignee));
        value->setProperty("title", task.title);
        value->setProperty("instructions", task.instructions);
        value->setProperty("prerequisiteTaskId", task.prerequisiteTaskId);
        value->setProperty("status", static_cast<int>(task.status));
        value->setProperty("priority", static_cast<int>(task.priority));
        value->setProperty("latestReport", task.latestReport);
        value->setProperty("latestStatusUpdate", task.latestStatusUpdate);
        value->setProperty("reviewNote", task.reviewNote);
        value->setProperty("failureReason", task.failureReason);
        tasks.add(juce::var(value));
    }

    for (const auto& decision : intelligentCore.decisionLog())
    {
        auto* value = new juce::DynamicObject();
        value->setProperty("sequence", static_cast<juce::int64>(decision.sequence));
        value->setProperty("timestamp", decision.timestamp);
        value->setProperty("taskId", decision.taskId);
        value->setProperty("actor", static_cast<int>(decision.actor));
        value->setProperty("event", static_cast<int>(decision.event));
        value->setProperty("note", decision.note);
        decisions.add(juce::var(value));
    }

    root->setProperty("schemaVersion", 1);
    root->setProperty("savedAt", juce::Time::getCurrentTime().toISO8601(true));
    root->setProperty("tasks", tasks);
    root->setProperty("decisions", decisions);
    return store.saveSnapshot(juce::var(root));
}

bool OfficeRuntime::restoreOfficeSnapshot()
{
    if (!store.isReady())
        return false;
    const auto snapshot = store.loadSnapshot();
    if (snapshot.isVoid())
        return true;
    return intelligentCore.restoreFromSnapshot(snapshot);
}

bool OfficeRuntime::isPersistenceReady() const
{
    return store.isReady();
}
}
