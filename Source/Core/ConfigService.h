#pragma once
#include <JuceHeader.h>

namespace mbp
{
class ConfigService
{
public:
    ConfigService();
    juce::String getString(const juce::String& key, const juce::String& fallback = {}) const;
    int getInt(const juce::String& key, int fallback = 0) const;
    void setString(const juce::String& key, const juce::String& value);
    void setInt(const juce::String& key, int value);
    juce::ValueTree toValueTree() const;
    void fromValueTree(const juce::ValueTree& tree);
private:
    juce::ValueTree values { "Config" };
};
}
