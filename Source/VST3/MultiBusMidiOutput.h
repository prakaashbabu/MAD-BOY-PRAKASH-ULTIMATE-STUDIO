#pragma once
#include <JuceHeader.h>

namespace mbp::vst3
{
// Bus 0-19 carry FI composition slots; bus 20 carries percussion.
class MultiBusMidiOutput
{
public:
    static constexpr int compositionBusCount = 20;
    static constexpr int percussionBusIndex = compositionBusCount;
    static constexpr int busCount = compositionBusCount + 1;
    virtual ~MultiBusMidiOutput() = default;
    virtual juce::MidiBuffer& getVST3MidiOutputBuffer(int busIndex) noexcept = 0;
};
} // namespace mbp::vst3
