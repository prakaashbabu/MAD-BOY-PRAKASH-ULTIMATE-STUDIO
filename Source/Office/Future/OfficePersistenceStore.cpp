#include "OfficePersistenceStore.h"
#include <memory>
#include <utility>
namespace mbp::office {
OfficePersistenceStore::OfficePersistenceStore(juce::File file)
 : storageFile(std::move(file)),
   snapshotFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.json")),
   backupFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.backup.json")) {}
bool OfficePersistenceStore::isReady() const {
 if (storageFile.getFileName().isEmpty() || storageFile.isDirectory()) return false;
 const auto parent = storageFile.getParentDirectory();
 return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}
bool OfficePersistenceStore::appendEvent(const juce::var& event) {
 if (!isReady() || event.isVoid() || event.isUndefined()) return false;
 const auto line = juce::JSON::toString(event, true) + "\n";
 const auto lineBytes = static_cast<juce::int64>(line.getNumBytesAsUTF8());
 const auto currentBytes = storageFile.existsAsFile() ? storageFile.getSize() : 0;
 if (lineBytes <= 1 || lineBytes > maximumEventBytes
     || currentBytes < 0 || currentBytes > maximumJournalBytes - lineBytes)
  return false;
 std::unique_ptr<juce::FileOutputStream> stream(storageFile.createOutputStream());
 if (stream == nullptr || !stream->openedOk()) return false;
 // Explicitly seek to EOF: the journal must never overwrite earlier events.
 if (!stream->setPosition(storageFile.getSize())) return false;
 if (!stream->writeText(line, false, false, "\n")) return false;
 stream->flush();
 return stream->getStatus().wasOk();
}
bool OfficePersistenceStore::saveSnapshot(const juce::var& snapshot) {
 if (!isReady() || snapshot.isVoid() || snapshot.isUndefined()) return false;
 const auto serialized = juce::JSON::toString(snapshot, true);
 if (serialized.getNumBytesAsUTF8() <= 0
     || serialized.getNumBytesAsUTF8() > maximumSnapshotBytes) return false;
 // Keep the last known-good snapshot before replacing the current one.
 if (snapshotFile.existsAsFile()) {
  backupFile.deleteFile();
  if (!snapshotFile.copyFileTo(backupFile)) return false;
 }
 const auto written = snapshotFile.replaceWithText(serialized);
 if (!written && backupFile.existsAsFile()) {
  snapshotFile.deleteFile();
  backupFile.copyFileTo(snapshotFile);
 }
 return written;
}
juce::var OfficePersistenceStore::loadSnapshot() const {
 auto parseFile = [](const juce::File& file) -> juce::var {
  if (!file.existsAsFile() || file.getSize() <= 0
      || file.getSize() > maximumSnapshotBytes) return {};
  juce::var parsed;
  const auto parseResult = juce::JSON::parse(file.loadFileAsString(), parsed);
  return parseResult.wasOk() && parsed.isObject() ? parsed : juce::var();
 };
 const auto current = parseFile(snapshotFile);
 return current.isVoid() ? parseFile(backupFile) : current;
}
juce::Array<juce::var> OfficePersistenceStore::loadEvents() const {
 juce::Array<juce::var> events;
 if (!storageFile.existsAsFile()) return events;
 const auto journalBytes = storageFile.getSize();
 if (journalBytes <= 0 || journalBytes > maximumJournalBytes) return events;
 juce::FileInputStream stream(storageFile);
 if (!stream.openedOk()) return events;
 while (!stream.isExhausted() && events.size() < maximumLoadedEvents)
 {
  const auto line = stream.readNextLine();
  if (line.isEmpty()) continue;
  if (line.getNumBytesAsUTF8() > maximumEventBytes) continue;
  juce::var parsed;
  const auto parseResult = juce::JSON::parse(line, parsed);
  if (parseResult.wasOk() && parsed.isObject()) events.add(parsed);
 }
 return events;
}
}
