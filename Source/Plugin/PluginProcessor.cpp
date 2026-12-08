#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Modules/FoundationModule.h"

MadBoyPrakashAudioProcessor::MadBoyPrakashAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Main Input", juce::AudioChannelSet::stereo(), false)
          .withInput("Sidechain Input", juce::AudioChannelSet::stereo(), false)
          .withOutput("Main Output", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output 2", juce::AudioChannelSet::stereo(), false)
          .withOutput("Output 3", juce::AudioChannelSet::stereo(), false)
          .withOutput("Output 4", juce::AudioChannelSet::stereo(), false))
{
    modules.registerModule(std::make_unique<mbp::FoundationModule>());
    modules.initialiseAll();
    auto generatorParameters = midiGenerator.getParameters();
    generatorParameters.enabled = false;
    generatorParameters.midiChannel = 16;
    midiGenerator.setParameters(generatorParameters);
    mbp::Logger::info("Plugin processor constructed");
}

void MadBoyPrakashAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    modules.prepareAll();
    midiGenerator.prepare(sampleRate);
    arrangement.prepare(sampleRate);
}

void MadBoyPrakashAudioProcessor::releaseResources()
{
    modules.releaseAll();
}

bool MadBoyPrakashAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto isSupportedBus = [](const juce::AudioChannelSet& set, bool required)
    {
        if (set.isDisabled())
            return !required;
        return set == juce::AudioChannelSet::mono()
            || set == juce::AudioChannelSet::stereo();
    };

    if (!isSupportedBus(layouts.getMainOutputChannelSet(), true))
        return false;

    for (int bus = 0; bus < layouts.inputBuses.size(); ++bus)
        if (!isSupportedBus(layouts.getChannelSet(true, bus), false))
            return false;

    for (int bus = 1; bus < layouts.outputBuses.size(); ++bus)
        if (!isSupportedBus(layouts.getChannelSet(false, bus), false))
            return false;

    return true;
}

void MadBoyPrakashAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear(channel, 0, buffer.getNumSamples());
    // Follow the host transport when the host exposes a valid playhead position.
    // In Standalone or hosts without position data, the arrangement free-runs.
    bool hasHostTransport = false;
    bool hostIsPlaying = true;
    double hostBpm = 0.0;
    double hostPpq = 0.0;
    bool hasHostPpq = false;
    if (auto* playHead = getPlayHead())
    {
        const auto position = playHead->getPosition();
        if (position.hasValue())
        {
            hasHostTransport = true;
            hostIsPlaying = position->getIsPlaying();
            const auto bpm = position->getBpm();
            if (bpm.hasValue())
                hostBpm = *bpm;
            const auto ppq = position->getPpqPosition();
            if (ppq.hasValue())
            {
                hostPpq = *ppq;
                hasHostPpq = true;
            }
        }
    }
    arrangement.setHostTransport(hasHostTransport, hostIsPlaying, hostBpm,
                                 hostPpq, hasHostPpq);

    // Preserve incoming host MIDI and append generated events when enabled.
    // Audio generation and independent audio mixer outputs remain separate work.
    midiGenerator.generateMidi(midi, buffer.getNumSamples());
    arrangement.generateMidi(midi, buffer.getNumSamples());
}

juce::AudioProcessorEditor* MadBoyPrakashAudioProcessor::createEditor()
{
    return new MadBoyPrakashAudioProcessorEditor(*this);
}

void MadBoyPrakashAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    arrangement.saveToConfig(config);
    state.saveTo(destData, config);
    std::unique_ptr<juce::XmlElement> xml(juce::AudioProcessor::getXmlFromBinary(destData.getData(), (int)destData.getSize()));
    if (xml != nullptr) { auto pianoXml = pianoRoll.toValueTree().createXml(); if (pianoXml != nullptr) xml->addChildElement(pianoXml.release()); juce::AudioProcessor::copyXmlToBinary(*xml, destData); }
}

void MadBoyPrakashAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (!state.loadFrom(data, sizeInBytes, config))
        mbp::ErrorReporter::report("Plugin state could not be restored");
    else
    {
        arrangement.loadFromConfig(config);
        std::unique_ptr<juce::XmlElement> xml(juce::AudioProcessor::getXmlFromBinary(data, sizeInBytes));
        if (xml != nullptr)
            forEachXmlChildElement(*xml, child)
                if (child->hasTagName("PIANO_ROLL")) pianoRoll.fromValueTree(juce::ValueTree::fromXml(*child));
    }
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
