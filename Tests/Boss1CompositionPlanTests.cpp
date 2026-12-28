#include <JuceHeader.h>
#include "../Source/Office/Future/Boss1ComposerEngine.h"

class Boss1CompositionPlanTests final : public juce::UnitTest
{
public:
    Boss1CompositionPlanTests() : UnitTest("BOSS-1 Structured Composition Plan", "Office-BOSS1") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("Regional folk brief preserves explicit tempo, meter, language and instruments");
        const auto brief = Boss1ComposerEngine::analyseBrief(
            "Create a Sambalpuri folk song at 105 BPM in 6/8, lyrics in Sambalpuri, "
            "with Dhol, Madal, Muhuri and Nishan. Keep separate MIDI parts.");
        expectEquals(brief.style, juce::String("Sambalpuri/Kosli folk request; regional variant must be identified before tradition-specific claims are treated as rules."));
        expect(brief.tempoWasSpecified);
        expectEquals(static_cast<int>(brief.tempoBpm), 105);
        expect(brief.meterWasSpecified);
        expectEquals(brief.meterNumerator, 6);
        expectEquals(brief.meterDenominator, 8);
        expectEquals(brief.language, juce::String("Sambalpuri"));
        expect(brief.constraints.contains("regional variant"));
        expect(brief.instrumentRoles.joinIntoString(" ").contains("verify local tuning"));
        expect(brief.instrumentRoles.size() >= 4);
        expect(brief.sectionPlan.size() >= 5);
        expect(brief.constraints.contains("separate MIDI channels"));

        beginTest("BOSS-1 accepts BPM before or after the number");
        const auto bpmAfter = Boss1ComposerEngine::analyseBrief("Sambalpuri folk song at 110 BPM");
        const auto bpmBefore = Boss1ComposerEngine::analyseBrief("Sambalpuri folk song at BPM 115");
        const auto bpmTempo = Boss1ComposerEngine::analyseBrief("Odia song, tempo: 92");
        const auto invalidBpm = Boss1ComposerEngine::analyseBrief("Odia song, BPM 400");
        expect(bpmAfter.tempoWasSpecified);
        expectWithinAbsoluteError(bpmAfter.tempoBpm, 110.0, 0.001);
        expect(bpmBefore.tempoWasSpecified);
        expectWithinAbsoluteError(bpmBefore.tempoBpm, 115.0, 0.001);
        expect(bpmTempo.tempoWasSpecified);
        expectWithinAbsoluteError(bpmTempo.tempoBpm, 92.0, 0.001);
        expect(!invalidBpm.tempoWasSpecified);

        beginTest("Unspecified musical facts are not fabricated");
        const auto minimal = Boss1ComposerEngine::analyseBrief("Compose a folk melody.");
        expect(!minimal.tempoWasSpecified);
        expect(!minimal.meterWasSpecified);
        expect(minimal.requestedKey.isEmpty());
        expect(minimal.requestedScale.isEmpty());
        expect(minimal.constraints.contains("do not silently invent"));

        beginTest("FI track work order produces editable MIDI note data using the selected musical settings");
        const auto bassProposal = Boss1ComposerEngine::buildFiTrackMidiProposal(
            "FI TRACK REQUEST: REGENERATE\n"
            "Track ID: 2\nTrack: Bass\n"
            "Tempo BPM: 110\nMeter: 4/4\nRoot MIDI note: 60\n"
            "Scale: MAJOR\nStyle: ODIA / SAMBALPURI FOLK\n");
        expect(bassProposal.contains("MIDI_NOTE_DATA_V1"));
        expect(bassProposal.contains("MIDI_NOTE_DATA_END"));
        expect(bassProposal.contains("110 BPM"));
        expect(bassProposal.contains("Odia/Sambalpuri Folk"));
        expect(bassProposal.contains("Note count: 32"));
        expect(bassProposal.contains("36,96,0.000,3.280"));
        const auto melodyProposal = Boss1ComposerEngine::buildFiTrackMidiProposal(
            "FI TRACK REQUEST: RE-CREATE\nTrack ID: 0\nTrack: Lead\nTempo BPM: 105\n");
        expect(melodyProposal.contains("MIDI_NOTE_DATA_V1"));
        expect(melodyProposal.contains("Note count: 512"));
        expect(Boss1ComposerEngine::buildFiTrackMidiProposal("ordinary composition request")
            .startsWith("BOSS-1 FI MIDI proposal rejected"));

        beginTest("Explicit key and scale are retained");
        const auto tonal = Boss1ComposerEngine::analyseBrief(
            "Odia devotional song, key: D, scale: Kafi");
        expectEquals(tonal.requestedKey, juce::String("D"));
        expectEquals(tonal.requestedScale, juce::String("Kafi"));
        expectEquals(tonal.language, juce::String("Odia"));
    }
};

static Boss1CompositionPlanTests boss1CompositionPlanTests;
