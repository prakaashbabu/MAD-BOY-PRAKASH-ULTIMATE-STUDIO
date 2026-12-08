#include "ConfigService.h"
namespace mbp
{
ConfigService::ConfigService() = default;
juce::String ConfigService::getString(const juce::String& key, const juce::String& fallback) const
{
    return values.hasProperty(key) ? values.getProperty(key).toString() : fallback;
}
int ConfigService::getInt(const juce::String& key, int fallback) const
{
    return values.hasProperty(key) ? static_cast<int>(values.getProperty(key)) : fallback;
}
void ConfigService::setString(const juce::String& key, const juce::String& value) { values.setProperty(key, value, nullptr); }
void ConfigService::setInt(const juce::String& key, int value) { values.setProperty(key, value, nullptr); }
juce::ValueTree ConfigService::toValueTree() const { return values.createCopy(); }
void ConfigService::fromValueTree(const juce::ValueTree& tree) { if (tree.hasType("Config")) values = tree.createCopy(); }
}
