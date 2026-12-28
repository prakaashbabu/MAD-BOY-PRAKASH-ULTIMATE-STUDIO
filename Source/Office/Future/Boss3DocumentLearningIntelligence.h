#pragma once
#include <JuceHeader.h>
namespace mbp::office {
struct DocumentTheoryMatch { int pageNumber = 1; juce::String termId, matchedText, languageTag; };
struct DocumentTheoryPage { int pageNumber = 1, characterCount = 0; juce::Array<DocumentTheoryMatch> matches; };
struct Boss3DocumentLearningResult {
 juce::String sourceName, sourceSha256, scriptSummary;
 bool pageBoundariesPreserved = false;
 int pageCount = 0, totalMatches = 0;
 juce::Array<DocumentTheoryPage> pages;
 juce::String summary() const;
};
/** Bounded, source-indexed glossary scan; not a semantic language model. */
class Boss3DocumentLearningIntelligence final {
public:
 static bool review(const juce::String& extractedUtf8, const juce::String& sourceName,
                    Boss3DocumentLearningResult& result, juce::String& report);
 static bool writeReport(const Boss3DocumentLearningResult& result,
                         const juce::File& destination, juce::String& report);
};
}
