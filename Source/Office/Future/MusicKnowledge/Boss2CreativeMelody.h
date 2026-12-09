#pragma once
#include <vector>

namespace mbp::office::music {

struct MelodyGenerationRequest {
    std::vector<int> sourceMidiNotes;
    std::vector<int> allowedPitchClasses;
    int minMidiNote = 48;
    int maxMidiNote = 84;
    int maximumStepSemitones = 7;
    unsigned int seed = 1;
    double variationAmount = 0.25;
    bool preserveFirstAndLast = true;
};

struct MelodyGenerationResult {
    std::vector<int> midiNotes;
    std::vector<int> changedIndices;
    bool valid = false;
};

class CreativeMelodyGenerator {
public:
    MelodyGenerationResult createVariation(const MelodyGenerationRequest&) const;
};

} // namespace mbp::office::music
