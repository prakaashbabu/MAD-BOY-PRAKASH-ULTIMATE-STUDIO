#include <JuceHeader.h>
#include <atomic>
#include <thread>
#include <memory>
#include "../Source/FI/FINoteSnapshot.h"

class FINoteSnapshotTests final : public juce::UnitTest
{
public:
    FINoteSnapshotTests() : UnitTest("FI Note Snapshot", "FI-NoteSnapshot") {}
    void runTest() override
    {
        using namespace mbp::fi;
        auto publisher = std::make_unique<FINoteSnapshot>();

        beginTest("Publishes bounded track data as an immutable snapshot");
        const FINoteSnapshot::Note notes[] { { 60, 100, 0.0, 1.0 }, { 64, 92, 1.0, 0.5 } };
        expect(publisher->publishTrack(4, notes, 2, 7, true, false, true));
        int token = -1;
        const auto* snapshot = publisher->acquireRead(token);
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
            publisher->releaseRead(token);
        }

        beginTest("Rejects invalid and over-capacity note data without replacing publication");
        const FINoteSnapshot::Note invalid[] { { 200, 100, 0.0, 1.0 } };
        expect(!publisher->publishTrack(4, invalid, 1, 7, true, false, false));
        expect(!publisher->publishTrack(4, notes, FINoteSnapshot::maximumNotesPerTrack + 1,
                                       7, true, false, false));
        snapshot = publisher->acquireRead(token);
        expect(snapshot != nullptr);
        if (snapshot != nullptr)
        {
            expectEquals(static_cast<int>(snapshot->tracks[4].noteCount), 2);
            expect(snapshot->tracks[4].solo);
            publisher->releaseRead(token);
        }


        beginTest("A held reader snapshot stays immutable while the writer publishes newer generations");
        auto leasedPublisher = std::make_unique<FINoteSnapshot>();
        const FINoteSnapshot::Note first[] { { 60, 90, 0.0, 0.5 } };
        const FINoteSnapshot::Note second[] { { 67, 105, 1.0, 0.25 } };
        expect(leasedPublisher->publishTrack(0, first, 1, 1, true, false, false));
        int heldToken = -1;
        const auto* held = leasedPublisher->acquireRead(heldToken);
        expect(held != nullptr);
        if (held != nullptr)
        {
            const auto heldGeneration = held->generation;
            expect(leasedPublisher->publishTrack(1, second, 1, 2, true, false, false));
            expect(leasedPublisher->publishTrack(2, second, 1, 3, true, false, false));
            expectEquals(held->generation, heldGeneration);
            expectEquals(held->tracks[0].notes[0].note, 60);
            expectEquals(static_cast<int>(held->tracks[1].noteCount), 0);
            leasedPublisher->releaseRead(heldToken);
        }
        int latestToken = -1;
        const auto* latest = leasedPublisher->acquireRead(latestToken);
        expect(latest != nullptr);
        if (latest != nullptr)
        {
            expectEquals(static_cast<int>(latest->tracks[1].noteCount), 1);
            expectEquals(static_cast<int>(latest->tracks[2].noteCount), 1);
            leasedPublisher->releaseRead(latestToken);
        }


        beginTest("Multiple reader leases keep a snapshot immutable until every reader releases");
        auto multiReaderPublisher = std::make_unique<FINoteSnapshot>();
        expect(multiReaderPublisher->publishTrack(0, first, 1, 1, true, false, false));
        int readerA = -1, readerB = -1;
        const auto* viewA = multiReaderPublisher->acquireRead(readerA);
        const auto* viewB = multiReaderPublisher->acquireRead(readerB);
        expect(viewA != nullptr);
        expect(viewB != nullptr);
        if (viewA != nullptr && viewB != nullptr)
        {
            for (int track = 1; track < 12; ++track)
                expect(multiReaderPublisher->publishTrack(track, second, 1, (track % 16) + 1, true, false, false));
            expectEquals(viewA->tracks[0].notes[0].note, 60);
            expectEquals(viewB->tracks[0].notes[0].note, 60);
            expectEquals(viewB->tracks[1].noteCount, static_cast<std::size_t>(0));
            multiReaderPublisher->releaseRead(readerA);
            for (int track = 12; track < 20; ++track)
                expect(multiReaderPublisher->publishTrack(track, second, 1, (track % 16) + 1, true, false, false));
            expectEquals(viewB->tracks[0].notes[0].note, 60);
            expectEquals(viewB->tracks[11].noteCount, static_cast<std::size_t>(0));
            multiReaderPublisher->releaseRead(readerB);
        }
        else
        {
            if (viewA != nullptr) multiReaderPublisher->releaseRead(readerA);
            if (viewB != nullptr) multiReaderPublisher->releaseRead(readerB);
        }

        beginTest("Concurrent snapshot publication never exposes a torn track payload");
        auto concurrentPublisher = std::make_unique<FINoteSnapshot>();
        std::atomic<bool> writerDone { false };
        std::atomic<int> tornReads { 0 };
        std::thread writer([&]()
        {
            for (int sequence = 1; sequence <= 300; ++sequence)
            {
                const FINoteSnapshot::Note payload {
                    sequence % 128,
                    (sequence % 127) + 1,
                    static_cast<double>(sequence),
                    static_cast<double>((sequence % 10) + 1)
                };
                while (!concurrentPublisher->publishTrack(0, &payload, 1, 1, true, false, false))
                    std::this_thread::yield();
            }
            writerDone.store(true, std::memory_order_release);
        });
        do
        {
            int readToken = -1;
            if (const auto* current = concurrentPublisher->acquireRead(readToken))
            {
                const auto& track = current->tracks[0];
                if (track.noteCount > 1)
                    tornReads.fetch_add(1, std::memory_order_relaxed);
                if (track.noteCount == 1)
                {
                    const auto& value = track.notes[0];
                    const int sequence = static_cast<int>(value.startBeat);
                    if (sequence < 1 || sequence > 300
                        || value.note != sequence % 128
                        || value.velocity != (sequence % 127) + 1
                        || value.lengthBeats != static_cast<double>((sequence % 10) + 1))
                        tornReads.fetch_add(1, std::memory_order_relaxed);
                }
                concurrentPublisher->releaseRead(readToken);
            }
            else
                std::this_thread::yield();
        }
        while (!writerDone.load(std::memory_order_acquire));
        writer.join();
        expectEquals(tornReads.load(std::memory_order_relaxed), 0);

        beginTest("Retains independent track snapshots across successive updates");
        const FINoteSnapshot::Note bass[] { { 36, 110, 0.0, 0.25 } };
        expect(publisher->publishTrack(19, bass, 1, 10, true, false, false));
        snapshot = publisher->acquireRead(token);
        expect(snapshot != nullptr);
        if (snapshot != nullptr)
        {
            expectEquals(static_cast<int>(snapshot->tracks[4].noteCount), 2);
            expectEquals(static_cast<int>(snapshot->tracks[19].noteCount), 1);
            expectEquals(snapshot->tracks[19].midiChannel, 10);
            publisher->releaseRead(token);
        }
    }
};
static FINoteSnapshotTests fiNoteSnapshotTests;
