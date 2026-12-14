#include <JuceHeader.h>
#include <cstdio>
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
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] before root cleanup\\n"); std::fflush(stderr);
        root.deleteRecursively();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] after root cleanup\\n"); std::fflush(stderr);
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] before createDirectory call\\n"); std::fflush(stderr);
        const auto rootCreationResult = root.createDirectory();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] createDirectory returned: %s\\n",
                     rootCreationResult.wasOk() ? "success" : rootCreationResult.getErrorMessage().toRawUTF8());
        std::fflush(stderr);
        if (!rootCreationResult.wasOk() || !root.isDirectory())
        {
            expect(false, "Temporary persistence test directory could not be created: "
                          + rootCreationResult.getErrorMessage());
            return;
        }
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] after root creation validation\\n"); std::fflush(stderr);

        const auto journal = root.getChildFile("office-events.jsonl");
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] journal path prepared: %s\\n", journal.getFullPathName().toRawUTF8()); std::fflush(stderr);
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] before store construction\\n"); std::fflush(stderr);
        OfficePersistenceStore store(journal);
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] after store construction\\n"); std::fflush(stderr);
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] before isReady\\n"); std::fflush(stderr);
        const auto storeReady = store.isReady();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] isReady returned: %s\\n", storeReady ? "true" : "false"); std::fflush(stderr);
        expect(storeReady);

        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] before journal beginTest\\n"); std::fflush(stderr);
        beginTest("Event journal appends valid records and ignores a truncated final line");
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] after journal beginTest\\n"); std::fflush(stderr);
        auto* eventA = new juce::DynamicObject();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] eventA allocated\\n"); std::fflush(stderr);
        eventA->setProperty("event", "created");
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] eventA property set\\n"); std::fflush(stderr);
        const auto appendA = store.appendEvent(juce::var(eventA));
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] appendA returned: %s\\n", appendA ? "true" : "false"); std::fflush(stderr);
        expect(appendA);

        auto* eventB = new juce::DynamicObject();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] eventB allocated\\n"); std::fflush(stderr);
        eventB->setProperty("event", "approved");
        const auto appendB = store.appendEvent(juce::var(eventB));
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] appendB returned: %s\\n", appendB ? "true" : "false"); std::fflush(stderr);
        expect(appendB);
        const auto loadedEvents = store.loadEvents();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] loadEvents returned: %d\\n", loadedEvents.size()); std::fflush(stderr);
        expectEquals(loadedEvents.size(), 2);
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] first journal round trip\\n"); std::fflush(stderr);

        {
            juce::FileOutputStream stream(journal);
            expect(stream.openedOk());
            expect(stream.setPosition(journal.getSize()));
            expect(stream.writeText("{ truncated", false, false, "\n"));
            stream.flush();
            expect(stream.getStatus().wasOk());
        }
        expectEquals(store.loadEvents().size(), 2);

        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] truncated tail verified\\n"); std::fflush(stderr);
        beginTest("Persistence health retains a failed write instead of reporting healthy");
        OfficePersistenceStore failingStore(root.getChildFile("failure-events.jsonl"));
        expect(failingStore.isHealthy());
        expect(!failingStore.appendEvent(juce::var()));
        expect(!failingStore.isHealthy());
        expect(failingStore.healthMessage().contains("refused an empty or non-object audit event"));

        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] failed write health verified\\n"); std::fflush(stderr);
        beginTest("Snapshot backup recovery is reported as degraded health");
        OfficePersistenceStore recoveryStore(root.getChildFile("recovery-events.jsonl"));
        auto* backupSnapshot = new juce::DynamicObject();
        backupSnapshot->setProperty("marker", "known-good-backup");
        expect(recoveryStore.saveSnapshot(juce::var(backupSnapshot)));
        auto* replacementSnapshot = new juce::DynamicObject();
        replacementSnapshot->setProperty("marker", "newer-snapshot");
        expect(recoveryStore.saveSnapshot(juce::var(replacementSnapshot)));
        expect(recoveryStore.file().getSiblingFile("recovery-events.snapshot.json")
                   .replaceWithText("{ invalid snapshot"));
        const auto recovered = recoveryStore.loadSnapshot();
        expectEquals(recovered.getProperty("marker", {}).toString(), juce::String("known-good-backup"));
        expect(!recoveryStore.isHealthy());
        expect(recoveryStore.healthMessage().contains("PERSISTENCE RECOVERED"));
        expect(recoveryStore.recoveryMessage().contains("primary snapshot was invalid"));

        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] backup recovery verified\\n"); std::fflush(stderr);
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
        const auto recoveredPrevious = store.loadSnapshot();
        expectEquals(static_cast<int>(recoveredPrevious.getProperty("revision", 0)), 1);

        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] before final cleanup\\n"); std::fflush(stderr);
        root.deleteRecursively();
        std::fprintf(stderr, "[OFFICE PERSISTENCE CHECKPOINT] test complete\\n"); std::fflush(stderr);
    }
};

static OfficePersistenceBackupTests officePersistenceBackupTests;
