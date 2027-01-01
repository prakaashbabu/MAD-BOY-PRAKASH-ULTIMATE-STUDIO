#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office
{
enum class CreativeKnowledgeState { Candidate, Approved, Rejected };

struct CreativePreset
{
    juce::String id, name;
};

struct CreativeKnowledgeList
{
    juce::String id, presetId, name;
};

struct CreativeKnowledgeEntry
{
    juce::String id, listId, title, content, sourceMaterialId, sourceReference;
    double confidence = 0.0;
    CreativeKnowledgeState state = CreativeKnowledgeState::Candidate;
};

class MusicVidyaCreativeLibrary final
{
public:
    explicit MusicVidyaCreativeLibrary(juce::File rootDirectory);
    bool initialise(juce::String& error);
    const std::vector<CreativePreset>& presets() const noexcept { return presetItems; }
    const std::vector<CreativeKnowledgeList>& lists() const noexcept { return listItems; }
    const std::vector<CreativeKnowledgeEntry>& entries() const noexcept { return entryItems; }

    bool createPreset(const juce::String& name, CreativePreset& created, juce::String& error);
    bool renamePreset(const juce::String& presetId, const juce::String& name, juce::String& error);
    bool deletePreset(const juce::String& presetId, juce::String& error);
    bool duplicatePreset(const juce::String& presetId, const juce::String& newName,
                         CreativePreset& created, juce::String& error);
    bool createList(const juce::String& presetId, const juce::String& name,
                    CreativeKnowledgeList& created, juce::String& error);
    bool renameList(const juce::String& listId, const juce::String& name, juce::String& error);
    bool deleteList(const juce::String& listId, juce::String& error);
    bool duplicateList(const juce::String& listId, const juce::String& newName,
                       CreativeKnowledgeList& created, juce::String& error);
    bool moveList(const juce::String& listId, const juce::String& destinationPresetId,
                  juce::String& error);
    bool deleteEntry(const juce::String& entryId, juce::String& error);
    int importExtractedText(const juce::String& presetName, const juce::String& listName,
                            const juce::String& sourceMaterialId, const juce::String& sourceType,
                            const juce::String& extractedText, juce::String& error);
    bool addEntry(const CreativeKnowledgeEntry& entry, CreativeKnowledgeEntry& created,
                  juce::String& error);
    bool setEntryState(const juce::String& entryId, CreativeKnowledgeState state,
                       juce::String& error);
    juce::String approvedContext(const juce::String& presetId,
                                 const juce::String& optionalListId = {}) const;
    bool exportPreset(const juce::String& presetId, const juce::File& destination,
                      juce::String& error) const;
    juce::String creativeBrief(const juce::String& presetId,
                               const juce::String& optionalListId = {}) const;

private:
    juce::File root, stateFile;
    std::vector<CreativePreset> presetItems;
    std::vector<CreativeKnowledgeList> listItems;
    std::vector<CreativeKnowledgeEntry> entryItems;
    static juce::String makeId();
    static juce::String stateName(CreativeKnowledgeState state);
    bool save(juce::String& error) const;
    bool load(juce::String& error);
    int presetIndex(const juce::String& id) const;
    int listIndex(const juce::String& id) const;
    int entryIndex(const juce::String& id) const;
    bool uniqueName(const juce::String& name, const juce::String& parentId,
                    bool isPreset, const juce::String& exceptId = {}) const;
};
}
