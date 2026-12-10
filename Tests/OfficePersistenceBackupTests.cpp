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
        std::cerr << "[OFFICE PERSIST TEST] before temp root cleanup" << std::endl;
        root.deleteRecursively();
        std::cerr << "[OFFICE PERSIST TEST] after temp root cleanup" << std::endl;
        const auto rootCreated = root.createDirectory().wasOk();
        std::cerr << "[OFFICE PERSIST TEST] root created=" << rootCreated << std::endl;
        if (!rootCreated)
        {
            std::cerr << "[OFFICE PERSIST TEST] cannot create temporary root; aborting this suite safely" << std::endl;
            return;
        }

        const auto journal = root.getChildFile("office-events.jsonl");
        std::cerr << "[OFFICE PERSIST TEST] before store construction" << std::endl;
        OfficePersistenceStore store(journal);
        std::cerr << "[OFFICE PERSIST TEST] after store construction ready=" << store.isReady() << std::endl;
        expect(store.isReady());
        std::cerr << "[OFFICE PERSIST TEST] readiness assertion complete" << std::endl;

        std::cerr << "[OFFICE PERSIST TEST] before first beginTest" << std::endl;
        beginTest("Event journal appends valid records and ignores a truncated final line");
        std::cerr << "[OFFICE PERSIST TEST] after first beginTest" << std::endl;
        std::cerr << "[OFFICE PERSIST TEST] before eventA allocation" << std::endl;
        auto* eventA = new juce::DynamicObject();
        eventA->setProperty("event", "created");
        std::cerr << "[OFFICE PERSIST TEST] eventA initialized" << std::endl;
        std::cerr << "[OFFICE PERSIST TEST] before first append" << std::endl;
        const juce::var eventAVar(eventA);
        std::cerr << "[OFFICE PERSIST TEST] before appendEvent call" << std::endl;
        expect(store.appendEvent(eventAVar));
        std::cerr << "[OFFICE PERSIST TEST] after first append" << std::endl;

        auto* eventB = new juce::DynamicObject();
        eventB->setProperty("event", "approved");
        expect(store.appendEvent(juce::var(eventB)));
        std::cerr << "[OFFICE PERSIST TEST] after second append" << std::endl;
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
        std::cerr << "[OFFICE PERSIST TEST] before first snapshot" << std::endl;
        expect(store.saveSnapshot(juce::var(first)));
        std::cerr << "[OFFICE PERSIST TEST] after first snapshot" << std::endl;

        auto* second = new juce::DynamicObject();
        second->setProperty("revision", 2);
        expect(store.saveSnapshot(juce::var(second)));
        std::cerr << "[OFFICE PERSIST TEST] after second snapshot" << std::endl;

        const auto recoveredBeforeCorruption = store.loadSnapshot();
        expectEquals(static_cast<int>(recoveredBeforeCorruption.getProperty("revision", 0)), 2);

        const auto primary = root.getChildFile("office-events.snapshot.json");
        expect(primary.replaceWithText("{ broken json"));
        const auto recovered = store.loadSnapshot();
        expectEquals(static_cast<int>(recovered.getProperty("revision", 0)), 1);

        beginTest("Storage migration verifies copied files and refuses conflicting destination data");
        const auto migratedJournal = root.getChildFile("migrated").getChildFile("office-events.jsonl");
        juce::String migrationError;
        std::cerr << "[OFFICE PERSIST TEST] before storage migration" << std::endl;
        expect(store.setStorageFile(migratedJournal, migrationError));
        std::cerr << "[OFFICE PERSIST TEST] after storage migration: " << migrationError << std::endl;
        expect(migratedJournal.existsAsFile());
        expectEquals(migratedJournal.getSize(), journal.getSize());
        const auto conflictJournal = root.getChildFile("conflict").getChildFile("office-events.jsonl");
        expect(conflictJournal.getParentDirectory().createDirectory().wasOk());
        expect(conflictJournal.replaceWithText("x"));
        OfficePersistenceStore conflictStore(journal);
        expect(!conflictStore.setStorageFile(conflictJournal, migrationError));
        std::cerr << "[OFFICE PERSIST TEST] conflict rejection complete" << std::endl;

        root.deleteRecursively();
    }
};

static OfficePersistenceBackupTests officePersistenceBackupTests;
