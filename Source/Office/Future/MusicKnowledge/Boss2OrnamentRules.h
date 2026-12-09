#pragma once
#include <JuceHeader.h>
#include <vector>
#include "Boss2InstrumentCapabilities.h"

namespace mbp::office::music {

struct OrnamentEvent {
    Articulation articulation = Articulation::Sustain;
    double startBeat = 0.0;
    double durationBeats = 0.25;
    int sourceMidiNote = 60;
    int targetMidiNote = 60;
    double intensity = 0.5;
};

struct OrnamentFinding {
    juce::String code;
    juce::String message;
    bool error = false;
};

class OrnamentValidator {
public:
    std::vector<OrnamentFinding> validate(const OrnamentEvent&,
                                          const InstrumentProfile&) const;
};

} // namespace mbp::office::music
