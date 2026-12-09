#include "Boss2MusicFoundations.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace mbp::office::music {

const std::array<SwaraPosition, 12>& hindustaniChromaticPositions() noexcept {
    static const std::array<SwaraPosition, 12> positions {{
        {SwaraDegree::Sa,  SwaraVariant::Achala,  0, "Sa"},
        {SwaraDegree::Re,  SwaraVariant::Komal,   1, "komal Re"},
        {SwaraDegree::Re,  SwaraVariant::Shuddha, 2, "Re"},
        {SwaraDegree::Ga,  SwaraVariant::Komal,   3, "komal Ga"},
        {SwaraDegree::Ga,  SwaraVariant::Shuddha, 4, "Ga"},
        {SwaraDegree::Ma,  SwaraVariant::Shuddha, 5, "Ma"},
        {SwaraDegree::Ma,  SwaraVariant::Tivra,   6, "tivra Ma"},
        {SwaraDegree::Pa,  SwaraVariant::Achala,  7, "Pa"},
        {SwaraDegree::Dha, SwaraVariant::Komal,   8, "komal Dha"},
        {SwaraDegree::Dha, SwaraVariant::Shuddha, 9, "Dha"},
        {SwaraDegree::Ni,  SwaraVariant::Komal,  10, "komal Ni"},
        {SwaraDegree::Ni,  SwaraVariant::Shuddha,11, "Ni"}
    }};
    return positions;
}

int PitchMath::pitchClass(int midiNote) noexcept {
    const int value = midiNote % 12;
    return value < 0 ? value + 12 : value;
}

double PitchMath::midiToFrequency(double midiNote, double tuningA4) noexcept {
    if (!std::isfinite(midiNote) || !std::isfinite(tuningA4) || tuningA4 <= 0.0)
        return 0.0;
    return tuningA4 * std::pow(2.0, (midiNote - 69.0) / 12.0);
}

double PitchMath::frequencyToMidi(double frequency, double tuningA4) noexcept {
    if (!std::isfinite(frequency) || !std::isfinite(tuningA4)
        || frequency <= 0.0 || tuningA4 <= 0.0)
        return -1.0;
    return 69.0 + 12.0 * std::log2(frequency / tuningA4);
}

double PitchMath::centsBetween(double frequencyA, double frequencyB) noexcept {
    if (!std::isfinite(frequencyA) || !std::isfinite(frequencyB)
        || frequencyA <= 0.0 || frequencyB <= 0.0)
        return 0.0;
    return 1200.0 * std::log2(frequencyB / frequencyA);
}

double PitchMath::frequencyAtSemitone(double tonicHz, double semitones,
                                      double divisionsPerOctave) noexcept {
    if (!std::isfinite(tonicHz) || !std::isfinite(semitones)
        || !std::isfinite(divisionsPerOctave) || tonicHz <= 0.0
        || divisionsPerOctave <= 0.0)
        return 0.0;
    return tonicHz * std::pow(2.0, semitones / divisionsPerOctave);
}

bool TalaDefinition::isStructurallyValid() const noexcept {
    if (beatsPerCycle <= 0 || vibhagSizes.empty())
        return false;
    if (std::any_of(vibhagSizes.begin(), vibhagSizes.end(),
                    [](int n) { return n <= 0; }))
        return false;
    if (std::accumulate(vibhagSizes.begin(), vibhagSizes.end(), 0) != beatsPerCycle)
        return false;
    const auto validBeat = [this](int beat) { return beat >= 1 && beat <= beatsPerCycle; };
    return std::all_of(taliBeatNumbers.begin(), taliBeatNumbers.end(), validBeat)
        && std::all_of(khaliBeatNumbers.begin(), khaliBeatNumbers.end(), validBeat);
}

int TalaDefinition::beatInCycle(double absoluteBeat) const noexcept {
    if (!std::isfinite(absoluteBeat) || absoluteBeat < 0.0 || beatsPerCycle <= 0)
        return -1;
    const auto wholeBeat = static_cast<long long>(std::floor(absoluteBeat));
    return static_cast<int>(wholeBeat % beatsPerCycle) + 1;
}

int TalaDefinition::cycleIndex(double absoluteBeat) const noexcept {
    if (!std::isfinite(absoluteBeat) || absoluteBeat < 0.0 || beatsPerCycle <= 0)
        return -1;
    return static_cast<int>(std::floor(absoluteBeat / static_cast<double>(beatsPerCycle)));
}

int TalaDefinition::vibhagForBeat(int beatNumber) const noexcept {
    if (beatNumber < 1 || beatNumber > beatsPerCycle)
        return -1;
    int boundary = 0;
    for (size_t i = 0; i < vibhagSizes.size(); ++i) {
        boundary += vibhagSizes[i];
        if (beatNumber <= boundary)
            return static_cast<int>(i);
    }
    return -1;
}

const std::vector<TalaDefinition>& commonHindustaniTalas() {
    // Tali/khali positions are 1-based. These are standard teaching-cycle layouts;
    // performance theka, subdivisions and regional variants are separate layers.
    static const std::vector<TalaDefinition> talas {
        {"teentaal", "Teentaal", 16, {4, 4, 4, 4}, {1, 5, 13}, {9}},
        {"dadra", "Dadra", 6, {3, 3}, {1}, {4}},
        {"keherwa", "Keherwa", 8, {4, 4}, {1}, {5}},
        {"jhaptal", "Jhaptal", 10, {2, 3, 2, 3}, {1, 3, 8}, {6}}
    };
    return talas;
}

} // namespace mbp::office::music
