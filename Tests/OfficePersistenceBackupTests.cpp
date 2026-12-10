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
        expect(root.createDirectory().wasOk());

        const auto journal = root.getChildFile("office-events.jsonl");
        OfficePersistenceStore store(journal);
        expect(store.isReady());

        beginTest("Event journal appends valid records and ignores a truncated final line");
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
        expectEquals(store.loadEvents().size(), 2);

        beginTest("Snapshot recovery falls back to the previous valid snapshot");
        auto* first = new juce::DynamicObject();
        first->setProperty("revision", 1);
        expect(store.saveSnapshot(juce::var(first)));

        auto* second = new juce::DynamicObject();
        second->setProperty("revision", 2);
        expect(store.saveSnapshot(juce::var(second)));

        const auto recoveredBeforeCorruption = store.loadSnapshot();
        expectEquals(static_cast<int>(recoveredBeforeCorruption.getProperty("revision", 0)), 2);

        const auto primary = root.getChildFile("office-events.snapshot.json");
        expect(primary.replaceWithText("{ broken json"));
        const auto recovered = store.loadSnapshot();
        expectEquals(static_cast<int>(recovered.getProperty("revision", 0)), 1);

        beginTest("Storage migration verifies copied files and refuses conflicting destination data");
        const auto migratedJournal = root.getChildFile("migrated").getChildFile("office-events.jsonl");
        juce::String migrationError;
        expect(store.setStorageFile(migratedJournal, migrationError));
        expect(migratedJournal.existsAsFile());
        expectEquals(migratedJournal.getSize(), journal.getSize());
        const auto conflictJournal = root.getChildFile("conflict").getChildFile("office-events.jsonl");
        expect(conflictJournal.getParentDirectory().createDirectory().wasOk());
        expect(conflictJournal.replaceWithText("x"));
        OfficePersistenceStore conflictStore(journal);
        expect(!conflictStore.setStorageFile(conflictJournal, migrationError));

        root.deleteRecursively();
    }
};

static OfficePersistenceBackupTests officePersistenceBackupTests;
