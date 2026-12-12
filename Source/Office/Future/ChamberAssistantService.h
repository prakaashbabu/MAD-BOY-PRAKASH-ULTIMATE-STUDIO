#pragma once
#include "OfficeWorker.h"

namespace mbp::office
{
class ChamberAssistantService final : public OfficeWorker
{
public:
    ChamberAssistantService(OfficeCore& office, juce::File permittedRoot);
    // Constructor performs no filesystem I/O. Call initializeWorkspace() after the user selects a root.\n    bool initializeWorkspace(const juce::File& root);\n    bool workspaceReady() const noexcept { return workspaceInitialized; }
    juce::File permittedRoot() const { return rootDirectory; }

protected:
    juce::String handleCommand(const OfficeMessage& command) override;

private:
    bool resolveSafePath(const juce::String& relativePath, juce::File& result) const;
    juce::String listFiles(const juce::String& relativePath) const;
    juce::String readTextFile(const juce::String& relativePath) const;
    juce::String createTextFile(const juce::String& relativePath, const juce::String& contents) const;
    juce::String createFolder(const juce::String& relativePath) const;
    juce::File rootDirectory;\n    bool workspaceInitialized = false;
};
}
