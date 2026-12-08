#include <JuceHeader.h>
#include "../Source/Core/ModuleRegistry.h"
#include "../Source/Core/ConfigService.h"
#include "../Source/Modules/FoundationModule.h"

class CoreTests final : public juce::UnitTest
{
public:
    CoreTests() : UnitTest("MBP Core", "Foundation") {}
    void runTest() override
    {
        beginTest("Registry accepts unique module and finds it");
        mbp::ModuleRegistry registry;
        expect(registry.registerModule(std::make_unique<mbp::FoundationModule>()));
        expectEquals(registry.size(), 1);
        expect(registry.findById("foundation") != nullptr);
        expect(!registry.registerModule(std::make_unique<mbp::FoundationModule>()));

        beginTest("Config stores and restores values");
        mbp::ConfigService config;
        config.setString("theme", "dark-gold");
        config.setInt("buffer", 512);
        config.setInt("ui.page.1.control.2", 64);
        expectEquals(config.getString("theme"), juce::String("dark-gold"));
        expectEquals(config.getInt("buffer"), 512);
        mbp::ConfigService restored;
        restored.fromValueTree(config.toValueTree());
        expectEquals(restored.getInt("buffer"), 512);
        expectEquals(restored.getInt("ui.page.1.control.2"), 64);
    }
};
static CoreTests coreTests;

int main()
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    juce::UnitTestRunner runner;
    runner.runAllTests();
    return runner.getNumResults() > 0 ? 0 : 1;
}
