#include "ErrorReporter.h"
#include "Logger.h"
namespace mbp
{
void ErrorReporter::report(const juce::String& message)
{
    Logger::error(message);
    juce::Logger::outputDebugString("MAD BOY PRAKASH: " + message);
}
}
