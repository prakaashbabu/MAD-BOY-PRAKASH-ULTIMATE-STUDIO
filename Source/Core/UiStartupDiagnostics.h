#pragma once
#include <JuceHeader.h>

namespace mbp
{
inline void writeUiStartupDiagnostic(const juce::String& phase) noexcept
{
    try
    {
        static juce::CriticalSection lock;
        const juce::ScopedLock guard(lock);
        const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
        const auto folder = appData.getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio");
        if (!folder.createDirectory() && !folder.isDirectory())
            return;

        const auto line = juce::Time::getCurrentTime().toISO8601(true) + " | " + phase + "\n";
        folder.getChildFile("startup-diagnostics.log").appendText(line, false, false, "\n");
    }
    catch (...)
    {
        // Diagnostics must never prevent the plug-in editor from loading.
    }
}
}
