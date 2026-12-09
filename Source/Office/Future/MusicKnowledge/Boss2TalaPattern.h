#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office::music {

struct TalaBolEvent {
    int beatNumber = 1;          // 1-based beat in cycle
    double subdivision = 0.0;   // fractional beat position
    juce::String bol;
    int velocity = 80;
    bool isSam = false;
    bool isTali = false;
    bool isKhali = false;
};

struct TalaPattern {
    juce::String id;
    juce::String name;
    int beatsPerCycle = 0;
    std::vector<int> vibhagSizes;
    std::vector<TalaBolEvent> events;
    juce::String traditionOrRegion;
    juce::String variant;
    juce::String provenance;
    bool practitionerVerified = false;
};

struct TalaPatternFinding {
    juce::String code;
    juce::String message;
    bool error = false;
};

class TalaPatternValidator {
public:
    bool validate(const TalaPattern&, std::vector<TalaPatternFinding>&) const;
    std::vector<TalaBolEvent> eventsForCycle(const TalaPattern&, int cycleIndex) const;
};

} // namespace mbp::office::music
