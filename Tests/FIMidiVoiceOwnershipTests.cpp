#include <JuceHeader.h>
#include "../Source/FI/FIMidiVoiceOwnership.h"

class FIMidiVoiceOwnershipTests final : public juce::UnitTest
{
public:
    FIMidiVoiceOwnershipTests() : UnitTest("FI MIDI Voice Ownership", "FI") {}

    void runTest() override
    {
        using mbp::fi::FIMidiVoiceOwnership;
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

        beginTest("Invalid owners and MIDI values are ignored safely");
        expect(!ledger.noteOn(FIMidiVoiceOwnership::ownerCount, 1, 60));
        expect(!ledger.noteOn(0, 0, 60));
        expect(!ledger.noteOn(0, 1, 128));
        expect(!ledger.noteOff(0, 1, 60));
    }
};
static FIMidiVoiceOwnershipTests fiMidiVoiceOwnershipTests;
