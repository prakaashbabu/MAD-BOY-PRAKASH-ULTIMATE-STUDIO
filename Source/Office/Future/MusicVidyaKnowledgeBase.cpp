#include "MusicVidyaKnowledgeBase.h"
#include "BinaryData.h"

namespace mbp::office
{
namespace
{
juce::String resourceText(const char* name)
{
    int size = 0;
    const auto* bytes = BinaryData::getNamedResource(name, size);
    return bytes != nullptr && size > 0 ? juce::String::fromUTF8(bytes, size) : juce::String();
}
}

MusicVidyaKnowledgeBase::MusicVidyaKnowledgeBase()
{
    const auto manifestText = resourceText("music_vidya_manifest_json");
    manifest = juce::JSON::parse(manifestText);
    const bool hindi = load("hindi_music_curriculum_json", "Hindi");
    const bool odia = load("odia_music_curriculum_json", "Odia");
    const bool sambalpuri = load("sambalpuri_music_curriculum_json", "Sambalpuri");

    bool manifestValid = manifest.isObject()
        && manifest.getProperty("schema_version", {}).toString().isNotEmpty()
        && manifest.getProperty("dataset_id", {}).toString().isNotEmpty();
    const auto declarations = manifest.getProperty("language_datasets", {});
    manifestValid = manifestValid && declarations.getArray() != nullptr
        && declarations.getArray()->size() == 3;
    if (manifestValid)
    {
        juce::StringArray declaredFiles;
        juce::StringArray declaredLanguages;
        for (const auto& declaration : *declarations.getArray())
        {
            const auto file = declaration.getProperty("file", {}).toString().trim();
            const auto languageCode = declaration.getProperty("language", {}).toString().trim();
            const auto scope = declaration.getProperty("scope", {}).toString().trim();
            if (file.isEmpty() || languageCode.isEmpty() || scope.isEmpty()
                || declaredFiles.contains(file) || declaredLanguages.contains(languageCode))
            {
                manifestValid = false;
                break;
            }
            declaredFiles.add(file);
            declaredLanguages.add(languageCode);
        }
    }
    ready = manifestValid && hindi && odia && sambalpuri
        && datasets.size() == 3 && hasLanguage("Hindi")
        && hasLanguage("Odia") && hasLanguage("Sambalpuri");
}

bool MusicVidyaKnowledgeBase::load(const char* resourceName, const char* language)
{
    const auto parsed = juce::JSON::parse(resourceText(resourceName));
    if (!parsed.isObject())
        return false;
    const auto datasetId = parsed.getProperty("dataset_id", {}).toString().trim();
    const auto declaredLanguage = parsed.getProperty("language", {}).toString().trim();
    const auto modules = parsed.getProperty("modules", {});
    const auto sources = parsed.getProperty("sources", {});
    if (datasetId.isEmpty() || declaredLanguage.isEmpty()
        || !declaredLanguage.equalsIgnoreCase(language)
        || modules.getArray() == nullptr || modules.getArray()->isEmpty()
        || sources.getArray() == nullptr || sources.getArray()->isEmpty())
        return false;
    for (const auto& existing : datasets)
        if (existing.id == datasetId || existing.language.equalsIgnoreCase(language))
            return false;
    for (const auto& source : *sources.getArray())
    {
        const auto title = source.getProperty("title", {}).toString().trim();
        const auto publisher = source.getProperty("publisher_or_author", {}).toString().trim();
        const auto url = source.getProperty("url", {}).toString().trim();
        const auto accessed = source.getProperty("accessed_on", {}).toString().trim();
        const auto scope = source.getProperty("claim_scope", {}).toString().trim();
        const bool validAccessDate = accessed.length() == 10
            && accessed[4] == '-' && accessed[7] == '-'
            && accessed.substring(0, 4).containsOnly("0123456789")
            && accessed.substring(5, 7).containsOnly("0123456789")
            && accessed.substring(8, 10).containsOnly("0123456789");
        if (title.isEmpty() || publisher.isEmpty() || !validAccessDate || scope.isEmpty()
            || !url.startsWithIgnoreCase("https://"))
            return false;
    }
    Dataset item;
    item.language = language;
    item.id = datasetId;
    item.document = parsed;
    datasets.push_back(std::move(item));
    return true;
}

bool MusicVidyaKnowledgeBase::hasLanguage(const juce::String& language) const
{
    for (const auto& dataset : datasets)
        if (dataset.language.equalsIgnoreCase(language))
            return true;
    return false;
}

juce::String MusicVidyaKnowledgeBase::summarize(const Dataset& dataset) const
{
    juce::String result;
    result << dataset.language << " curriculum (" << dataset.id << "): ";
    const auto modules = dataset.document.getProperty("modules", {});
    if (const auto* array = modules.getArray())
    {
        for (int i = 0; i < array->size(); ++i)
        {
            const auto module = array->getReference(i);
            if (i != 0) result << "; ";
            result << module.getProperty("title", module.getProperty("id", "Module")).toString();
        }
    }
    const auto traditions = dataset.document.getProperty("tradition_map", {});
    if (const auto* array = traditions.getArray())
    {
        result << ". Tradition references: ";
        for (int i = 0; i < array->size(); ++i)
        {
            if (i != 0) result << ", ";
            result << array->getReference(i).getProperty("name", "regional form").toString();
        }
    }
    const auto sources = dataset.document.getProperty("sources", {});
    if (const auto* array = sources.getArray())
    {
        result << ". Declared source references: ";
        for (int i = 0; i < array->size(); ++i)
        {
            const auto source = array->getReference(i);
            if (i != 0) result << "; ";
            result << source.getProperty("title", {}).toString()
                   << " — " << source.getProperty("publisher_or_author", {}).toString()
                   << " [" << source.getProperty("url", {}).toString() << "]"
                   << " (accessed " << source.getProperty("accessed_on", {}).toString()
                   << "; scope: " << source.getProperty("claim_scope", {}).toString() << ")";
        }
    }
    const auto instruments = dataset.document.getProperty("instruments", {});
    if (const auto* array = instruments.getArray())
    {
        result << ". Instrument roles: ";
        for (int i = 0; i < array->size(); ++i)
        {
            const auto instrument = array->getReference(i);
            if (i != 0) result << "; ";
            result << instrument.getProperty("name", {}).toString() << " — "
                   << instrument.getProperty("role", {}).toString();
        }
    }
    return result;
}

juce::String MusicVidyaKnowledgeBase::contextFor(const juce::String& request) const
{
    juce::String output;
    const bool asksSambalpuri = request.containsIgnoreCase("sambalpuri")
        || request.containsIgnoreCase("kosli") || request.containsIgnoreCase("western odisha");
    const bool asksOdia = asksSambalpuri || request.containsIgnoreCase("odia")
        || request.containsIgnoreCase("odissi");
    const bool asksHindi = request.containsIgnoreCase("hindi")
        || request.containsIgnoreCase("hindustani") || request.containsIgnoreCase("bhajan")
        || request.containsIgnoreCase("ghazal");
    for (const auto& dataset : datasets)
    {
        const bool include = (asksSambalpuri && dataset.language == "Sambalpuri")
            || (asksOdia && dataset.language == "Odia")
            || (asksHindi && dataset.language == "Hindi")
            || (!asksSambalpuri && !asksOdia && !asksHindi);
        if (include)
        {
            if (output.isNotEmpty()) output << "\n";
            output << summarize(dataset);
        }
    }
    if (output.isEmpty())
        output = "No matching curriculum entry found; do not invent regional conventions.";
    return output;
}

juce::String MusicVidyaKnowledgeBase::manifestSummary() const
{
    return juce::JSON::toString(manifest, true);
}
}
