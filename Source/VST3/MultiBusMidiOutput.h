#pragma once
#include <JuceHeader.h>
#include <array>

namespace mbp::vst3
{
/**
 * Destination-buffer adapter shared by the processor and its VST3 wrapper.
 * Indices 0..19 address composition destinations; index 20 addresses percussion.
 * This adapter does not itself declare VST3 event buses in the JUCE wrapper.
 */
class MultiBusMidiOutput
{
public:
    static constexpr int compositionBusCount = 20;
    static constexpr int percussionBusIndex = compositionBusCount;
    virtual ~MultiBusMidiOutput() = default;
    virtual juce::MidiBuffer& getVST3MidiOutputBuffer(int busIndex) noexcept = 0;

    template <typename BufferArray>
    static juce::MidiBuffer* getOutputBuffer(BufferArray& composition,
                                             juce::MidiBuffer& percussion,
                                             int busIndex) noexcept
    {
        if (busIndex >= 0 && busIndex < compositionBusCount)
            return &composition[static_cast<std::size_t>(busIndex)];
        if (busIndex == percussionBusIndex)
            return &percussion;
        return nullptr;
    }
};
}
