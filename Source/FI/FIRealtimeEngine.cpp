#include "FIRealtimeEngine.h"
#include <cmath>

namespace mbp::fi
{
FIRealtimeEngine::FIRealtimeEngine() noexcept
{
    lastSentVolume.fill(-1);
    lastSentPan.fill(-1);
    lastSentChannel.fill(-1);
    for (int section = 0; section < sectionCount; ++section)
    {
        for (int pad = 0; pad < percussionPadCount; ++pad)
        {
            const int layerBase = pad < 10 ? 36 : (pad < 20 ? 48 : (pad < 30 ? 60 : 72));
            auto& pattern = sectionPercussionPatterns[static_cast<std::size_t>(section)][static_cast<std::size_t>(pad)];
            pattern.enabled.store(false, std::memory_order_relaxed);
            pattern.velocity.store(96, std::memory_order_relaxed);
            pattern.stepMask.store(0x1111u, std::memory_order_relaxed);
            pattern.midiNote.store(layerBase + (pad % 10), std::memory_order_relaxed);
        }
    }
}

void FIRealtimeEngine::storePattern(SectionTrackPattern& destination,
                                    const StepMidiGenerator::Parameters& p) noexcept
{
    destination.tempoHundredths.store(juce::roundToInt(juce::jlimit(30.0f, 300.0f, p.tempoBpm) * 100.0f), std::memory_order_release);
    destination.rootNote.store(juce::jlimit(0, 127, p.rootNote), std::memory_order_release);
    destination.scale.store(juce::jlimit(0, 1, p.scale), std::memory_order_release);
    destination.stepMask.store(static_cast<unsigned int>(p.stepMask), std::memory_order_release);
    destination.gateThousandths.store(juce::roundToInt(juce::jlimit(0.05f, 1.0f, p.gate) * 1000.0f), std::memory_order_release);
    destination.velocity.store(juce::jlimit(1, 127, p.velocity), std::memory_order_release);
    destination.midiChannel.store(juce::jlimit(1, 16, p.midiChannel), std::memory_order_release);
    const int division = p.stepDivision == 1 || p.stepDivision == 2 || p.stepDivision == 4 ? p.stepDivision : 4;
    destination.stepDivision.store(division, std::memory_order_release);
    destination.enabled.store(p.enabled, std::memory_order_release);
}

StepMidiGenerator::Parameters FIRealtimeEngine::readPattern(const SectionTrackPattern& source) noexcept
{
    StepMidiGenerator::Parameters p;
    p.tempoBpm = static_cast<float>(source.tempoHundredths.load(std::memory_order_acquire)) / 100.0f;
    p.rootNote = source.rootNote.load(std::memory_order_acquire);
    p.scale = source.scale.load(std::memory_order_acquire);
    p.stepMask = static_cast<std::uint16_t>(source.stepMask.load(std::memory_order_acquire));
    p.gate = static_cast<float>(source.gateThousandths.load(std::memory_order_acquire)) / 1000.0f;
    p.velocity = source.velocity.load(std::memory_order_acquire);
    p.midiChannel = source.midiChannel.load(std::memory_order_acquire);
    p.stepDivision = source.stepDivision.load(std::memory_order_acquire);
    p.enabled = source.enabled.load(std::memory_order_acquire);
    return p;
}

void FIRealtimeEngine::prepare(double sampleRate) noexcept
{
    lastSentVolume.fill(-1);
    lastSentPan.fill(-1);
    lastSentChannel.fill(-1);
    for (auto& track : tracks)
        track.generator.prepare(sampleRate);
    for (auto& pad : percussionPads)
        pad.generator.prepare(sampleRate);
}

void FIRealtimeEngine::setHostTransport(bool available, bool playing, double bpm,
                                        double ppqPosition, bool ppqAvailable) noexcept
{
    for (auto& track : tracks)
        track.generator.setHostTransport(available, playing, bpm, ppqPosition, ppqAvailable);
    for (auto& pad : percussionPads)
        pad.generator.setHostTransport(available, playing, bpm, ppqPosition, ppqAvailable);
}

void FIRealtimeEngine::setTrack(int id, const StepMidiGenerator::Parameters& parameters,
                                bool isActive, bool isMuted, bool isSolo,
                                float volume, float pan) noexcept
{
    if (id < 0 || id >= trackCount)
        return;
    auto& track = tracks[static_cast<std::size_t>(id)];
    storePattern(sectionPatterns[static_cast<std::size_t>(getActiveSection())][static_cast<std::size_t>(id)], parameters);
    track.generator.setParameters(parameters);
    track.active.store(isActive, std::memory_order_release);
    track.muted.store(isMuted, std::memory_order_release);
    track.solo.store(isSolo, std::memory_order_release);
    track.volume.store(std::isfinite(volume) ? juce::jlimit(0.0f, 1.0f, volume) : 0.8f,
                       std::memory_order_release);
    track.pan.store(std::isfinite(pan) ? juce::jlimit(-1.0f, 1.0f, pan) : 0.0f,
                    std::memory_order_release);
}

StepMidiGenerator::Parameters FIRealtimeEngine::getParameters(int id) const noexcept
{
    return id >= 0 && id < trackCount
        ? tracks[static_cast<std::size_t>(id)].generator.getParameters()
        : StepMidiGenerator::Parameters{};
}

void FIRealtimeEngine::setPercussionPad(int padIndex, bool enabled, int velocity,
                                        std::uint16_t stepMask, int midiNote) noexcept
{
    if (padIndex < 0 || padIndex >= percussionPadCount)
        return;

    auto& pad = percussionPads[static_cast<std::size_t>(padIndex)];
    StepMidiGenerator::Parameters parameters;
    parameters.tempoBpm = 110.0f;
    parameters.rootNote = juce::jlimit(0, 127, midiNote);
    parameters.scale = 0;
    parameters.stepMask = stepMask;
    parameters.gate = 0.72f;
    parameters.velocity = juce::jlimit(1, 127, velocity);
    parameters.midiChannel = 10;
    parameters.stepDivision = 4;
    parameters.enabled = true;
    pad.generator.setParameters(parameters);
    pad.enabled.store(enabled, std::memory_order_release);
    auto& stored = sectionPercussionPatterns[static_cast<std::size_t>(getActiveSection())][static_cast<std::size_t>(padIndex)];
    stored.enabled.store(enabled, std::memory_order_release);
    stored.velocity.store(parameters.velocity, std::memory_order_release);
    stored.stepMask.store(static_cast<unsigned int>(stepMask), std::memory_order_release);
    stored.midiNote.store(parameters.rootNote, std::memory_order_release);
    if (!enabled)
        pad.generator.setRuntimeEnabled(false);
}

FIRealtimeEngine::PercussionPattern FIRealtimeEngine::getPercussionPadPattern(int padIndex) const noexcept
{
    if (padIndex < 0 || padIndex >= percussionPadCount)
        return {};
    const auto& stored = sectionPercussionPatterns[static_cast<std::size_t>(getActiveSection())][static_cast<std::size_t>(padIndex)];
    PercussionPattern result;
    result.enabled = stored.enabled.load(std::memory_order_acquire);
    result.velocity = stored.velocity.load(std::memory_order_acquire);
    result.stepMask = static_cast<std::uint16_t>(stored.stepMask.load(std::memory_order_acquire));
    result.midiNote = stored.midiNote.load(std::memory_order_acquire);
    return result;
}

void FIRealtimeEngine::setActiveSection(int section) noexcept
{
    const int bounded = juce::jlimit(0, sectionCount - 1, section);
    const int previous = activeSection.exchange(bounded, std::memory_order_acq_rel);
    if (previous == bounded)
        return;

    for (int id = 0; id < trackCount; ++id)
    {
        auto& track = tracks[static_cast<std::size_t>(id)];
        track.generator.setParameters(
            readPattern(sectionPatterns[static_cast<std::size_t>(bounded)][static_cast<std::size_t>(id)]));
        track.generator.requestReset();
    }

    for (int id = 0; id < percussionPadCount; ++id)
    {
        auto& pad = percussionPads[static_cast<std::size_t>(id)];
        const auto& stored = sectionPercussionPatterns[static_cast<std::size_t>(bounded)][static_cast<std::size_t>(id)];
        StepMidiGenerator::Parameters parameters;
        parameters.tempoBpm = 110.0f;
        parameters.rootNote = juce::jlimit(0, 127, stored.midiNote.load(std::memory_order_acquire));
        parameters.stepMask = static_cast<std::uint16_t>(stored.stepMask.load(std::memory_order_acquire));
        parameters.gate = 0.72f;
        parameters.velocity = juce::jlimit(1, 127, stored.velocity.load(std::memory_order_acquire));
        parameters.midiChannel = 10;
        parameters.stepDivision = 4;
        parameters.enabled = true;
        pad.generator.setParameters(parameters);
        pad.enabled.store(stored.enabled.load(std::memory_order_acquire), std::memory_order_release);
        pad.generator.requestReset();
    }
}

void FIRealtimeEngine::setSectionBars(int section, int bars) noexcept
{
    if (section >= 0 && section < sectionCount)
        sectionBars[static_cast<std::size_t>(section)].store(juce::jlimit(1, 64, bars),
                                                            std::memory_order_release);
}

int FIRealtimeEngine::getSectionBars(int section) const noexcept
{
    return section >= 0 && section < sectionCount
        ? sectionBars[static_cast<std::size_t>(section)].load(std::memory_order_acquire) : 4;
}

void FIRealtimeEngine::generateMidiByDestination(
    std::array<juce::MidiBuffer, trackCount>& outputs,
    juce::MidiBuffer& percussionOutput, int numSamples)
{
    percussionOutput.clear();
    if (numSamples <= 0)
        return;

    bool anySolo = false;
    for (const auto& track : tracks)
        anySolo = anySolo || (track.active.load(std::memory_order_acquire)
                              && track.solo.load(std::memory_order_acquire));

    for (int id = 0; id < trackCount; ++id)
    {
        auto& state = tracks[static_cast<std::size_t>(id)];
        const bool active = state.active.load(std::memory_order_acquire);
        const bool muted = state.muted.load(std::memory_order_acquire);
        const bool solo = state.solo.load(std::memory_order_acquire);
        auto& destination = outputs[static_cast<std::size_t>(id)];
        if (active)
        {
            const auto parameters = state.generator.getParameters();
            const int channel = juce::jlimit(1, 16, parameters.midiChannel);
            const int volume = juce::jlimit(0, 127, juce::roundToInt(
                state.volume.load(std::memory_order_acquire) * 127.0f));
            const int pan = juce::jlimit(0, 127, juce::roundToInt(
                (state.pan.load(std::memory_order_acquire) + 1.0f) * 63.5f));
            if (volume != lastSentVolume[static_cast<std::size_t>(id)]
                || channel != lastSentChannel[static_cast<std::size_t>(id)])
            {
                destination.addEvent(juce::MidiMessage::controllerEvent(channel, 7, volume), 0);
                lastSentVolume[static_cast<std::size_t>(id)] = volume;
            }
            if (pan != lastSentPan[static_cast<std::size_t>(id)]
                || channel != lastSentChannel[static_cast<std::size_t>(id)])
            {
                destination.addEvent(juce::MidiMessage::controllerEvent(channel, 10, pan), 0);
                lastSentPan[static_cast<std::size_t>(id)] = pan;
            }
            lastSentChannel[static_cast<std::size_t>(id)] = channel;
        }
        else
        {
            lastSentVolume[static_cast<std::size_t>(id)] = -1;
            lastSentPan[static_cast<std::size_t>(id)] = -1;
            lastSentChannel[static_cast<std::size_t>(id)] = -1;
        }
        state.generator.setRuntimeEnabled(active && !muted && (!anySolo || solo));
        state.generator.generateMidi(destination, numSamples);
    }

    for (auto& pad : percussionPads)
    {
        pad.generator.setRuntimeEnabled(pad.enabled.load(std::memory_order_acquire));
        pad.generator.generateMidi(percussionOutput, numSamples);
    }
}

void FIRealtimeEngine::saveToConfig(ConfigService& config) const
{
    config.setInt("fi.realtime.activeSection", getActiveSection());
    for (int section = 0; section < sectionCount; ++section)
    {
        const auto sectionPrefix = "fi.realtime.section." + juce::String(section) + ".";
        config.setInt(sectionPrefix + "bars", getSectionBars(section));
        for (int id = 0; id < trackCount; ++id)
        {
            const auto key = sectionPrefix + "track." + juce::String(id) + ".";
            const auto p = readPattern(sectionPatterns[static_cast<std::size_t>(section)][static_cast<std::size_t>(id)]);
            config.setInt(key + "tempo", juce::roundToInt(p.tempoBpm * 100.0f));
            config.setInt(key + "root", p.rootNote);
            config.setInt(key + "scale", p.scale);
            config.setInt(key + "mask", static_cast<int>(p.stepMask));
            config.setInt(key + "gate", juce::roundToInt(p.gate * 1000.0f));
            config.setInt(key + "velocity", p.velocity);
            config.setInt(key + "channel", p.midiChannel);
            config.setInt(key + "division", p.stepDivision);
            config.setInt(key + "enabled", p.enabled ? 1 : 0);
        }
        for (int id = 0; id < percussionPadCount; ++id)
        {
            const auto key = sectionPrefix + "pad." + juce::String(id) + ".";
            const auto& pad = sectionPercussionPatterns[static_cast<std::size_t>(section)][static_cast<std::size_t>(id)];
            config.setInt(key + "enabled", pad.enabled.load(std::memory_order_acquire) ? 1 : 0);
            config.setInt(key + "velocity", pad.velocity.load(std::memory_order_acquire));
            config.setInt(key + "mask", static_cast<int>(pad.stepMask.load(std::memory_order_acquire)));
            config.setInt(key + "note", pad.midiNote.load(std::memory_order_acquire));
        }
    }

    for (int id = 0; id < trackCount; ++id)
    {
        const auto prefix = "fi.realtime.track." + juce::String(id) + ".";
        const auto& state = tracks[static_cast<std::size_t>(id)];
        const auto p = state.generator.getParameters();
        config.setInt(prefix + "active", state.active.load(std::memory_order_acquire) ? 1 : 0);
        config.setInt(prefix + "muted", state.muted.load(std::memory_order_acquire) ? 1 : 0);
        config.setInt(prefix + "solo", state.solo.load(std::memory_order_acquire) ? 1 : 0);
        config.setInt(prefix + "volume", juce::roundToInt(state.volume.load(std::memory_order_acquire) * 1000.0f));
        config.setInt(prefix + "pan", juce::roundToInt(state.pan.load(std::memory_order_acquire) * 1000.0f));
        config.setInt(prefix + "tempo", juce::roundToInt(p.tempoBpm * 100.0f));
        config.setInt(prefix + "root", p.rootNote);
        config.setInt(prefix + "scale", p.scale);
        config.setInt(prefix + "mask", static_cast<int>(p.stepMask));
        config.setInt(prefix + "gate", juce::roundToInt(p.gate * 1000.0f));
        config.setInt(prefix + "velocity", p.velocity);
        config.setInt(prefix + "channel", p.midiChannel);
        config.setInt(prefix + "division", p.stepDivision);
        config.setInt(prefix + "enabled", p.enabled ? 1 : 0);
    }
}

void FIRealtimeEngine::loadFromConfig(const ConfigService& config) noexcept
{
    const int restoredSection = juce::jlimit(0, sectionCount - 1,
        config.getInt("fi.realtime.activeSection", 0));

    for (int section = 0; section < sectionCount; ++section)
    {
        const auto sectionPrefix = "fi.realtime.section." + juce::String(section) + ".";
        setSectionBars(section, config.getInt(sectionPrefix + "bars", getSectionBars(section)));
        for (int id = 0; id < trackCount; ++id)
        {
            const auto key = sectionPrefix + "track." + juce::String(id) + ".";
            StepMidiGenerator::Parameters p;
            p.tempoBpm = static_cast<float>(config.getInt(key + "tempo", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".tempo", 11000) : 11000)) / 100.0f;
            p.rootNote = config.getInt(key + "root", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".root", 60) : 60);
            p.scale = config.getInt(key + "scale", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".scale", 0) : 0);
            p.stepMask = static_cast<std::uint16_t>(config.getInt(key + "mask", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".mask", 0x1111) : 0x1111));
            p.gate = static_cast<float>(config.getInt(key + "gate", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".gate", 780) : 780)) / 1000.0f;
            p.velocity = config.getInt(key + "velocity", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".velocity", 100) : 100);
            p.midiChannel = config.getInt(key + "channel", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".channel", id % 16 + 1) : id % 16 + 1);
            p.stepDivision = config.getInt(key + "division", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".division", 4) : 4);
            p.enabled = config.getInt(key + "enabled", section == restoredSection
                ? config.getInt("fi.realtime.track." + juce::String(id) + ".enabled", 1) : 1) != 0;
            storePattern(sectionPatterns[static_cast<std::size_t>(section)][static_cast<std::size_t>(id)], p);
        }
        for (int id = 0; id < percussionPadCount; ++id)
        {
            const auto key = sectionPrefix + "pad." + juce::String(id) + ".";
            auto& pad = sectionPercussionPatterns[static_cast<std::size_t>(section)][static_cast<std::size_t>(id)];
            pad.enabled.store(config.getInt(key + "enabled", 0) != 0, std::memory_order_release);
            pad.velocity.store(juce::jlimit(1, 127, config.getInt(key + "velocity", 96)), std::memory_order_release);
            pad.stepMask.store(static_cast<unsigned int>(config.getInt(key + "mask", 0x1111)), std::memory_order_release);
            const int layerBase = id < 10 ? 36 : (id < 20 ? 48 : (id < 30 ? 60 : 72));
            const int defaultNote = layerBase + (id % 10);
            pad.midiNote.store(juce::jlimit(0, 127, config.getInt(key + "note", defaultNote)), std::memory_order_release);
        }
    }

    activeSection.store(restoredSection, std::memory_order_release);
    // Hydrate the active percussion generators from the restored section bank.
    // Patterns are stored independently of the FI Office's editable pad labels.
    for (int id = 0; id < percussionPadCount; ++id)
    {
        auto& runtimePad = percussionPads[static_cast<std::size_t>(id)];
        const auto& stored = sectionPercussionPatterns[static_cast<std::size_t>(restoredSection)][static_cast<std::size_t>(id)];
        StepMidiGenerator::Parameters parameters;
        parameters.tempoBpm = 110.0f;
        parameters.rootNote = juce::jlimit(0, 127, stored.midiNote.load(std::memory_order_acquire));
        parameters.scale = 0;
        parameters.stepMask = static_cast<std::uint16_t>(stored.stepMask.load(std::memory_order_acquire));
        parameters.gate = 0.72f;
        parameters.velocity = juce::jlimit(1, 127, stored.velocity.load(std::memory_order_acquire));
        parameters.midiChannel = 10;
        parameters.stepDivision = 4;
        parameters.enabled = true;
        runtimePad.generator.setParameters(parameters);
        runtimePad.enabled.store(stored.enabled.load(std::memory_order_acquire), std::memory_order_release);
        runtimePad.generator.requestReset();
    }
    for (int id = 0; id < trackCount; ++id)
    {
        const auto prefix = "fi.realtime.track." + juce::String(id) + ".";
        auto& state = tracks[static_cast<std::size_t>(id)];
        state.generator.setParameters(readPattern(sectionPatterns[static_cast<std::size_t>(restoredSection)][static_cast<std::size_t>(id)]));
        state.active.store(config.getInt(prefix + "active", 0) != 0, std::memory_order_release);
        state.muted.store(config.getInt(prefix + "muted", 0) != 0, std::memory_order_release);
        state.solo.store(config.getInt(prefix + "solo", 0) != 0, std::memory_order_release);
        state.volume.store(juce::jlimit(0.0f, 1.0f,
            static_cast<float>(config.getInt(prefix + "volume", 800)) / 1000.0f),
            std::memory_order_release);
        state.pan.store(juce::jlimit(-1.0f, 1.0f,
            static_cast<float>(config.getInt(prefix + "pan", 0)) / 1000.0f),
            std::memory_order_release);
    }
}
}
