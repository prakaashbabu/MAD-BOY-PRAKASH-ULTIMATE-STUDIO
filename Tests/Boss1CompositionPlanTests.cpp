#include <JuceHeader.h>
#include "../Source/Office/Future/Boss1ComposerEngine.h"
#include "../Source/Office/Future/ArrangementComposer.h"
#include <algorithm>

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

        beginTest("Meter parser accepts supported signatures and rejects malformed or unsupported values");
        int meterNumerator = 0, meterDenominator = 0;
        bool meterSpecified = false;
        expect(Boss1ComposerEngine::parseMeter("6/8", meterNumerator, meterDenominator, meterSpecified));
        expect(meterSpecified);
        expectEquals(meterNumerator, 6);
        expectEquals(meterDenominator, 8);
        expect(Boss1ComposerEngine::parseMeter("", meterNumerator, meterDenominator, meterSpecified));
        expect(!meterSpecified);
        expect(!Boss1ComposerEngine::parseMeter("0/4", meterNumerator, meterDenominator, meterSpecified));
        expect(!Boss1ComposerEngine::parseMeter("7/3", meterNumerator, meterDenominator, meterSpecified));
        expect(!Boss1ComposerEngine::parseMeter("4/4/4", meterNumerator, meterDenominator, meterSpecified));
        expect(!Boss1ComposerEngine::parseMeter("six/eight", meterNumerator, meterDenominator, meterSpecified));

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

        beginTest("Arrangement composer does not silently impose a major scale");
        ArrangementComposer::Settings neutralSettings;
        neutralSettings.rootNote = 62;
        const auto neutral = ArrangementComposer::compose(neutralSettings);
        expect(neutral.valid);
        const auto neutralMelody = std::find_if(neutral.tracks.begin(), neutral.tracks.end(), [](const auto& track) { return track.role == ArrangementComposer::Role::Melody; });
        expect(neutralMelody != neutral.tracks.end());
        expect(neutral.settings.scalePitchClasses.isEmpty(),
               "An unspecified scale must remain unconstrained.");
        if (neutralMelody != neutral.tracks.end())
        {
            bool hasContour = false;
            for (const auto& note : neutralMelody->notes)
                if (note.pitch != 62) hasContour = true;
            expect(hasContour, "An unconstrained composition still needs a changing melodic contour.");
        }
        const auto neutralHarmony = std::find_if(neutral.tracks.begin(), neutral.tracks.end(), [](const auto& track) { return track.role == ArrangementComposer::Role::Chords; });
        expect(neutralHarmony != neutral.tracks.end());
        if (neutralHarmony != neutral.tracks.end()) expectEquals(static_cast<int>(neutralHarmony->notes.size()), 64);
        ArrangementComposer::Settings majorSettings;
        majorSettings.rootNote = 62;
        majorSettings.scalePitchClasses.addArray({ 0, 2, 4, 5, 7, 9, 11 });
        const auto majorArrangement = ArrangementComposer::compose(majorSettings);
        expect(majorArrangement.valid);
        const auto majorMelody = std::find_if(majorArrangement.tracks.begin(), majorArrangement.tracks.end(), [](const auto& track) { return track.role == ArrangementComposer::Role::Melody; });
        expect(majorMelody != majorArrangement.tracks.end());
        if (majorMelody != majorArrangement.tracks.end())
            for (const auto& note : majorMelody->notes)
            {
                const int pitchClass = (note.pitch - 62) % 12;
                expect(pitchClass == 0 || pitchClass == 2 || pitchClass == 4 || pitchClass == 5
                    || pitchClass == 7 || pitchClass == 9 || pitchClass == 11);
            }

        beginTest("Indian classical draft uses a tonic drone and neutral pulse rather than invented triads");
        ArrangementComposer::Settings classicalSettings;
        classicalSettings.style = ArrangementComposer::Style::IndianClassical;
        classicalSettings.sectionCount = 4;
        classicalSettings.barsPerSection = 2;
        const auto classicalArrangement = ArrangementComposer::compose(classicalSettings);
        expect(classicalArrangement.valid);
        const auto classicalHarmony = std::find_if(classicalArrangement.tracks.begin(), classicalArrangement.tracks.end(),
            [](const auto& track) { return track.role == ArrangementComposer::Role::Chords; });
        const auto classicalRhythm = std::find_if(classicalArrangement.tracks.begin(), classicalArrangement.tracks.end(),
            [](const auto& track) { return track.role == ArrangementComposer::Role::Rhythm; });
        expect(classicalHarmony != classicalArrangement.tracks.end());
        expect(classicalRhythm != classicalArrangement.tracks.end());
        if (classicalHarmony != classicalArrangement.tracks.end())
        {
            expect(classicalHarmony->name.contains("Drone"));
            expectEquals(static_cast<int>(classicalHarmony->notes.size()), 4);
            for (const auto& note : classicalHarmony->notes) expectEquals(note.pitch, classicalSettings.rootNote);
        }
        const auto classicalMelody = std::find_if(classicalArrangement.tracks.begin(), classicalArrangement.tracks.end(),
            [](const auto& track) { return track.role == ArrangementComposer::Role::Melody; });
        if (classicalMelody != classicalArrangement.tracks.end())
            for (const auto& note : classicalMelody->notes)
                expect(note.pitch == classicalSettings.rootNote || note.pitch == classicalSettings.rootNote + 12,
                       "Unknown raga drafts must not invent scale degrees.");
        if (classicalRhythm != classicalArrangement.tracks.end())
        {
            expect(classicalRhythm->name.contains("Tala Pulse"));
            for (const auto& note : classicalRhythm->notes) expectEquals(note.pitch, 37);
        }

        beginTest("Regional folk arrangement exposes a distinct GM percussion guide");
        ArrangementComposer::Settings folkSettings;
        folkSettings.style = ArrangementComposer::Style::OdiaSambalpuriFolk;
        const auto folkArrangement = ArrangementComposer::compose(folkSettings);
        const auto folkRhythm = std::find_if(folkArrangement.tracks.begin(), folkArrangement.tracks.end(),
            [](const auto& track) { return track.role == ArrangementComposer::Role::Rhythm; });
        expect(folkRhythm != folkArrangement.tracks.end());
        if (folkRhythm != folkArrangement.tracks.end())
        {
            expect(folkRhythm->name.contains("Folk"));
            bool hasFolkGuideNotes = false;
            for (const auto& note : folkRhythm->notes)
                if (note.pitch == 45 || note.pitch == 47 || note.pitch == 50 || note.pitch == 54)
                    hasFolkGuideNotes = true;
            expect(hasFolkGuideNotes);
        }

        ArrangementComposer::Settings quietSettings;
        quietSettings.velocity = 1;
        const auto quietArrangement = ArrangementComposer::compose(quietSettings);
        expect(quietArrangement.valid);
        for (const auto& track : quietArrangement.tracks)
            for (const auto& note : track.notes) expect(note.velocity >= 1 && note.velocity <= 127);

        beginTest("Four-role arrangement proposal is serialized for the approval-gated FI path");
        const auto arrangementReport = Boss1ComposerEngine::buildArrangementProposal(
            "ARRANGEMENT REQUEST: compose Sambalpuri folk\nTempo BPM: 108\nMeter: 6/8\nRoot MIDI note: 60\n");
        expect(arrangementReport.contains("ARRANGEMENT_ROLE_DATA_V1"));
        expect(arrangementReport.contains("ARRANGEMENT_ROLE_DATA_END"));
        expect(arrangementReport.contains("ROLE,0,1,Main Melody"));
        expect(arrangementReport.contains("ROLE,1,2,Bass"));
        expect(arrangementReport.contains("ROLE,2,3,Harmony"));
        expect(arrangementReport.contains("ROLE,3,10,Percussion Guide"));
        expect(arrangementReport.contains("No scale imposed"));
        expect(arrangementReport.contains("108 BPM"));
        expect(arrangementReport.contains("Section length beats: 12.000"));

        beginTest("Explicit key and scale are retained");
        const auto tonal = Boss1ComposerEngine::analyseBrief(
            "Odia devotional song, key: D, scale: Kafi");
        expectEquals(tonal.requestedKey, juce::String("D"));
        expectEquals(tonal.requestedScale, juce::String("Kafi"));
        expectEquals(tonal.language, juce::String("Odia"));
        const auto dMajorProposal = Boss1ComposerEngine::buildFiTrackMidiProposal(
            "FI TRACK REQUEST: REGENERATE\nTrack ID: 0\nTrack: Lead\nKey: D\nScale: MAJOR\n");
        expect(dMajorProposal.contains("62,104,0.000"));
        expect(dMajorProposal.contains("Explicit scale constraint applied"));
        const auto dFlatNeutralProposal = Boss1ComposerEngine::buildFiTrackMidiProposal(
            "FI TRACK REQUEST: REGENERATE\nTrack ID: 0\nTrack: Lead\nKey: Db\nScale: Kafi\n");
        expect(dFlatNeutralProposal.startsWith("BOSS-1 FI MIDI proposal rejected:"));
        expect(dFlatNeutralProposal.contains("Kafi"));
        const auto unknownArrangementScale = Boss1ComposerEngine::buildArrangementProposal(
            "ARRANGEMENT REQUEST: compose Sambalpuri folk\nScale: Kafi\n");
        expect(unknownArrangementScale.startsWith("BOSS-1 arrangement proposal rejected:"));
        expect(unknownArrangementScale.contains("Kafi"));
    }
};

static Boss1CompositionPlanTests boss1CompositionPlanTests;
