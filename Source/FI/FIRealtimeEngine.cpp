#include "FIRealtimeEngine.h"
#include <cmath>

namespace mbp::fi
{
void FIRealtimeEngine::prepare(double sampleRate) noexcept
{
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
    if (padIndex < 0 || padIndex >= static_cast<int>(percussionPads.size()))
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
    if (!enabled)
        pad.generator.setRuntimeEnabled(false);
}

void FIRealtimeEngine::setActiveSection(int section) noexcept
{
    const int bounded = juce::jlimit(0, sectionCount - 1, section);
    const int previous = activeSection.exchange(bounded, std::memory_order_acq_rel);
    if (previous != bounded)
        for (auto& track : tracks)
            track.generator.reset();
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
        state.generator.setRuntimeEnabled(active && !muted && (!anySolo || solo));
        state.generator.generateMidi(outputs[static_cast<std::size_t>(id)], numSamples);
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
        config.setInt("fi.realtime.section." + juce::String(section) + ".bars", getSectionBars(section));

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
    setActiveSection(config.getInt("fi.realtime.activeSection", 0));
    for (int section = 0; section < sectionCount; ++section)
    {
        const auto key = "fi.realtime.section." + juce::String(section) + ".bars";
        setSectionBars(section, config.getInt(key, getSectionBars(section)));
    }

    for (int id = 0; id < trackCount; ++id)
    {
        const auto prefix = "fi.realtime.track." + juce::String(id) + ".";
        StepMidiGenerator::Parameters p;
        p.tempoBpm = static_cast<float>(config.getInt(prefix + "tempo", 11000)) / 100.0f;
        p.rootNote = config.getInt(prefix + "root", 60);
        p.scale = config.getInt(prefix + "scale", 0);
        p.stepMask = static_cast<std::uint16_t>(config.getInt(prefix + "mask", 0x1111));
        p.gate = static_cast<float>(config.getInt(prefix + "gate", 780)) / 1000.0f;
        p.velocity = config.getInt(prefix + "velocity", 100);
        p.midiChannel = config.getInt(prefix + "channel", id % 16 + 1);
        p.stepDivision = config.getInt(prefix + "division", 4);
        p.enabled = config.getInt(prefix + "enabled", 1) != 0;
        setTrack(id, p,
                 config.getInt(prefix + "active", 0) != 0,
                 config.getInt(prefix + "muted", 0) != 0,
                 config.getInt(prefix + "solo", 0) != 0,
                 static_cast<float>(config.getInt(prefix + "volume", 800)) / 1000.0f,
                 static_cast<float>(config.getInt(prefix + "pan", 0)) / 1000.0f);
    }
}
}
