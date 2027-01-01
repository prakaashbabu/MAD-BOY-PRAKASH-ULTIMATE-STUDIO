#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeAdvancedServices.h"

class MusicVidyaCreativeCompositionTests final : public juce::UnitTest
{
public:
    MusicVidyaCreativeCompositionTests()
        : UnitTest("PRO VIDYA approved knowledge composition generation", "Office-R&D") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-MV-Composition-" + juce::Uuid().toString().removeCharacters("{}-"));
        root.createDirectory();
        CompositionBrief brief;
        brief.requestedKey = "C";
        brief.requestedScale = "major";
        brief.tempoBpm = 100.0;
        brief.tempoWasSpecified = true;
        brief.meterNumerator = 4;
        brief.meterDenominator = 4;
        brief.meterWasSpecified = true;
        brief.sectionPlan.add("Intro"); brief.sectionPlan.add("Theme");
        brief.sectionPlan.add("Variation"); brief.sectionPlan.add("Outro");

        beginTest("Candidate-only or empty knowledge cannot generate a knowledge-led MIDI");
        juce::String error;
        expect(!Boss1MidiComposer::renderKnowledgeGuided(brief, {}, root.getChildFile("empty.mid"), error));

        beginTest("Approved knowledge generates editable multitrack MIDI with provenance metadata");
        const juce::String approved =
            "LIST: Melody and Raga\nFACT: Approved melodic contour\n"
            "Use ascending scale degrees 0, 2, 4, 7, 9.\nCONFIDENCE: 98.0%\n"
            "SOURCE: material-01 / PDF page 12\n";
        const auto midiPath = root.getChildFile("knowledge-led.mid");
        expect(Boss1MidiComposer::renderKnowledgeGuided(brief, approved, midiPath, error));
        expect(midiPath.existsAsFile());
        juce::FileInputStream input(midiPath);
        juce::MidiFile midi;
        expect(input.openedOk() && midi.readFrom(input));
        expectEquals(midi.getNumTracks(), 5);
        int notes = 0;
        bool provenanceMeta = false;
        for (int track = 0; track < midi.getNumTracks(); ++track)
        {
            const auto* sequence = midi.getTrack(track);
            for (int i = 0; i < sequence->getNumEvents(); ++i)
            {
                const auto& message = sequence->getEventPointer(i)->message;
                if (message.isNoteOn()) ++notes;
                if (message.isMetaEvent() && message.getMetaEventType() == 0x01 && message.getTextFromTextMetaEvent()
                    .containsIgnoreCase("approved Music Vidya knowledge")) provenanceMeta = true;
            }
        }
        expect(notes > 0);
        expect(provenanceMeta);
        expect(error.containsIgnoreCase("variation seed applied"));

        beginTest("Approved explicit scale-degree evidence drives a custom composition scale");
        const juce::String customScaleKnowledge =
            "FACT: Ascending scale degrees 0, 2, 4, 7, 9\nSOURCE: PDF page 12\n";
        const auto customPath = root.getChildFile("custom-scale.mid");
        expect(Boss1MidiComposer::renderKnowledgeGuided(brief, customScaleKnowledge, customPath, error));
        juce::FileInputStream customInput(customPath);
        juce::MidiFile customMidi;
        expect(customInput.openedOk() && customMidi.readFrom(customInput));
        juce::Array<int> usedPitchClasses;
        if (customMidi.getNumTracks() > 1)
        {
            const auto* melodyTrack = customMidi.getTrack(1);
            for (int i = 0; i < melodyTrack->getNumEvents(); ++i)
            {
                const auto& message = melodyTrack->getEventPointer(i)->message;
                if (!message.isNoteOn()) continue;
                const int pitchClass = message.getNoteNumber() % 12;
                if (!usedPitchClasses.contains(pitchClass)) usedPitchClasses.add(pitchClass);
            }
        }
        expect(usedPitchClasses.size() > 0);
        for (const auto pitchClass : usedPitchClasses)
            expect(pitchClass == 0 || pitchClass == 2 || pitchClass == 4 || pitchClass == 7 || pitchClass == 9);
        beginTest("Approved audio note candidates influence the generated melody");
        const juce::String audioKnowledge =
            "AUDIO_NOTE: 57, 0.100, 0.300, 0.92\\n"
            "AUDIO_NOTE: 64, 0.450, 0.250, 0.88\\n"
            "SOURCE: recording-01 / audio analysis\\n";
        const auto audioGuidedPath = root.getChildFile("audio-guided.mid");
        expect(Boss1MidiComposer::renderKnowledgeGuided(brief, audioKnowledge, audioGuidedPath, error));
        juce::FileInputStream audioGuidedInput(audioGuidedPath);
        juce::MidiFile audioGuidedMidi;
        expect(audioGuidedInput.openedOk() && audioGuidedMidi.readFrom(audioGuidedInput));
        bool hasA = false, hasE = false;
        const auto* audioMelody = audioGuidedMidi.getTrack(1);
        for (int i = 0; i < audioMelody->getNumEvents(); ++i)
        {
            const auto& message = audioMelody->getEventPointer(i)->message;
            if (!message.isNoteOn()) continue;
            hasA = hasA || message.getNoteNumber() % 12 == 9;
            hasE = hasE || message.getNoteNumber() % 12 == 4;
        }
        expect(hasA && hasE);
        root.deleteRecursively();
    }
};

static MusicVidyaCreativeCompositionTests musicVidyaCreativeCompositionTests;
