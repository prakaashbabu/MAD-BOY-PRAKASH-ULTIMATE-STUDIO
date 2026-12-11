#include <JuceHeader.h>
#include "../Source/FI/FITrackOffice.h"

class FITrackOfficeTests final : public juce::UnitTest
{
public:
    FITrackOfficeTests() : UnitTest("FI Office - Track and Percussion Management", "FI") {}
    void runTest() override
    {
        using namespace mbp;
        using namespace mbp::fi;
        juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-FI-Office-Test");
        root.deleteRecursively();
        root.createDirectory();
        office::OfficeRuntime runtime(root, root.getChildFile("events.jsonl"));
        auto writeValidMidi = [](const juce::File& file)
        {
            juce::MidiFile midi;
            midi.setTicksPerQuarterNote(960);
            juce::MidiMessageSequence sequence;
            sequence.addEvent(juce::MidiMessage::tempoMetaEvent(500000), 0.0);
            sequence.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0.0);
            sequence.addEvent(juce::MidiMessage::noteOff(1, 60), 960.0);
            sequence.updateMatchedPairs();
            midi.addTrack(sequence);
            juce::FileOutputStream output(file);
            if (!output.openedOk() || !midi.writeTo(output)) return false;
            output.flush();
            return output.getStatus().wasOk();
        };
        FITrackOffice fi(runtime.boss2());

        beginTest("Composition tracks and external reference share a twenty-slot ceiling");
        expectEquals(fi.activeTrackCount(), 0);
        expectEquals(fi.compositionTrackCount(), 0);
        expectEquals(fi.percussionTrackId(), -1);
        expectEquals(fi.availableCompositionTrackCapacity(), 20);
        int last = -1;
        for (int i = 0; i < 19; ++i)
            last = fi.createTrack("Track " + juce::String(i + 1), (i % 16) + 1);
        expectEquals(fi.activeTrackCount(), 19);
        expectEquals(last, 18);
        const auto capacityMidi = root.getChildFile("capacity.mid");
        expect(writeValidMidi(capacityMidi));
        expect(fi.setExternalMidiReference(capacityMidi));
        expectEquals(fi.externalReferenceSlotCount(), 1);
        expectEquals(fi.totalUsedSlots(), 20);
        expectEquals(fi.availableCompositionTrackCapacity(), 19);
        expectEquals(fi.createTrack("Overflow with reference"), -1);
        fi.useVocalMainMelodyReference();
        expectEquals(fi.availableCompositionTrackCapacity(), 20);
        expectEquals(fi.createTrack("Track 20"), 19);
        expectEquals(fi.compositionTrackCount(), 20);
        expectEquals(fi.createTrack("Overflow"), -1);

        beginTest("Reference fallback and explicit external MIDI validation");
        FITrackOffice referenceFi(runtime.boss2());
        referenceFi.useVocalMainMelodyReference();
        expect(referenceFi.referenceDescription().contains("Vocal/Main Melody"));
        const auto fakeMidi = root.getChildFile("reference.mid");
        fakeMidi.replaceWithText("not a real MIDI file");
        expect(!referenceFi.setExternalMidiReference(fakeMidi));
        expect(referenceFi.referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);
        expectEquals(referenceFi.totalUsedSlots(), 0);
        expect(!referenceFi.setExternalMidiReference(root.getChildFile("missing.mid")));
        expect(referenceFi.referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);
        expect(!fi.setExternalMidiReference(fakeMidi)); // Invalid MIDI is rejected even when slots are available.

        beginTest("Valid external MIDI reference yields beat-aligned note events");
        FITrackOffice parsedReference(runtime.boss2());
        juce::MidiFile sourceMidi;
        sourceMidi.setTicksPerQuarterNote(960);
        juce::MidiMessageSequence sourceSequence;
        sourceSequence.addEvent(juce::MidiMessage::tempoMetaEvent(500000), 0.0);
        sourceSequence.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0.0);
        sourceSequence.addEvent(juce::MidiMessage::noteOff(1, 60), 960.0);
        sourceSequence.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8) 90), 960.0);
        sourceSequence.addEvent(juce::MidiMessage::noteOff(1, 64), 1920.0);
        sourceSequence.updateMatchedPairs();
        sourceMidi.addTrack(sourceSequence);
        const auto validReference = root.getChildFile("valid-reference.mid");
        {
            juce::FileOutputStream output(validReference);
            expect(output.openedOk());
            expect(sourceMidi.writeTo(output));
            output.flush();
        }
        expect(parsedReference.setExternalMidiReference(validReference));
        std::vector<FITrackOffice::NoteEvent> parsedNotes;
        double parsedTempo = 0.0;
        juce::String parseReport;
        expect(parsedReference.readExternalReferenceNotes(parsedNotes, parsedTempo, parseReport));
        expectEquals(static_cast<int>(parsedNotes.size()), 2);
        expectWithinAbsoluteError(parsedTempo, 120.0, 0.1);
        if (parsedNotes.size() == 2)
        {
            expectWithinAbsoluteError(parsedNotes[0].startBeat, 0.0, 0.01);
            expectWithinAbsoluteError(parsedNotes[1].startBeat, 1.0, 0.01);
            expectEquals(parsedNotes[0].note, 60);
            expectEquals(parsedNotes[1].note, 64);
        }

        beginTest("Reference sequence comparison measures contour and rhythm without style inference");
        const std::vector<FITrackOffice::NoteEvent> sourceShape {
            { 60, 90, 0.0, 1.0 }, { 64, 88, 1.0, 0.5 }, { 67, 92, 2.0, 1.0 }, { 65, 84, 3.0, 0.5 }
        };
        const std::vector<FITrackOffice::NoteEvent> transposedShape {
            { 67, 96, 0.0, 1.0 }, { 71, 86, 1.0, 0.5 }, { 74, 90, 2.0, 1.0 }, { 72, 82, 3.0, 0.5 }
        };
        const auto matched = FITrackOffice::compareNoteSequences(transposedShape, sourceShape);
        expect(matched.valid);
        expectWithinAbsoluteError(matched.contourSimilarity, 100.0, 0.01);
        expectWithinAbsoluteError(matched.rhythmSimilarity, 100.0, 0.01);
        expectWithinAbsoluteError(matched.overallSimilarity, 100.0, 0.01);
        auto alteredRhythm = transposedShape;
        alteredRhythm[2].startBeat = 2.75;
        const auto lessMatched = FITrackOffice::compareNoteSequences(alteredRhythm, sourceShape);
        expect(lessMatched.valid);
        expect(lessMatched.rhythmSimilarity < matched.rhythmSimilarity);
        expect(!FITrackOffice::compareNoteSequences({}, sourceShape).valid);
        auto timingCandidate = transposedShape;
        timingCandidate[1].startBeat = 1.5;
        timingCandidate[2].startBeat = 2.5;
        timingCandidate[3].startBeat = 3.75;
        const auto originalPitch = timingCandidate[0].note;
        expect(FITrackOffice::alignPhraseTimingToReference(timingCandidate, sourceShape));
        expectEquals(timingCandidate[0].note, originalPitch); // Timing alignment never copies reference pitches.
        expect(timingCandidate[1].startBeat < 1.5);
        expect(timingCandidate[1].startBeat >= timingCandidate[0].startBeat);
        expect(!FITrackOffice::alignPhraseTimingToReference(timingCandidate, {}));

        beginTest("Forty pads are individually configurable and lock protected");
        expect(!fi.setPercussionPad(40, {}));
        auto pad = fi.getPercussionPad(0);
        pad.enabled = false; pad.velocity = 111; pad.locked = true;
        expect(fi.setPercussionPad(0, pad));
        pad.enabled = true;
        expect(!fi.setPercussionPad(0, pad));
        expect(!fi.getPercussionPad(0).enabled);
        expect(fi.setPercussionPadLock(0, false));
        pad.enabled = true;
        expect(fi.setPercussionPad(0, pad));
        expect(fi.getPercussionPad(0).enabled);

        beginTest("FI requests are delegated through BOSS-2 to BOSS-1");
        const auto task = fi.requestTrackWork(1, FITrackOffice::Operation::Regenerate, "Preserve melody contour.");
        expect(task.isNotEmpty());
        const auto* work = runtime.boss2().findTask(task);
        expect(work != nullptr);
        if (work != nullptr)
        {
            expect(work->assignee == office::MemberId::Boss1Composer);
            expect(work->instructions.contains("FI TRACK REQUEST"));
            expect(work->instructions.contains("BOSS-2 MUSIC RULES"));
        }
        expect(fi.setTrackLock(1, true));
        expect(fi.requestTrackWork(1, FITrackOffice::Operation::Recreate).isEmpty());
        expect(fi.setTrackLock(1, false));

        beginTest("Approved result application preserves versions and supports undo");
        // BOSS-2 can review only after the assigned composer submits a report.
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "FI initial composition", "Initial proposed MIDI notes are ready.", task));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(task, false, "Revise the submitted composition plan."));
        const auto* taskAfterReview = runtime.boss2().findTask(task);
        expect(taskAfterReview != nullptr);
        if (taskAfterReview != nullptr)
            expect(taskAfterReview->status == office::TaskStatus::NeedsRevision);
        expect(!fi.applyApprovedResult(task, {{60, 90, 0.0, 1.0}}));
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "FI revised composition", "Proposed MIDI notes are ready.", task));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(task, true, "Approved by BOSS-2."));
        expect(fi.applyApprovedResult(task, {{60, 90, 0.0, 1.0}, {64, 88, 1.0, 1.0}}));
        expectEquals(static_cast<int>(fi.getTrack(1).notes.size()), 2);
        expect(fi.undoTrack(1));
        expect(fi.getTrack(1).notes.empty());
        root.deleteRecursively();
    }
};
static FITrackOfficeTests fiTrackOfficeTests;
