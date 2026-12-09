#include "Boss1ComposerEngine.h"

namespace mbp::office
{
namespace
{
bool mentions(const juce::String& text, const juce::String& term)
{
    return text.containsIgnoreCase(term);
}
}

Boss1ComposerEngine::Boss1ComposerEngine(OfficeCore& office) noexcept
    : OfficeWorker(office, MemberId::Boss1Composer) {}

CompositionBrief Boss1ComposerEngine::analyseBrief(const juce::String& instructions)
{
    CompositionBrief brief;
    const auto text = instructions.trim();
    brief.objective = text;
    brief.style = "Not specified - classify the requested genre before arranging.";
    brief.constraints =
        "Extract and preserve any user-stated BPM, key/scale, tala/meter, language, "
        "vocal range and instrument restrictions. Do not invent missing musical facts.";
    brief.deliverable =
        "Composition plan, section map, groove and bass direction, instrument roles, "
        "vocal phrasing notes, and separate MIDI-generation requirements.";

    if (mentions(text, "sambalpuri") || mentions(text, "odia"))
        brief.style = "Odia/Sambalpuri folk context detected; prioritize regional groove, "
                      "call-and-response phrasing and locally appropriate instrumentation.";
    else if (mentions(text, "classical") || mentions(text, "raga") || mentions(text, "raag"))
        brief.style = "Indian classical context detected; identify raga, tala and laya "
                      "before proposing melodic material.";
    else if (mentions(text, "rock") || mentions(text, "metal"))
        brief.style = "Band-oriented context detected; define guitar, bass and drum roles.";
    else if (mentions(text, "electronic") || mentions(text, "edm"))
        brief.style = "Electronic context detected; define pulse, sound palette and transitions.";

    juce::String detected;
    if (mentions(text, "bpm"))
        detected << "Tempo is mentioned; preserve the exact requested BPM. ";
    if (mentions(text, "scale") || mentions(text, "key"))
        detected << "Key/scale is mentioned; verify it before writing notes. ";
    if (mentions(text, "tala") || mentions(text, "jhaptal") || mentions(text, "dadra")
        || mentions(text, "keherwa") || mentions(text, "kaharwa"))
        detected << "Rhythmic cycle is mentioned; preserve its matra count and accents. ";
    if (mentions(text, "midi"))
        detected << "MIDI output requested; keep instrument parts independently editable. ";
    if (detected.isNotEmpty())
        brief.constraints = detected + brief.constraints;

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
           << "Planned deliverable: " << brief.deliverable << "\n"
           << "Execution boundary: this module prepares a structured composition brief; "
              "it does not yet generate audio or MIDI.";
    return result;
}

juce::String Boss1ComposerEngine::reportSubject(const OfficeMessage& command) const
{
    return "Composer brief prepared: " + command.subject;
}
}
