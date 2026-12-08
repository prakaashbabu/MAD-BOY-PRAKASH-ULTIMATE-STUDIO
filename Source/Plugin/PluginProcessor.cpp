#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Modules/FoundationModule.h"

MadBoyPrakashAudioProcessor::MadBoyPrakashAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    modules.registerModule(std::make_unique<mbp::FoundationModule>());
    modules.initialiseAll();
    mbp::Logger::info("Plugin processor constructed");
}

void MadBoyPrakashAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(sampleRate, samplesPerBlock);
    modules.prepareAll();
}

void MadBoyPrakashAudioProcessor::releaseResources()
{
    modules.releaseAll();
}

bool MadBoyPrakashAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MadBoyPrakashAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear(channel, 0, buffer.getNumSamples());
    // Stage 1 intentionally passes MIDI through the architecture boundary.
    // Sound generation and the internal instrument engine are added in later stages.
    juce::ignoreUnused(midi);
}

juce::AudioProcessorEditor* MadBoyPrakashAudioProcessor::createEditor()
{
    return new MadBoyPrakashAudioProcessorEditor(*this);
}

void MadBoyPrakashAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    state.saveTo(destData, config);
}

void MadBoyPrakashAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (!state.loadFrom(data, sizeInBytes, config))
        mbp::ErrorReporter::report("Plugin state could not be restored");
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MadBoyPrakashAudioProcessor();
}
