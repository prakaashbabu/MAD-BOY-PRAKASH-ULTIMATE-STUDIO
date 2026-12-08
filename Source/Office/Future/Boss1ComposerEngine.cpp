#include "Boss1ComposerEngine.h"

namespace mbp::office
{
Boss1ComposerEngine::Boss1ComposerEngine(OfficeCore& office) noexcept
    : OfficeWorker(office, MemberId::Boss1Composer) {}

CompositionBrief Boss1ComposerEngine::analyseBrief(const juce::String& instructions)
{
    CompositionBrief brief;
    brief.objective = instructions.trim();
    brief.style = "Not specified - request clarification during creative review.";
    brief.constraints = "Preserve user-provided tempo, key, meter and instrumentation constraints.";
    brief.deliverable = "Composition plan, section map, arrangement notes and MIDI-generation requirements.";
    const auto lower = instructions.toLowerCase();
    if (lower.contains("sambalpuri") || lower.contains("odia"))
        brief.style = "Odia/Sambalpuri folk context detected; confirm regional rhythm and instruments.";
    else if (lower.contains("classical") || lower.contains("raga"))
        brief.style = "Indian classical context detected; confirm raga, tala and laya.";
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
           << "Stage: structured brief prepared; actual generative composition/MIDI engine must be connected.";
    return result;
}

juce::String Boss1ComposerEngine::reportSubject(const OfficeMessage& command) const
{
    return "Composer brief prepared: " + command.subject;
}
}
