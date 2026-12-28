#include "OfficePersistenceStore.h"
#include <memory>
#include <utility>
namespace mbp::office {
namespace {
bool isSupportedSnapshot(const juce::var& snapshot)
{
 return snapshot.isObject()
     && static_cast<int>(snapshot.getProperty("schemaVersion", 0)) == 1;
}
}
OfficePersistenceStore::OfficePersistenceStore(juce::File file)
 : storageFile(std::move(file)),
   snapshotFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.json")),
   backupFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.backup.json")) {}
bool OfficePersistenceStore::relocateTo(juce::File newStorageFile) {
 if (newStorageFile == storageFile) return isReady();
 if (newStorageFile.getFileName().isEmpty() || newStorageFile.isDirectory()) return false;
 const auto newParent = newStorageFile.getParentDirectory();
 if (!newParent.createDirectory().wasOk()) return false;
 const auto newSnapshot = newStorageFile.getSiblingFile(
     newStorageFile.getFileNameWithoutExtension() + ".snapshot.json");
 const auto newBackup = newStorageFile.getSiblingFile(
     newStorageFile.getFileNameWithoutExtension() + ".snapshot.backup.json");
 // Never merge or overwrite an unrelated history at the destination.
 if (newStorageFile.exists() || newSnapshot.exists() || newBackup.exists()) return false;
 // Refuse relocation before copying or rebinding if the current journal is damaged.
 if (hasCorruptEvents()) return false;
 const juce::File sources[] { storageFile, snapshotFile, backupFile };
 const juce::File destinations[] { newStorageFile, newSnapshot, newBackup };
 juce::Array<juce::File> copied;
 for (int i = 0; i < 3; ++i) {
  if (!sources[i].existsAsFile()) continue;
  if (!sources[i].copyFileTo(destinations[i])) {
   for (const auto& file : copied) file.deleteFile();
   return false;
  }
  copied.add(destinations[i]);
 }
 storageFile = std::move(newStorageFile);
 snapshotFile = newSnapshot;
 backupFile = newBackup;
 return isReady();
}
bool OfficePersistenceStore::isReady() const {
 if (storageFile.getFileName().isEmpty() || storageFile.isDirectory()) return false;
 const auto parent = storageFile.getParentDirectory();
 return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}
void OfficePersistenceStore::recordWriteError(const juce::String& message)
{
 lastWriteError = message;
}
bool OfficePersistenceStore::isHealthy() const
{
 return isReady() && lastWriteError.isEmpty()
     && lastRecoveryWarning.isEmpty() && !hasCorruptEvents();
}
juce::String OfficePersistenceStore::healthMessage() const
{
 if (!lastWriteError.isEmpty()) return "PERSISTENCE ERROR: " + lastWriteError;
 if (lastRecoveryWarning.isNotEmpty()) return "PERSISTENCE RECOVERED: " + lastRecoveryWarning;
 if (!isReady()) return "PERSISTENCE UNAVAILABLE: storage folder is not ready";
 if (hasCorruptEvents()) return "PERSISTENCE ERROR: audit journal contains invalid data";
 return "PERSISTENCE HEALTHY";
}
juce::String OfficePersistenceStore::recoveryMessage() const
{
 return lastRecoveryWarning;
}
bool OfficePersistenceStore::appendEvent(const juce::var& event) {
 if (!isReady()) { recordWriteError("storage folder is unavailable"); return false; }
 if (hasCorruptEvents()) { recordWriteError("audit journal is corrupt; append blocked"); return false; }
 if (event.isVoid() || event.isUndefined() || !event.isObject()) {
  recordWriteError("refused an empty or non-object audit event"); return false;
 }
 std::unique_ptr<juce::FileOutputStream> stream(storageFile.createOutputStream());
 if (stream == nullptr || !stream->openedOk()) {
  recordWriteError("could not open audit journal for writing"); return false;
 }
 // Explicitly seek to EOF: the journal must never overwrite earlier events.
 if (!stream->setPosition(storageFile.getSize())) {
  recordWriteError("could not seek to the end of the audit journal"); return false;
 }
 const auto line = juce::JSON::toString(event, true) + "\n";
 if (!stream->writeText(line, false, false, "\n")) {
  recordWriteError("audit journal write failed"); return false;
 }
 stream->flush();
 if (!stream->getStatus().wasOk()) {
  recordWriteError("audit journal flush failed"); return false;
 }
 return true;
}
bool OfficePersistenceStore::saveSnapshot(const juce::var& snapshot) {
 if (!isReady()) { recordWriteError("storage folder is unavailable"); return false; }
 if (hasCorruptEvents()) { recordWriteError("audit journal is corrupt; snapshot save blocked"); return false; }
 if (snapshot.isVoid() || snapshot.isUndefined() || !isSupportedSnapshot(snapshot)) {
  recordWriteError("refused an empty snapshot or unsupported snapshot schema version"); return false;
 }
 // Rotate only a valid, supported snapshot; preserve a known-good backup if
 // the current primary file is corrupt or belongs to a future schema.
 if (snapshotFile.existsAsFile()) {
  juce::var previousSnapshot;
  const auto previousParse = juce::JSON::parse(snapshotFile.loadFileAsString(), previousSnapshot);
  if (previousParse.wasOk() && isSupportedSnapshot(previousSnapshot)) {
   if (!snapshotFile.copyFileTo(backupFile)) {
    recordWriteError("could not preserve the previous snapshot backup"); return false;
   }
  }
 }
 const auto written = snapshotFile.replaceWithText(juce::JSON::toString(snapshot, true));
 if (!written) {
  if (backupFile.existsAsFile()) {
   snapshotFile.deleteFile();
   if (!backupFile.copyFileTo(snapshotFile))
    recordWriteError("snapshot write and backup restoration both failed");
   else
    recordWriteError("snapshot write failed; previous snapshot restored");
  } else recordWriteError("snapshot write failed");
  return false;
 }
 lastRecoveryWarning.clear();
 return true;
}
juce::var OfficePersistenceStore::loadSnapshot() const {
 auto parseFile = [](const juce::File& file) -> juce::var {
  if (!file.existsAsFile()) return {};
  juce::var parsed;
  const auto parseResult = juce::JSON::parse(file.loadFileAsString(), parsed);
  return parseResult.wasOk() && isSupportedSnapshot(parsed) ? parsed : juce::var();
 };
 const auto current = parseFile(snapshotFile);
 if (!current.isVoid())
 {
  lastRecoveryWarning.clear();
  return current;
 }

 const auto backup = parseFile(backupFile);
 if (!backup.isVoid())
 {
  lastRecoveryWarning = snapshotFile.existsAsFile()
      ? "primary snapshot was invalid; restored the last known-good backup"
      : "primary snapshot was missing; restored the last known-good backup";
  return backup;
 }

 if (snapshotFile.existsAsFile() || backupFile.existsAsFile())
  lastRecoveryWarning = "snapshot and backup are both missing or invalid; no saved state was restored";
 else
  lastRecoveryWarning.clear();
 return {};
}
bool OfficePersistenceStore::hasCorruptEvents() const {
 if (!storageFile.existsAsFile()) return false;
 const auto contents = storageFile.loadFileAsString();
 if (contents.isEmpty()) return storageFile.getSize() > 0;
 juce::StringArray lines;
 lines.addLines(contents);
 for (const auto& line : lines) {
  if (line.trim().isEmpty()) continue;
  juce::var parsed;
  if (!juce::JSON::parse(line, parsed).wasOk() || !parsed.isObject())
   return true;
 }
 return false;
}
juce::Array<juce::var> OfficePersistenceStore::loadEvents() const {
 juce::Array<juce::var> events;
 // Never replay a valid prefix as if it were the complete decision journal.
 if (hasCorruptEvents() || !storageFile.existsAsFile()) return events;
 juce::StringArray lines;
 lines.addLines(storageFile.loadFileAsString());
 for (const auto& line : lines) {
  if (line.trim().isEmpty()) continue;
  juce::var parsed;
  if (juce::JSON::parse(line, parsed).wasOk() && parsed.isObject())
   events.add(parsed);
 }
 return events;
}
}
