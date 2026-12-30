#include <JuceHeader.h>
#include "../Source/FI/FIMidiVoiceOwnership.h"

class FIMidiVoiceOwnershipTests final : public juce::UnitTest
{
public:
    FIMidiVoiceOwnershipTests() : UnitTest("FI MIDI Voice Ownership", "FI-MidiVoice") {}

    void runTest() override
    {
        using mbp::fi::FIMidiVoiceOwnership;
        using mbp::fi::FIMidiDestinationVoiceOwnership;
        beginTest("Two independent sources sharing a channel and pitch emit one Note-On and one final Note-Off");
        FIMidiVoiceOwnership ledger;
        expect(ledger.noteOn(0, 10, 60));
        expect(!ledger.noteOn(1, 10, 60));
        expect(!ledger.noteOff(0, 10, 60));
        expect(ledger.isActive(10, 60));
        expect(ledger.noteOff(1, 10, 60));
        expect(!ledger.isActive(10, 60));

        beginTest("One source can overlap the same pitch without an early Note-Off");
        expect(ledger.noteOn(2, 3, 72));
        expect(!ledger.noteOn(2, 3, 72));
        expect(!ledger.noteOff(2, 3, 72));
        expect(ledger.isActive(3, 72));
        expect(ledger.noteOff(2, 3, 72));
        expect(!ledger.isActive(3, 72));

        beginTest("Same pitch on different MIDI channels remains independently owned");
        expect(ledger.noteOn(3, 1, 48));
        expect(ledger.noteOn(4, 16, 48));
        expect(ledger.noteOff(3, 1, 48));
        expect(ledger.isActive(16, 48));
        expect(ledger.noteOff(4, 16, 48));

        beginTest("Releasing a source returns only voices no other source still owns");
        expect(ledger.noteOn(5, 10, 36));
        expect(!ledger.noteOn(6, 10, 36));
        expect(ledger.noteOn(5, 10, 38));
        FIMidiVoiceOwnership::Note released[2] {};
        const auto count = ledger.releaseOwner(5, released, 2);
        expectEquals(static_cast<int>(count), 1);
        expectEquals(static_cast<int>(released[0].channel), 10);
        expectEquals(static_cast<int>(released[0].pitch), 38);
        expect(ledger.isActive(10, 36));
        expect(!ledger.isActive(10, 38));
        expect(ledger.noteOff(6, 10, 36));


        beginTest("All 80 reserved source identities can own independent notes");
        ledger.reset();
        for (std::size_t owner = 0; owner < FIMidiVoiceOwnership::ownerCount; ++owner)
            expect(ledger.noteOn(owner, static_cast<int>((owner % 16) + 1),
                                 static_cast<int>(owner % 128)));
        for (std::size_t owner = 0; owner < FIMidiVoiceOwnership::ownerCount; ++owner)
            expect(ledger.isActive(static_cast<int>((owner % 16) + 1),
                                   static_cast<int>(owner % 128)));
        for (std::size_t owner = 0; owner < FIMidiVoiceOwnership::ownerCount; ++owner)
            expect(ledger.noteOff(owner, static_cast<int>((owner % 16) + 1),
                                  static_cast<int>(owner % 128)));

        beginTest("Source release preserves ownership when the output list is full");
        ledger.reset();
        expect(ledger.noteOn(7, 1, 40));
        expect(ledger.noteOn(7, 1, 41));
        FIMidiVoiceOwnership::Note oneOnly[1] {};
        const auto firstRelease = ledger.releaseOwner(7, oneOnly, 1);
        expectEquals(static_cast<int>(firstRelease), 1);
        expect(!ledger.isActive(1, 40));
        expect(ledger.isActive(1, 41));
        FIMidiVoiceOwnership::Note secondOnly[1] {};
        const auto secondRelease = ledger.releaseOwner(7, secondOnly, 1);
        expectEquals(static_cast<int>(secondRelease), 1);
        expect(!ledger.isActive(1, 41));


        beginTest("Typed owner mapping assigns unique stable slots to all FI producers");
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::snapshotTrackOwner(0)), 0);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::snapshotTrackOwner(19)), 19);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::stepTrackOwner(0)), 20);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::stepTrackOwner(19)), 39);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::percussionPadOwner(0)), 40);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::percussionPadOwner(39)), 79);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::snapshotTrackOwner(20)), 80);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::stepTrackOwner(20)), 80);
        expectEquals(static_cast<int>(FIMidiVoiceOwnership::percussionPadOwner(40)), 80);
        for (std::size_t track = 0; track < 20; ++track)
        {
            expect(FIMidiVoiceOwnership::snapshotTrackOwner(track)
                   != FIMidiVoiceOwnership::stepTrackOwner(track));
            expect(FIMidiVoiceOwnership::isValidOwner(FIMidiVoiceOwnership::snapshotTrackOwner(track)));
            expect(FIMidiVoiceOwnership::isValidOwner(FIMidiVoiceOwnership::stepTrackOwner(track)));
        }
        for (std::size_t pad = 0; pad < 40; ++pad)
            expect(FIMidiVoiceOwnership::isValidOwner(FIMidiVoiceOwnership::percussionPadOwner(pad)));


        beginTest("Snapshot track, Step Generator, and percussion pad can share one key safely");
        ledger.reset();
        const auto snapshotOwner = FIMidiVoiceOwnership::snapshotTrackOwner(4);
        const auto stepOwner = FIMidiVoiceOwnership::stepTrackOwner(4);
        const auto padOwner = FIMidiVoiceOwnership::percussionPadOwner(0);
        expect(ledger.noteOn(snapshotOwner, 10, 36));
        expect(!ledger.noteOn(stepOwner, 10, 36));
        expect(!ledger.noteOn(padOwner, 10, 36));
        expect(!ledger.noteOff(snapshotOwner, 10, 36));
        expect(ledger.isActive(10, 36));
        FIMidiVoiceOwnership::Note noReleasedKeys[1] {};
        expectEquals(static_cast<int>(ledger.releaseOwner(stepOwner, noReleasedKeys, 1)), 0);
        expect(ledger.isActive(10, 36));
        // The snapshot owner was already released above. Once the step owner
        // is released, the pad is the final owner and must emit the final Note-Off.
        expect(ledger.noteOff(padOwner, 10, 36));
        expect(!ledger.isActive(10, 36));
        expect(!ledger.noteOff(snapshotOwner, 10, 36));

        beginTest("Ownership accepts both MIDI key-space boundaries");
        ledger.reset();
        expect(ledger.noteOn(0, 1, 0));
        expect(ledger.noteOn(79, 16, 127));
        expect(ledger.isActive(1, 0));
        expect(ledger.isActive(16, 127));
        expect(ledger.noteOff(0, 1, 0));
        expect(ledger.noteOff(79, 16, 127));

        beginTest("Invalid owners and MIDI values are ignored safely");
        expect(!ledger.noteOn(FIMidiVoiceOwnership::ownerCount, 1, 60));
        expect(!ledger.noteOn(0, 0, 60));
        expect(!ledger.noteOn(0, 1, 128));
        expect(!ledger.noteOff(0, 1, 60));

        beginTest("Equal channel and pitch on separate destination buses remain independent");
        FIMidiDestinationVoiceOwnership<2> compositionBus;
        FIMidiDestinationVoiceOwnership<40> percussionBus;
        expect(compositionBus.noteOn(0, 10, 36),
               "The first composition-bus owner must start its voice.");
        expect(percussionBus.noteOn(0, 10, 36),
               "The percussion bus must independently start the same MIDI key.");
        expect(compositionBus.isActive(10, 36));
        expect(percussionBus.isActive(10, 36));
        expect(compositionBus.noteOff(0, 10, 36));
        expect(percussionBus.isActive(10, 36),
               "Releasing the composition bus must not silence percussion.");
        expect(percussionBus.noteOff(0, 10, 36));
        expect(!compositionBus.isActive(10, 36));
        expect(!percussionBus.isActive(10, 36));

        beginTest("Snapshot and step-generator owners share a composition destination ledger");
        FIMidiDestinationVoiceOwnership<2> sharedCompositionBus;
        expect(sharedCompositionBus.noteOn(0, 5, 60),
               "Snapshot owner starts the destination voice.");
        expect(!sharedCompositionBus.noteOn(1, 5, 60),
               "Step owner must share the already sounding voice on that destination.");
        expect(!sharedCompositionBus.noteOff(0, 5, 60),
               "Snapshot release must preserve the step-owned voice.");
        expect(sharedCompositionBus.isActive(5, 60));
        expect(sharedCompositionBus.noteOff(1, 5, 60),
               "The final destination owner must emit the Note-Off.");
        expect(!sharedCompositionBus.isActive(5, 60));

        beginTest("Resetting one destination ledger cannot clear another destination");
        FIMidiDestinationVoiceOwnership<2> firstDestination;
        FIMidiDestinationVoiceOwnership<2> secondDestination;
        expect(firstDestination.noteOn(0, 1, 48));
        expect(secondDestination.noteOn(0, 1, 48));
        firstDestination.reset();
        expect(!firstDestination.isActive(1, 48));
        expect(secondDestination.isActive(1, 48));
        expect(secondDestination.noteOff(0, 1, 48));
    }
};
static FIMidiVoiceOwnershipTests fiMidiVoiceOwnershipTests;
