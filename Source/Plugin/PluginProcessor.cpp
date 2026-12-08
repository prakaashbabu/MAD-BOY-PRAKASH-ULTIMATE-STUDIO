#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Modules/FoundationModule.h"

MadBoyPrakashAudioProcessor::MadBoyPrakashAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    modules.registerModule(std::make_unique<mbp::FoundationModule>());
    modules.initialiseAll();
    auto generatorParameters = midiGenerator.getParameters();
    generatorParameters.enabled = false;
    midiGenerator.setParameters(generatorParameters);
    mbp::Logger::info("Plugin processor constructed");
}

void MadBoyPrakashAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    modules.prepareAll();
    midiGenerator.prepare(sampleRate);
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
    // Preserve incoming host MIDI and append generated events when explicitly enabled.
    // Internal instrument audition/mixer routing is a later engine integration step.
    midiGenerator.generateMidi(midi, buffer.getNumSamples());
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

void MadBoyPrakashAudioProcessor::setMidiGeneratorParameters(
    const mbp::StepMidiGenerator::Parameters& parameters) noexcept
{
    midiGenerator.setParameters(parameters);
}

mbp::StepMidiGenerator::Parameters MadBoyPrakashAudioProcessor::getMidiGeneratorParameters() const noexcept
{
    return midiGenerator.getParameters();
}
