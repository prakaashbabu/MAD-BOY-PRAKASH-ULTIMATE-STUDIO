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
        FITrackOffice fi(runtime.boss2());

        beginTest("One dedicated percussion track and a twenty-track ceiling");
        expectEquals(fi.activeTrackCount(), 1);
        expect(fi.getTrack(0).percussion);
        expectEquals(fi.getTrack(0).midiChannel, 10);
        int last = -1;
        for (int i = 1; i < FITrackOffice::maximumTracks; ++i)
            last = fi.createTrack("Track " + juce::String(i), i);
        expectEquals(fi.activeTrackCount(), 20);
        expectEquals(fi.createTrack("Overflow"), -1);
        expectEquals(last, 19);

        beginTest("Reference fallback and explicit external MIDI validation");
        fi.useVocalMainMelodyReference();
        expect(fi.referenceDescription().contains("Vocal/Main Melody"));
        const auto fakeMidi = root.getChildFile("reference.mid");
        fakeMidi.replaceWithText("not a real MIDI file");
        expect(fi.setExternalMidiReference(fakeMidi));
        expect(fi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi);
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
