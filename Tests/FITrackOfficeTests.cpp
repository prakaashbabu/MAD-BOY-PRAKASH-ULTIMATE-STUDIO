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
        beginTest("External MIDI reference reserves one of the twenty slots");
        office::OfficeRuntime referenceRuntime(root, root.getChildFile("reference-events.jsonl"));
        FITrackOffice referenceFi(referenceRuntime.boss2());
        for (int i = 0; i < 18; ++i)
            expect(referenceFi.createTrack("Composition " + juce::String(i)) >= 0);
        expectEquals(referenceFi.totalSlotCount(), 19);
        const auto validMidi = root.getChildFile("valid-reference.mid");
        juce::MidiFile midiFile;
        juce::MidiMessageSequence midiTrack;
        midiTrack.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(96)), 0.0);
        midiTrack.addEvent(juce::MidiMessage::noteOff(1, 60), 480.0);
        midiTrack.updateMatchedPairs();
        midiFile.addTrack(midiTrack);
        midiFile.setTicksPerQuarterNote(480);
        auto midiOutput = validMidi.createOutputStream();
        expect(midiOutput != nullptr);
        if (midiOutput != nullptr)
        {
            expect(midiFile.writeTo(*midiOutput));
            midiOutput->flush();
            midiOutput.reset();
        }
        expect(referenceFi.setExternalMidiReference(validMidi));
        expectEquals(referenceFi.totalSlotCount(), 20);
        expectEquals(referenceFi.createTrack("Must not overflow"), -1);
        referenceFi.useVocalMainMelodyReference();
        expectEquals(referenceFi.totalSlotCount(), 19);

        beginTest("Percussion work is separately delegated and approved pad results support undo");
        const auto percussionTask = referenceFi.requestPercussionWork(Operation::Regenerate,
            "Keep the Odia/Sambalpuri folk groove intact.");
        expect(percussionTask.isNotEmpty());
        const auto* percussionWork = referenceRuntime.boss2().findTask(percussionTask);
        expect(percussionWork != nullptr);
        if (percussionWork != nullptr)
        {
            expect(percussionWork->assignee == office::MemberId::Boss1Composer);
            expect(percussionWork->instructions.contains("LOW: pads 1-10"));
            expect(percussionWork->instructions.contains("Do not include it in ALL TRACKS"));
        }
        expect(referenceRuntime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "Percussion proposal", "40-pad proposal is ready.", percussionTask));
        expectEquals(referenceRuntime.boss2().collectReports(), 1);
        expect(referenceRuntime.boss2().reviewTask(percussionTask, true, "Approved percussion pattern."));
        expect(referenceFi.setPercussionPadLock(39, true));
        const auto lockedPadMask = referenceFi.getPercussionPad(39).stepMask;
        auto proposedPads = std::array<Pad, FITrackOffice::percussionPadCount>{};
        for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
        {
            proposedPads[static_cast<size_t>(i)] = referenceFi.getPercussionPad(i);
            proposedPads[static_cast<size_t>(i)].stepMask = static_cast<std::uint16_t>(1u << (i % 16));
        }
        proposedPads[39].stepMask = static_cast<std::uint16_t>(~lockedPadMask);
        expect(referenceFi.applyApprovedPercussionResult(percussionTask, proposedPads));
        expectEquals(static_cast<int>(referenceFi.getPercussionPad(39).stepMask), static_cast<int>(lockedPadMask));
        expectEquals(referenceFi.percussionHistoryDepth(), 1);
        expect(referenceFi.undoPercussion());
        expectEquals(referenceFi.percussionHistoryDepth(), 0);
        office::OfficeRuntime runtime(root, root.getChildFile("events.jsonl"));
        FITrackOffice fi(runtime.boss2());

        beginTest("One dedicated percussion track and a twenty-track ceiling");
        expectEquals(fi.activeTrackCount(), 1);
        expect(fi.getTrack(0).percussion);
        expectEquals(fi.getTrack(0).midiChannel, 10);
        int last = -1;
        for (int i = 1; i < FITrackOffice::maximumTracks; ++i)
            last = fi.createTrack("Track " + juce::String(i), i);
        expectEquals(fi.activeTrackCount(), 20);
        expectEquals(fi.totalSlotCount(), 20);
        expectEquals(fi.compositionTrackCount(), 19);
        expectEquals(fi.createTrack("Overflow"), -1);
        expectEquals(last, 19);

        beginTest("Reference fallback and explicit external MIDI validation");
        fi.useVocalMainMelodyReference();
        expect(fi.referenceDescription().contains("Vocal/Main Melody"));
        const auto fakeMidi = root.getChildFile("reference.mid");
        fakeMidi.replaceWithText("not a real MIDI file");
        expect(!fi.setExternalMidiReference(fakeMidi)); // all twenty slots are already occupied
        expect(fi.referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);
        expect(!fi.setExternalMidiReference(root.getChildFile("missing.mid")));
        expect(fi.referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);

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
        expectEquals(static_cast<int>(fi.getPercussionPad(0).layer), static_cast<int>(PadLayer::Low));
        expectEquals(static_cast<int>(fi.getPercussionPad(10).layer), static_cast<int>(PadLayer::Mid));
        expectEquals(static_cast<int>(fi.getPercussionPad(20).layer), static_cast<int>(PadLayer::High));
        expectEquals(static_cast<int>(fi.getPercussionPad(30).layer), static_cast<int>(PadLayer::FX));
        expect(fi.selectPercussionPad(39));
        expectEquals(fi.selectedPercussionPad(), 39);
        expect(!fi.selectPercussionPad(40));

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
        expect(runtime.boss2().reviewTask(task, false, "Await actual composition plan first."));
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
