#include "OfficePersistenceStore.h"
#include <memory>
#include <utility>
namespace mbp::office {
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
 return isReady() && !hasCorruptEvents();
}
bool OfficePersistenceStore::isReady() const {
 if (storageFile.getFileName().isEmpty() || storageFile.isDirectory()) return false;
 const auto parent = storageFile.getParentDirectory();
 return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}
bool OfficePersistenceStore::appendEvent(const juce::var& event) {
 if (!isReady() || hasCorruptEvents() || event.isVoid() || event.isUndefined()) return false;
 std::unique_ptr<juce::FileOutputStream> stream(storageFile.createOutputStream());
 if (stream == nullptr || !stream->openedOk()) return false;
 // Explicitly seek to EOF: the journal must never overwrite earlier events.
 if (!stream->setPosition(storageFile.getSize())) return false;
 const auto line = juce::JSON::toString(event, true) + "\n";
 if (!stream->writeText(line, false, false, "\n")) return false;
 stream->flush();
 return stream->getStatus().wasOk();
}
bool OfficePersistenceStore::saveSnapshot(const juce::var& snapshot) {
 if (!isReady() || hasCorruptEvents() || snapshot.isVoid() || snapshot.isUndefined()) return false;
 // Keep the last known-good snapshot before replacing the current one.
 if (snapshotFile.existsAsFile()) {
  backupFile.deleteFile();
  if (!snapshotFile.copyFileTo(backupFile)) return false;
 }
 const auto written = snapshotFile.replaceWithText(juce::JSON::toString(snapshot, true));
 if (!written && backupFile.existsAsFile()) {
  snapshotFile.deleteFile();
  backupFile.copyFileTo(snapshotFile);
 }
 return written;
}
juce::var OfficePersistenceStore::loadSnapshot() const {
 auto parseFile = [](const juce::File& file) -> juce::var {
  if (!file.existsAsFile()) return {};
  juce::var parsed;
  const auto parseResult = juce::JSON::parse(file.loadFileAsString(), parsed);
  return parseResult.wasOk() && parsed.isObject() ? parsed : juce::var();
 };
 const auto current = parseFile(snapshotFile);
 return current.isVoid() ? parseFile(backupFile) : current;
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
