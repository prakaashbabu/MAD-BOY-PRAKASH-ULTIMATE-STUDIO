#include "Logger.h"
namespace mbp
{
void Logger::write(const juce::String& level, const juce::String& message)
{
    juce::Logger::writeToLog("[MBP][" + level + "] " + message);
}
void Logger::info(const juce::String& m) { write("INFO", m); }
void Logger::warning(const juce::String& m) { write("WARN", m); }
void Logger::error(const juce::String& m) { write("ERROR", m); }
}
