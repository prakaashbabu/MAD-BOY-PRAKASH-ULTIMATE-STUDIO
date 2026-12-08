#include "Boss3ResearchEngine.h"

namespace mbp::office
{
Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office) noexcept
    : OfficeWorker(office, MemberId::Boss3Research) {}

ResearchFinding Boss3ResearchEngine::prepareResearch(const juce::String& question)
{
    ResearchFinding finding;
    finding.question = question.trim();
    finding.methodology = "Define the question, split it into verifiable claims, compare alternatives, and record reproducible tests.";
    finding.evidenceNeeded = "Primary documentation, source code, controlled test results and dated references.";
    finding.limitation = "This local scaffold does not browse the web or execute experiments by itself.";
    return finding;
}

juce::String Boss3ResearchEngine::handleCommand(const OfficeMessage& command)
{
    const auto finding = prepareResearch(command.payload);
    juce::String result;
    result << "BOSS-3 RESEARCH PLAN\n"
           << "Question: " << finding.question << "\n"
           << "Method: " << finding.methodology << "\n"
           << "Evidence required: " << finding.evidenceNeeded << "\n"
           << "Limitation: " << finding.limitation;
    return result;
}

juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& command) const
{
    return "Research plan prepared: " + command.subject;
}
}
