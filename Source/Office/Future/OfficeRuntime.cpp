#include "OfficeRuntime.h"
#include <algorithm>
#include <unordered_map>
namespace mbp::office {
namespace {
juce::var makeDecisionEvent(const OfficeDecisionRecord& decision) {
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
bool hasMatchingTaskState(const juce::var& snapshotTask, const juce::var& journalTask) {
 if (!snapshotTask.isObject() || !journalTask.isObject()) return false;
 const juce::String fields[] = {
  "taskId", "assignee", "title", "instructions", "prerequisiteTaskId",
  "status", "priority", "latestReport", "latestStatusUpdate",
  "lastAcceptedMessageTimestampMilliseconds", "lastAcceptedMessageId",
  "reviewNote", "failureReason", "reportSchemaVersion", "reportComponent",
  "reportSucceeded", "reportRequiresReview"
 };
 for (const auto& field : fields)
  if (snapshotTask.getProperty(field, {}) != journalTask.getProperty(field, {}))
   return false;
 return true;
}
bool hasConsistentTaskLifecycleStatus(const juce::var& decision, const juce::var& task) {
 const int event = static_cast<int>(decision.getProperty("event", -1));
 const int status = static_cast<int>(task.getProperty("status", -1));
 int expectedStatus = -1;
 switch (static_cast<DecisionEventType>(event)) {
  case DecisionEventType::TaskBlocked: expectedStatus = static_cast<int>(TaskStatus::Blocked); break;
  case DecisionEventType::TaskDispatched:
  case DecisionEventType::TaskRetried: expectedStatus = static_cast<int>(TaskStatus::Dispatched); break;
  case DecisionEventType::ReportReceived: expectedStatus = static_cast<int>(TaskStatus::AwaitingReview); break;
  case DecisionEventType::RevisionRequested: expectedStatus = static_cast<int>(TaskStatus::NeedsRevision); break;
  case DecisionEventType::TaskApproved: expectedStatus = static_cast<int>(TaskStatus::Approved); break;
  case DecisionEventType::TaskFailed: expectedStatus = static_cast<int>(TaskStatus::Failed); break;
  case DecisionEventType::TaskCancelled: expectedStatus = static_cast<int>(TaskStatus::Cancelled); break;
  default: return true; // Metadata-only decisions do not change task status.
 }
 return status == expectedStatus;
}
juce::var makeTaskTransitionEvent(const OfficeTask& task, const OfficeDecisionRecord& decision) {
 auto* event = new juce::DynamicObject();
 event->setProperty("recordType", "office-task-transition");
 event->setProperty("decision", makeDecisionEvent(decision));
 auto* state = new juce::DynamicObject();
 state->setProperty("taskId", task.taskId);
 state->setProperty("assignee", static_cast<int>(task.assignee));
 state->setProperty("title", task.title);
 state->setProperty("instructions", task.instructions);
 state->setProperty("prerequisiteTaskId", task.prerequisiteTaskId);
 state->setProperty("status", static_cast<int>(task.status));
 state->setProperty("priority", static_cast<int>(task.priority));
 state->setProperty("latestReport", task.latestReport);
 state->setProperty("latestStatusUpdate", task.latestStatusUpdate);
 state->setProperty("lastAcceptedMessageTimestampMilliseconds", task.lastAcceptedMessageTimestampMilliseconds);
 state->setProperty("lastAcceptedMessageId", task.lastAcceptedMessageId);
 state->setProperty("reviewNote", task.reviewNote);
 state->setProperty("failureReason", task.failureReason);
 state->setProperty("reportSchemaVersion", task.reportSchemaVersion);
 state->setProperty("reportComponent", task.reportComponent);
 state->setProperty("reportSucceeded", task.reportSucceeded);
 state->setProperty("reportRequiresReview", task.reportRequiresReview);
 event->setProperty("task", juce::var(state));
 return juce::var(event);
}
}
OfficeRuntime::OfficeRuntime(juce::File assistantRoot, juce::File persistenceFile)
 // Keep each Office runtime's evidence and learning state beside its configured
 // assistant workspace. This prevents tests, portable installs and separately
 // configured workspaces from sharing mutable user-profile files accidentally.
 : evidence(assistantRoot.getParentDirectory().getChildFile("OfficeData")
       .getChildFile("research-evidence.jsonl")),
   intelligentCore(office, &knowledge), workers(office, assistantRoot, &knowledge),
   store(std::move(persistenceFile)),
   learning(assistantRoot.getParentDirectory().getChildFile("OfficeData")
       .getChildFile("Music Vidya")) {
 juce::Logger::writeToLog("OfficeRuntime: member construction complete");
 // Activate the selected Chamber workspace before BOSS-2 can dispatch file tasks.
 // Construction of the service itself remains side-effect free; initialization is explicit here.
 const bool workspaceReady = workers.assistant().initializeWorkspace(workers.assistant().permittedRoot());
 if (!workspaceReady) {
  startupRestoreOk = false;
  startupRestoreMessage = "Chamber Assistant workspace initialization failed; Office processing is paused.";
 }
 // Attribute BOSS-2 approvals to the authenticated local OS login session.
 // The provider remains empty only when the host cannot identify that session;
 // Boss2IntelligentCore then continues to deny approval rather than guessing.
 intelligentCore.setReviewerIdentityProvider([] {
  const auto account = juce::SystemStats::getLogonName().trim();
  const auto machine = juce::SystemStats::getComputerName().trim();
  if (account.isEmpty()) return juce::String();
  return (machine.isNotEmpty() ? machine + "/" : juce::String())
      + account;
 });
 intelligentCore.setResearchEvidenceLedger(&evidence);
 juce::String learningError;
 if (!learning.initialise(learningError))
  juce::Logger::writeToLog("Music Vidya initialisation failed: " + learningError);
 juce::Logger::writeToLog("OfficeRuntime: learning initialisation complete");
 intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& decision) {
  const auto* task = intelligentCore.findTask(decision.taskId);
  const bool appended = task != nullptr
      ? store.appendEvent(makeTaskTransitionEvent(*task, decision))
      : store.appendEvent(makeDecisionEvent(decision));
  if (!appended)
  {
   decisionJournalWriteFailed = true;
   startupRestoreOk = false;
   startupRestoreMessage = "BOSS-2 decision journal append failed; Office processing is paused to protect recoverability.";
  }
 });
 // Restore the last committed office state before the runtime accepts new work.
 // A missing snapshot is a clean first launch; a corrupt snapshot is reported
 // by restoreOfficeSnapshot() and does not prevent the host plug-in from loading.
 juce::Logger::writeToLog("OfficeRuntime: starting snapshot restore");
 const bool snapshotRestored = restoreOfficeSnapshot();
 startupRestoreOk = workspaceReady && snapshotRestored;
 if (!workspaceReady)
  startupRestoreMessage = "Chamber Assistant workspace initialization failed; Office processing is paused.";
 juce::Logger::writeToLog("OfficeRuntime: snapshot restore complete");
}
bool OfficeRuntime::setAssistantRoot(const juce::File& root) {
    if (root == juce::File())
        return false;

    const auto previousRoot = workers.assistant().permittedRoot();
    if (!root.createDirectory().wasOk())
        return false;

    if (!workers.assistant().initializeWorkspace(root))
        return false;

    const auto auditFile = root.getChildFile("BOSS-2").getChildFile("History")
                               .getChildFile("boss2-audit.jsonl");
    if (!store.relocateTo(auditFile))
    {
        // Workspace selection and audit relocation are one logical operation.
        // If the destination journal is occupied or migration fails, restore
        // the previous active Chamber root instead of leaving a split runtime.
        if (previousRoot != juce::File() && previousRoot != root)
            workers.assistant().initializeWorkspace(previousRoot);
        return false;
    }

    return true;
}
bool OfficeRuntime::loadAssistantRootFromSettings(const ConfigService& settings)
{
    const auto path = settings.getString("chamber.rootPath").trim();
    if (path.isEmpty())
        return false;
    return setAssistantRoot(juce::File(path));
}
int OfficeRuntime::tick() {
 if (!startupRestoreOk) return 0;
 // Poll delivery leases on the normal office heartbeat; no background thread is created.
 office.processDeliveryTimeouts();
 const auto completed = workers.tick();
 intelligentCore.collectReports();
 if (office.transportRevision() != lastSavedTransportRevision
     || intelligentCore.decisionCount() != lastSavedDecisionCount) {
  if (!saveOfficeSnapshot()) {
   startupRestoreOk = false;
   startupRestoreMessage = "BOSS-2 autosave failed; Office processing is paused to protect recoverability.";
  }
 }
 return completed;
}
bool OfficeRuntime::saveOfficeSnapshot() {
 if (!startupRestoreOk) return false;
 auto* root = new juce::DynamicObject();
 juce::Array<juce::var> tasks;
 for (const auto& task : intelligentCore.tasks()) {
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
  item->setProperty("lastAcceptedMessageTimestampMilliseconds", task.lastAcceptedMessageTimestampMilliseconds);
  item->setProperty("lastAcceptedMessageId", task.lastAcceptedMessageId);
  item->setProperty("reviewNote", task.reviewNote);
  item->setProperty("failureReason", task.failureReason);
  item->setProperty("reportSchemaVersion", task.reportSchemaVersion);
  item->setProperty("reportComponent", task.reportComponent);
  item->setProperty("reportSucceeded", task.reportSucceeded);
  item->setProperty("reportRequiresReview", task.reportRequiresReview);
  tasks.add(juce::var(item));
 }
 juce::Array<juce::var> decisions;
 for (const auto& decision : intelligentCore.decisionLog()) {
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
 root->setProperty("tasks", tasks); root->setProperty("decisions", decisions);
 root->setProperty("transport", office.createTransportSnapshot());
 const bool saved = store.saveSnapshot(juce::var(root));
 if (saved) {
  auto* event = new juce::DynamicObject();
  event->setProperty("recordType", "office-snapshot");
  event->setProperty("timestamp", juce::Time::getCurrentTime().toISO8601(true));
  event->setProperty("taskCount", static_cast<int>(intelligentCore.taskCount()));
  event->setProperty("decisionCount", static_cast<juce::int64>(intelligentCore.decisionCount()));
  if (!store.appendEvent(juce::var(event))) return false;
  lastSavedTransportRevision = office.transportRevision();
  lastSavedDecisionCount = intelligentCore.decisionCount();
 }
 return saved;
}
bool OfficeRuntime::restoreOfficeSnapshot() {
 startupRestoreMessage.clear();
 decisionJournalWriteFailed = false;
 const auto failRestore = [this](const juce::String& reason) {
  startupRestoreMessage = "BOSS-2 startup recovery blocked: " + reason
      + ". Safety: stop new Office writes; do not reset or delete anything. Back up the complete BOSS-2/History folder, preserving the current snapshot, backup snapshot and journal before manual recovery.";
  return false;
 };
 if (!store.isReady()) return failRestore("the persistence storage folder is unavailable");
 // A damaged journal may contain a lost approval/status transition. Do not
 // restore a potentially stale snapshot and silently continue as healthy.
 if (store.hasCorruptEvents()) return failRestore("the audit journal contains invalid or truncated data");
 auto snapshot = store.loadSnapshot();
 if (snapshot.isVoid() && store.recoveryMessage().isNotEmpty())
  return failRestore(store.recoveryMessage()); // Never disguise damaged snapshots as a first launch.
 if (snapshot.isVoid()) {
  auto* empty = new juce::DynamicObject();
  empty->setProperty("schemaVersion", 1);
  empty->setProperty("tasks", juce::Array<juce::var>());
  empty->setProperty("decisions", juce::Array<juce::var>());
  snapshot = juce::var(empty);
 }
 if (static_cast<int>(snapshot.getProperty("schemaVersion", 0)) != 1)
  return failRestore("the snapshot schema version is unsupported");
 auto* merged = new juce::DynamicObject();
 merged->setProperty("schemaVersion", 1);
 juce::Array<juce::var> tasks, decisions;
 const auto savedTasks = snapshot.getProperty("tasks", {});
 const auto savedDecisions = snapshot.getProperty("decisions", {});
 if (!savedTasks.isArray() || !savedDecisions.isArray()
     || savedTasks.getArray()->size() > 10000
     || savedDecisions.getArray()->size() > 100000) return failRestore("the snapshot structure is invalid or exceeds safe recovery limits");
 for (const auto& item : *savedTasks.getArray()) tasks.add(item);
 juce::int64 snapshotDecisionSequence = 0;
 for (const auto& item : *savedDecisions.getArray()) {
  const auto sequence = static_cast<juce::int64>(item.getProperty("sequence", 0));
  if (!item.isObject() || sequence <= snapshotDecisionSequence
      || sequence <= 0) return failRestore("the snapshot decision sequence is invalid or out of order");
  snapshotDecisionSequence = sequence;
  decisions.add(item);
 }

 // Validate the complete decision stream before replay. A duplicate, reversed,
 // or missing sequence means the journal cannot prove a complete recovery.
 // Keep the journal's decision payloads so the snapshot prefix can be compared
 // field-by-field, not merely by sequence number.
 const auto journalEvents = store.loadEvents();
 std::unordered_map<juce::String, juce::var> latestJournalTaskStates;
 for (const auto& event : journalEvents) {
  if (event.getProperty("recordType", {}).toString() != "office-task-transition")
   continue;
  const auto taskValue = event.getProperty("task", {});
  const auto taskId = taskValue.getProperty("taskId", {}).toString();
  if (!taskValue.isObject() || taskId.isEmpty())
   return failRestore("the journal contains a task transition without a valid task state");
  latestJournalTaskStates[taskId] = taskValue;
 }
 juce::Array<juce::var> journalDecisions;
 juce::int64 previousJournalSequence = 0;
 juce::int64 latestJournalSequence = 0;
 for (const auto& event : journalEvents) {
  const auto type = event.getProperty("recordType", {}).toString();
  juce::var decisionValue;
  if (type == "office-task-transition")
   decisionValue = event.getProperty("decision", {});
  else if (type == "office-decision" || type == "boss2-decision")
   decisionValue = event;
  else
   continue;
  if (!decisionValue.isObject()) return failRestore("the journal contains a malformed decision record");
  if (type == "office-task-transition") {
   const auto taskValue = event.getProperty("task", {});
   const auto decisionTaskId = decisionValue.getProperty("taskId", {}).toString();
   const auto payloadTaskId = taskValue.getProperty("taskId", {}).toString();
   if (!taskValue.isObject() || decisionTaskId.isEmpty() || decisionTaskId != payloadTaskId)
    return failRestore("a task-transition decision and its task payload have different task identifiers");
   if (!hasConsistentTaskLifecycleStatus(decisionValue, taskValue))
    return failRestore("a task-transition lifecycle decision conflicts with its task status");
  }
  const auto sequence = static_cast<juce::int64>(decisionValue.getProperty("sequence", 0));
  if (sequence != previousJournalSequence + 1) return failRestore("the journal decision sequence is missing, duplicated, reversed or invalid");
  previousJournalSequence = sequence;
  latestJournalSequence = sequence;
  journalDecisions.add(decisionValue);
 }
 if (snapshotDecisionSequence > latestJournalSequence)
  return failRestore("the saved snapshot is ahead of the audit journal or its decision history is missing");

 // The persisted snapshot is a complete decision-history checkpoint. Require
 // a contiguous prefix and exact agreement with the append-only journal.
 if (static_cast<juce::int64>(savedDecisions.getArray()->size()) != snapshotDecisionSequence)
  return failRestore("the snapshot decision history is incomplete");
 for (int i = 0; i < savedDecisions.getArray()->size(); ++i) {
  const auto& saved = savedDecisions.getArray()->getReference(i);
  const auto sequence = static_cast<juce::int64>(saved.getProperty("sequence", 0));
  if (sequence != static_cast<juce::int64>(i + 1))
   return failRestore("the snapshot decision history contains a missing sequence");
  if (i >= journalDecisions.size())
   return failRestore("the journal is missing a decision stored in the snapshot");
  const auto& journal = journalDecisions.getReference(i);
  const bool sameDecision =
      saved.getProperty("sequence", 0) == journal.getProperty("sequence", 0)
      && saved.getProperty("timestamp", {}).toString() == journal.getProperty("timestamp", {}).toString()
      && saved.getProperty("taskId", {}).toString() == journal.getProperty("taskId", {}).toString()
      && static_cast<int>(saved.getProperty("actor", -1)) == static_cast<int>(journal.getProperty("actor", -1))
      && static_cast<int>(saved.getProperty("event", -1)) == static_cast<int>(journal.getProperty("event", -1))
      && saved.getProperty("note", {}).toString() == journal.getProperty("note", {}).toString();
  if (!sameDecision)
   return failRestore("the snapshot and journal disagree about a stored decision");
 }

 // Replay complete task transitions written after/between snapshots. Each
 // transition carries its decision and resulting task state in one JSONL row.
 juce::int64 expectedReplaySequence = snapshotDecisionSequence + 1;
 for (const auto& event : journalEvents) {
  const auto type = event.getProperty("recordType", {}).toString();
  const bool hasTaskTransition = type == "office-task-transition";
  if (!hasTaskTransition && type != "office-decision" && type != "boss2-decision")
   continue;
  const auto decisionValue = hasTaskTransition
      ? event.getProperty("decision", {}) : event;
  if (!decisionValue.isObject()) return failRestore("snapshot or journal validation failed; saved state was not restored");
  const auto sequence = static_cast<juce::int64>(decisionValue.getProperty("sequence", 0));
  if (sequence <= snapshotDecisionSequence) continue;
  if (sequence != expectedReplaySequence) return failRestore("the audit journal has a missing decision sequence; replay would be incomplete");
  ++expectedReplaySequence;

  // Standalone decisions have no task payload but still occupy a sequence.
  if (!hasTaskTransition) {
   if (decisions.size() >= 100000) return failRestore("the recovered decision history exceeds the safe limit");
   decisions.add(decisionValue);
   continue;
  }

  const auto taskValue = event.getProperty("task", {});
  if (!taskValue.isObject()) return failRestore("a task-transition journal record has no valid task payload");
  const auto taskId = taskValue.getProperty("taskId", {}).toString();
  const auto decisionTaskId = decisionValue.getProperty("taskId", {}).toString();
  if (taskId.isEmpty() || taskId.length() > 128) return failRestore("a recovered task has an invalid identifier");
  if (decisionTaskId.isEmpty() || decisionTaskId != taskId)
   return failRestore("a task-transition decision and its task payload have different task identifiers");
  if (tasks.size() >= 10000 && std::none_of(tasks.begin(), tasks.end(),
      [&taskId](const juce::var& saved) {
          return saved.getProperty("taskId", {}).toString() == taskId;
      })) return failRestore("the recovered task history exceeds the safe limit");
  if (decisions.size() >= 100000) return failRestore("snapshot or journal validation failed; saved state was not restored");
  int existingTask = -1;
  for (int i = 0; i < tasks.size(); ++i)
   if (tasks.getReference(i).getProperty("taskId", {}).toString() == taskId)
    existingTask = i;
  if (existingTask >= 0) tasks.set(existingTask, taskValue);
  else tasks.add(taskValue);
  decisions.add(decisionValue);
 }
 if (latestJournalSequence > snapshotDecisionSequence
     && expectedReplaySequence != latestJournalSequence + 1)
  return failRestore("the journal ends with an incomplete decision sequence");
 // Bind each persisted task payload, including approved reports, to the
 // latest full task transition in the append-only journal.
 if (latestJournalTaskStates.size() != static_cast<size_t>(tasks.size()))
  return failRestore("the snapshot task set differs from the complete audit journal");
 for (const auto& taskValue : tasks) {
  const auto taskId = taskValue.getProperty("taskId", {}).toString();
  const auto journalState = latestJournalTaskStates.find(taskId);
  if (journalState == latestJournalTaskStates.end()
      || !hasMatchingTaskState(taskValue, journalState->second))
   return failRestore("a snapshot task payload differs from its latest journal transition: " + taskId);
 }
 merged->setProperty("tasks", tasks);
 merged->setProperty("decisions", decisions);
 const auto transportSnapshot = snapshot.getProperty("transport", {});
 // Validate transport in an isolated bus before mutating live BOSS-2 state.
 if (!transportSnapshot.isVoid()) {
  OfficeMessageBus validationBus;
  if (!validationBus.restorePersistenceSnapshot(transportSnapshot))
   return failRestore("the saved message bus state is invalid or exceeds recovery limits");
 }
 if (!intelligentCore.restoreFromSnapshot(juce::var(merged)))
  return failRestore("BOSS-2 rejected the recovered snapshot contents");
 if (!transportSnapshot.isVoid() && !office.restoreTransportSnapshot(transportSnapshot))
  return failRestore("the validated message bus snapshot could not be applied");
 intelligentCore.resumeOutstandingTasks();
 if (decisionJournalWriteFailed)
  return failRestore("a recovered task transition could not be appended to the audit journal");
 lastSavedTransportRevision = office.transportRevision();
 lastSavedDecisionCount = intelligentCore.decisionCount();
 return true;
}
bool OfficeRuntime::retryStartupRecovery() {
 if (startupRestoreOk) return true;
 startupRestoreOk = restoreOfficeSnapshot();
 return startupRestoreOk;
}
bool OfficeRuntime::isPersistenceReady() const { return store.isHealthy(); }
juce::String OfficeRuntime::persistenceHealthMessage() const { return store.healthMessage(); }
}
