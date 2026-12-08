#pragma once
#include <JuceHeader.h>
namespace mbp
{
class Logger
{
public:
    static void info(const juce::String& message);
    static void warning(const juce::String& message);
    static void error(const juce::String& message);
private:
    static void write(const juce::String& level, const juce::String& message);
};
}
