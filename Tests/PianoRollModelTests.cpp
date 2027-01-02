#include <JuceHeader.h>
#include "../Source/MIDI/PianoRollModel.h"

class PianoRollModelTests final : public juce::UnitTest
{
public:
    PianoRollModelTests() : UnitTest("Piano Roll Model", "MIDI") {}

    void runTest() override
    {
        beginTest("Twenty independent tracks retain stable MIDI channels");
        mbp::PianoRollModel model;
        expectEquals(model.getTrack(0).midiChannel, 1);
        expectEquals(model.getTrack(7).midiChannel, 8);
        expect(model.setTrackName(2, "Sambalpuri Lead"));
        expectEquals(model.getTrack(2).name, juce::String("Sambalpuri Lead"));

        beginTest("Notes can be added, moved, resized and deleted by stable ID");
        const auto id = model.addNote(2, 64, 960, 480, 100);
        expect(id != 0);
        expectEquals(static_cast<int>(model.getTrack(2).notes.size()), 1);
        expect(model.moveNote(2, id, 1440, 67));
        expect(model.resizeNote(2, id, 960));
        expect(model.setNoteVelocity(2, id, 72));
        expectEquals(model.getTrack(2).notes.front().velocity, 72);
        const auto moved = model.getTrack(2).notes.front();
        expectEquals(moved.key, 67);
        expectEquals(static_cast<int>(moved.startTick), 1440);
        expectEquals(static_cast<int>(moved.lengthTicks), 960);
        expect(model.deleteNote(2, id));
        expect(model.getTrack(2).notes.empty());

        beginTest("Quantize, transpose and seeded humanize preserve valid notes");
        const auto first = model.addNote(0, 60, 470, 480, 80);
        model.addNote(0, 64, 980, 480, 90);
        expectEquals(model.quantizeTrack(0, 240, 1.0f), 2);
        expectEquals(static_cast<int>(model.getTrack(0).notes.front().startTick), 480);
        expectEquals(model.transposeTrack(0, 12), 2);
        expectEquals(model.getTrack(0).notes.front().key, 72);
        expectEquals(model.humanizeTrack(0, 12345u, 8, 4), 2);
        expect(model.getTrack(0).notes.front().isValid());
        expect(first != 0);

        beginTest("ValueTree round trip preserves twenty-track notes and note controllers");
        auto& noteModel = model;
        auto track = noteModel.getTrackSnapshot(0);
        expectEquals(static_cast<int>(track.notes.size()), 2);
        const auto saved = model.toValueTree();
        mbp::PianoRollModel restored;
        expect(restored.fromValueTree(saved));
        expectEquals(static_cast<int>(restored.getTrack(0).notes.size()),
                     static_cast<int>(model.getTrack(0).notes.size()));
        expectEquals(restored.getTrack(0).midiChannel, 1);
        expectEquals(restored.getTrack(2).name, juce::String("Sambalpuri Lead"));
        expect(!restored.fromValueTree(juce::ValueTree("INVALID")));

        beginTest("Malformed snapshots reject duplicate identities");
        auto duplicateTrackState = model.toValueTree();
        duplicateTrackState.addChild(duplicateTrackState.getChild(0).createCopy(), -1, nullptr);
        expect(!restored.fromValueTree(duplicateTrackState));
        mbp::PianoRollModel collisionModel;
        collisionModel.addNote(0, 60, 0, 120);
        collisionModel.addNote(1, 64, 0, 120);
        auto duplicateNoteState = collisionModel.toValueTree();
        auto firstTrack = duplicateNoteState.getChild(0);
        auto secondTrack = duplicateNoteState.getChild(1);
        secondTrack.getChild(0).setProperty("id", firstTrack.getChild(0).getProperty("id"), nullptr);
        expect(!restored.fromValueTree(duplicateNoteState));
        expectEquals(restored.getTrack(2).name, juce::String("Sambalpuri Lead"));
        beginTest("BOSS-1 conductor track is skipped and parts map to consecutive FI tracks");
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-PianoRoll-Multitrack-" + juce::Uuid().toString().removeCharacters("{}-") + ".mid");
        juce::MidiFile midi;
        midi.setTicksPerQuarterNote(960);
        juce::MidiMessageSequence conductor;
        conductor.addEvent(juce::MidiMessage::tempoMetaEvent(600000), 0.0);
        midi.addTrack(conductor);
        juce::MidiMessageSequence melody;
        melody.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8) 96), 0.0);
        melody.addEvent(juce::MidiMessage::noteOff(1, 64), 480.0);
        melody.updateMatchedPairs();
        midi.addTrack(melody);
        juce::MidiMessageSequence bass;
        bass.addEvent(juce::MidiMessage::noteOn(2, 40, (juce::uint8) 88), 960.0);
        bass.addEvent(juce::MidiMessage::noteOff(2, 40), 1440.0);
        bass.updateMatchedPairs();
        midi.addTrack(bass);
        {
            juce::FileOutputStream output(file);
            expect(output.openedOk());
            expect(midi.writeTo(output));
            output.flush();
        }
        mbp::PianoRollModel imported;
        expectEquals(imported.importMidiFileToTracks(file, 4), 2);
        expectEquals(static_cast<int>(imported.getTrack(4).notes.size()), 1);
        expectEquals(static_cast<int>(imported.getTrack(5).notes.size()), 1);
        expectEquals(imported.getTrack(4).notes.front().key, 64);
        expectEquals(imported.getTrack(5).notes.front().key, 40);
        expect(imported.getTrack(3).notes.empty());
        expect(imported.getTrack(6).notes.empty());
        expect(file.deleteFile());
    }
};

static PianoRollModelTests pianoRollModelTests;
