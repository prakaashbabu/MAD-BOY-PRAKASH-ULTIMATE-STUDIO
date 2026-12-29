#include <JuceHeader.h>
#include "../Source/Office/Future/OfficePersistenceStore.h"

class OfficePersistenceBackupTests final : public juce::UnitTest
{
public:
    OfficePersistenceBackupTests() : UnitTest("Office Snapshot Backup Recovery", "Office-Persistence") {}

    void runTest() override
    {
        using namespace mbp::office;
        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("MBP_OfficePersistenceBackupTests");
        root.deleteRecursively();
        const auto rootCreationResult = root.createDirectory();
        if (!rootCreationResult.wasOk() || !root.isDirectory())
        {
            beginTest("Temporary persistence directory is created");
            expect(false, "Temporary persistence test directory could not be created: "
                          + rootCreationResult.getErrorMessage());
            return;
        }

        const auto journal = root.getChildFile("office-events.jsonl");
        OfficePersistenceStore store(journal);
        beginTest("Persistence store initialises its storage location");
        expect(store.isReady());

        beginTest("Event journal appends valid records and blocks replay when its final line is truncated");
        auto* eventA = new juce::DynamicObject();
        eventA->setProperty("event", "created");
        expect(store.appendEvent(juce::var(eventA)));

        auto* eventB = new juce::DynamicObject();
        eventB->setProperty("event", "approved");
        expect(store.appendEvent(juce::var(eventB)));
        expectEquals(store.loadEvents().size(), 2);

        {
            juce::FileOutputStream stream(journal);
            expect(stream.openedOk());
            expect(stream.setPosition(journal.getSize()));
            expect(stream.writeText("{ truncated", false, false, "\n"));
            stream.flush();
            expect(stream.getStatus().wasOk());
        }
        expect(store.hasCorruptEvents());
        // A valid prefix is not a complete decision history. Recovery must
        // block the whole journal rather than replaying a partial approval log.
        expectEquals(store.loadEvents().size(), 0);

        beginTest("Persistence health retains a failed write instead of reporting healthy");
        OfficePersistenceStore failingStore(root.getChildFile("failure-events.jsonl"));
        expect(failingStore.isHealthy());
        expect(!failingStore.appendEvent(juce::var()));
        expect(!failingStore.isHealthy());
        expect(failingStore.healthMessage().contains("refused an empty or non-object audit event"));

        beginTest("Snapshot backup recovery is reported as degraded health");
        OfficePersistenceStore recoveryStore(root.getChildFile("recovery-events.jsonl"));
        auto* backupSnapshot = new juce::DynamicObject();
        backupSnapshot->setProperty("schemaVersion", 1);
        backupSnapshot->setProperty("marker", "known-good-backup");
        expect(recoveryStore.saveSnapshot(juce::var(backupSnapshot)));
        auto* replacementSnapshot = new juce::DynamicObject();
        replacementSnapshot->setProperty("schemaVersion", 1);
        replacementSnapshot->setProperty("marker", "newer-snapshot");
        expect(recoveryStore.saveSnapshot(juce::var(replacementSnapshot)));
        expect(recoveryStore.file().getSiblingFile("recovery-events.snapshot.json")
                   .replaceWithText("{ invalid snapshot"));
        const auto recovered = recoveryStore.loadSnapshot();
        expectEquals(recovered.getProperty("marker", {}).toString(), juce::String("known-good-backup"));
        expect(!recoveryStore.isHealthy());
        expect(recoveryStore.healthMessage().contains("PERSISTENCE RECOVERED"));
        expect(recoveryStore.recoveryMessage().contains("primary snapshot was invalid"));

        // Snapshot rotation is tested with a clean journal. The primary journal
        // above intentionally contains a truncated tail and must remain blocked.
        OfficePersistenceStore snapshotStore(root.getChildFile("snapshot-events.jsonl"));
        beginTest("Snapshot recovery falls back to the previous valid snapshot");
        auto* first = new juce::DynamicObject();
        first->setProperty("schemaVersion", 1);
        first->setProperty("revision", 1);
        expect(snapshotStore.saveSnapshot(juce::var(first)));

        auto* second = new juce::DynamicObject();
        second->setProperty("schemaVersion", 1);
        second->setProperty("revision", 2);
        expect(snapshotStore.saveSnapshot(juce::var(second)));

        const auto recoveredBeforeCorruption = snapshotStore.loadSnapshot();
        expectEquals(static_cast<int>(recoveredBeforeCorruption.getProperty("revision", 0)), 2);

        const auto primary = snapshotStore.file().getSiblingFile("snapshot-events.snapshot.json");
        expect(primary.replaceWithText("{ broken json"));
        const auto recoveredPrevious = snapshotStore.loadSnapshot();
        expectEquals(static_cast<int>(recoveredPrevious.getProperty("revision", 0)), 1);

        root.deleteRecursively();
    }
};

static OfficePersistenceBackupTests officePersistenceBackupTests;
