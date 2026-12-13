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
 int lastNonEmpty = -1;
 for (int i = 0; i < lines.size(); ++i)
  if (lines[i].trim().isNotEmpty()) lastNonEmpty = i;
 for (int i = 0; i <= lastNonEmpty; ++i) {
  if (lines[i].trim().isEmpty()) continue;
  juce::var parsed;
  if (!juce::JSON::parse(lines[i], parsed).wasOk() || !parsed.isObject()) {
   // A torn final append is recoverable; malformed interior records are not.
   if (i != lastNonEmpty) return true;
  }
 }
 return false;
}
juce::Array<juce::var> OfficePersistenceStore::loadEvents() const {
 juce::Array<juce::var> events;
 // Do not replay a valid prefix when corruption occurs before the final record.
 if (hasCorruptEvents() || !storageFile.existsAsFile()) return events;
 juce::StringArray lines;
 lines.addLines(storageFile.loadFileAsString());
 for (const auto& line : lines) {
  if (line.trim().isEmpty()) continue;
  juce::var parsed;
  if (!juce::JSON::parse(line, parsed).wasOk() || !parsed.isObject())
   break; // Ignore only a truncated final record.
  events.add(parsed);
 }
 return events;
}
}
