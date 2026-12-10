#include <JuceHeader.h>
#include <iostream>

// Route JUCE UnitTestRunner messages to stdout so CI logs retain the exact
// beginTest subsection and failure message for every failed assertion.
namespace
{
class MBPConsoleTestLogger final : public juce::Logger
{
protected:
    void logMessage(const juce::String& message) override
    {
        std::cout << message << std::endl;
    }
};

MBPConsoleTestLogger consoleTestLogger;

struct InstallMBPConsoleTestLogger
{
    InstallMBPConsoleTestLogger()
    {
        juce::Logger::setCurrentLogger(&consoleTestLogger);
    }
};

InstallMBPConsoleTestLogger installConsoleTestLogger;
}
