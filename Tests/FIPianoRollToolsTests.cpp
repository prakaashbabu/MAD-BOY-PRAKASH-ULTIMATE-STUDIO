#include <algorithm>
#include <JuceHeader.h>
#include "FI/FIPianoRollTools.h"

class FIPianoRollToolsTests final : public juce::UnitTest
{
public:
    FIPianoRollToolsTests() : UnitTest("Piano Roll editing tools", "FI-PianoRoll") {}
    void runTest() override
    {
        using Tools = mbp::fi::FIPianoRollTools;
        using Note = mbp::fi::FITrackOffice::NoteEvent;
        beginTest("Snap divisions and quantize strength");
        expectWithinAbsoluteError(Tools::snapInterval(Tools::Snap::Triplet), 1.0 / 3.0, 1.0e-9);
        std::vector<Note> quantized { { 60, 90, 0.62, 0.5 } };
        Tools::quantize(quantized, Tools::Snap::HalfBeat, 1.0);
        expectWithinAbsoluteError(quantized[0].startBeat, 0.5, 1.0e-9);
        Tools::quantize(quantized, Tools::Snap::HalfBeat, 0.5);
        expectWithinAbsoluteError(quantized[0].startBeat, 0.5, 1.0e-9);
        std::vector<Note> customGrid { { 60, 90, 2.8, 0.5 } };
        Tools::quantizeToInterval(customGrid, 3.0);
        expectWithinAbsoluteError(customGrid[0].startBeat, 3.0, 1.0e-9);

        beginTest("Transpose clamps MIDI pitches");
        std::vector<Note> transposed { { 126, 90, 0.0, 1.0 }, { 2, 90, 1.0, 1.0 } };
        Tools::transpose(transposed, 12);
        expectEquals(transposed[0].note, 127);
        expectEquals(transposed[1].note, 14);

        beginTest("Chord stamps produce correct intervals and velocity");
        auto chord = Tools::makeChord(60, Tools::Chord::Minor7, 2.0, 1.0, 100);
        expectEquals(static_cast<int>(chord.size()), 4);
        expectEquals(chord[0].note, 60);
        expectEquals(chord[1].note, 63);
        expectEquals(chord[2].note, 67);
        expectEquals(chord[3].note, 70);
        expectEquals(chord[0].velocity, 100);
        auto scalePattern = Tools::makeScalePattern(60, { 0, 2, 4, 5, 7 }, 1.0, 0.25, 88);
        expectEquals(static_cast<int>(scalePattern.size()), 5);
        expectEquals(scalePattern[0].note, 60);
        expectEquals(scalePattern[1].note, 62);
        expectWithinAbsoluteError(scalePattern[1].startBeat, 1.25, 1.0e-9);

        beginTest("Slice splits only notes crossing the requested beat");
        std::vector<Note> sliced { { 60, 90, 0.0, 2.0 }, { 64, 90, 3.0, 1.0 } };
        expect(Tools::slice(sliced, 1.0));
        expectEquals(static_cast<int>(sliced.size()), 3);
        expectWithinAbsoluteError(sliced[0].lengthBeats, 1.0, 1.0e-9);
        expectWithinAbsoluteError(sliced[1].startBeat, 1.0, 1.0e-9);
        expect(!Tools::slice(sliced, 1.0));

        beginTest("Glue joins overlapping and adjacent same-pitch notes");
        std::vector<Note> glued { { 60, 80, 0.0, 1.0 }, { 60, 90, 1.0, 0.5 }, { 64, 90, 0.0, 1.0 } };
        expect(Tools::glue(glued, 60));
        expectEquals(static_cast<int>(glued.size()), 2);
        const auto it = std::find_if(glued.begin(), glued.end(), [](const auto& n) { return n.note == 60; });
        expect(it != glued.end());
        if (it != glued.end()) expectWithinAbsoluteError(it->lengthBeats, 1.5, 1.0e-9);

        beginTest("Strum and arpeggiate spread simultaneous notes");
        std::vector<Note> strummed { { 64, 90, 0.0, 1.0 }, { 60, 90, 0.0, 1.0 }, { 67, 90, 0.0, 1.0 } };
        Tools::strum(strummed, 0.125);
        expectWithinAbsoluteError(strummed[0].startBeat, 0.0, 1.0e-9);
        expectWithinAbsoluteError(strummed[1].startBeat, 0.125, 1.0e-9);
        expectWithinAbsoluteError(strummed[2].startBeat, 0.25, 1.0e-9);

        beginTest("Waveform peak envelope aggregates channels and clamps amplitudes");
        juce::AudioBuffer<float> audioBlock(2, 4);
        audioBlock.clear();
        audioBlock.setSample(0, 0, 0.25f);
        audioBlock.setSample(1, 1, -0.75f);
        audioBlock.setSample(0, 2, 1.5f);
        std::vector<float> peaks(2, 0.0f);
        Tools::accumulateWaveformPeaks(peaks, audioBlock, 4, 0, 4);
        expectWithinAbsoluteError(peaks[0], 0.75f, 1.0e-6f);
        expectWithinAbsoluteError(peaks[1], 1.0f, 1.0e-6f);
        beginTest("Waveform follows beat-to-seconds mapping and clamps to loaded audio");
        expectEquals(Tools::waveformPeakIndex(120.0, 120.0, 120.0, 2048), 1024);
        expectEquals(Tools::waveformPeakIndex(-4.0, 120.0, 120.0, 2048), 0);
        expectEquals(Tools::waveformPeakIndex(500.0, 120.0, 120.0, 2048), 2047);
        expectEquals(Tools::waveformPeakIndex(4.0, 0.0, 120.0, 2048), 0);

        beginTest("Randomize is deterministic for a fixed seed");
        std::vector<Note> a { { 60, 90, 1.0, 1.0 }, { 64, 90, 2.0, 1.0 } }, b = a;
        Tools::randomize(a, 8, 0.05, 1234);
        Tools::randomize(b, 8, 0.05, 1234);
        expectEquals(a[0].velocity, b[0].velocity);
        expectWithinAbsoluteError(a[0].startBeat, b[0].startBeat, 1.0e-12);
    }
};
static FIPianoRollToolsTests pianoRollToolsTests;
