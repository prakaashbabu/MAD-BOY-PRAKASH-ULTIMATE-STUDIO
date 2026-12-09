#include "Boss2TalaPattern.h"
#include <algorithm>
#include <numeric>
#include <cmath>

namespace mbp::office::music {

bool TalaPatternValidator::validate(const TalaPattern& p,
                                    std::vector<TalaPatternFinding>& findings) const {
    findings.clear();
    auto add = [&findings](const char* code, const juce::String& message, bool error) {
        findings.push_back({code, message, error});
    };
    if (p.id.isEmpty() || p.name.isEmpty()) add("TALA-001", "Tala ID and name are required.", true);
    if (p.beatsPerCycle <= 0 || p.vibhagSizes.empty()) add("TALA-002", "Cycle length and vibhag layout are required.", true);
    if (std::any_of(p.vibhagSizes.begin(), p.vibhagSizes.end(), [](int n) { return n <= 0; }))
        add("TALA-003", "Every vibhag must contain a positive number of beats.", true);
    if (!p.vibhagSizes.empty()
        && std::accumulate(p.vibhagSizes.begin(), p.vibhagSizes.end(), 0) != p.beatsPerCycle)
        add("TALA-004", "Vibhag sizes must add up to the cycle length.", true);
    bool hasSam = false;
    for (const auto& e : p.events) {
        if (e.beatNumber < 1 || e.beatNumber > p.beatsPerCycle)
            add("TALA-005", "Bol event beat lies outside the cycle.", true);
        if (!std::isfinite(e.subdivision) || e.subdivision < 0.0 || e.subdivision >= 1.0)
            add("TALA-006", "Subdivision must be in the interval [0,1).", true);
        if (e.bol.isEmpty()) add("TALA-007", "Bol text cannot be empty.", true);
        if (e.velocity < 1 || e.velocity > 127) add("TALA-008", "Velocity must be in MIDI range 1..127.", true);
        hasSam = hasSam || e.isSam;
    }
    if (!p.events.empty() && !hasSam)
        add("TALA-009", "No event is marked as sam; verify the cycle's first-beat convention.", false);
    if (!p.practitionerVerified || p.provenance.isEmpty())
        add("TALA-010", "Pattern is a draft until its source and local performance variant are verified.", false);
    return std::none_of(findings.begin(), findings.end(), [](const auto& f) { return f.error; });
}

std::vector<TalaBolEvent> TalaPatternValidator::eventsForCycle(const TalaPattern& p, int cycleIndex) const {
    std::vector<TalaBolEvent> result;
    if (cycleIndex < 0 || p.beatsPerCycle <= 0) return result;
    result.reserve(p.events.size());
    for (auto event : p.events) {
        event.beatNumber += cycleIndex * p.beatsPerCycle;
        result.push_back(std::move(event));
    }
    return result;
}
} // namespace mbp::office::music
