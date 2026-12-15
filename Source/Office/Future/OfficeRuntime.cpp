#include "OfficeRuntime.h"
#include "ResearchEvidenceLedger.h"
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
}
OfficeRuntime::OfficeRuntime(juce::File assistantRoot, juce::File persistenceFile)
 : intelligentCore(office, &knowledge), workers(office, std::move(assistantRoot), &knowledge),
   store(std::move(persistenceFile)) {
 intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& decision) {
  store.appendEvent(makeDecisionEvent(decision));

  // Persist BOSS-2's decision against the source evidence emitted by BOSS-3.
  // The task report is the correlation boundary; no evidence ID is guessed.
  const auto* task = intelligentCore.findTask(decision.taskId);
  if (task == nullptr || task->latestReport.isEmpty())
   return;
  const juce::String marker = "EVIDENCE_LEDGER_ID: ";
  const int markerPosition = task->latestReport.indexOf(marker);
  if (markerPosition < 0)
   return;
  const auto evidenceId = task->latestReport.substring(markerPosition + marker.length())
      .upToFirstOccurrenceOf("\n", false, true).trim();
  if (evidenceId.isEmpty())
   return;

  EvidenceReviewStatus reviewStatus = EvidenceReviewStatus::Unreviewed;
  switch (decision.event)
  {
   case DecisionEventType::TaskApproved:
    reviewStatus = EvidenceReviewStatus::Accepted;
    break;
   case DecisionEventType::RevisionRequested:
    reviewStatus = EvidenceReviewStatus::NeedsFollowUp;
    break;
   case DecisionEventType::TaskFailed:
   case DecisionEventType::TaskCancelled:
    reviewStatus = EvidenceReviewStatus::Rejected;
    break;
   default:
    return;
  }
  workers.evidenceLedger().setReviewStatus(evidenceId, reviewStatus,
      decision.note.isNotEmpty() ? decision.note : "BOSS-2 decision recorded.");
 });
 // Restore the last committed office state before the runtime accepts new work.
 // A missing snapshot is a clean first launch; a corrupt snapshot is reported
 // by restoreOfficeSnapshot() and does not prevent the host plug-in from loading.
 startupRestoreOk = restoreOfficeSnapshot();
 const auto events = store.loadEvents();
 journalEventCount = events.size();
 if (recoveryReportText.isEmpty()) recoveryReportText = startupRestoreOk ? ("Office recovery complete. Journal events read: " + juce::String(journalEventCount) + ".") : "Office recovery failed validation; inspect snapshot and journal.";
}
int OfficeRuntime::tick() {
 const auto completed = workers.tick();
 intelligentCore.collectReports();
 return completed;
}
bool OfficeRuntime::saveOfficeSnapshot() {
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
  item->setProperty("reviewNote", task.reviewNote);
  item->setProperty("failureReason", task.failureReason);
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
 const bool saved = store.saveSnapshot(juce::var(root));
 if (saved) {
  auto* event = new juce::DynamicObject();
  event->setProperty("recordType", "office-snapshot");
  event->setProperty("timestamp", juce::Time::getCurrentTime().toISO8601(true));
  event->setProperty("taskCount", static_cast<int>(intelligentCore.taskCount()));
  event->setProperty("decisionCount", static_cast<juce::int64>(intelligentCore.decisionCount()));
  store.appendEvent(juce::var(event));
 }
 return saved;
}
bool OfficeRuntime::restoreOfficeSnapshot() {
 if (!store.isReady()) return false;
 const auto snapshotFile = store.file().getSiblingFile(
     store.file().getFileNameWithoutExtension() + ".snapshot.json");
 if (!snapshotFile.existsAsFile()) return true;
 const auto snapshot = store.loadSnapshot();
 if (snapshot.isVoid() || !snapshot.isObject()) {
  recoveryReportText = "Office snapshot exists but is unreadable or invalid JSON; recovery was refused to protect prior task history.";
  return false;
 }
 if (!intelligentCore.restoreFromSnapshot(snapshot)) {
  recoveryReportText = "Office snapshot failed schema or task validation; recovery was refused to protect prior task history.";
  return false;
 }
 const auto resumed = intelligentCore.resumeOutstandingTasks();
 recoveryReportText = "Snapshot restored; outstanding tasks re-dispatched: " + juce::String(resumed) + ".";
 return true;
}
bool OfficeRuntime::setAssistantRoot(const juce::File& root) {
 const auto previousRoot = workers.assistant().permittedRoot();
 if (!workers.setAssistantRoot(root)) return false;
 const auto persistencePath = workers.assistant().permittedRoot()
     .getChildFile("BOSS2").getChildFile("office-events.jsonl");
 if (store.setStorageFile(persistencePath)) return true;
 workers.setAssistantRoot(previousRoot);
 return false;
}
bool OfficeRuntime::loadAssistantRootFromSettings(const ConfigService& settings) {
 const auto previousRoot = workers.assistant().permittedRoot();
 if (!workers.loadAssistantRootFromSettings(settings)) return false;
 const auto persistencePath = workers.assistant().permittedRoot()
     .getChildFile("BOSS2").getChildFile("office-events.jsonl");
 if (store.setStorageFile(persistencePath)) return true;
 workers.setAssistantRoot(previousRoot);
 return false;
}
bool OfficeRuntime::isPersistenceReady() const { return store.isReady(); }
}
