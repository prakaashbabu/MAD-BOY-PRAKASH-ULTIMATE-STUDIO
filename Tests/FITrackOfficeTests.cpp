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
        capacityMidi.replaceWithText("MIDI placeholder");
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
        expect(referenceFi.setExternalMidiReference(fakeMidi));
        expect(referenceFi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi);
        expectEquals(referenceFi.totalUsedSlots(), 1);
        expect(!referenceFi.setExternalMidiReference(root.getChildFile("missing.mid")));
        expect(referenceFi.referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);
        expect(!fi.setExternalMidiReference(fakeMidi)); // 20 composition tracks already occupy all slots.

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
        beginTest("Per-track MIDI output enable is independent from mute and persists");
        expect(fi.setTrackOutputEnabled(1, false));
        expect(!fi.getTrack(1).outputEnabled);
        expect(!fi.getTrack(1).muted);
        expect(fi.setTrackMute(1, true));
        ConfigService outputState;
        fi.saveToConfig(outputState);
        FITrackOffice restoredOutput(runtime.boss2());
        expect(restoredOutput.loadFromConfig(outputState));
        expect(!restoredOutput.getTrack(1).outputEnabled);
        expect(restoredOutput.getTrack(1).muted);
        fi.setTrackLock(1, false);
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

        beginTest("Malformed restore is rejected without replacing live FI state");
        ConfigService validState;
        fi.saveToConfig(validState);
        auto malformedState = validState;
        auto parsedState = juce::JSON::parse(malformedState.getString("fi.office.state"));
        auto* stateObject = parsedState.getDynamicObject();
        if (stateObject != nullptr)
        {
            auto storedTracks = stateObject->getProperty("tracks");
            if (storedTracks.isArray() && !storedTracks.getArray()->isEmpty())
            {
                auto* firstTrack = storedTracks.getArray()->getReference(0).getDynamicObject();
                if (firstTrack != nullptr)
                    firstTrack->setProperty("id", 99);
            }
        }
        malformedState.setString("fi.office.state", juce::JSON::toString(parsedState, false));
        expect(!fi.loadFromConfig(malformedState));
        expect(fi.getTrack(1).active);
        expectEquals(static_cast<int>(fi.getTrack(1).notes.size()), 0);

        beginTest("Invalid percussion layer is rejected before mutation");
        auto invalidLayerPad = fi.getPercussionPad(2);
        invalidLayerPad.layer = static_cast<FITrackOffice::PadLayer>(99);
        expect(!fi.setPercussionPad(2, invalidLayerPad));
        expect(fi.getPercussionPad(2).layer != invalidLayerPad.layer);
        root.deleteRecursively();
    }
};
static FITrackOfficeTests fiTrackOfficeTests;
