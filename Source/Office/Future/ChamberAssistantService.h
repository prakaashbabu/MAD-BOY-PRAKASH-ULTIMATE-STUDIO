#pragma once
#include "OfficeWorker.h"
#include "../../Core/ConfigService.h"

namespace mbp::office
{
class ChamberAssistantService final : public OfficeWorker
{
public:
    ChamberAssistantService(OfficeCore& office, juce::File permittedRoot);
    // Constructor performs no filesystem I/O. Call initializeWorkspace() after the user selects a root.
    bool initializeWorkspace(const juce::File& root);
    bool setPermittedRoot(const juce::File& root) { return initializeWorkspace(root); }
    bool loadRootFromSettings(const ConfigService& settings);
    bool saveRootToSettings(ConfigService& settings) const;
    bool importFile(const juce::File& source, const juce::String& destinationRelativePath);
    bool exportFile(const juce::String& sourceRelativePath, const juce::File& destination);
    bool workspaceReady() const noexcept { return workspaceInitialized; }
    juce::File permittedRoot() const { return rootDirectory; }
    static constexpr juce::int64 maximumTransferBytes = 400LL * 1024LL * 1024LL;

protected:
    juce::String handleCommand(const OfficeMessage& command) override;

private:
    bool resolveSafePath(const juce::String& relativePath, juce::File& result) const;
    juce::String listFiles(const juce::String& relativePath) const;
    juce::String readTextFile(const juce::String& relativePath) const;
    juce::String createTextFile(const juce::String& relativePath, const juce::String& contents) const;
    juce::String createAutoNamedTextFile(const juce::String& relativeFolder, const juce::String& baseName,
                                         const juce::String& extension, const juce::String& contents) const;
    juce::String createFolder(const juce::String& relativePath) const;
    juce::File rootDirectory;
    bool workspaceInitialized = false;
};
}
