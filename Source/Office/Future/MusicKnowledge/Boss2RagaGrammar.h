#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office::music {

enum class GrammarEvidence { Unverified, SourceDocumented, MultipleSources, PractitionerVerified };
enum class PhraseDirection { Any, Ascending, Descending, Mixed };

struct RagaDefinition {
    juce::String id;
    juce::String name;
    juce::String tradition;
    std::vector<int> arohaPitchClasses;
    std::vector<int> avarohaPitchClasses;
    std::vector<int> permittedPitchClasses;
    std::vector<int> varjitPitchClasses;
    std::vector<int> vadiPitchClasses;
    std::vector<int> samvadiPitchClasses;
    std::vector<int> nyasPitchClasses;
    std::vector<std::vector<int>> pakadPhrases;
    PhraseDirection preferredDirection = PhraseDirection::Any;
    GrammarEvidence evidence = GrammarEvidence::Unverified;
    juce::String provenance;
    juce::String variantNotes;
};

struct RagaGrammarFinding {
    juce::String code;
    juce::String message;
    bool hardFailure = false;
};

class RagaGrammarValidator {
public:
    bool validateDefinition(const RagaDefinition&, std::vector<RagaGrammarFinding>&) const;
    std::vector<RagaGrammarFinding> validatePhrase(const std::vector<int>& midiNotes,
                                                   const RagaDefinition&) const;
    static int normalizePitchClass(int pitchClass) noexcept;
};

} // namespace mbp::office::music
