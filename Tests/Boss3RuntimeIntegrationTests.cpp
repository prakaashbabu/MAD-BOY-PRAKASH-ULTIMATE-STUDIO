#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"

class Boss3RuntimeIntegrationTests final : public juce::UnitTest
{
public:
    Boss3RuntimeIntegrationTests() : UnitTest("BOSS-3 shared Office runtime integration", "Office") {}

    void runTest() override
    {
        using namespace mbp::office;
        beginTest("OfficeRuntime starts the BOSS-3 core, bounded worker pool and streaming intake");
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("MBP_Boss3RuntimeIntegrationTests");
        root.deleteRecursively();
        const auto assistant = root.getChildFile("Assistant");
        assistant.createDirectory();
        const auto journal = assistant.getChildFile("BOSS-2").getChildFile("History")
                                 .getChildFile("boss2-audit.jsonl");
        {
            OfficeRuntime runtime(assistant, journal);
            expect(runtime.boss3Initialised(), runtime.boss3InitialisationMessage());
            expect(&runtime.boss3() == &runtime.coordinator().boss3().core(),
                   "OfficeRuntime and OfficeCoordinator must expose one shared BOSS-3 core.");
            expect(runtime.boss3PipelineReady(), "BOSS-3 intake and worker pool must initialise");
            expect(runtime.boss3Processing().workerCount() >= 1);
            expect(&runtime.boss3Input() == &runtime.coordinator().boss3().stagedInputs(),
                   "OfficeRuntime intake must be the same intake used by PRO VIDYA commands.");
            expect(runtime.boss3().config().offlineFirst);
            expectEquals(runtime.boss3().config().maximumInputBytes,
                         static_cast<juce::int64>(400LL * 1024LL * 1024LL));
            expect(runtime.boss3().hardware().logicalCpuCores >= 1u);
            expect(runtime.boss3().models().all().size() >= 5);
            expect(assistant.getChildFile("BOSS-3").getChildFile("boss3-settings.json").existsAsFile());
            expect(runtime.boss3().config().stagingDirectory == assistant.getChildFile("BOSS-3").getChildFile("Staging"));
            expect(assistant.getChildFile("BOSS-3").getChildFile("model-registry.json").existsAsFile());
            expect(assistant.getChildFile("BOSS-3").getChildFile("Staging").isDirectory());
            const auto recovery = juce::JSON::parse(runtime.boss3Input().inspectStagingRecovery());
            expect((bool) recovery.getProperty("rootAvailable", false));
        }
        root.deleteRecursively();
    }
};

static Boss3RuntimeIntegrationTests boss3RuntimeIntegrationTests;
