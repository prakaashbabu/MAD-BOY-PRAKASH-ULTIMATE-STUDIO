#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office
{
class MusicVidyaKnowledgeBase final
{
public:
    MusicVidyaKnowledgeBase();
    bool isReady() const noexcept { return ready; }
    int datasetCount() const noexcept { return static_cast<int>(datasets.size()); }
    bool hasLanguage(const juce::String& language) const;
    juce::String contextFor(const juce::String& request) const;
    juce::String manifestSummary() const;

private:
    struct Dataset { juce::String id; juce::String language; juce::var document; };
    bool load(const char* resourceName, const char* language);
    juce::String summarize(const Dataset& dataset) const;
    std::vector<Dataset> datasets;
    juce::var manifest;
    bool ready = false;
};
}
