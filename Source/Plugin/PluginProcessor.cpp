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
    const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    const juce::File defaultOfficeRoot = appData.getChildFile("MAD BOY PRAKASH")
                                           .getChildFile("Ultimate Studio")
                                           .getChildFile("Office");
    defaultOfficeRoot.createDirectory();
    juce::PropertiesFile::Options settingsOptions;
    settingsOptions.applicationName = "MAD BOY PRAKASH";
    settingsOptions.folderName = "MAD BOY PRAKASH/Ultimate Studio";
    settingsOptions.filenameSuffix = "settings";
    settingsOptions.osxLibrarySubFolder = "Application Support";
    userSettings = std::make_unique<juce::PropertiesFile>(settingsOptions);
    const auto configuredRoot = userSettings->getValue("office.storageRoot");
    const auto savedRoot = configuredRoot.isNotEmpty() ? juce::File(configuredRoot) : juce::File();
    const auto assistantRoot = savedRoot.isDirectory() ? savedRoot : defaultOfficeRoot.getChildFile("Assistant");
    assistantRoot.createDirectory();
    const auto journal = assistantRoot.getChildFile("BOSS-2").getChildFile("History")
                             .getChildFile("boss2-audit.jsonl");
    officeRuntime = std::make_unique<mbp::office::OfficeRuntime>(assistantRoot, journal);
    officeRuntime->setAssistantRoot(assistantRoot);
    if (!officeRuntime->startupRestoreSucceeded())
        mbp::Logger::warning("Office snapshot recovery failed; check the Office snapshot file");
    fiOffice = std::make_unique<mbp::fi::FITrackOffice>(officeRuntime->boss2());
    // OfficeRuntime restores its snapshot during construction; do not restore twice,
    // because startup recovery re-dispatches unfinished tasks to the Office workers.
    mbp::Logger::info("Plugin processor constructed; Office runtime "
                      + juce::String(officeRuntime->isPersistenceReady() ? "ready" : "not ready"));
}

MadBoyPrakashAudioProcessor::~MadBoyPrakashAudioProcessor()
{
    saveOfficeRuntime();
}

int MadBoyPrakashAudioProcessor::tickOfficeRuntime()
{
    return officeRuntime != nullptr ? officeRuntime->tick() : 0;
}

bool MadBoyPrakashAudioProcessor::saveOfficeRuntime()
{
    return officeRuntime != nullptr && officeRuntime->saveOfficeSnapshot();
}

int MadBoyPrakashAudioProcessor::getOfficeTaskCount() const noexcept
{
    return officeRuntime != nullptr
        ? static_cast<int>(officeRuntime->boss2().taskCount()) : 0;
}

bool MadBoyPrakashAudioProcessor::isOfficeRuntimeReady() const noexcept
{
    return officeRuntime != nullptr && officeRuntime->isPersistenceReady();
}

bool MadBoyPrakashAudioProcessor::setOfficeStorageRoot(const juce::File& root)
{
    if (officeRuntime == nullptr || !officeRuntime->setAssistantRoot(root))
        return false;
    config.setString("office.storageRoot", root.getFullPathName());
    if (userSettings != nullptr)
    {
        userSettings->setValue("office.storageRoot", root.getFullPathName());
        userSettings->saveIfNeeded();
    }
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

juce::File MadBoyPrakashAudioProcessor::getOfficeStorageRoot() const
{
    const auto globalPath = userSettings != nullptr ? userSettings->getValue("office.storageRoot") : juce::String();
    if (globalPath.isNotEmpty() && juce::File(globalPath).isDirectory())
        return juce::File(globalPath);
    const auto configured = config.getString("office.storageRoot");
    return configured.isNotEmpty() ? juce::File(configured) : officeRuntime->assistantRoot();
}

bool MadBoyPrakashAudioProcessor::hasConfiguredOfficeStorageRoot() const
{
    if (userSettings == nullptr) return false;
    const auto path = userSettings->getValue("office.storageRoot");
    return path.isNotEmpty() && juce::File(path).isDirectory();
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
    if (fiOffice != nullptr) fiOffice->saveToConfig(config);
    state.saveTo(destData, config);
}

void MadBoyPrakashAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (!state.loadFrom(data, sizeInBytes, config))
        mbp::ErrorReporter::report("Plugin state could not be restored");
    else
    {
        arrangement.loadFromConfig(config);
        if (fiOffice != nullptr) fiOffice->loadFromConfig(config);
        const auto globalStoragePath = userSettings != nullptr
            ? userSettings->getValue("office.storageRoot") : juce::String();
        const auto storagePath = globalStoragePath.isNotEmpty()
            ? globalStoragePath : config.getString("office.storageRoot");
        if (storagePath.isNotEmpty() && juce::File(storagePath).isDirectory())
            setOfficeStorageRoot(juce::File(storagePath));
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
