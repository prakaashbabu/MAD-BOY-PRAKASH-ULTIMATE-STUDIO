#pragma once
#include <JuceHeader.h>
namespace mbp
{
class ConfigService;
class PluginState
{
public:
    void saveTo(juce::MemoryBlock& destination, const ConfigService& config) const;
    bool loadFrom(const void* data, int size, ConfigService& config) const;
};
}
