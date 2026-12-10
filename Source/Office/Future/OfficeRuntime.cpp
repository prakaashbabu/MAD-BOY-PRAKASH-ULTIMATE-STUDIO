#include "OfficeRuntime.h"
#include <utility>
namespace mbp::office {
namespace {
juce::File officeStorageSettingsFile()
{
 return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
  .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio")
  .getChildFile("Office").getChildFile("assistant-root.txt");
}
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
 : evidence(assistantRoot.getChildFile("BOSS-3 R&D").getChildFile("research-evidence.jsonl")),
   intelligentCore(office, &knowledge), workers(office, assistantRoot, &knowledge),
   store(std::move(persistenceFile)),
   learning(assistantRoot.getChildFile("BOSS-3 R&D").getChildFile("Music Vidya")) {
 intelligentCore.setResearchEvidenceLedger(&evidence);
 juce::String learningError;
 const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
 const auto legacyOfficeRoot = appData.getChildFile("MAD BOY PRAKASH")
     .getChildFile("Ultimate Studio").getChildFile("Office");
 const bool usingDefaultRoot = assistantRoot == legacyOfficeRoot;
 if (usingDefaultRoot)
 {
  const auto legacyJournal = legacyOfficeRoot.getChildFile("office-events.jsonl");
  const auto legacyEvidence = legacyOfficeRoot.getChildFile("research-evidence.jsonl");
  if (!store.importLegacyFiles(legacyJournal, learningError))
   juce::Logger::writeToLog("Legacy Office journal migration warning: " + learningError);
  learningError.clear();
  if (!evidence.importLegacyFile(legacyEvidence, learningError))
   juce::Logger::writeToLog("Legacy evidence migration warning: " + learningError);
  const auto legacyLearningRoot = legacyOfficeRoot.getChildFile("Music Vidya");
  const auto newLearningRoot = assistantRoot.getChildFile("BOSS-3 R&D").getChildFile("Music Vidya");
  if (legacyLearningRoot.getChildFile("learning-state.json").existsAsFile()
      && !newLearningRoot.getChildFile("learning-state.json").existsAsFile())
  {
   learningError.clear();
   if (learning.setLibraryRoot(legacyLearningRoot, learningError))
   {
    learningError.clear();
    if (!learning.setLibraryRoot(newLearningRoot, learningError))
     juce::Logger::writeToLog("Music Vidya migration warning: " + learningError);
   }
   else
    juce::Logger::writeToLog("Music Vidya legacy migration warning: " + learningError);
  }
 }
 learningError.clear();
 if (!learning.initialise(learningError))
  juce::Logger::writeToLog("Music Vidya initialisation failed: " + learningError);
 intelligentCore.setDecisionObserver([this](const OfficeDecisionRecord& decision) {
  store.appendEvent(makeDecisionEvent(decision));
 });
 // Restore the last committed office state before the runtime accepts new work.
 // A missing snapshot is a clean first launch; a corrupt snapshot is reported
 // by restoreOfficeSnapshot() and does not prevent the host plug-in from loading.
 startupRestoreOk = restoreOfficeSnapshot();
}
int OfficeRuntime::tick() {
 const auto completed = workers.tick(16, learning.researchState() == ResearchQueueState::Running);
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
 const auto snapshot = store.loadSnapshot();
 if (snapshot.isVoid()) return true;
 if (!intelligentCore.restoreFromSnapshot(snapshot)) return false;
 intelligentCore.resumeOutstandingTasks();
 return true;
}
bool OfficeRuntime::isPersistenceReady() const { return store.isReady(); }

bool OfficeRuntime::hasSavedStorageRoot()
{
 const auto settings = officeStorageSettingsFile();
 if (!settings.existsAsFile()) return false;
 const auto savedPath = settings.loadFileAsString().trim();
 return savedPath.isNotEmpty() && juce::File(savedPath).isDirectory();
}

juce::File OfficeRuntime::resolveStorageRoot(const juce::File& fallbackRoot)
{
 const auto settings = officeStorageSettingsFile();
 const auto savedPath = settings.existsAsFile() ? settings.loadFileAsString().trim() : juce::String();
 const juce::File savedRoot(savedPath);
 return savedPath.isNotEmpty() && savedRoot.isDirectory() ? savedRoot : fallbackRoot;
}

bool OfficeRuntime::setStorageRoot(const juce::File& requestedRoot, juce::String& error)
{
 if (requestedRoot == juce::File())
 {
  error = "Choose a valid Office storage folder.";
  return false;
 }
 const auto root = juce::File(requestedRoot.getFullPathName());
 if (!root.isDirectory() && !root.createDirectory().wasOk())
 {
  error = "Could not create the selected Office storage folder.";
  return false;
 }
 const auto previousRoot = storageRoot();
 if (root == previousRoot)
 {
  if (!workers.assistant().setPermittedRoot(root))
  {
   error = "Could not remember the selected Office storage folder.";
   return false;
  }
  error = "The current Office storage folder has been saved for future launches.";
  return true;
 }
 if (root.isAChildOf(previousRoot) || previousRoot.isAChildOf(root))
 {
  error = "The new Office storage folder must be separate from the current folder; nested roots are blocked to prevent recursive copies.";
  return false;
 }
 const auto boss2Root = root.getChildFile("BOSS-2 Intelligent Core");
 const auto boss3Root = root.getChildFile("BOSS-3 R&D");
 if ((!boss2Root.createDirectory().wasOk() && !boss2Root.isDirectory())
     || (!boss3Root.createDirectory().wasOk() && !boss3Root.isDirectory()))
 {
  error = "Could not initialize the BOSS-2/BOSS-3 storage areas.";
  return false;
 }
 auto rollback = [this, &previousRoot]
 {
  juce::String ignored;
  learning.setLibraryRoot(previousRoot.getChildFile("BOSS-3 R&D").getChildFile("Music Vidya"), ignored);
  evidence.setLedgerFile(previousRoot.getChildFile("BOSS-3 R&D").getChildFile("research-evidence.jsonl"), ignored);
  store.setStorageFile(previousRoot.getChildFile("BOSS-2 Intelligent Core").getChildFile("office-events.jsonl"), ignored);
  workers.assistant().setPermittedRoot(previousRoot);
 };

 // Migrate/copy existing service data before changing the persisted root.
 if (!learning.setLibraryRoot(boss3Root.getChildFile("Music Vidya"), error))
 {
  rollback();
  return false;
 }
 if (!evidence.setLedgerFile(boss3Root.getChildFile("research-evidence.jsonl"), error))
 {
  rollback();
  return false;
 }
 if (!store.setStorageFile(boss2Root.getChildFile("office-events.jsonl"), error))
 {
  rollback();
  return false;
 }
 if (!workers.assistant().setPermittedRoot(root))
 {
  error = "The Chamber Assistant could not persist the selected storage folder.";
  rollback();
  return false;
 }
 if (!saveOfficeSnapshot())
 {
  error = "Storage migration could not save the current Office snapshot; previous paths were restored.";
  rollback();
  return false;
 }
 error = "Office storage switched to " + root.getFullPathName()
       + ". Existing destination data takes precedence; prior source folders remain untouched.";
 return true;
}
}
