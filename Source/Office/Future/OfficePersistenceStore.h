#pragma once
#include <JuceHeader.h>

namespace mbp::office
{
class OfficePersistenceStore
{
public:
    static constexpr juce::int64 maximumJournalBytes = 64LL * 1024 * 1024;
    static constexpr juce::int64 maximumSnapshotBytes = 8LL * 1024 * 1024;
    static constexpr juce::int64 maximumEventBytes = 1024LL * 1024;
    static constexpr int maximumLoadedEvents = 100000;
    explicit OfficePersistenceStore(juce::File storageFile);
    bool isReady() const;
    bool appendEvent(const juce::var& event);
    bool saveSnapshot(const juce::var& snapshot);
    juce::var loadSnapshot() const;
    juce::Array<juce::var> loadEvents() const;
    const juce::File& file() const noexcept { return storageFile; }

private:
    juce::File storageFile;
    juce::File snapshotFile;
    juce::File backupFile;
};
}
