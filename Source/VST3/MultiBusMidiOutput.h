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
    static_assert(compositionBusCount == 20, "FI exposes exactly 20 composition MIDI destinations");
    static_assert(percussionBusIndex == 20 && busCount == 21,
                  "FI percussion is the dedicated 21st VST3 MIDI event bus");
    virtual ~MultiBusMidiOutput() = default;
    virtual juce::MidiBuffer& getVST3MidiOutputBuffer(int busIndex) noexcept = 0;
};
} // namespace mbp::vst3
