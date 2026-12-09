#pragma once
#include "OfficeWorker.h"

namespace mbp::office
{
class ChamberAssistantService final : public OfficeWorker
{
public:
    ChamberAssistantService(OfficeCore& office, juce::File permittedRoot);
    bool setPermittedRoot(const juce::File& root);
    juce::File permittedRoot() const { return rootDirectory; }

protected:
    juce::String handleCommand(const OfficeMessage& command) override;

private:
    bool resolveSafePath(const juce::String& relativePath, juce::File& result) const;
    juce::String listFiles(const juce::String& relativePath) const;
    juce::String readTextFile(const juce::String& relativePath) const;
    juce::String createDirectory(const juce::String& relativePath) const;
    juce::String writeTextFile(const juce::String& relativePath, const juce::String& contents) const;
    juce::File rootDirectory;
};
}
