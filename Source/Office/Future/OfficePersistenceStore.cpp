#include "OfficePersistenceStore.h"
#include <memory>
#include <utility>
namespace mbp::office {
namespace
{
constexpr juce::int64 maximumJournalBytes = 64 * 1024 * 1024;
constexpr int maximumEventBytes = 1024 * 1024;
}
OfficePersistenceStore::OfficePersistenceStore(juce::File file)
 : storageFile(std::move(file)),
   snapshotFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.json")),
   backupFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.backup.json")) {}
bool OfficePersistenceStore::setStorageFile(const juce::File& newFile, juce::String& error) {
 if (newFile == juce::File() || newFile.isDirectory()) { error = "Invalid Office journal path."; return false; }
 const auto parent = newFile.getParentDirectory();
 if (!parent.createDirectory().wasOk() && !parent.isDirectory()) { error = "Could not create the new Office journal folder."; return false; }
 const auto newSnapshot = newFile.getSiblingFile(newFile.getFileNameWithoutExtension() + ".snapshot.json");
 const auto newBackup = newFile.getSiblingFile(newFile.getFileNameWithoutExtension() + ".snapshot.backup.json");
 auto copyIfMissing = [&error](const juce::File& source, const juce::File& destination) {
  if (!source.existsAsFile()) return true;
  if (destination.existsAsFile())
  {
   if (source.getSize() == destination.getSize()) return true;
   error = "Destination already contains a different-sized " + destination.getFileName()
         + "; migration stopped without overwriting either copy.";
   return false;
  }
  if (source.copyFileTo(destination) && destination.existsAsFile()
      && destination.getSize() == source.getSize()) return true;
  error = "Could not verify migrated file " + source.getFileName() + " in the selected Office folder.";
  return false;
 };
 if (!copyIfMissing(storageFile, newFile)
     || !copyIfMissing(snapshotFile, newSnapshot)
     || !copyIfMissing(backupFile, newBackup)) return false;
 storageFile = newFile;
 snapshotFile = newSnapshot;
 backupFile = newBackup;
 return isReady();
}
bool OfficePersistenceStore::importLegacyFiles(const juce::File& legacyJournal, juce::String& error) {
 if (legacyJournal == juce::File()) return true;
 const auto legacySnapshot = legacyJournal.getSiblingFile(legacyJournal.getFileNameWithoutExtension() + ".snapshot.json");
 const auto legacyBackup = legacyJournal.getSiblingFile(legacyJournal.getFileNameWithoutExtension() + ".snapshot.backup.json");
 auto copyIfMissing = [&error](const juce::File& source, const juce::File& destination) {
  if (!source.existsAsFile()) return true;
  if (destination.existsAsFile())
  {
   if (source.getSize() == destination.getSize()) return true;
   error = "Legacy import found a different-sized destination file: " + destination.getFileName();
   return false;
  }
  if (source.copyFileTo(destination) && destination.existsAsFile()
      && destination.getSize() == source.getSize()) return true;
  error = "Could not verify imported legacy Office file: " + source.getFileName();
  return false;
 };
 return copyIfMissing(legacyJournal, storageFile)
     && copyIfMissing(legacySnapshot, snapshotFile)
     && copyIfMissing(legacyBackup, backupFile);
}
bool OfficePersistenceStore::isReady() const {
 if (storageFile.getFileName().isEmpty() || storageFile.isDirectory()) return false;
 const auto parent = storageFile.getParentDirectory();
 return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}
bool OfficePersistenceStore::appendEvent(const juce::var& event) {
 if (!isReady() || event.isVoid() || event.isUndefined()) return false;
 std::unique_ptr<juce::FileOutputStream> stream(storageFile.createOutputStream());
 if (stream == nullptr || !stream->openedOk()) return false;
 // Explicitly seek to EOF: the journal must never overwrite earlier events.
 if (!stream->setPosition(storageFile.getSize())) return false;
 const auto line = juce::JSON::toString(event, true) + "\n";
 if (line.getNumBytesAsUTF8() > maximumEventBytes
     || storageFile.getSize() > maximumJournalBytes - line.getNumBytesAsUTF8())
  return false;
 if (!stream->writeText(line, false, false, "\n")) return false;
 stream->flush();
 return stream->getStatus().wasOk();
}
bool OfficePersistenceStore::saveSnapshot(const juce::var& snapshot) {
 if (!isReady() || snapshot.isVoid() || snapshot.isUndefined()) return false;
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
juce::Array<juce::var> OfficePersistenceStore::loadEvents() const {
 juce::Array<juce::var> events;
 if (!storageFile.existsAsFile() || storageFile.getSize() > maximumJournalBytes) return events;
 juce::StringArray lines;
 lines.addLines(storageFile.loadFileAsString());
 for (const auto& line : lines) {
  if (events.size() >= 100000) break;
  if (line.trim().isEmpty() || line.getNumBytesAsUTF8() > maximumEventBytes) continue;
  juce::var parsed;
  const auto parseResult = juce::JSON::parse(line, parsed);
  if (parseResult.wasOk()) events.add(parsed);
 }
 return events;
}
}
