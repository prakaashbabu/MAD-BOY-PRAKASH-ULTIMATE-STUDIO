#include <JuceHeader.h>
#include "../Source/VST3/MultiBusMidiOutput.h"

class VST3MultiBusRoutingTests final : public juce::UnitTest
{
public:
    VST3MultiBusRoutingTests() : UnitTest("VST3 Multi-Bus MIDI Routing", "VST3-MultiBus") {}

    void runTest() override
    {
        using mbp::vst3::MultiBusMidiOutput;
        std::array<juce::MidiBuffer, MultiBusMidiOutput::compositionBusCount> tracks;
        juce::MidiBuffer percussion;

        beginTest("All 20 composition buses map to their own buffer");
        for (int bus = 0; bus < MultiBusMidiOutput::compositionBusCount; ++bus)
        {
            auto* output = MultiBusMidiOutput::getOutputBuffer(tracks, percussion, bus);
            expect(output == &tracks[static_cast<std::size_t>(bus)]);
            expect(output != &percussion);
            output->addEvent(juce::MidiMessage::noteOn(1, 48 + bus, (juce::uint8) 100), bus);
        }
        for (int bus = 0; bus < MultiBusMidiOutput::compositionBusCount; ++bus)
            expectEquals(tracks[static_cast<std::size_t>(bus)].getNumEvents(), 1);

        beginTest("Bus 20 maps only to the dedicated percussion buffer");
        auto* percussionOutput = MultiBusMidiOutput::getOutputBuffer(
            tracks, percussion, MultiBusMidiOutput::percussionBusIndex);
        expect(percussionOutput == &percussion);
        percussionOutput->addEvent(juce::MidiMessage::noteOn(10, 36, (juce::uint8) 96), 0);
        expectEquals(percussion.getNumEvents(), 1);
        expectEquals(tracks[0].getNumEvents(), 1);

        beginTest("Invalid bus indices do not alias a valid output");
        expect(MultiBusMidiOutput::getOutputBuffer(tracks, percussion, -1) == nullptr);
        expect(MultiBusMidiOutput::getOutputBuffer(
            tracks, percussion, MultiBusMidiOutput::busCount) == nullptr);
    }
};

static VST3MultiBusRoutingTests vst3MultiBusRoutingTests;
