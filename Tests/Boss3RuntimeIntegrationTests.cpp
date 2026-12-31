#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"

class Boss3RuntimeIntegrationTests final : public juce::UnitTest
{
public:
    Boss3RuntimeIntegrationTests() : UnitTest("BOSS-3 shared Office runtime integration", "Office") {}

    void runTest() override
    {
        using namespace mbp::office;
        beginTest("OfficeRuntime owns and initialises the offline-first BOSS-3 core");
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("MBP_Boss3RuntimeIntegrationTests");
        root.deleteRecursively();
        const auto assistant = root.getChildFile("Assistant");
        assistant.createDirectory();
        const auto journal = assistant.getChildFile("BOSS-2").getChildFile("History")
                                 .getChildFile("boss2-audit.jsonl");
        OfficeRuntime runtime(assistant, journal);

        expect(runtime.boss3Initialised(), runtime.boss3InitialisationMessage());
        expect(runtime.boss3().config().offlineFirst);
        expectEquals(runtime.boss3().config().maximumInputBytes,
                     static_cast<juce::int64>(400LL * 1024LL * 1024LL));
        expect(runtime.boss3().hardware().logicalCpuCores >= 1u);
        expect(runtime.boss3().models().all().size() >= 5);
        expect(assistant.getChildFile("BOSS-3").getChildFile("boss3-settings.json").existsAsFile());
        expect(assistant.getChildFile("BOSS-3").getChildFile("model-registry.json").existsAsFile());
        root.deleteRecursively();
    }
};

static Boss3RuntimeIntegrationTests boss3RuntimeIntegrationTests;
