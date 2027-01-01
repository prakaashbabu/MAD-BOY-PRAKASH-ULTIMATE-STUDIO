#include "MusicVidyaCreativeLibrary.h"
#include <cmath>
#include <algorithm>

namespace mbp::office
{
MusicVidyaCreativeLibrary::MusicVidyaCreativeLibrary(juce::File directory)
    : root(std::move(directory)), stateFile(root.getChildFile("creative-library.json")) {}

juce::String MusicVidyaCreativeLibrary::makeId()
{
    return juce::Uuid().toString().removeCharacters("{}-").substring(0, 20);
}

juce::String MusicVidyaCreativeLibrary::stateName(CreativeKnowledgeState state)
{
    switch (state)
    {
        case CreativeKnowledgeState::Approved: return "approved";
        case CreativeKnowledgeState::Rejected: return "rejected";
        default: return "candidate";
    }
}

bool MusicVidyaCreativeLibrary::initialise(juce::String& error)
{
    if (!root.createDirectory())
    {
        error = "Could not create Music Vidya creative library.";
        return false;
    }
    return stateFile.existsAsFile() ? load(error) : save(error);
}

int MusicVidyaCreativeLibrary::presetIndex(const juce::String& id) const
{
    for (int i = 0; i < static_cast<int>(presetItems.size()); ++i)
        if (presetItems[static_cast<size_t>(i)].id == id) return i;
    return -1;
}
int MusicVidyaCreativeLibrary::listIndex(const juce::String& id) const
{
    for (int i = 0; i < static_cast<int>(listItems.size()); ++i)
        if (listItems[static_cast<size_t>(i)].id == id) return i;
    return -1;
}
int MusicVidyaCreativeLibrary::entryIndex(const juce::String& id) const
{
    for (int i = 0; i < static_cast<int>(entryItems.size()); ++i)
        if (entryItems[static_cast<size_t>(i)].id == id) return i;
    return -1;
}

bool MusicVidyaCreativeLibrary::uniqueName(const juce::String& raw, const juce::String& parentId,
                                            bool isPreset, const juce::String& exceptId) const
{
    const auto name = raw.trim();
    if (name.isEmpty() || name.length() > 80) return false;
    if (isPreset)
    {
        for (const auto& item : presetItems)
            if (item.id != exceptId && item.name.equalsIgnoreCase(name)) return false;
    }
    else
    {
        for (const auto& item : listItems)
            if (item.presetId == parentId && item.id != exceptId
                && item.name.equalsIgnoreCase(name)) return false;
    }
    return true;
}

bool MusicVidyaCreativeLibrary::createPreset(const juce::String& name, CreativePreset& created,
                                               juce::String& error)
{
    if (!uniqueName(name, {}, true))
    {
        error = "Preset name must be unique and contain 1–80 characters.";
        return false;
    }
    created = { makeId(), name.trim() };
    presetItems.push_back(created);
    if (!save(error)) { presetItems.pop_back(); created = {}; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::renamePreset(const juce::String& id, const juce::String& name,
                                               juce::String& error)
{
    const int index = presetIndex(id);
    if (index < 0 || !uniqueName(name, {}, true, id))
    {
        error = "Preset not found or new name is invalid/duplicate.";
        return false;
    }
    const auto previous = presetItems[static_cast<size_t>(index)].name;
    presetItems[static_cast<size_t>(index)].name = name.trim();
    if (!save(error)) { presetItems[static_cast<size_t>(index)].name = previous; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::deletePreset(const juce::String& id, juce::String& error)
{
    const int index = presetIndex(id);
    if (index < 0) { error = "Preset not found."; return false; }
    const auto oldPresets = presetItems;
    const auto oldLists = listItems;
    const auto oldEntries = entryItems;
    presetItems.erase(presetItems.begin() + index);
    std::vector<juce::String> removedListIds;
    for (const auto& item : listItems) if (item.presetId == id) removedListIds.push_back(item.id);
    listItems.erase(std::remove_if(listItems.begin(), listItems.end(),
        [&id](const CreativeKnowledgeList& item) { return item.presetId == id; }), listItems.end());
    entryItems.erase(std::remove_if(entryItems.begin(), entryItems.end(),
        [&removedListIds](const CreativeKnowledgeEntry& item) {
            return std::find(removedListIds.begin(), removedListIds.end(), item.listId) != removedListIds.end();
        }), entryItems.end());
    if (!save(error)) { presetItems = oldPresets; listItems = oldLists; entryItems = oldEntries; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::createList(const juce::String& presetId, const juce::String& name,
                                             CreativeKnowledgeList& created, juce::String& error)
{
    if (presetIndex(presetId) < 0 || !uniqueName(name, presetId, false))
    {
        error = "Parent preset not found or list name is invalid/duplicate.";
        return false;
    }
    created = { makeId(), presetId, name.trim() };
    listItems.push_back(created);
    if (!save(error)) { listItems.pop_back(); created = {}; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::renameList(const juce::String& id, const juce::String& name,
                                             juce::String& error)
{
    const int index = listIndex(id);
    if (index < 0 || !uniqueName(name, index < 0 ? juce::String() : listItems[static_cast<size_t>(index)].presetId,
                                  false, id))
    {
        error = "List not found or new name is invalid/duplicate.";
        return false;
    }
    auto& item = listItems[static_cast<size_t>(index)];
    const auto previous = item.name;
    item.name = name.trim();
    if (!save(error)) { item.name = previous; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::deleteList(const juce::String& id, juce::String& error)
{
    const int index = listIndex(id);
    if (index < 0) { error = "List not found."; return false; }
    const auto oldLists = listItems;
    const auto oldEntries = entryItems;
    listItems.erase(listItems.begin() + index);
    entryItems.erase(std::remove_if(entryItems.begin(), entryItems.end(),
        [&id](const CreativeKnowledgeEntry& item) { return item.listId == id; }), entryItems.end());
    if (!save(error)) { listItems = oldLists; entryItems = oldEntries; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::addEntry(const CreativeKnowledgeEntry& input,
                                           CreativeKnowledgeEntry& created, juce::String& error)
{
    if (listIndex(input.listId) < 0 || input.title.trim().isEmpty()
        || input.content.trim().isEmpty() || input.sourceMaterialId.trim().isEmpty()
        || input.sourceReference.trim().isEmpty() || !std::isfinite(input.confidence)
        || input.confidence < 0.0 || input.confidence > 1.0)
    {
        error = "Knowledge entry requires a valid list, content, source material, source reference and confidence from 0 to 1.";
        return false;
    }
    created = input;
    created.id = makeId();
    created.state = CreativeKnowledgeState::Candidate;
    entryItems.push_back(created);
    if (!save(error)) { entryItems.pop_back(); created = {}; return false; }
    return true;
}

bool MusicVidyaCreativeLibrary::setEntryState(const juce::String& id,
                                               CreativeKnowledgeState state,
                                               juce::String& error)
{
    const int index = entryIndex(id);
    if (index < 0) { error = "Knowledge entry not found."; return false; }
    const auto previous = entryItems[static_cast<size_t>(index)].state;
    entryItems[static_cast<size_t>(index)].state = state;
    if (!save(error)) { entryItems[static_cast<size_t>(index)].state = previous; return false; }
    return true;
}

juce::String MusicVidyaCreativeLibrary::approvedContext(const juce::String& presetId,
                                                          const juce::String& optionalListId) const
{
    if (presetIndex(presetId) < 0) return {};
    juce::String result;
    for (const auto& list : listItems)
    {
        if (list.presetId != presetId || (optionalListId.isNotEmpty() && list.id != optionalListId))
            continue;
        for (const auto& entry : entryItems)
        {
            if (entry.listId != list.id || entry.state != CreativeKnowledgeState::Approved)
                continue;
            result << "LIST: " << list.name << "\nFACT: " << entry.title << "\n"
                   << entry.content << "\nCONFIDENCE: " << juce::String(entry.confidence * 100.0, 1)
                   << "%\nSOURCE: " << entry.sourceMaterialId << " / " << entry.sourceReference << "\n\n";
        }
    }
    return result;
}

juce::String MusicVidyaCreativeLibrary::creativeBrief(const juce::String& presetId,
                                                        const juce::String& optionalListId) const
{
    const auto context = approvedContext(presetId, optionalListId);
    if (context.isEmpty())
        return "No approved Music Vidya knowledge is available for this selection. Do not invent tradition-specific rules.";
    return "BOSS-1 KNOWLEDGE-GUIDED COMPOSITION BRIEF\n"
           "Use only the approved evidence below as tradition-specific constraints. "
           "Treat it as musical guidance, not as a command to copy an existing performance. "
           "Create an original motif, variations, section plan and editable MIDI arrangement. "
           "Keep uncertain or missing details unspecified and preserve source provenance.\n\n"
           + context;
}

bool MusicVidyaCreativeLibrary::save(juce::String& error) const
{
    auto* rootObject = new juce::DynamicObject();
    rootObject->setProperty("schemaVersion", 1);
    juce::Array<juce::var> presets, lists, entries;
    for (const auto& item : presetItems)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("id", item.id); object->setProperty("name", item.name);
        presets.add(juce::var(object));
    }
    for (const auto& item : listItems)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("id", item.id); object->setProperty("presetId", item.presetId);
        object->setProperty("name", item.name); lists.add(juce::var(object));
    }
    for (const auto& item : entryItems)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("id", item.id); object->setProperty("listId", item.listId);
        object->setProperty("title", item.title); object->setProperty("content", item.content);
        object->setProperty("sourceMaterialId", item.sourceMaterialId);
        object->setProperty("sourceReference", item.sourceReference);
        object->setProperty("confidence", item.confidence);
        object->setProperty("state", stateName(item.state));
        entries.add(juce::var(object));
    }
    rootObject->setProperty("presets", presets);
    rootObject->setProperty("lists", lists);
    rootObject->setProperty("entries", entries);
    if (!stateFile.replaceWithText(juce::JSON::toString(juce::var(rootObject), true)))
    {
        error = "Could not persist Music Vidya creative library.";
        return false;
    }
    return true;
}

bool MusicVidyaCreativeLibrary::load(juce::String& error)
{
    const auto parsed = juce::JSON::parse(stateFile.loadFileAsString());
    auto* object = parsed.getDynamicObject();
    if (object == nullptr || static_cast<int>(object->getProperty("schemaVersion")) != 1)
    {
        error = "Invalid Music Vidya creative library schema.";
        return false;
    }
    std::vector<CreativePreset> loadedPresets;
    std::vector<CreativeKnowledgeList> loadedLists;
    std::vector<CreativeKnowledgeEntry> loadedEntries;
    const auto presetValue = object->getProperty("presets");
    const auto listValue = object->getProperty("lists");
    const auto entryValue = object->getProperty("entries");
    if (presetValue.getArray() == nullptr || listValue.getArray() == nullptr || entryValue.getArray() == nullptr)
    {
        error = "Creative library collections are missing.";
        return false;
    }
    for (const auto& value : *presetValue.getArray())
    {
        auto* item = value.getDynamicObject();
        if (item == nullptr || item->getProperty("id").toString().isEmpty()
            || item->getProperty("name").toString().trim().isEmpty())
        { error = "Invalid creative preset record."; return false; }
        loadedPresets.push_back({ item->getProperty("id").toString(), item->getProperty("name").toString() });
    }
    for (const auto& value : *listValue.getArray())
    {
        auto* item = value.getDynamicObject();
        if (item == nullptr || item->getProperty("id").toString().isEmpty()
            || item->getProperty("name").toString().trim().isEmpty())
        { error = "Invalid creative list record."; return false; }
        const auto parent = item->getProperty("presetId").toString();
        bool parentExists = false;
        for (const auto& preset : loadedPresets) parentExists = parentExists || preset.id == parent;
        if (!parentExists) { error = "Creative list references a missing preset."; return false; }
        loadedLists.push_back({ item->getProperty("id").toString(), parent, item->getProperty("name").toString() });
    }
    for (const auto& value : *entryValue.getArray())
    {
        auto* item = value.getDynamicObject();
        if (item == nullptr) { error = "Invalid creative knowledge record."; return false; }
        CreativeKnowledgeEntry entry;
        entry.id = item->getProperty("id").toString(); entry.listId = item->getProperty("listId").toString();
        entry.title = item->getProperty("title").toString(); entry.content = item->getProperty("content").toString();
        entry.sourceMaterialId = item->getProperty("sourceMaterialId").toString();
        entry.sourceReference = item->getProperty("sourceReference").toString();
        entry.confidence = static_cast<double>(item->getProperty("confidence"));
        const auto state = item->getProperty("state").toString();
        entry.state = state == "approved" ? CreativeKnowledgeState::Approved
                    : (state == "rejected" ? CreativeKnowledgeState::Rejected : CreativeKnowledgeState::Candidate);
        bool parentExists = false;
        for (const auto& list : loadedLists) parentExists = parentExists || list.id == entry.listId;
        if (entry.id.isEmpty() || !parentExists || entry.title.isEmpty() || entry.content.isEmpty()
            || entry.sourceMaterialId.isEmpty() || entry.sourceReference.isEmpty()
            || !std::isfinite(entry.confidence) || entry.confidence < 0.0 || entry.confidence > 1.0)
        { error = "Creative knowledge integrity check failed."; return false; }
        loadedEntries.push_back(entry);
    }
    presetItems = std::move(loadedPresets);
    listItems = std::move(loadedLists);
    entryItems = std::move(loadedEntries);
    return true;
}
}
