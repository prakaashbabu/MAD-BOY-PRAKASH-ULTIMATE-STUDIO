#pragma once
#include <JuceHeader.h>
namespace mbp
{
class ErrorReporter
{
public:
    static void report(const juce::String& message);
};
}
