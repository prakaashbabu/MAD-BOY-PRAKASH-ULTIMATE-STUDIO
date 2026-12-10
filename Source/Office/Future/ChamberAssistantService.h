#pragma once
#include "OfficeWorker.h"
#include "../../Core/ConfigService.h"
namespace mbp::office
{
class ChamberAssistantService final : public OfficeWorker
{
public:
    ChamberAssistantService(OfficeCore& office, juce::File permittedRoot);
    bool setPermittedRoot(const juce::File& root);
    bool loadRootFromSettings(const ConfigService& settings);
    bool saveRootToSettings(ConfigService& settings) const;
    bool importFile(const juce::File& source, const juce::String& destinationRelativePath);
    bool exportFile(const juce::String& sourceRelativePath, const juce::File& destination);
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
