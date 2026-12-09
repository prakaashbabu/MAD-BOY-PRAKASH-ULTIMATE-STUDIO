#include "Boss2CreativeMelody.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace mbp::office::music {

MelodyGenerationResult CreativeMelodyGenerator::createVariation(
    const MelodyGenerationRequest& r) const {
    MelodyGenerationResult out;
    out.midiNotes = r.sourceMidiNotes;
    if (r.sourceMidiNotes.empty() || r.allowedPitchClasses.empty()
        || r.minMidiNote < 0 || r.maxMidiNote > 127 || r.minMidiNote > r.maxMidiNote
        || !std::isfinite(r.variationAmount) || r.variationAmount < 0.0 || r.variationAmount > 1.0
        || r.maximumStepSemitones < 0)
        return out;

    auto allowed = [&r](int note) {
        int pc = note % 12; if (pc < 0) pc += 12;
        return std::find(r.allowedPitchClasses.begin(), r.allowedPitchClasses.end(), pc)
               != r.allowedPitchClasses.end();
    };
    for (int note : r.sourceMidiNotes)
        if (note < r.minMidiNote || note > r.maxMidiNote || !allowed(note))
            return out;

    std::mt19937 rng(r.seed);
    std::uniform_real_distribution<double> chance(0.0, 1.0);
    std::uniform_int_distribution<int> step(-r.maximumStepSemitones, r.maximumStepSemitones);
    for (size_t i = 0; i < out.midiNotes.size(); ++i) {
        if (r.preserveFirstAndLast && (i == 0 || i + 1 == out.midiNotes.size()))
            continue;
        if (chance(rng) > r.variationAmount)
            continue;
        const int original = out.midiNotes[i];
        int best = original;
        for (int attempt = 0; attempt < 24; ++attempt) {
            const int candidate = original + step(rng);
            if (candidate >= r.minMidiNote && candidate <= r.maxMidiNote
                && std::abs(candidate - out.midiNotes[i == 0 ? i : i - 1]) <= r.maximumStepSemitones
                && allowed(candidate)) {
                best = candidate;
                break;
            }
        }
        if (best != original) {
            out.midiNotes[i] = best;
            out.changedIndices.push_back(static_cast<int>(i));
        }
    }
    out.valid = true;
    return out;
}
} // namespace mbp::office::music
