#pragma once
#include <JuceHeader.h>
namespace mbp
{
class IStateSerializable
{
public:
    virtual ~IStateSerializable() = default;
    virtual juce::ValueTree saveState() const = 0;
    virtual bool restoreState(const juce::ValueTree&) = 0;
};
}
