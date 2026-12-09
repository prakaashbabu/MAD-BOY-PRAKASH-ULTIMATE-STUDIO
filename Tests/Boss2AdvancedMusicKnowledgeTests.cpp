#include <JuceHeader.h>
#include <algorithm>
#include "../Source/Office/Future/MusicKnowledge/Boss2RagaGrammar.h"
#include "../Source/Office/Future/MusicKnowledge/Boss2TalaPattern.h"
#include "../Source/Office/Future/MusicKnowledge/Boss2InstrumentCapabilities.h"
#include "../Source/Office/Future/MusicKnowledge/Boss2OrnamentRules.h"
#include "../Source/Office/Future/MusicKnowledge/Boss2CreativeMelody.h"

class Boss2AdvancedMusicKnowledgeTests final : public juce::UnitTest {
public:
    Boss2AdvancedMusicKnowledgeTests() : UnitTest("BOSS-2 Advanced Music Knowledge", "Office") {}
    void runTest() override {
        using namespace mbp::office::music;
        beginTest("Raga grammar rejects contradictory and malformed data");
        RagaDefinition r;
        r.id = "test"; r.name = "Test"; r.arohaPitchClasses = {0,2,4};
        r.avarohaPitchClasses = {4,2,0}; r.permittedPitchClasses = {0,2,4};
        r.varjitPitchClasses = {3};
        std::vector<RagaGrammarFinding> rf;
        expect(RagaGrammarValidator().validateDefinition(r, rf));
        r.varjitPitchClasses = {2};
        expect(!RagaGrammarValidator().validateDefinition(r, rf));

        beginTest("Tala pattern validates cycle and expands repeated cycles");
        TalaPattern p;
        p.id = "sample"; p.name = "Sample cycle"; p.beatsPerCycle = 4;
        p.vibhagSizes = {2,2};
        p.events = {{1,0.0,"Dha",110,true,true,false},{3,0.0,"Tin",80,false,false,true}};
        std::vector<TalaPatternFinding> tf;
        expect(TalaPatternValidator().validate(p, tf));
        expectEquals(static_cast<int>(TalaPatternValidator().eventsForCycle(p, 2).size()), 2);
        expectEquals(TalaPatternValidator().eventsForCycle(p, 2)[0].beatNumber, 9);

        beginTest("Instrument capability checker respects configured range and articulation");
        InstrumentProfile instrument;
        instrument.id = "test"; instrument.name = "Test"; instrument.midiNoteMin = 48;
        instrument.midiNoteMax = 84; instrument.articulations = {Articulation::Sustain, Articulation::Slide};
        instrument.evidence = InstrumentEvidence::PractitionerVerified; instrument.provenance = "unit test";
        expect(InstrumentCapabilityChecker().checkNote(instrument, 60).front().playable);
        expect(!InstrumentCapabilityChecker().checkNote(instrument, 90).front().playable);
        expect(InstrumentCapabilityChecker().checkArticulation(instrument, Articulation::Slide).front().playable);

        beginTest("Ornament validator detects unsupported articulation");
        OrnamentEvent ornament; ornament.articulation = Articulation::Bend;
        expect(!OrnamentValidator().validate(ornament, instrument).empty());

        beginTest("Creative melody variation is deterministic and scale constrained");
        MelodyGenerationRequest request;
        request.sourceMidiNotes = {60,62,64,65,67};
        request.allowedPitchClasses = {0,2,4,5,7};
        request.minMidiNote = 60; request.maxMidiNote = 72;
        request.seed = 42; request.variationAmount = 1.0;
        const auto a = CreativeMelodyGenerator().createVariation(request);
        const auto b = CreativeMelodyGenerator().createVariation(request);
        expect(a.valid && b.valid);
        expect(a.midiNotes == b.midiNotes);
        for (int note : a.midiNotes) {
            int pc = note % 12;
            expect(std::find(request.allowedPitchClasses.begin(), request.allowedPitchClasses.end(), pc)
                   != request.allowedPitchClasses.end());
        }
    }
};
static Boss2AdvancedMusicKnowledgeTests boss2AdvancedMusicKnowledgeTests;
