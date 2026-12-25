#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Modules/FoundationModule.h"

namespace
{
void writeStartupDiagnostic(const juce::String& phase) noexcept
{
    // Keep a small, per-launch trace outside the plug-in bundle so FL Studio
    // and Standalone failures can be compared on the user's machine.
    static juce::String trace;
    trace += juce::Time::getCurrentTime().toISO8601(true) + " | " + phase + "\n";
    try
    {
        const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
        const auto folder = appData.getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio");
        if (folder.createDirectory() || folder.isDirectory())
            folder.getChildFile("startup-diagnostics.log").replaceWithText(trace);
    }
    catch (...)
    {
        // Diagnostics must never prevent the plug-in from loading.
    }
}
}

MadBoyPrakashAudioProcessor::MadBoyPrakashAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Main Input", juce::AudioChannelSet::stereo(), false)
          .withInput("Sidechain Input", juce::AudioChannelSet::stereo(), false)
          .withOutput("Main Output", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output 2", juce::AudioChannelSet::stereo(), false)
          .withOutput("Output 3", juce::AudioChannelSet::stereo(), false)
          .withOutput("Output 4", juce::AudioChannelSet::stereo(), false))
{
    writeStartupDiagnostic("processor constructor: entered");
    writeStartupDiagnostic("processor constructor: before module registration");
    modules.registerModule(std::make_unique<mbp::FoundationModule>());
    modules.initialiseAll();
    writeStartupDiagnostic("processor constructor: modules initialised");
    auto generatorParameters = midiGenerator.getParameters();
    generatorParameters.enabled = false;
    generatorParameters.midiChannel = 16;
    midiGenerator.setParameters(generatorParameters);
    const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    const auto officeRoot = appData.getChildFile("MAD BOY PRAKASH")
                                    .getChildFile("Ultimate Studio")
                                    .getChildFile("Office");
    const auto assistantRoot = officeRoot.getChildFile("Assistant");
    writeStartupDiagnostic("processor constructor: before Office folders");
    assistantRoot.createDirectory();
    writeStartupDiagnostic("processor constructor: Office folders ready");
    const auto journal = officeRoot.getChildFile("office-events.jsonl");
    writeStartupDiagnostic("processor constructor: before OfficeRuntime");
    officeRuntime = std::make_unique<mbp::office::OfficeRuntime>(assistantRoot, journal);
    writeStartupDiagnostic("processor constructor: OfficeRuntime ready");
    if (!officeRuntime->startupRestoreSucceeded())
        mbp::Logger::warning("Office snapshot recovery failed; check the Office snapshot file");
    writeStartupDiagnostic("processor constructor: before FITrackOffice");
    fiOffice = std::make_unique<mbp::fi::FITrackOffice>(officeRuntime->boss2());
    writeStartupDiagnostic("processor constructor: FITrackOffice ready");
    fiRealtime.setNoteSnapshot(&fiOffice->noteSnapshot());
    writeStartupDiagnostic("processor constructor: completed");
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

void MadBoyPrakashAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    modules.prepareAll();
    midiGenerator.prepare(sampleRate);
    fiRealtime.prepare(sampleRate);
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
    if (auto* hostPlayHead = getPlayHead())
    {
        const auto position = hostPlayHead->getPosition();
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
    fiRealtime.setHostTransport(hasHostTransport, hostIsPlaying, hostBpm,
                                hostPpq, hasHostPpq);

    // Preserve incoming host MIDI and append generated events when enabled.
    // Audio generation and independent audio mixer outputs remain separate work.
    fiRealtime.generateMidi(midi, buffer.getNumSamples());
}

juce::AudioProcessorEditor* MadBoyPrakashAudioProcessor::createEditor()
{
    writeStartupDiagnostic("editor creation: entered");
    auto* editor = new MadBoyPrakashAudioProcessorEditor(*this);
    writeStartupDiagnostic("editor creation: completed");
    return editor;
}

void MadBoyPrakashAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    arrangement.saveToConfig(config); // legacy compatibility snapshot
    fiRealtime.saveToConfig(config);
    if (fiOffice != nullptr) fiOffice->saveToConfig(config);
    if (officeRuntime != nullptr)
        officeRuntime->coordinator().assistant().saveRootToSettings(config);
    state.saveTo(destData, config);
}

void MadBoyPrakashAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (!state.loadFrom(data, sizeInBytes, config))
        mbp::ErrorReporter::report("Plugin state could not be restored");
    else
    {
        arrangement.loadFromConfig(config);
        const bool hasFIState = config.getString("fi.office.state").isNotEmpty();
        if (fiOffice != nullptr) fiOffice->loadFromConfig(config);
        // Restore the user's Chamber Assistant folder only after the host state
        // has populated ConfigService. Keep the first-launch default if the saved
        // folder is missing or inaccessible; never silently invent a new path.
        if (officeRuntime != nullptr)
            officeRuntime->loadAssistantRootFromSettings(config);
        fiRealtime.loadFromConfig(config);
        if (!hasFIState && fiOffice != nullptr)
        {
            // Migrate every legacy section pattern into FI's 20-slot section bank.
            const int legacyActiveSection = arrangement.getActiveSection();
            for (int section = 0; section < mbp::MultiTrackArrangement::sectionCount; ++section)
            {
                arrangement.setActiveSection(section);
                fiRealtime.setActiveSection(section);
                fiRealtime.setSectionBars(section, arrangement.getSectionBars(section));
                for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
                {
                    const auto oldTrack = arrangement.getTrack(i);
                    if (section == 0)
                    {
                        const int id = fiOffice->createTrack(oldTrack.name, oldTrack.midiChannel);
                        if (id >= 0)
                        {
                            fiOffice->setTrackRouting(id, oldTrack.midiChannel, oldTrack.instrument);
                            fiOffice->setTrackMute(id, oldTrack.muted);
                            fiOffice->setTrackSolo(id, oldTrack.solo);
                            fiOffice->setTrackVolumePan(id, oldTrack.volume, oldTrack.pan);
                        }
                    }
                    const auto& fiTrack = fiOffice->getTrack(i);
                    if (fiTrack.active)
                        fiRealtime.setTrack(i, oldTrack.generator, true, oldTrack.muted, oldTrack.solo,
                                            oldTrack.volume, oldTrack.pan);
                }
            }
            arrangement.setActiveSection(legacyActiveSection);
            fiRealtime.setActiveSection(legacyActiveSection);
        }
        if (fiOffice != nullptr)
        {
            for (int i = 0; i < mbp::fi::FITrackOffice::maximumTracks; ++i)
            {
                const auto& track = fiOffice->getTrack(i);
                auto parameters = fiRealtime.getParameters(i);
                parameters.midiChannel = track.midiChannel;
                fiRealtime.setTrack(i, parameters, track.active, track.muted, track.solo, track.volume, track.pan);
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    writeStartupDiagnostic("JUCE factory: entered");
    auto* processor = new MadBoyPrakashAudioProcessor();
    writeStartupDiagnostic("JUCE factory: processor returned");
    return processor;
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
