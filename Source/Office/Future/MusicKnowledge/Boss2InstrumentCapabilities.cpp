#include "Boss2InstrumentCapabilities.h"
#include <algorithm>

namespace mbp::office::music {

std::vector<InstrumentFinding> InstrumentCapabilityChecker::checkNote(
    const InstrumentProfile& p, int midiNote) const {
    std::vector<InstrumentFinding> out;
    if (midiNote < 0 || midiNote > 127) {
        out.push_back({"INST-001", "MIDI note is outside the valid 0..127 range.", false});
        return out;
    }
    if (p.midiNoteMin < 0 || p.midiNoteMax > 127 || p.midiNoteMin > p.midiNoteMax) {
        out.push_back({"INST-002", "Instrument profile has an invalid MIDI range.", false});
        return out;
    }
    if (midiNote < p.midiNoteMin || midiNote > p.midiNoteMax)
        out.push_back({"INST-003", "Note is outside the configured instrument range.", false});
    else
        out.push_back({"INST-OK", "Note is inside the configured instrument range.", true});
    if (p.evidence == InstrumentEvidence::Unverified)
        out.push_back({"INST-004", "Range is a configurable estimate, not a verified instrument specification.", true});
    return out;
}

std::vector<InstrumentFinding> InstrumentCapabilityChecker::checkArticulation(
    const InstrumentProfile& p, Articulation articulation) const {
    const bool listed = std::find(p.articulations.begin(), p.articulations.end(), articulation)
                        != p.articulations.end();
    bool supported = listed;
    if (articulation == Articulation::Slide) supported = supported || p.supportsSlide;
    if (articulation == Articulation::Bend || articulation == Articulation::Glissando)
        supported = supported || p.supportsPitchBend;
    if (articulation == Articulation::Roll) supported = supported || p.supportsRoll;
    if (supported)
        return {{"INST-ART-OK", "Articulation is enabled in the instrument profile.", true}};
    return {{"INST-ART-001", "Articulation is not declared as supported by this profile.", false}};
}

bool InstrumentCapabilityChecker::isProfileAuthoritative(const InstrumentProfile& p) const noexcept {
    return p.evidence != InstrumentEvidence::Unverified && p.provenance.isNotEmpty();
}
} // namespace mbp::office::music
