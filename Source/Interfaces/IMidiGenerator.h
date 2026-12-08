#pragma once
#include <JuceHeader.h>
namespace mbp
{
class IMidiGenerator
{
public:
    virtual ~IMidiGenerator() = default;
    virtual void generateMidi(juce::MidiBuffer& destination, int numSamples) = 0;
};
}
