#pragma once
#include <JuceHeader.h>

namespace mbp::office
{
class OfficePersistenceStore
{
public:
    explicit OfficePersistenceStore(juce::File storageFile);
    bool isReady() const;
    bool setStorageFile(const juce::File& newFile, juce::String& error);
    bool importLegacyFiles(const juce::File& legacyJournal, juce::String& error);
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
