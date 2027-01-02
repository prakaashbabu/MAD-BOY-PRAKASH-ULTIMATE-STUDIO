#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Resources/SoundLibraryFileTypes.h"
#include "../Resources/SfzPreset.h"
#include "../Resources/Sf2Preset.h"
#include "../Modules/FoundationModule.h"
#include <algorithm>
#include <cmath>
#include <limits>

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
          .withOutput("Main Output", juce::AudioChannelSet::stereo(), true))
{
    masterOutputGainParameter = new juce::AudioParameterFloat(
        "master_output_gain", "Master Output", 0.0f, 2.0f, 1.0f);
    addParameter(masterOutputGainParameter);
    previewFormats.registerBasicFormats();
    setSoundLibraryInstrumentSettings({
        config.getInt("library.instrument.rootNote", 60),
        static_cast<float>(config.getInt("library.instrument.gainPercent", 22)) / 100.0f,
        config.getInt("library.instrument.attackMs", 5),
        config.getInt("library.instrument.releaseMs", 80)
    });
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
    writeStartupDiagnostic("processor constructor: completed");
    // OfficeRuntime restores its snapshot during construction; do not restore twice,
    // because startup recovery re-dispatches unfinished tasks to the Office workers.
    mbp::Logger::info("Plugin processor constructed; Office runtime "
                      + juce::String(officeRuntime->isPersistenceReady() ? "ready" : "not ready"));
}

MadBoyPrakashAudioProcessor::~MadBoyPrakashAudioProcessor()
{
    cancelPendingUpdate();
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
    generatedMidiOutput.ensureSize(8192);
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

void MadBoyPrakashAudioProcessor::publishPianoRollTrack(int track) noexcept
{
    if (track < 0 || track >= mbp::PianoRollModel::trackCount || fiOffice == nullptr)
        return;
    const auto snapshot = pianoRoll.getTrackSnapshot(track);
    auto notes = std::make_shared<PianoRollPlaybackNotes>(snapshot.notes);
    std::atomic_store_explicit(&pianoRollPlayback[static_cast<size_t>(track)],
        std::shared_ptr<const PianoRollPlaybackNotes>(std::move(notes)), std::memory_order_release);

    auto& office = *fiOffice;
    if (!office.getTrack(track).active)
        office.createTrackAt(track, snapshot.name, track % 16 + 1);
    const auto& fiTrack = office.getTrack(track);
    if (fiTrack.active)
    {
        std::vector<mbp::fi::FITrackOffice::NoteEvent> fiNotes;
        fiNotes.reserve(snapshot.notes.size());
        for (const auto& note : snapshot.notes)
            fiNotes.push_back({ note.key, note.velocity,
                static_cast<double>(note.startTick) / mbp::PianoRollModel::ticksPerQuarter,
                static_cast<double>(note.lengthTicks) / mbp::PianoRollModel::ticksPerQuarter });
        office.replaceTrackNotes(track, fiNotes);
        pianoRollTrackActive[static_cast<size_t>(track)].store(true, std::memory_order_release);
        pianoRollTrackMuted[static_cast<size_t>(track)].store(fiTrack.muted, std::memory_order_release);
        pianoRollTrackOutputEnabled[static_cast<size_t>(track)].store(fiTrack.outputEnabled, std::memory_order_release);
        pianoRollTrackSolo[static_cast<size_t>(track)].store(fiTrack.solo, std::memory_order_release);
        pianoRollTrackChannel[static_cast<size_t>(track)].store(fiTrack.midiChannel, std::memory_order_release);
    }
}

void MadBoyPrakashAudioProcessor::syncPianoRollTrackRouting() noexcept
{
    if (fiOffice == nullptr) return;
    for (int track = 0; track < mbp::PianoRollModel::trackCount; ++track)
    {
        const auto& state = fiOffice->getTrack(track);
        const auto index = static_cast<size_t>(track);
        pianoRollTrackActive[index].store(state.active, std::memory_order_release);
        pianoRollTrackMuted[index].store(state.muted, std::memory_order_release);
        pianoRollTrackSolo[index].store(state.solo, std::memory_order_release);
        pianoRollTrackOutputEnabled[index].store(state.outputEnabled, std::memory_order_release);
        pianoRollTrackChannel[index].store(state.midiChannel, std::memory_order_release);
    }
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

    // All twenty logical FI tracks and percussion pads share one MIDI output.
    // MIDI channels 1..16 remain event attributes, not separate host ports.
    fiRealtime.generateMidi(generatedMidiOutput, buffer.getNumSamples());
    midi.addEvents(generatedMidiOutput, 0, buffer.getNumSamples(), 0);
    // Schedule editable Piano Roll notes on the host PPQ timeline. When a host
    // does not expose PPQ, use a free-running 110 BPM fallback clock.
    const double playbackBpm = hostBpm > 0.0 ? juce::jlimit(30.0, 300.0, hostBpm) : 110.0;
    const double sampleRate = getSampleRate();
    if (buffer.getNumSamples() > 0 && sampleRate > 0.0 && std::isfinite(sampleRate))
    {
        const double blockStartBeat = hasHostPpq ? hostPpq : pianoRollFreeRunPpq;
        const double beatsPerSample = playbackBpm / (60.0 * sampleRate);
        const double blockEndBeat = blockStartBeat + beatsPerSample * buffer.getNumSamples();
        if (hostIsPlaying)
        {
            bool anySolo = false;
            for (int track = 0; track < mbp::PianoRollModel::trackCount; ++track)
                anySolo = anySolo || (pianoRollTrackActive[static_cast<size_t>(track)].load(std::memory_order_acquire)
                    && pianoRollTrackOutputEnabled[static_cast<size_t>(track)].load(std::memory_order_acquire)
                    && !pianoRollTrackMuted[static_cast<size_t>(track)].load(std::memory_order_acquire)
                    && pianoRollTrackSolo[static_cast<size_t>(track)].load(std::memory_order_acquire));
            for (int track = 0; track < mbp::PianoRollModel::trackCount; ++track)
            {
                const auto index = static_cast<size_t>(track);
                if (!pianoRollTrackActive[index].load(std::memory_order_acquire)
                    || pianoRollTrackMuted[index].load(std::memory_order_acquire)
                    || !pianoRollTrackOutputEnabled[index].load(std::memory_order_acquire)
                    || (anySolo && !pianoRollTrackSolo[index].load(std::memory_order_acquire)))
                    continue;
                const auto notes = std::atomic_load_explicit(&pianoRollPlayback[index], std::memory_order_acquire);
                if (!notes) continue;
                const int channel = juce::jlimit(1, 16, pianoRollTrackChannel[index].load(std::memory_order_acquire));
                for (const auto& note : *notes)
                {
                    const double startBeat = static_cast<double>(note.startTick) / mbp::PianoRollModel::ticksPerQuarter;
                    const double endBeat = startBeat + static_cast<double>(note.lengthTicks) / mbp::PianoRollModel::ticksPerQuarter;
                    if (startBeat >= blockStartBeat && startBeat < blockEndBeat)
                    {
                        const int offset = juce::jlimit(0, buffer.getNumSamples() - 1,
                            static_cast<int>(std::floor((startBeat - blockStartBeat) / beatsPerSample)));
                        midi.addEvent(juce::MidiMessage::noteOn(channel, note.key,
                            static_cast<juce::uint8>(note.velocity)), offset);
                    }
                    if (endBeat >= blockStartBeat && endBeat < blockEndBeat)
                    {
                        const int offset = juce::jlimit(0, buffer.getNumSamples() - 1,
                            static_cast<int>(std::floor((endBeat - blockStartBeat) / beatsPerSample)));
                        midi.addEvent(juce::MidiMessage::noteOff(channel, note.key), offset);
                    }
                }
            }
        }
        if (!hasHostPpq && hostIsPlaying)
            pianoRollFreeRunPpq = blockEndBeat;
    }
    if (soundLibraryInstrumentMode.load(std::memory_order_acquire))
        renderSoundLibraryInstrument(buffer, midi);
    else
        renderSoundLibraryPreview(buffer);

    // Host automation controls the output of every built-in audio source.
    const float outputGain = masterOutputGainParameter != nullptr
        ? juce::jlimit(0.0f, 2.0f, masterOutputGainParameter->get()) : 1.0f;
    buffer.applyGain(outputGain);
}


bool MadBoyPrakashAudioProcessor::loadSoundLibraryPreview(const juce::File& file, juce::String& report)
{
    if (!file.existsAsFile()
        || !mbp::resources::isWithinByteLimit(
            file.getSize(), mbp::resources::maximumSoundLibraryFileBytes))
    {
        report = "Preview rejected: choose an existing audio file no larger than 256 MiB.";
        return false;
    }

    std::unique_ptr<juce::AudioFormatReader> reader(previewFormats.createReaderFor(file));
    if (reader == nullptr
        || !mbp::resources::isSupportedSoundLibraryReaderMetadata(
            static_cast<int>(reader->numChannels), reader->sampleRate, reader->lengthInSamples))
    {
        report = "Preview rejected: unsupported format, channel count or duration (maximum 2 channels / 120 seconds).";
        return false;
    }

    const int current = activePreviewSlot.load(std::memory_order_acquire);
    const int slotIndex = current == 0 ? 1 : 0;
    for (int attempt = 0; attempt < 2000
         && previewReaders[static_cast<std::size_t>(slotIndex)].load(std::memory_order_acquire) > 0; ++attempt)
        juce::Thread::sleep(1);
    if (previewReaders[static_cast<std::size_t>(slotIndex)].load(std::memory_order_acquire) > 0)
    {
        report = "Preview is busy; stop the current preview and try again.";
        return false;
    }

    auto& slot = previewSlots[static_cast<std::size_t>(slotIndex)];
    const int sampleCount = static_cast<int>(reader->lengthInSamples);
    slot.samples.setSize(static_cast<int>(reader->numChannels), sampleCount, false, true, false);
    if (!reader->read(&slot.samples, 0, sampleCount, 0, true, true))
    {
        slot.samples.setSize(0, 0);
        report = "The selected audio file could not be decoded.";
        return false;
    }

    mbp::resources::sanitizeDecodedAudioBuffer(slot.samples);
    slot.sourceSampleRate = reader->sampleRate;
    soundLibraryInstrumentMode.store(false, std::memory_order_release);
    previewGeneration.fetch_add(1, std::memory_order_acq_rel);
    activePreviewSlot.store(slotIndex, std::memory_order_release);
    report = "Loaded for in-app audition: " + file.getFileName()
        + " (" + juce::String(reader->sampleRate, 0) + " Hz, "
        + juce::String(reader->numChannels) + " channel(s)).";
    return true;
}

bool MadBoyPrakashAudioProcessor::loadSoundLibraryInstrument(const juce::File& file, juce::String& report)
{
    const bool isSfz = file.getFileExtension().equalsIgnoreCase(".sfz");
    const bool isSf2 = file.getFileExtension().equalsIgnoreCase(".sf2");
    mbp::resources::SfzPreset preset;
    juce::String sf2PresetName;
    if (isSfz)
    {
        if (!mbp::resources::parseSfzPreset(file, preset, report))
            return false;
    }
    else if (isSf2)
    {
        if (!mbp::resources::parseSf2Preset(file, preset, sf2PresetName, report))
            return false;
    }
    else
    {
        mbp::resources::SfzRegion region;
        region.sampleFile = file;
        region.rootKey = getSoundLibraryInstrumentSettings().rootNote;
        preset.regions.push_back(region);
    }

    if (preset.regions.empty() || preset.regions.size() > maximumSoundInstrumentRegions)
    {
        report = "Instrument rejected: region count must be between 1 and 32.";
        return false;
    }

    // Quiesce the audio reader before changing the fixed region bank. The audio
    // callback increments before checking mode, so a reader that races this
    // transition either gets counted or observes the disabled mode.
    const bool previousMode = soundLibraryInstrumentMode.exchange(false, std::memory_order_acq_rel);
    for (int attempt = 0; attempt < 2000
         && soundInstrumentBankReaders.load(std::memory_order_acquire) > 0; ++attempt)
        juce::Thread::sleep(1);
    if (soundInstrumentBankReaders.load(std::memory_order_acquire) > 0)
    {
        soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
        report = "Instrument bank is busy; stop playback and try loading again.";
        return false;
    }

    // Instrument loading is transactional: decode into the staging bank without
    // touching the audition preview slot. A failed region must leave the current
    // preview and the previously loaded instrument state unchanged.

    std::array<SoundInstrumentRegion, maximumSoundInstrumentRegions> stagedRegions;
    std::int64_t totalFileBytes = 0;
    std::int64_t totalDecodedBytes = 0;

    for (std::size_t index = 0; index < preset.regions.size(); ++index)
    {
        const auto& definition = preset.regions[index];
        auto& destination = stagedRegions[index];
        if (!definition.sampleFile.existsAsFile()
            || !mbp::resources::isWithinByteLimit(
                definition.sampleFile.getSize(), mbp::resources::maximumSoundLibraryFileBytes))
        {
            report = "Instrument rejected: each region sample must exist and be no larger than 256 MiB.";
            soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
            return false;
        }
        if (mbp::resources::wouldExceedByteLimit(
                totalFileBytes, definition.sampleFile.getSize(),
                mbp::resources::maximumSoundLibraryPresetFileBytes))
        {
            report = "Instrument rejected: total region sample files exceed the 512 MiB preset limit.";
            soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
            return false;
        }

        std::unique_ptr<juce::AudioFormatReader> reader(previewFormats.createReaderFor(definition.sampleFile));
        if (reader == nullptr
            || !mbp::resources::isSupportedSoundLibraryReaderMetadata(
                static_cast<int>(reader->numChannels), reader->sampleRate, reader->lengthInSamples))
        {
            report = "Instrument rejected: a region has an unsupported audio format, channel count or duration.";
            soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
            return false;
        }

        const int sampleCount = static_cast<int>(reader->lengthInSamples);
        std::int64_t regionDecodedBytes = 0;
        if (!mbp::resources::calculateDecodedAudioBytes(
                static_cast<int>(reader->numChannels), sampleCount,
                mbp::resources::maximumSoundLibraryDecodedBytes, regionDecodedBytes)
            || mbp::resources::wouldExceedByteLimit(
                totalDecodedBytes, regionDecodedBytes,
                mbp::resources::maximumSoundLibraryDecodedBytes))
        {
            report = "Instrument rejected: decoded region audio exceeds the 512 MiB memory limit.";
            soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
            return false;
        }
        totalFileBytes += definition.sampleFile.getSize();
        totalDecodedBytes += regionDecodedBytes;
        destination.samples.setSize(static_cast<int>(reader->numChannels), sampleCount, false, true, false);
        if (!reader->read(&destination.samples, 0, sampleCount, 0, true, true))
        {
            report = "Instrument rejected: a region sample could not be decoded.";
            soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
            return false;
        }
        mbp::resources::sanitizeDecodedAudioBuffer(destination.samples);
        destination.sourceSampleRate = reader->sampleRate;
        destination.lowKey = definition.lowKey;
        destination.highKey = definition.highKey;
        destination.rootKey = definition.rootKey;
        destination.lowVelocity = definition.lowVelocity;
        destination.highVelocity = definition.highVelocity;
        destination.gain = juce::Decibels::decibelsToGain(definition.volumeDb);
        destination.velocityTrack = juce::jlimit(0.0f, 100.0f, definition.velocityTrack);
        destination.amplitudeVelocityCurve = definition.amplitudeVelocityCurve;
        destination.amplitudeKeyCenter = juce::jlimit(0, 127, definition.amplitudeKeyCenter);
        destination.amplitudeKeyTrackDb = juce::jlimit(-96.0f, 96.0f, definition.amplitudeKeyTrackDb);
        destination.pitchKeyTrack = juce::jlimit(-1200.0f, 1200.0f, definition.pitchKeyTrack);
        destination.pitchVelocityTrackCents = juce::jlimit(-9600.0f, 9600.0f, definition.pitchVelocityTrackCents);
        destination.exclusiveGroup = juce::jlimit(0, 128, definition.exclusiveGroup);
        destination.offBy = juce::jlimit(0, 128, definition.offBy);
        destination.pan = juce::jlimit(-100.0f, 100.0f, definition.pan);
        destination.tuneCents = juce::jlimit(-1200.0f, 1200.0f, definition.tuneCents);
        destination.transposeSemitones = juce::jlimit(-120.0f, 120.0f, definition.transposeSemitones);
        destination.delaySeconds = definition.delaySeconds;
        destination.attackSeconds = definition.attackSeconds;
        destination.holdSeconds = definition.holdSeconds;
        destination.decaySeconds = definition.decaySeconds;
        destination.sustainLevel = definition.sustainPercent < 0.0f ? -1.0f
            : juce::jlimit(0.0f, 1.0f, definition.sustainPercent / 100.0f);
        destination.releaseSeconds = definition.releaseSeconds;
        destination.sampleStart = definition.sampleOffset;
        destination.sampleEnd = definition.sampleEnd >= 0 ? definition.sampleEnd : sampleCount;
        destination.loopStart = definition.loopStart >= 0 ? definition.loopStart : destination.sampleStart;
        destination.loopEnd = definition.loopEnd >= 0 ? definition.loopEnd : destination.sampleEnd;
        destination.loopContinuous = definition.loopContinuous;
        destination.loopSustain = definition.loopSustain;
        destination.oneShot = definition.oneShot;
        if (destination.sampleStart >= destination.sampleEnd || destination.sampleEnd > sampleCount
            || ((destination.loopContinuous || destination.loopSustain)
                && (destination.loopStart < destination.sampleStart
                    || destination.loopEnd > destination.sampleEnd || destination.loopStart >= destination.loopEnd)))
        {
            report = "Instrument rejected: SFZ sample offset/end or loop points exceed the decoded sample.";
            soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);
            return false;
        }
    }

    // A successful user-initiated load supersedes any host-state restore that
    // has not started yet. Do this only after every region has decoded, so a
    // rejected file does not discard a valid pending restore.
    cancelPendingUpdate();
    {
        const juce::ScopedLock lock(soundInstrumentStateLock);
        pendingSoundInstrumentPath.clear();
        pendingSoundInstrumentExpectedBytes = -1;
        pendingSoundInstrumentExpectedModifiedMs = -1;
        hasPendingSoundInstrumentRestore = false;
    }

    for (std::size_t index = 0; index < stagedRegions.size(); ++index)
        soundInstrumentRegions[index] = std::move(stagedRegions[index]);

    soundInstrumentRegionCount.store(static_cast<int>(preset.regions.size()), std::memory_order_release);
    // Invalidate voices from the previous bank before the audio callback sees
    // the newly published regions. The callback clears its voice state when
    // this generation changes.
    previewGeneration.fetch_add(1, std::memory_order_acq_rel);
    if (isSfz || isSf2)
    {
        auto settings = getSoundLibraryInstrumentSettings();
        settings.rootNote = preset.regions.front().rootKey;
        setSoundLibraryInstrumentSettings(settings);
    }
    soundLibraryInstrumentMode.store(true, std::memory_order_release);
    {
        const juce::ScopedLock lock(soundInstrumentStateLock);
        loadedSoundInstrumentPath = file.getFullPathName();
    }
    const auto settings = getSoundLibraryInstrumentSettings();
    report = "Loaded MIDI-triggered sample instrument: " + file.getFileName()
        + (isSfz ? " via " + juce::String(static_cast<int>(preset.regions.size())) + "-region SFZ"
           : isSf2 ? " • " + sf2PresetName + " (SF2)" : "")
        + " • 16 voices • " + juce::String(static_cast<int>(preset.regions.size())) + " key zones"
        + " • level " + juce::String(settings.gain * 100.0f, 0) + "%"
        + " • attack " + juce::String(settings.attackMs) + " ms"
        + " • release " + juce::String(settings.releaseMs) + " ms.";
    return true;
}

void MadBoyPrakashAudioProcessor::setSoundLibraryInstrumentSettings(
    const mbp::resources::SoundLibraryInstrumentSettings& settings) noexcept
{
    const auto bounded = mbp::resources::clampInstrumentSettings(settings);
    soundInstrumentRootNote.store(bounded.rootNote, std::memory_order_release);
    soundInstrumentGain.store(bounded.gain, std::memory_order_release);
    soundInstrumentAttackMs.store(bounded.attackMs, std::memory_order_release);
    soundInstrumentReleaseMs.store(bounded.releaseMs, std::memory_order_release);
}

mbp::resources::SoundLibraryInstrumentSettings MadBoyPrakashAudioProcessor::getSoundLibraryInstrumentSettings() const noexcept
{
    return {
        soundInstrumentRootNote.load(std::memory_order_acquire),
        soundInstrumentGain.load(std::memory_order_acquire),
        soundInstrumentAttackMs.load(std::memory_order_acquire),
        soundInstrumentReleaseMs.load(std::memory_order_acquire)
    };
}

void MadBoyPrakashAudioProcessor::stopSoundLibraryPreview() noexcept
{
    {
        const juce::ScopedLock lock(soundInstrumentStateLock);
        loadedSoundInstrumentPath.clear();
    }
    soundLibraryInstrumentMode.store(false, std::memory_order_release);
    activePreviewSlot.store(-1, std::memory_order_release);
    previewGeneration.fetch_add(1, std::memory_order_acq_rel);
}


void MadBoyPrakashAudioProcessor::renderSoundLibraryInstrument(
    juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi) noexcept
{
    soundInstrumentBankReaders.fetch_add(1, std::memory_order_acq_rel);
    if (!soundLibraryInstrumentMode.load(std::memory_order_acquire))
    {
        soundInstrumentBankReaders.fetch_sub(1, std::memory_order_release);
        return;
    }

    const auto generation = previewGeneration.load(std::memory_order_acquire);
    if (generation != soundInstrumentGeneration)
    {
        soundInstrumentVoices = {};
        soundInstrumentSustainPedalDown.fill(false);
        soundInstrumentSostenutoPedalDown.fill(false);
        soundInstrumentChannelVolume.fill(127);
        soundInstrumentChannelExpression.fill(127);
        soundInstrumentModulationWheel.fill(0);
        soundInstrumentPitchWheel.fill(8192);
        soundInstrumentPitchBendSemitones.fill(2);
        soundInstrumentPitchBendCents.fill(0);
        soundInstrumentRpnMsb.fill(127);
        soundInstrumentRpnLsb.fill(127);
        soundInstrumentGeneration = generation;
    }

    const int regionCount = soundInstrumentRegionCount.load(std::memory_order_acquire);
    const auto instrumentSettings = getSoundLibraryInstrumentSettings();
    const int attackSamples = static_cast<int>(std::round(
        static_cast<double>(instrumentSettings.attackMs) * getSampleRate() / 1000.0));
    const int releaseSamples = static_cast<int>(std::round(
        static_cast<double>(instrumentSettings.releaseMs) * getSampleRate() / 1000.0));
    const double outputRate = getSampleRate();
    auto output = getBusBuffer(buffer, false, 0);
    const int outputChannels = output.getNumChannels();
    if (regionCount < 1 || regionCount > maximumSoundInstrumentRegions
        || outputChannels < 1 || !std::isfinite(outputRate) || outputRate <= 0.0)
    {
        soundInstrumentBankReaders.fetch_sub(1, std::memory_order_release);
        return;
    }

    const auto renderRange = [&](int firstSample, int lastSample)
    {
        for (int sample = firstSample; sample < lastSample; ++sample)
        {
            for (auto& voice : soundInstrumentVoices)
            {
                if (!voice.active)
                    continue;
                if (voice.regionIndex < 0 || voice.regionIndex >= regionCount)
                {
                    voice.active = false;
                    voice.keyDown = false;
                    voice.sustainHeld = false;
                    continue;
                }
                const auto& source = soundInstrumentRegions[static_cast<std::size_t>(voice.regionIndex)];
                const int sourceChannels = source.samples.getNumChannels();
                const int sourceLength = source.samples.getNumSamples();
                const int playbackEnd = juce::jlimit(0, sourceLength, voice.sampleEnd);
                if (sourceChannels < 1 || sourceLength < 2
                    || !std::isfinite(source.sourceSampleRate) || source.sourceSampleRate <= 0.0
                    || playbackEnd < 2 || !std::isfinite(voice.position)
                    || !std::isfinite(voice.step) || voice.step <= 0.0)
                {
                    // A corrupt transport/pitch value must never reach the
                    // interpolation math: NaN positions otherwise poison the
                    // output buffer for the remainder of the block.
                    voice.active = false;
                    voice.keyDown = false;
                    voice.sustainHeld = false;
                    voice.sostenutoHeld = false;
                    continue;
                }
                voice.position = juce::jmax(0.0, voice.position);

                const bool looping = voice.loopContinuous || voice.loopSustain;
                const int playbackBoundary = looping
                    ? juce::jlimit(1, playbackEnd, voice.loopEnd) : playbackEnd;
                if (voice.position >= static_cast<double>(playbackBoundary))
                {
                    if (looping && voice.loopEnd > voice.loopStart)
                        voice.position = static_cast<double>(voice.loopStart)
                            + std::fmod(voice.position - static_cast<double>(voice.loopStart),
                                static_cast<double>(voice.loopEnd - voice.loopStart));
                    else
                    {
                        voice.active = false;
                        continue;
                    }
                }
                const auto interpolationFrames = mbp::resources::sampleInterpolationIndices(
                    voice.position, 0, playbackBoundary, voice.loopStart, looping);
                const int first = interpolationFrames[0];
                const int second = interpolationFrames[1];
                const float fraction = static_cast<float>(voice.position - first);
                const auto interpolateChannel = [&](int channel) noexcept
                {
                    const float a = source.samples.getSample(channel, first);
                    const float b = source.samples.getSample(channel, second);
                    return a + (b - a) * fraction;
                };
                const float mono = sourceChannels == 1
                    ? interpolateChannel(0)
                    : 0.5f * (interpolateChannel(0) + interpolateChannel(1));

                if (voice.releaseSamples > 0)
                {
                    voice.envelopeLevel = voice.releaseStartLevel
                        * static_cast<float>(voice.releaseSamples - 1) / static_cast<float>(voice.releaseSamplesTotal);
                    --voice.releaseSamples;
                    if (voice.releaseSamples == 0)
                    {
                        voice.envelopeLevel = 0.0f;
                        voice.active = false;
                    }
                }
                else if (voice.delaySamplesRemaining > 0)
                {
                    voice.envelopeLevel = 0.0f;
                    --voice.delaySamplesRemaining;
                }
                else if (voice.attackSamplesRemaining > 0)
                {
                    voice.envelopeLevel = 1.0f
                        - static_cast<float>(voice.attackSamplesRemaining - 1)
                            / static_cast<float>(voice.attackSamplesTotal);
                    --voice.attackSamplesRemaining;
                }
                else if (voice.holdSamplesRemaining > 0)
                {
                    voice.envelopeLevel = 1.0f;
                    --voice.holdSamplesRemaining;
                }
                else if (voice.decaySamplesRemaining > 0)
                {
                    const float progress = 1.0f
                        - static_cast<float>(voice.decaySamplesRemaining - 1)
                            / static_cast<float>(voice.decaySamplesTotal);
                    voice.envelopeLevel = 1.0f + (voice.sustainLevel - 1.0f) * progress;
                    --voice.decaySamplesRemaining;
                }
                else
                {
                    // Once delay, attack, hold and decay finish, remain at sustain.
                    voice.envelopeLevel = voice.sustainLevel;
                }
                const float envelope = voice.envelopeLevel;

                const float velocityGain = mbp::resources::velocityTrackGain(voice.velocity, source.velocityTrack);
                const float keyTrackGain = mbp::resources::amplitudeKeyTrackGain(
                    voice.midiNote, source.amplitudeKeyCenter, source.amplitudeKeyTrackDb);
                const float velocityCurve = mbp::resources::velocityCurveGain(voice.velocity, source.amplitudeVelocityCurve);
                const auto channelIndex = static_cast<std::size_t>(voice.midiChannel - 1);
                const float channelGain = mbp::resources::midiChannelGain(
                    soundInstrumentChannelVolume[channelIndex], soundInstrumentChannelExpression[channelIndex]);
                const float gainBase = velocityGain * velocityCurve * keyTrackGain * envelope
                    * channelGain * instrumentSettings.gain * source.gain;
                const float value = mono * gainBase;
                if (outputChannels == 1)
                {
                    output.addSample(0, sample, value);
                }
                else if (sourceChannels == 1)
                {
                    // Preserve the existing equal-power pan law for mono samples.
                    const float pan = juce::jlimit(-100.0f, 100.0f, source.pan) / 100.0f;
                    const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                    output.addSample(0, sample, value * std::cos(angle));
                    output.addSample(1, sample, value * std::sin(angle));
                    for (int channel = 2; channel < outputChannels; ++channel)
                        output.addSample(channel, sample, value * 0.70710678f);
                }
                else
                {
                    // Stereo samples retain their left/right image. SFZ pan is
                    // applied as balance attenuation, not by collapsing to mono
                    // and re-panning (which destroys stereo width and phase cues).
                    const auto panGains = mbp::resources::stereoBalanceGains(source.pan);
                    output.addSample(0, sample, interpolateChannel(0) * gainBase * panGains.left);
                    output.addSample(1, sample, interpolateChannel(1) * gainBase * panGains.right);
                    for (int channel = 2; channel < outputChannels; ++channel)
                        output.addSample(channel, sample, value * 0.70710678f);
                }
                const int wheel = soundInstrumentPitchWheel[channelIndex];
                const double wheelPosition = wheel < 8192
                    ? static_cast<double>(wheel - 8192) / 8192.0
                    : static_cast<double>(wheel - 8192) / 8191.0;
                const double bendRange = soundInstrumentPitchBendSemitones[channelIndex]
                    + soundInstrumentPitchBendCents[channelIndex] / 100.0;
                voice.step = voice.baseStep * std::pow(2.0, wheelPosition * bendRange / 12.0)
                    * mbp::resources::modulationPitchRatio(
                        soundInstrumentModulationWheel[channelIndex], voice.modulationPhase);
                if (!std::isfinite(voice.step) || voice.step <= 0.0)
                {
                    voice.active = false;
                    voice.keyDown = false;
                    voice.sustainHeld = false;
                    voice.sostenutoHeld = false;
                    continue;
                }
                voice.modulationPhase = std::fmod(voice.modulationPhase
                    + juce::MathConstants<double>::twoPi * 5.0 / outputRate,
                    juce::MathConstants<double>::twoPi);
                voice.position += voice.step;
            }
        }
    };

    const auto releaseVoice = [&](SoundInstrumentVoice& voice)
    {
        voice.sustainHeld = false;
        voice.sostenutoHeld = false;
        if (voice.loopSustain)
            voice.loopSustain = false;
        if (!voice.oneShot)
        {
            const auto& releasedRegion = soundInstrumentRegions[static_cast<std::size_t>(voice.regionIndex)];
            voice.releaseSamples = releasedRegion.releaseSeconds >= 0.0f
                ? static_cast<int>(std::round(releasedRegion.releaseSeconds * outputRate)) : releaseSamples;
            voice.releaseSamplesTotal = voice.releaseSamples;
            voice.releaseStartLevel = voice.envelopeLevel;
            if (voice.releaseSamples == 0)
                voice.active = false;
        }
    };

    juce::MidiBuffer::Iterator iterator(midi);
    juce::MidiMessage message;
    int eventSample = 0;
    int renderedUntil = 0;
    while (iterator.getNextEvent(message, eventSample))
    {
        const int boundedEventSample = juce::jlimit(0, buffer.getNumSamples(), eventSample);
        renderRange(renderedUntil, boundedEventSample);
        renderedUntil = boundedEventSample;

        if (message.isNoteOn())
        {
            const int note = message.getNoteNumber();
            const int velocity = juce::jlimit(0, 127,
                static_cast<int>(std::lround(message.getVelocity() * 127.0f)));
            // Apply incoming off_by classes before allocating any new layers.
            // This prevents layers belonging to the same note from choking each other.
            for (int region = 0; region < regionCount; ++region)
            {
                const auto& incoming = soundInstrumentRegions[static_cast<std::size_t>(region)];
                if (note < incoming.lowKey || note > incoming.highKey
                    || velocity < incoming.lowVelocity || velocity > incoming.highVelocity
                    || incoming.offBy == 0)
                    continue;
                for (auto& activeVoice : soundInstrumentVoices)
                    if (mbp::resources::shouldChokeExclusiveVoice(
                            activeVoice.active, activeVoice.midiChannel, activeVoice.exclusiveGroup,
                            message.getChannel(), incoming.offBy))
                    {
                        activeVoice.active = false;
                        activeVoice.keyDown = false;
                        activeVoice.releaseSamples = 0;
                    }
            }

            // SFZ permits overlapping regions: trigger every matching key/velocity zone.
            auto noteGroupId = ++soundInstrumentNoteGroupOrder;
            if (noteGroupId == 0)
                noteGroupId = ++soundInstrumentNoteGroupOrder;

            for (int region = 0; region < regionCount; ++region)
            {
                const auto& source = soundInstrumentRegions[static_cast<std::size_t>(region)];
                if (note < source.lowKey || note > source.highKey
                    || velocity < source.lowVelocity || velocity > source.highVelocity)
                    continue;

                SoundInstrumentVoice* target = nullptr;
                for (auto& voice : soundInstrumentVoices)
                    if (!voice.active) { target = &voice; break; }
                if (target == nullptr)
                {
                    const auto oldest = mbp::resources::findOldestActiveVoiceIndex(soundInstrumentVoices);
                    if (oldest < soundInstrumentVoices.size())
                        target = &soundInstrumentVoices[oldest];
                }
                if (target == nullptr)
                    continue;

                target->active = true;
                target->keyDown = true;
                target->sustainHeld = false;
                target->sostenutoHeld = false;
                target->midiNote = note;
                target->midiChannel = message.getChannel();
                target->startOrder = ++soundInstrumentVoiceOrder;
                target->noteGroupId = noteGroupId;
                target->regionIndex = region;
                target->velocity = message.getFloatVelocity();
                target->exclusiveGroup = source.exclusiveGroup;
                target->position = static_cast<double>(source.sampleStart);
                target->sampleEnd = source.sampleEnd;
                target->loopStart = source.loopStart;
                target->loopEnd = source.loopEnd;
                target->loopContinuous = source.loopContinuous;
                target->loopSustain = source.loopSustain;
                target->oneShot = source.oneShot;
                target->baseStep = (source.sourceSampleRate / outputRate)
                    * mbp::resources::samplePitchRatio(target->midiNote, source.rootKey, source.pitchKeyTrack)
                    * mbp::resources::pitchVelocityRatio(target->velocity, source.pitchVelocityTrackCents)
                    * std::pow(2.0, static_cast<double>(source.tuneCents) / 1200.0)
                    * std::pow(2.0, static_cast<double>(source.transposeSemitones) / 12.0);
                const auto channelIndex = static_cast<std::size_t>(target->midiChannel - 1);
                const int wheel = soundInstrumentPitchWheel[channelIndex];
                const double wheelPosition = wheel < 8192
                    ? static_cast<double>(wheel - 8192) / 8192.0
                    : static_cast<double>(wheel - 8192) / 8191.0;
                const double bendSemitones = soundInstrumentPitchBendSemitones[channelIndex]
                    + soundInstrumentPitchBendCents[channelIndex] / 100.0;
                target->step = target->baseStep * std::pow(2.0, wheelPosition * bendSemitones / 12.0);
                const int voiceDelay = source.delaySeconds >= 0.0f
                    ? static_cast<int>(std::round(source.delaySeconds * outputRate)) : 0;
                const int voiceAttack = source.attackSeconds >= 0.0f
                    ? static_cast<int>(std::round(source.attackSeconds * outputRate)) : attackSamples;
                const int voiceHold = source.holdSeconds >= 0.0f
                    ? static_cast<int>(std::round(source.holdSeconds * outputRate)) : 0;
                const int voiceDecay = source.decaySeconds >= 0.0f
                    ? static_cast<int>(std::round(source.decaySeconds * outputRate)) : 0;
                target->delaySamplesRemaining = voiceDelay;
                target->delaySamplesTotal = voiceDelay;
                target->attackSamplesRemaining = voiceAttack;
                target->attackSamplesTotal = voiceAttack;
                target->holdSamplesRemaining = voiceHold;
                target->holdSamplesTotal = voiceHold;
                target->decaySamplesRemaining = voiceDecay;
                target->decaySamplesTotal = voiceDecay;
                target->sustainLevel = source.sustainLevel >= 0.0f ? source.sustainLevel : 1.0f;
                target->envelopeLevel = mbp::resources::initialEnvelopeLevel(
                    voiceAttack, voiceDecay, target->sustainLevel, voiceDelay, voiceHold);
                target->releaseSamples = 0;
                target->releaseSamplesTotal = 0;
                target->releaseStartLevel = 0.0f;
            }
        }
        else if (message.isController()
                 && (message.getControllerNumber() == 6 || message.getControllerNumber() == 38
                     || message.getControllerNumber() == 64 || message.getControllerNumber() == 66
                     || message.getControllerNumber() == 1
                     || message.getControllerNumber() == 7 || message.getControllerNumber() == 11
                     || message.getControllerNumber() == 100 || message.getControllerNumber() == 101
                     || message.getControllerNumber() == 121))
        {
            const int channelIndex = message.getChannel() - 1;
            if (channelIndex >= 0 && channelIndex < static_cast<int>(soundInstrumentSustainPedalDown.size()))
            {
                const auto index = static_cast<std::size_t>(channelIndex);
                const int controller = message.getControllerNumber();
                if (controller == 1)
                    soundInstrumentModulationWheel[index] = message.getControllerValue();
                else if (controller == 7)
                    soundInstrumentChannelVolume[index] = message.getControllerValue();
                else if (controller == 11)
                    soundInstrumentChannelExpression[index] = message.getControllerValue();
                else if (controller == 101)
                    soundInstrumentRpnMsb[index] = message.getControllerValue();
                else if (controller == 100)
                    soundInstrumentRpnLsb[index] = message.getControllerValue();
                else if ((controller == 6 || controller == 38)
                         && soundInstrumentRpnMsb[index] == 0 && soundInstrumentRpnLsb[index] == 0)
                {
                    if (controller == 6)
                        soundInstrumentPitchBendSemitones[index] = juce::jlimit(0, 24, message.getControllerValue());
                    else
                        soundInstrumentPitchBendCents[index] = juce::jlimit(0, 99, message.getControllerValue());
                    const int wheel = soundInstrumentPitchWheel[index];
                    const double wheelPosition = wheel < 8192
                        ? static_cast<double>(wheel - 8192) / 8192.0
                        : static_cast<double>(wheel - 8192) / 8191.0;
                    const double bendRange = soundInstrumentPitchBendSemitones[index]
                        + soundInstrumentPitchBendCents[index] / 100.0;
                    for (auto& voice : soundInstrumentVoices)
                        if (voice.active && voice.midiChannel == message.getChannel())
                            voice.step = voice.baseStep * std::pow(2.0, wheelPosition * bendRange / 12.0);
                }
                else if (controller == 64)
                {
                    const bool pedalDown = message.getControllerValue() >= 64;
                    const bool wasDown = soundInstrumentSustainPedalDown[index];
                    soundInstrumentSustainPedalDown[index] = pedalDown;
                    if (wasDown && !pedalDown)
                        for (auto& voice : soundInstrumentVoices)
                            if (voice.active && voice.sustainHeld && voice.midiChannel == message.getChannel())
                            {
                                if (voice.sostenutoHeld)
                                    voice.sustainHeld = false;
                                else
                                    releaseVoice(voice);
                            }
                }
                else if (controller == 66)
                {
                    const bool pedalDown = message.getControllerValue() >= 64;
                    const bool wasDown = soundInstrumentSostenutoPedalDown[index];
                    soundInstrumentSostenutoPedalDown[index] = pedalDown;
                    if (!wasDown && pedalDown)
                    {
                        // Sostenuto captures only notes already held when the pedal is engaged.
                        for (auto& voice : soundInstrumentVoices)
                            if (voice.active && voice.keyDown && voice.midiChannel == message.getChannel())
                                voice.sostenutoHeld = true;
                    }
                    else if (wasDown && !pedalDown)
                    {
                        for (auto& voice : soundInstrumentVoices)
                            if (voice.active && voice.sostenutoHeld && voice.midiChannel == message.getChannel())
                            {
                                voice.sostenutoHeld = false;
                                if (!voice.sustainHeld)
                                    releaseVoice(voice);
                            }
                    }
                }
                else if (controller == 121)
                {
                    // Reset All Controllers releases pedal-held notes and clears both pedal states.
                    soundInstrumentSustainPedalDown[index] = false;
                    soundInstrumentSostenutoPedalDown[index] = false;
                    soundInstrumentChannelVolume[index] = 127;
                    soundInstrumentChannelExpression[index] = 127;
                    soundInstrumentModulationWheel[index] = 0;
                    soundInstrumentPitchWheel[index] = 8192;
                    soundInstrumentPitchBendSemitones[index] = 2;
                    soundInstrumentPitchBendCents[index] = 0;
                    soundInstrumentRpnMsb[index] = 127;
                    soundInstrumentRpnLsb[index] = 127;
                    for (auto& voice : soundInstrumentVoices)
                        if (voice.active && voice.midiChannel == message.getChannel())
                            voice.step = voice.baseStep;
                    for (auto& voice : soundInstrumentVoices)
                        if (voice.active && voice.midiChannel == message.getChannel()
                            && (voice.sustainHeld || voice.sostenutoHeld))
                            releaseVoice(voice);
                }
            }
        }
        else if (message.isPitchWheel())
        {
            const int channelIndex = message.getChannel() - 1;
            if (channelIndex >= 0 && channelIndex < static_cast<int>(soundInstrumentPitchWheel.size()))
            {
                const auto index = static_cast<std::size_t>(channelIndex);
                const int wheel = juce::jlimit(0, 16383, message.getPitchWheelValue());
                soundInstrumentPitchWheel[index] = wheel;
                const double wheelPosition = wheel < 8192
                    ? static_cast<double>(wheel - 8192) / 8192.0
                    : static_cast<double>(wheel - 8192) / 8191.0;
                const double bendRange = soundInstrumentPitchBendSemitones[index]
                    + soundInstrumentPitchBendCents[index] / 100.0;
                for (auto& voice : soundInstrumentVoices)
                    if (voice.active && voice.midiChannel == message.getChannel())
                        voice.step = voice.baseStep * std::pow(2.0, wheelPosition * bendRange / 12.0);
            }
        }
        else if (message.isNoteOff())
        {
            // Release all layers from the oldest matching press as one MIDI note group.
            const auto oldest = mbp::resources::findOldestMatchingVoiceIndex(
                soundInstrumentVoices, message.getChannel(), message.getNoteNumber());
            if (oldest < soundInstrumentVoices.size())
            {
                const auto groupId = soundInstrumentVoices[oldest].noteGroupId;
                for (auto& voice : soundInstrumentVoices)
                {
                    if (!voice.active || !voice.keyDown
                        || voice.midiChannel != message.getChannel()
                        || voice.midiNote != message.getNoteNumber()
                        || voice.noteGroupId != groupId)
                        continue;
                    voice.keyDown = false;
                    if (soundInstrumentSustainPedalDown[static_cast<std::size_t>(voice.midiChannel - 1)])
                        voice.sustainHeld = true;
                    if (!voice.sustainHeld && !voice.sostenutoHeld)
                        releaseVoice(voice);
                }
            }
        }
        else if (message.isAllNotesOff())
        {
            for (auto& voice : soundInstrumentVoices)
                if (voice.active && voice.keyDown && voice.midiChannel == message.getChannel())
                {
                    voice.keyDown = false;
                    if (soundInstrumentSustainPedalDown[static_cast<std::size_t>(voice.midiChannel - 1)])
                        voice.sustainHeld = true;
                    if (!voice.sustainHeld && !voice.sostenutoHeld)
                        releaseVoice(voice);
                }
        }
        else if (message.isAllSoundOff())
        {
            for (auto& voice : soundInstrumentVoices)
                if (voice.active && voice.midiChannel == message.getChannel())
                {
                    voice.active = false;
                    voice.keyDown = false;
                    voice.sustainHeld = false;
                    voice.sostenutoHeld = false;
                }
        }
    }
    renderRange(renderedUntil, buffer.getNumSamples());
    soundInstrumentBankReaders.fetch_sub(1, std::memory_order_release);
}

void MadBoyPrakashAudioProcessor::renderSoundLibraryPreview(juce::AudioBuffer<float>& buffer) noexcept
{
    if (soundLibraryInstrumentMode.load(std::memory_order_acquire))
        return;
    const auto generation = previewGeneration.load(std::memory_order_acquire);
    if (generation != audioPreviewGeneration)
    {
        previewPosition = 0.0;
        audioPreviewGeneration = generation;
    }

    const int slotIndex = activePreviewSlot.load(std::memory_order_acquire);
    if (slotIndex < 0 || slotIndex >= static_cast<int>(previewSlots.size()))
        return;

    auto& readers = previewReaders[static_cast<std::size_t>(slotIndex)];
    readers.fetch_add(1, std::memory_order_acq_rel);
    if (activePreviewSlot.load(std::memory_order_acquire) != slotIndex)
    {
        readers.fetch_sub(1, std::memory_order_release);
        return;
    }

    const auto& source = previewSlots[static_cast<std::size_t>(slotIndex)];
    auto output = getBusBuffer(buffer, false, 0);
    const int outputChannels = output.getNumChannels();
    const int sourceChannels = source.samples.getNumChannels();
    const int sourceLength = source.samples.getNumSamples();
    if (sourceChannels > 0 && sourceLength > 1 && outputChannels > 0
        && source.sourceSampleRate > 0.0 && getSampleRate() > 0.0)
    {
        const double step = source.sourceSampleRate / getSampleRate();
        for (int i = 0; i < output.getNumSamples(); ++i)
        {
            if (previewPosition >= static_cast<double>(sourceLength))
            {
                int expected = slotIndex;
                activePreviewSlot.compare_exchange_strong(expected, -1, std::memory_order_acq_rel);
                break;
            }
            const int first = static_cast<int>(previewPosition);
            const int second = juce::jmin(first + 1, sourceLength - 1);
            const float fraction = static_cast<float>(previewPosition - first);
            for (int channel = 0; channel < outputChannels; ++channel)
            {
                float sample = 0.0f;
                if (sourceChannels == 1)
                    sample = source.samples.getSample(0, first) * (1.0f - fraction)
                        + source.samples.getSample(0, second) * fraction;
                else if (outputChannels == 1)
                {
                    const float a = 0.5f * (source.samples.getSample(0, first) + source.samples.getSample(1, first));
                    const float b = 0.5f * (source.samples.getSample(0, second) + source.samples.getSample(1, second));
                    sample = a * (1.0f - fraction) + b * fraction;
                }
                else
                {
                    const int sourceChannel = juce::jmin(channel, sourceChannels - 1);
                    sample = source.samples.getSample(sourceChannel, first) * (1.0f - fraction)
                        + source.samples.getSample(sourceChannel, second) * fraction;
                }
                output.addSample(channel, i, sample * 0.7f);
            }
            previewPosition += step;
        }
    }
    readers.fetch_sub(1, std::memory_order_release);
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
    if (masterOutputGainParameter != nullptr)
        config.setFloat("automation.masterOutputGain", masterOutputGainParameter->get());
    juce::String instrumentPath;
    {
        const juce::ScopedLock lock(soundInstrumentStateLock);
        instrumentPath = loadedSoundInstrumentPath;
    }
    config.setString("library.instrument.file", instrumentPath);
    const juce::File instrumentFile(instrumentPath);
    config.setString("library.instrument.fileSize",
        instrumentFile.existsAsFile() ? juce::String(instrumentFile.getSize()) : juce::String());
    config.setString("library.instrument.fileModifiedMs",
        instrumentFile.existsAsFile()
            ? juce::String(instrumentFile.getLastModificationTime().toMilliseconds()) : juce::String());
    const auto soundSettings = getSoundLibraryInstrumentSettings();
    config.setInt("library.instrument.rootNote", soundSettings.rootNote);
    config.setInt("library.instrument.gainPercent", juce::roundToInt(soundSettings.gain * 100.0f));
    config.setInt("library.instrument.attackMs", soundSettings.attackMs);
    config.setInt("library.instrument.releaseMs", soundSettings.releaseMs);
    config.setString("midi.pianoRoll.state", pianoRoll.toValueTree().toXmlString());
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
        if (masterOutputGainParameter != nullptr)
        {
            const float restoredGain = juce::jlimit(0.0f, 2.0f,
                config.getFloat("automation.masterOutputGain", 1.0f));
            masterOutputGainParameter->setValueNotifyingHost(masterOutputGainParameter->convertTo0to1(restoredGain));
        }
        arrangement.loadFromConfig(config);
        const auto pianoRollXml = juce::XmlDocument::parse(config.getString("midi.pianoRoll.state"));
        if (pianoRollXml != nullptr)
            pianoRoll.fromValueTree(juce::ValueTree::fromXml(*pianoRollXml));
        setSoundLibraryInstrumentSettings({
            config.getInt("library.instrument.rootNote", 60),
            static_cast<float>(config.getInt("library.instrument.gainPercent", 22)) / 100.0f,
            config.getInt("library.instrument.attackMs", 5),
            config.getInt("library.instrument.releaseMs", 80)
        });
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
            // Rebuild immutable Piano Roll playback snapshots after ValueTree restore.
            // Saved UI notes must be audible immediately, even when the editor stays closed.
            for (int i = 0; i < mbp::PianoRollModel::trackCount; ++i)
            {
                const auto snapshot = pianoRoll.getTrackSnapshot(i);
                if (fiOffice->getTrack(i).active || !snapshot.notes.empty())
                    publishPianoRollTrack(i);
            }
            syncPianoRollTrackRouting();

            for (int i = 0; i < mbp::fi::FITrackOffice::maximumTracks; ++i)
            {
                const auto& track = fiOffice->getTrack(i);
                auto parameters = fiRealtime.getParameters(i);
                parameters.midiChannel = track.midiChannel;
                fiRealtime.setTrack(i, parameters, track.active, track.muted || !track.outputEnabled,
                                    track.solo, track.volume, track.pan);
            }
            // The realtime section bank owns pad pattern state. Reflect its active
            // section into FI Office before the editor's periodic Office->engine sync.
            for (int i = 0; i < mbp::fi::FITrackOffice::percussionPadCount; ++i)
            {
                auto pad = fiOffice->getPercussionPad(i);
                const auto pattern = fiRealtime.getPercussionPadPattern(i);
                pad.enabled = pattern.enabled;
                pad.velocity = pattern.velocity;
                pad.stepMask = pattern.stepMask;
                if (pattern.midiNote >= 36 && pattern.midiNote <= 45)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::Low;
                else if (pattern.midiNote >= 48 && pattern.midiNote <= 57)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::Mid;
                else if (pattern.midiNote >= 60 && pattern.midiNote <= 69)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::High;
                else if (pattern.midiNote >= 72 && pattern.midiNote <= 81)
                    pad.layer = mbp::fi::FITrackOffice::PadLayer::FX;
                const bool wasLocked = pad.locked;
                if (wasLocked)
                    fiOffice->setPercussionPadLock(i, false);
                fiOffice->setPercussionPad(i, pad);
                if (wasLocked)
                    fiOffice->setPercussionPadLock(i, true);
            }
        }
        // Host state callbacks may run off the message thread. Defer all sample
        // decoding and region-bank replacement until JUCE dispatches this update.
        {
            const juce::ScopedLock lock(soundInstrumentStateLock);
            pendingSoundInstrumentPath = config.getString("library.instrument.file");
            pendingSoundInstrumentExpectedBytes = config.getString("library.instrument.fileSize").getLargeIntValue();
            pendingSoundInstrumentExpectedModifiedMs = config.getString("library.instrument.fileModifiedMs").getLargeIntValue();
            hasPendingSoundInstrumentRestore = true;
        }
        triggerAsyncUpdate();
    }
}

void MadBoyPrakashAudioProcessor::handleAsyncUpdate()
{
    juce::String path;
    juce::int64 expectedBytes = -1;
    juce::int64 expectedModifiedMs = -1;
    {
        const juce::ScopedLock lock(soundInstrumentStateLock);
        if (!hasPendingSoundInstrumentRestore)
            return;
        path = pendingSoundInstrumentPath;
        expectedBytes = pendingSoundInstrumentExpectedBytes;
        expectedModifiedMs = pendingSoundInstrumentExpectedModifiedMs;
        pendingSoundInstrumentPath.clear();
        pendingSoundInstrumentExpectedBytes = -1;
        pendingSoundInstrumentExpectedModifiedMs = -1;
        hasPendingSoundInstrumentRestore = false;
    }

    if (path.isEmpty())
    {
        stopSoundLibraryPreview();
        return;
    }

    const juce::File file(path);
    juce::String report;
    if (!file.existsAsFile())
    {
        stopSoundLibraryPreview();
        mbp::Logger::warning("Saved Sound Library instrument is missing: " + file.getFullPathName());
        return;
    }

    // A host session stores a lightweight source fingerprint. Refuse a silent
    // restore when the preset changed since save, rather than loading different audio.
    const auto actualModifiedMs = file.getLastModificationTime().toMilliseconds();
    if ((expectedBytes > 0 && file.getSize() != expectedBytes)
        || (expectedModifiedMs > 0 && actualModifiedMs != expectedModifiedMs))
    {
        stopSoundLibraryPreview();
        mbp::Logger::warning("Saved Sound Library instrument changed since the project was saved: "
                             + file.getFullPathName());
        return;
    }

    if (!loadSoundLibraryInstrument(file, report))
    {
        stopSoundLibraryPreview();
        mbp::Logger::warning("Saved Sound Library instrument could not be restored: "
                             + (report.isNotEmpty() ? report : file.getFullPathName()));
        return;
    }
    mbp::Logger::info("Restored Sound Library instrument: " + file.getFileName());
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
