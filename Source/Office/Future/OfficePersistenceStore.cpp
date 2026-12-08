#include "OfficePersistenceStore.h"
#include <memory>

namespace mbp::office
{
OfficePersistenceStore::OfficePersistenceStore(juce::File file)
    : storageFile(std::move(file)),
      snapshotFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.json"))
{
}

bool OfficePersistenceStore::isReady() const
{
    return storageFile.getParentDirectory().createDirectory().wasOk();
}

bool OfficePersistenceStore::appendEvent(const juce::var& event)
{
    if (!isReady())
        return false;
    std::unique_ptr<juce::FileOutputStream> stream(storageFile.createOutputStream());
    if (stream == nullptr || !stream->openedOk())
        return false;
    stream->setPosition(stream->getTotalLength());
    stream->writeText(juce::JSON::toString(event, true) + "\n", false, false, "\n");
    return stream->flush();
}

bool OfficePersistenceStore::saveSnapshot(const juce::var& snapshot)
{
    if (!isReady())
        return false;
    const auto json = juce::JSON::toString(snapshot, true);
    return snapshotFile.replaceWithText(json);
}

juce::var OfficePersistenceStore::loadSnapshot() const
{
    if (!snapshotFile.existsAsFile())
        return {};
    juce::var parsed;
    juce::JSON::parse(snapshotFile.loadFileAsString(), parsed);
    return parsed;
}

juce::Array<juce::var> OfficePersistenceStore::loadEvents() const
{
    juce::Array<juce::var> events;
    if (!storageFile.existsAsFile())
        return events;
    juce::StringArray lines;
    lines.addLines(storageFile.loadFileAsString());
    for (const auto& line : lines)
    {
        if (line.trim().isEmpty())
            continue;
        juce::var parsed;
        if (juce::JSON::parse(line, parsed).wasOk())
            events.add(parsed);
    }
    return events;
}
}
