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
    ready = !manifest.isVoid() && hindi && odia && sambalpuri;
}

bool MusicVidyaKnowledgeBase::load(const char* resourceName, const char* language)
{
    const auto parsed = juce::JSON::parse(resourceText(resourceName));
    if (!parsed.isObject())
        return false;
    Dataset item;
    item.language = language;
    item.id = parsed.getProperty("dataset_id", {}).toString();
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

    const auto status = dataset.document.getProperty("status", {}).toString();
    if (status.isNotEmpty())
        result << "\\nDataset status: " << status << ".";

    const auto sources = dataset.document.getProperty("sources", {});
    if (const auto* array = sources.getArray())
    {
        result << "\\nSource references (verify the cited material before making a tradition claim): ";
        for (int i = 0; i < array->size(); ++i)
        {
            const auto source = array->getReference(i);
            if (i != 0) result << "; ";
            result << source.getProperty("title", "Untitled source").toString();
            const auto url = source.getProperty("url", {}).toString().trim();
            if (url.isNotEmpty()) result << " [" << url << "]";
            const auto relevance = source.getProperty("relevance", {}).toString().trim();
            if (relevance.isNotEmpty()) result << " — " << relevance;
        }
    }

    const auto gaps = dataset.document.getProperty("research_gaps", {});
    if (const auto* array = gaps.getArray())
    {
        result << "\\nKnown research gaps: ";
        for (int i = 0; i < array->size(); ++i)
        {
            if (i != 0) result << "; ";
            result << array->getReference(i).toString();
        }
    }

    const auto quality = dataset.document.getProperty("quality_rules", {});
    if (const auto* array = quality.getArray())
    {
        result << "\\nQuality rules: ";
        for (int i = 0; i < array->size(); ++i)
        {
            if (i != 0) result << "; ";
            result << array->getReference(i).toString();
        }
    }

    result << "\\nUse boundary: curriculum descriptions and creative production notes are not validated audio-recognition profiles. Do not infer raga, tala, theka, dialect or community provenance from tempo/spectral descriptors alone.";
    return result;
}

juce::String MusicVidyaKnowledgeBase::contextFor(const juce::String& request) const
{
    juce::String output;
    const bool asksSambalpuri = request.containsIgnoreCase("sambalpuri")
        || request.containsIgnoreCase("kosli") || request.containsIgnoreCase("western odisha");
    // Sambalpuri is kept as a distinct dataset; do not silently merge it into
    // the broader Odia curriculum just because it is spoken in Odisha.
    const bool asksOdia = request.containsIgnoreCase("odia")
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
