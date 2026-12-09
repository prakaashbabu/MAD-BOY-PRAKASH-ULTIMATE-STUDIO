#include "Boss2OrnamentRules.h"
#include <cmath>

namespace mbp::office::music {

std::vector<OrnamentFinding> OrnamentValidator::validate(
    const OrnamentEvent& e, const InstrumentProfile& instrument) const {
    std::vector<OrnamentFinding> out;
    auto add = [&out](const char* code, const juce::String& message, bool error) {
        out.push_back({code, message, error});
    };
    if (!std::isfinite(e.startBeat) || e.startBeat < 0.0)
        add("ORN-001", "Ornament start beat must be finite and non-negative.", true);
    if (!std::isfinite(e.durationBeats) || e.durationBeats <= 0.0)
        add("ORN-002", "Ornament duration must be positive.", true);
    if (!std::isfinite(e.intensity) || e.intensity < 0.0 || e.intensity > 1.0)
        add("ORN-003", "Ornament intensity must be in the 0..1 range.", true);
    if (e.sourceMidiNote < 0 || e.sourceMidiNote > 127
        || e.targetMidiNote < 0 || e.targetMidiNote > 127)
        add("ORN-004", "Ornament note endpoints must be valid MIDI notes.", true);
    const auto articulation = InstrumentCapabilityChecker().checkArticulation(instrument, e.articulation);
    if (!articulation.empty() && !articulation.front().playable)
        add("ORN-005", articulation.front().message, false);
    return out;
}
} // namespace mbp::office::music
