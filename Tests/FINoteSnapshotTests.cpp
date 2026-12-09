#include <JuceHeader.h>
#include "../Source/FI/FINoteSnapshot.h"

class FINoteSnapshotTests final : public juce::UnitTest
{
public:
    FINoteSnapshotTests() : UnitTest("FI Note Snapshot", "FI") {}
    void runTest() override
    {
        using namespace mbp::fi;
        FINoteSnapshot publisher;

        beginTest("Publishes bounded track data as an immutable snapshot");
        const FINoteSnapshot::Note notes[] { { 60, 100, 0.0, 1.0 }, { 64, 92, 1.0, 0.5 } };
        expect(publisher.publishTrack(4, notes, 2, 7, true, false, true));
        int token = -1;
        const auto* snapshot = publisher.acquireRead(token);
        expect(snapshot != nullptr);
        if (snapshot != nullptr)
        {
            const auto& track = snapshot->tracks[4];
            expect(track.active);
            expect(!track.muted);
            expect(track.solo);
            expectEquals(track.midiChannel, 7);
            expectEquals(static_cast<int>(track.noteCount), 2);
            expectEquals(track.notes[1].note, 64);
            expectEquals(track.notes[1].velocity, 92);
            expectWithinAbsoluteError(track.notes[1].startBeat, 1.0, 0.000001);
            publisher.releaseRead(token);
        }

        beginTest("Rejects invalid and over-capacity note data without replacing publication");
        const FINoteSnapshot::Note invalid[] { { 200, 100, 0.0, 1.0 } };
        expect(!publisher.publishTrack(4, invalid, 1, 7, true, false, false));
        expect(!publisher.publishTrack(4, notes, FINoteSnapshot::maximumNotesPerTrack + 1,
                                       7, true, false, false));
        snapshot = publisher.acquireRead(token);
        expect(snapshot != nullptr);
        if (snapshot != nullptr)
        {
            expectEquals(static_cast<int>(snapshot->tracks[4].noteCount), 2);
            expect(snapshot->tracks[4].solo);
            publisher.releaseRead(token);
        }

        beginTest("Retains independent track snapshots across successive updates");
        const FINoteSnapshot::Note bass[] { { 36, 110, 0.0, 0.25 } };
        expect(publisher.publishTrack(19, bass, 1, 10, true, false, false));
        snapshot = publisher.acquireRead(token);
        expect(snapshot != nullptr);
        if (snapshot != nullptr)
        {
            expectEquals(static_cast<int>(snapshot->tracks[4].noteCount), 2);
            expectEquals(static_cast<int>(snapshot->tracks[19].noteCount), 1);
            expectEquals(snapshot->tracks[19].midiChannel, 10);
            publisher.releaseRead(token);
        }
    }
};
static FINoteSnapshotTests fiNoteSnapshotTests;
