#include "OfficePersistenceStore.h"
#include <memory>
#include <utility>

namespace mbp::office
{
OfficePersistenceStore::OfficePersistenceStore(juce::File file)
    : storageFile(std::move(file)),
      snapshotFile(storageFile.getSiblingFile(storageFile.getFileNameWithoutExtension() + ".snapshot.json"))
{
}

bool OfficePersistenceStore::isReady() const
{
    const auto parent = storageFile.getParentDirectory();
    return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}

bool OfficePersistenceStore::appendEvent(const juce::var& event)
{
    if (!isReady())
        return false;

    std::unique_ptr<juce::FileOutputStream> stream(storageFile.createOutputStream());
    if (stream == nullptr || !stream->openedOk())
        return false;

    if (!stream->setPosition(storageFile.getSize()))
        return false;

    stream->writeText(juce::JSON::toString(event, true) + "\n", false, false, "\n");
    stream->flush();
    return stream->getStatus().wasOk();
}

bool OfficePersistenceStore::saveSnapshot(const juce::var& snapshot)
{
    if (!isReady())
        return false;

    return snapshotFile.replaceWithText(juce::JSON::toString(snapshot, true));
}

juce::var OfficePersistenceStore::loadSnapshot() const
{
    if (!snapshotFile.existsAsFile())
        return {};

    juce::var parsed;
    const auto parseResult = juce::JSON::parse(snapshotFile.loadFileAsString(), parsed);
    return parseResult.wasOk() ? parsed : juce::var();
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
        const auto parseResult = juce::JSON::parse(line, parsed);
        if (parseResult.wasOk())
            events.add(parsed);
    }
    return events;
}
}
