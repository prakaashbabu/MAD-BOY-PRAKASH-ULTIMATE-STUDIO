#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office::music {

enum class InstrumentEvidence { Unverified, ManufacturerSpecification, ScholarlyReference, PractitionerVerified };
enum class Articulation { Sustain, Staccato, Tremolo, Trill, Slide, Bend, Glissando, Breath, Roll };

struct InstrumentProfile {
    juce::String id;
    juce::String name;
    int midiNoteMin = 0;
    int midiNoteMax = 127;
    int polyphony = 1;
    double maxNotesPerBeat = 4.0;
    bool supportsPitchBend = false;
    bool supportsSlide = false;
    bool supportsRoll = false;
    std::vector<Articulation> articulations;
    InstrumentEvidence evidence = InstrumentEvidence::Unverified;
    juce::String provenance;
    juce::String tuningAndVariantNotes;
};

struct InstrumentFinding {
    juce::String code;
    juce::String message;
    bool playable = false;
};

class InstrumentCapabilityChecker {
public:
    std::vector<InstrumentFinding> checkNote(const InstrumentProfile&, int midiNote) const;
    std::vector<InstrumentFinding> checkArticulation(const InstrumentProfile&, Articulation) const;
    bool isProfileAuthoritative(const InstrumentProfile&) const noexcept;
};

} // namespace mbp::office::music
