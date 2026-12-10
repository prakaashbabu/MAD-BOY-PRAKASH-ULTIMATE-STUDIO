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

        root.deleteRecursively();
    }
};

static OfficePersistenceBackupTests officePersistenceBackupTests;
