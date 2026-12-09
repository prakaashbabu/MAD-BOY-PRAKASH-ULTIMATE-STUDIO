#include "Boss3ResearchEngine.h"

namespace mbp::office
{
Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office) noexcept
    : OfficeWorker(office, MemberId::Boss3Research) {}

ResearchFinding Boss3ResearchEngine::prepareResearch(const juce::String& question)
{
    ResearchFinding finding;
    finding.question = question.trim();
    finding.methodology =
        "1) Rewrite the request as one answerable question. "
        "2) Split it into independently testable claims. "
        "3) Identify the primary source or experiment for each claim. "
        "4) Compare at least one alternative explanation. "
        "5) Record dates, versions, assumptions and reproducible steps. "
        "6) Separate verified findings from inference and open questions.";
    finding.evidenceNeeded =
        "Prefer primary documentation, standards, source code, measured test results "
        "and dated first-hand records. For each item record source, date, exact claim "
        "supported, method and confidence. Use independent corroboration for important claims.";
    finding.limitation =
        "This local module creates a research protocol only. It does not browse the web, "
        "retrieve documents or execute experiments; no evidence may be marked verified "
        "until a source or test result is actually attached.";
    return finding;
}

juce::String Boss3ResearchEngine::handleCommand(const OfficeMessage& command)
{
    const auto finding = prepareResearch(command.payload);
    juce::String result;
    result << "BOSS-3 RESEARCH WORK ORDER\n"
           << "Question: " << finding.question << "\n"
           << "Method: " << finding.methodology << "\n"
           << "Evidence required: " << finding.evidenceNeeded << "\n"
           << "Verification rule: label each statement VERIFIED, INFERENCE or OPEN; "
              "never treat a plan as a finding.\n"
           << "Limitation: " << finding.limitation;
    return result;
}

juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& command) const
{
    return "Research protocol prepared: " + command.subject;
}
}
