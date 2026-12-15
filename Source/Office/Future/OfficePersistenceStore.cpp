#include "OfficePersistenceStore.h"
#include <memory>
#include <utility>
namespace mbp::office {
OfficePersistenceStore::OfficePersistenceStore(juce::File file)
 : storageFile(std::move(file)),
   snapshotFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.json")) {}
bool OfficePersistenceStore::isReady() const {
 if (storageFile.getFileName().isEmpty() || storageFile.isDirectory()) return false;
 const auto parent = storageFile.getParentDirectory();
 return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}
bool OfficePersistenceStore::setStorageFile(const juce::File& nextFile) {
 if (nextFile.getFileName().isEmpty() || nextFile.isDirectory()) return false;
 const auto parent = nextFile.getParentDirectory();
 if (!parent.exists() && !parent.createDirectory()) return false;
 if (nextFile == storageFile) return true;

 const auto nextSnapshot = nextFile.getSiblingFile(
     nextFile.getFileNameWithoutExtension() + ".snapshot.json");

 // Merge append-only journal lines when returning to a previously used root.
 // Existing destination records are retained; source lines are appended once.
 if (storageFile.existsAsFile()) {
  if (nextFile.existsAsFile()) {
   juce::StringArray merged;
   merged.addLines(nextFile.loadFileAsString());
   juce::StringArray sourceLines;
   sourceLines.addLines(storageFile.loadFileAsString());
   for (const auto& line : sourceLines)
    if (line.trim().isNotEmpty() && !merged.contains(line))
     merged.add(line);
   if (!nextFile.replaceWithText(merged.joinIntoString("\n") + "\n"))
    return false;
  } else if (!storageFile.copyFileTo(nextFile)) {
   return false;
  }
 }

 // Keep the newest valid snapshot. A malformed destination is never overwritten.
 if (snapshotFile.existsAsFile()) {
  if (!nextSnapshot.existsAsFile()) {
   if (!snapshotFile.copyFileTo(nextSnapshot)) return false;
  } else {
   juce::var sourceValue, destinationValue;
   const auto sourceText = snapshotFile.loadFileAsString();
   const auto destinationText = nextSnapshot.loadFileAsString();
   if (juce::JSON::parse(sourceText, sourceValue).wasOk()
       && sourceValue.isObject()
       && juce::JSON::parse(destinationText, destinationValue).wasOk()
       && destinationValue.isObject()) {
    const auto sourceTime = sourceValue.getProperty("savedAt", {}).toString();
    const auto destinationTime = destinationValue.getProperty("savedAt", {}).toString();
    if (sourceTime.isNotEmpty() && sourceTime > destinationTime
        && !nextSnapshot.replaceWithText(sourceText))
     return false;
   }
  }
 }
 storageFile = nextFile;
 snapshotFile = nextSnapshot;
 return true;
}
bool OfficePersistenceStore::appendEvent(const juce::var& event) {
 if (!isReady() || event.isVoid() || event.isUndefined()) return false;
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
 if (!isReady() || snapshot.isVoid() || snapshot.isUndefined()) return false;
 return snapshotFile.replaceWithText(juce::JSON::toString(snapshot, true));
}
juce::var OfficePersistenceStore::loadSnapshot() const {
 if (!snapshotFile.existsAsFile()) return {};
 juce::var parsed;
 const auto parseResult = juce::JSON::parse(snapshotFile.loadFileAsString(), parsed);
 return parseResult.wasOk() ? parsed : juce::var();
}
juce::Array<juce::var> OfficePersistenceStore::loadEvents() const {
 juce::Array<juce::var> events;
 if (!storageFile.existsAsFile()) return events;
 juce::StringArray lines;
 lines.addLines(storageFile.loadFileAsString());
 for (const auto& line : lines) {
  if (line.trim().isEmpty()) continue;
  juce::var parsed;
  const auto parseResult = juce::JSON::parse(line, parsed);
  if (parseResult.wasOk()) events.add(parsed);
 }
 return events;
}
}
