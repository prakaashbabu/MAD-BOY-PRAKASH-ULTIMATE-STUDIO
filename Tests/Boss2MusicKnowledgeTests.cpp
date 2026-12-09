#include <JuceHeader.h>
#include "../Source/Office/Future/MusicKnowledge/Boss2MusicFoundations.h"
#include "../Source/Office/Future/MusicKnowledge/Boss2OdishaFolkKnowledge.h"
#include <cmath>

class Boss2MusicKnowledgeTests final : public juce::UnitTest {
public:
    Boss2MusicKnowledgeTests() : UnitTest("BOSS-2 Music Knowledge Foundations", "Office") {}
    void runTest() override {
        using namespace mbp::office::music;

        beginTest("Chromatic Hindustani note positions cover twelve pitch classes");
        const auto& swaras = hindustaniChromaticPositions();
        expectEquals(static_cast<int>(swaras.size()), 12);
        for (int i = 0; i < 12; ++i)
            expectEquals(swaras[static_cast<size_t>(i)].semitoneFromSa, i);
        expectEquals(PitchMath::pitchClass(-1), 11);

        beginTest("Equal-temperament frequency conversion is reversible");
        const auto a4 = PitchMath::midiToFrequency(69.0);
        expect(std::abs(a4 - 440.0) < 0.0001);
        expect(std::abs(PitchMath::frequencyToMidi(a4) - 69.0) < 0.0001);
        expect(std::abs(PitchMath::centsBetween(440.0, 880.0) - 1200.0) < 0.0001);
        expectEquals(ShrutiTheory::traditionalCount, 22);
        expect(!ShrutiTheory::assumesEqualDivision);

        beginTest("Common tala cycles validate and expose vibhag boundaries");
        const auto& talas = commonHindustaniTalas();
        expectEquals(static_cast<int>(talas.size()), 4);
        for (const auto& tala : talas)
            expect(tala.isStructurallyValid());
        expectEquals(talas[0].beatsPerCycle, 16);
        expectEquals(talas[0].vibhagForBeat(9), 2);
        expectEquals(talas[3].beatsPerCycle, 10);
        expectEquals(talas[3].vibhagForBeat(6), 2);
        expectEquals(talas[1].beatInCycle(6.0), 1);
        expectEquals(talas[1].cycleIndex(6.0), 1);

        beginTest("Regional records are source-labelled and not empty");
        const auto& instruments = sambalpurInstrumentKnowledge();
        const auto& forms = sambalpurDanceAndSongKnowledge();
        const auto& odissi = odissiMusicInstrumentKnowledge();
        expect(instruments.size() >= 10);
        expect(forms.size() >= 4);
        expect(!odissi.empty());
        expect(hasDocumentedEvidence(instruments.front().evidence));
        expect(!hasDocumentedEvidence(EvidenceLevel::Unverified));
    }
};
static Boss2MusicKnowledgeTests boss2MusicKnowledgeTests;
