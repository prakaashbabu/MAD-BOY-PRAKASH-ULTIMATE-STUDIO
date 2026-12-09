#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>

namespace mbp::office::music {

enum class SwaraDegree { Sa, Re, Ga, Ma, Pa, Dha, Ni };
enum class SwaraVariant { Achala, Shuddha, Komal, Tivra };

struct SwaraPosition {
    SwaraDegree degree;
    SwaraVariant variant;
    int semitoneFromSa;
    const char* label;
};

// Hindustani chromatic note positions expressed relative to Sa.
// This is a 12-position pitch-class model, not a claim that every raga uses all notes.
const std::array<SwaraPosition, 12>& hindustaniChromaticPositions() noexcept;

struct PitchMath {
    static int pitchClass(int midiNote) noexcept;
    static double midiToFrequency(double midiNote, double tuningA4 = 440.0) noexcept;
    static double frequencyToMidi(double frequency, double tuningA4 = 440.0) noexcept;
    static double centsBetween(double frequencyA, double frequencyB) noexcept;
    static double frequencyAtSemitone(double tonicHz, double semitones,
                                      double divisionsPerOctave = 12.0) noexcept;
};

struct ShrutiTheory {
    static constexpr int traditionalCount = 22;
    // The 22-shruti concept is not represented as 22 equal divisions here.
    static constexpr bool assumesEqualDivision = false;
};

struct TalaDefinition {
    juce::String id;
    juce::String name;
    int beatsPerCycle = 0;
    std::vector<int> vibhagSizes;
    std::vector<int> taliBeatNumbers;  // 1-based beat numbers
    std::vector<int> khaliBeatNumbers; // 1-based beat numbers

    bool isStructurallyValid() const noexcept;
    int beatInCycle(double absoluteBeat) const noexcept; // 1-based
    int cycleIndex(double absoluteBeat) const noexcept;
    int vibhagForBeat(int beatNumber) const noexcept; // 0-based, -1 if invalid
};

const std::vector<TalaDefinition>& commonHindustaniTalas();

} // namespace mbp::office::music
