#pragma once
#include <JuceHeader.h>

namespace mbp
{
class IModule
{
public:
    virtual ~IModule() = default;
    virtual juce::String getId() const = 0;
    virtual juce::String getDisplayName() const = 0;
    virtual bool initialise() = 0;
    virtual void prepare() = 0;
    virtual void release() = 0;
    virtual void process(juce::AudioBuffer<float>&, juce::MidiBuffer&) = 0;
};
}
