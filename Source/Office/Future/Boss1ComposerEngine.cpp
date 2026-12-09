#include "Boss1ComposerEngine.h"
#include "MusicVidyaKnowledgeBase.h"

namespace mbp::office
{
namespace
{
bool mentions(const juce::String& text, const juce::String& term)
{
    return text.containsIgnoreCase(term);
}
}

Boss1ComposerEngine::Boss1ComposerEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge) noexcept
    : OfficeWorker(office, MemberId::Boss1Composer), knowledgeBase(knowledge) {}

CompositionBrief Boss1ComposerEngine::analyseBrief(const juce::String& instructions)
{
    CompositionBrief brief;
    const auto text = instructions.trim();
    brief.objective = text;
    brief.style = "Not specified - classify the requested genre before arranging.";
    brief.constraints =
        "Extract and preserve user-stated BPM, key/scale, tala/meter, language, vocal range "
        "and instrument restrictions. Do not invent missing musical facts.";
    brief.deliverable =
        "Composition plan, section map, groove and bass direction, instrument roles, "
        "vocal phrasing notes, and separate MIDI-generation requirements.";

    if (mentions(text, "sambalpuri") || mentions(text, "kosli") || mentions(text, "odia"))
        brief.style = "Regional Odia/Sambalpuri folk context; preserve dialect, call-and-response "
                      "and distinguish local variants from documented general traits.";
    else if (mentions(text, "classical") || mentions(text, "raga") || mentions(text, "raag"))
        brief.style = "Indian classical context; identify raga grammar, tala and laya before composition.";
    else if (mentions(text, "rock") || mentions(text, "metal"))
        brief.style = "Band-oriented context; define guitar, bass and drum roles.";
    else if (mentions(text, "electronic") || mentions(text, "edm"))
        brief.style = "Electronic context; define pulse, sound palette and transitions.";

    juce::String detected;
    if (mentions(text, "bpm")) detected << "Preserve the exact requested BPM. ";
    if (mentions(text, "scale") || mentions(text, "key")) detected << "Verify the requested key/scale before writing notes. ";
    if (mentions(text, "tala") || mentions(text, "jhaptal") || mentions(text, "dadra")
        || mentions(text, "keherwa") || mentions(text, "kaharwa"))
        detected << "Preserve tala cycle, matra count and accents. ";
    if (mentions(text, "midi")) detected << "Keep instrument parts independently editable. ";
    if (detected.isNotEmpty()) brief.constraints = detected + brief.constraints;
    return brief;
}

juce::String Boss1ComposerEngine::handleCommand(const OfficeMessage& command)
{
    const auto brief = analyseBrief(command.payload);
    juce::String result;
    result << "BOSS-1 COMPOSITION INTAKE\n"
           << "Objective: " << brief.objective << "\n"
           << "Style assessment: " << brief.style << "\n"
           << "Constraints: " << brief.constraints << "\n"
           << "Planned deliverable: " << brief.deliverable << "\n";
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "MUSIC VIDYA CONTEXT USED\n" << knowledgeBase->contextFor(command.payload) << "\n";
    else
        result << "MUSIC VIDYA: unavailable; regional claims remain unverified.\n";
    result << "Execution boundary: prepares a knowledge-backed composition brief; "
              "audio/MIDI generation remains a separate execution stage.";
    return result;
}

juce::String Boss1ComposerEngine::reportSubject(const OfficeMessage& command) const
{
    return "Composer brief prepared: " + command.subject;
}
}
