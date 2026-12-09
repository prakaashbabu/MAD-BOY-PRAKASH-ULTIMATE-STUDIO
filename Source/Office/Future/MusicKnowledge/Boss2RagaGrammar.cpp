#include "Boss2RagaGrammar.h"
#include <algorithm>

namespace mbp::office::music {
namespace {
bool contains(const std::vector<int>& values, int pc) {
    return std::find(values.begin(), values.end(), pc) != values.end();
}
bool validPitchClasses(const std::vector<int>& values) {
    return std::all_of(values.begin(), values.end(), [](int v) { return v >= 0 && v < 12; });
}
}

int RagaGrammarValidator::normalizePitchClass(int pitchClass) noexcept {
    const int v = pitchClass % 12;
    return v < 0 ? v + 12 : v;
}

bool RagaGrammarValidator::validateDefinition(const RagaDefinition& r,
                                               std::vector<RagaGrammarFinding>& findings) const {
    findings.clear();
    auto add = [&findings](const char* code, const juce::String& message, bool hard) {
        findings.push_back({code, message, hard});
    };
    if (r.id.isEmpty() || r.name.isEmpty())
        add("RAGA-001", "Raga ID and name are required.", true);
    if (r.arohaPitchClasses.empty() || r.avarohaPitchClasses.empty())
        add("RAGA-002", "Aroha and avaroha sequences must not be empty.", true);
    if (!validPitchClasses(r.arohaPitchClasses) || !validPitchClasses(r.avarohaPitchClasses)
        || !validPitchClasses(r.permittedPitchClasses) || !validPitchClasses(r.varjitPitchClasses)
        || !validPitchClasses(r.vadiPitchClasses) || !validPitchClasses(r.samvadiPitchClasses)
        || !validPitchClasses(r.nyasPitchClasses))
        add("RAGA-003", "Pitch classes must be normalized to 0..11.", true);
    if (r.permittedPitchClasses.empty())
        add("RAGA-004", "Permitted pitch-class set is required for automated checking.", true);
    for (int pc : r.varjitPitchClasses)
        if (contains(r.permittedPitchClasses, pc))
            add("RAGA-005", "A pitch class cannot be both permitted and varjit in the same grammar layer.", true);
    for (const auto& phrase : r.pakadPhrases)
        if (phrase.empty() || !validPitchClasses(phrase))
            add("RAGA-006", "Every pakad phrase must contain valid pitch classes.", true);
    if (r.evidence == GrammarEvidence::Unverified)
        add("RAGA-007", "This grammar is unverified; do not enforce it as an authoritative tradition rule.", false);
    if (r.provenance.isEmpty())
        add("RAGA-008", "No provenance recorded; the grammar must remain a draft.", false);
    return std::none_of(findings.begin(), findings.end(),
                        [](const auto& f) { return f.hardFailure; });
}

std::vector<RagaGrammarFinding> RagaGrammarValidator::validatePhrase(
    const std::vector<int>& midiNotes, const RagaDefinition& r) const {
    std::vector<RagaGrammarFinding> findings;
    if (midiNotes.empty()) {
        findings.push_back({"RAGA-PHRASE-001", "Phrase is empty.", true});
        return findings;
    }
    for (int note : midiNotes) {
        if (note < 0 || note > 127) {
            findings.push_back({"RAGA-PHRASE-002", "MIDI note is outside 0..127.", true});
            continue;
        }
        const int pc = normalizePitchClass(note);
        if (!r.permittedPitchClasses.empty() && !contains(r.permittedPitchClasses, pc))
            findings.push_back({"RAGA-PHRASE-003", "Phrase contains a pitch class outside the configured raga set.", false});
        if (contains(r.varjitPitchClasses, pc))
            findings.push_back({"RAGA-PHRASE-004", "Phrase uses a configured varjit pitch class.", true});
    }
    // Aroha/avaroha, vakra movement and phrase-specific exceptions require
    // ordered grammar data. This first validator deliberately does not infer them.
    return findings;
}
} // namespace mbp::office::music
