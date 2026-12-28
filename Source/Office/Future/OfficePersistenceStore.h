#pragma once
#include <JuceHeader.h>

namespace mbp::office
{
class OfficePersistenceStore
{
public:
    explicit OfficePersistenceStore(juce::File storageFile);
    bool isReady() const;
    // Rebinds storage after safely migrating existing journal and snapshots.
    bool relocateTo(juce::File newStorageFile);
    bool appendEvent(const juce::var& event);
    bool saveSnapshot(const juce::var& snapshot);
    juce::var loadSnapshot() const;
    juce::Array<juce::var> loadEvents() const;
    // True only when every non-empty journal line is valid JSON object data.
    bool hasCorruptEvents() const;
    bool isHealthy() const;
    juce::String healthMessage() const;
    juce::String recoveryMessage() const;
    const juce::File& file() const noexcept { return storageFile; }

private:
    juce::File storageFile;
    juce::File snapshotFile;
    juce::File backupFile;
    juce::String lastWriteError;
    mutable juce::String lastRecoveryWarning;
    void recordWriteError(const juce::String& message);
};
}
