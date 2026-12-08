#include "MultiTrackArrangement.h"
#include <cmath>

namespace mbp
{
namespace
{
const std::array<const char*, MultiTrackArrangement::trackCount> trackNames {
    "Bassline", "Pluck", "Synth Lead", "Pad / Chords",
    "Drums / Percussion", "Piano", "Strings", "Vocal Melody"
};
const std::array<std::uint16_t, MultiTrackArrangement::trackCount> defaultMasks {
    0x1111, 0x2222, 0x4444, 0x0f0f, 0x5555, 0x3333, 0x8888, 0x00ff
};
const std::array<const char*, MultiTrackArrangement::sectionCount> sectionNames {
    "Intro", "Verse A", "Pre-Chorus", "Chorus",
    "Verse B", "Bridge", "Final Chorus", "Outro"
};
}

MultiTrackArrangement::MultiTrackArrangement()
{
    for (int i = 0; i < trackCount; ++i)
    {
        auto& track = tracks[static_cast<size_t>(i)];
        track.name = trackNames[static_cast<size_t>(i)];
        track.instrument = "Assign FL Studio VST in Patcher";
        auto parameters = track.generator.getParameters();
        parameters.midiChannel = i + 1;
        parameters.enabled = true;
        parameters.stepMask = defaultMasks[static_cast<size_t>(i)];
        parameters.rootNote = i == 0 ? 36 : (i == 4 ? 48 : 60);
        parameters.grooveProfile = i;
        const auto grooveDefaults = GrooveEngine::profileDefaults(i);
        parameters.timingHumanizeMs = grooveDefaults.timingHumanizeMs;
        parameters.velocityHumanize = grooveDefaults.velocityHumanize;
        parameters.swingPercent = grooveDefaults.swingPercent;
        track.generator.setParameters(parameters);
    }
    initialiseSectionPatterns();
}

void MultiTrackArrangement::initialiseSectionPatterns() noexcept
{
    for (int section = 0; section < sectionCount; ++section)
    {
        for (int track = 0; track < trackCount; ++track)
        {
            const auto source = tracks[static_cast<size_t>(track)].generator.getParameters().stepMask;
            const auto shift = static_cast<unsigned int>((section * 2) & 15);
            sectionMasks[static_cast<size_t>(section)][static_cast<size_t>(track)] =
                shift == 0 ? source : static_cast<std::uint16_t>((source << shift) | (source >> (16u - shift)));
        }
    }
}

juce::String MultiTrackArrangement::getSectionName(int section)
{
    if (section < 0 || section >= sectionCount)
        return {};
    return sectionNames[static_cast<size_t>(section)];
}

MultiTrackArrangement::TrackInfo MultiTrackArrangement::getTrack(int index) const
{
    TrackInfo info;
    if (index < 0 || index >= trackCount)
        return info;
    const auto& track = tracks[static_cast<size_t>(index)];
    info.name = track.name;
    info.instrument = track.instrument;
    info.midiChannel = index + 1;
    info.volume = track.volume.load();
    info.pan = track.pan.load();
    info.muted = track.muted.load();
    info.solo = track.solo.load();
    info.locked = track.locked.load();
    info.generator = track.generator.getParameters();
    return info;
}

void MultiTrackArrangement::setTrack(int index, const TrackInfo& info) noexcept
{
    if (index < 0 || index >= trackCount)
        return;
    auto& track = tracks[static_cast<size_t>(index)];
    auto parameters = info.generator;
    parameters.midiChannel = index + 1;
    track.generator.setParameters(parameters);
    sectionMasks[static_cast<size_t>(activeSection)][static_cast<size_t>(index)] = parameters.stepMask;
    track.volume.store(juce::jlimit(0.0f, 1.0f, info.volume));
    track.pan.store(juce::jlimit(-1.0f, 1.0f, info.pan));
    track.muted.store(info.muted);
    track.solo.store(info.solo);
    track.locked.store(info.locked);
    if (info.instrument.isNotEmpty())
        track.instrument = info.instrument;
}

void MultiTrackArrangement::setMute(int index, bool value) noexcept
{
    if (index >= 0 && index < trackCount)
        tracks[static_cast<size_t>(index)].muted.store(value);
}

void MultiTrackArrangement::setSolo(int index, bool value) noexcept
{
    if (index >= 0 && index < trackCount)
        tracks[static_cast<size_t>(index)].solo.store(value);
}

void MultiTrackArrangement::setLock(int index, bool value) noexcept
{
    if (index >= 0 && index < trackCount)
        tracks[static_cast<size_t>(index)].locked.store(value);
}

void MultiTrackArrangement::setVolumePan(int index, float volume, float pan) noexcept
{
    if (index < 0 || index >= trackCount)
        return;
    auto& track = tracks[static_cast<size_t>(index)];
    track.volume.store(juce::jlimit(0.0f, 1.0f, volume));
    track.pan.store(juce::jlimit(-1.0f, 1.0f, pan));
}

void MultiTrackArrangement::setInstrumentName(int index, const juce::String& name) noexcept
{
    if (index >= 0 && index < trackCount)
        tracks[static_cast<size_t>(index)].instrument = name.substring(0, 128).trim();
}

bool MultiTrackArrangement::regenerateTrack(int index, std::uint32_t seed) noexcept
{
    if (index < 0 || index >= trackCount)
        return false;
    auto& track = tracks[static_cast<size_t>(index)];
    if (track.locked.load())
        return false;

    auto parameters = track.generator.getParameters();
    const int shift = static_cast<int>(seed % 15u) + 1;
    const auto mask = parameters.stepMask;
    parameters.stepMask = static_cast<std::uint16_t>((mask << shift) | (mask >> (16 - shift)));
    if (seed & 1u)
        parameters.stepMask ^= static_cast<std::uint16_t>(1u << ((seed >> 8u) & 15u));
    parameters.velocity = juce::jlimit(1, 127,
        parameters.velocity + static_cast<int>((seed >> 16u) % 17u) - 8);
    track.generator.setParameters(parameters);
    sectionMasks[static_cast<size_t>(activeSection)][static_cast<size_t>(index)] = parameters.stepMask;
    return true;
}

void MultiTrackArrangement::regenerateAll(std::uint32_t seed) noexcept
{
    for (int i = 0; i < trackCount; ++i)
        regenerateTrack(i, seed + static_cast<std::uint32_t>(i * 977));
}

void MultiTrackArrangement::setActiveSection(int section) noexcept
{
    if (section < 0 || section >= sectionCount || section == activeSection)
        return;

    for (int track = 0; track < trackCount; ++track)
    {
        auto parameters = tracks[static_cast<size_t>(track)].generator.getParameters();
        parameters.stepMask = sectionMasks[static_cast<size_t>(section)][static_cast<size_t>(track)];
        tracks[static_cast<size_t>(track)].generator.setParameters(parameters);
    }
    activeSection = section;
}

int MultiTrackArrangement::getSectionBars(int section) const noexcept
{
    return section >= 0 && section < sectionCount ? sectionBars[static_cast<size_t>(section)] : 4;
}

void MultiTrackArrangement::setSectionBars(int section, int bars) noexcept
{
    if (section >= 0 && section < sectionCount)
        sectionBars[static_cast<size_t>(section)] = juce::jlimit(1, 64, bars);
}

void MultiTrackArrangement::prepare(double sampleRate) noexcept
{
    for (auto& track : tracks)
        track.generator.prepare(sampleRate);
}

void MultiTrackArrangement::reset() noexcept
{
    for (auto& track : tracks)
        track.generator.reset();
}

void MultiTrackArrangement::setHostTransport(bool available, bool playing, double bpm,
                                               double ppq, bool ppqAvailable) noexcept
{
    for (auto& track : tracks)
        track.generator.setHostTransport(available, playing, bpm, ppq, ppqAvailable);
}

void MultiTrackArrangement::generateMidi(juce::MidiBuffer& output, int numSamples)
{
    bool anySolo = false;
    for (const auto& track : tracks)
        anySolo = anySolo || track.solo.load();

    for (int index = 0; index < trackCount; ++index)
    {
        auto& track = tracks[static_cast<size_t>(index)];
        const int channel = index + 1;
        const int volume = juce::jlimit(0, 127, static_cast<int>(std::lround(track.volume.load() * 127.0f)));
        const int pan = juce::jlimit(0, 127, static_cast<int>(std::lround((track.pan.load() + 1.0f) * 63.5f)));
        if (track.lastVolumeCC.exchange(volume) != volume)
            output.addEvent(juce::MidiMessage::controllerEvent(channel, 7, volume), 0);
        if (track.lastPanCC.exchange(pan) != pan)
            output.addEvent(juce::MidiMessage::controllerEvent(channel, 10, pan), 0);

        auto parameters = track.generator.getParameters();
        const bool wasEnabled = parameters.enabled;
        parameters.enabled = wasEnabled && !track.muted.load()
            && (!anySolo || track.solo.load());
        track.generator.setParameters(parameters);
        track.generator.generateMidi(output, numSamples);
        if (parameters.enabled != wasEnabled)
        {
            parameters.enabled = wasEnabled;
            track.generator.setParameters(parameters);
        }
    }
}

void MultiTrackArrangement::saveToConfig(ConfigService& config) const
{
    config.setInt("song.activeSection", activeSection);
    for (int section = 0; section < sectionCount; ++section)
    {
        const auto prefix = "song.section." + juce::String(section) + ".";
        config.setInt(prefix + "bars", sectionBars[static_cast<size_t>(section)]);
        for (int track = 0; track < trackCount; ++track)
            config.setInt(prefix + "track." + juce::String(track) + ".mask",
                sectionMasks[static_cast<size_t>(section)][static_cast<size_t>(track)]);
    }

    for (int i = 0; i < trackCount; ++i)
    {
        const auto key = "arrangement.track." + juce::String(i) + ".";
        const auto track = getTrack(i);
        config.setString(key + "instrument", track.instrument);
        config.setInt(key + "volume", static_cast<int>(std::lround(track.volume * 1000.0f)));
        config.setInt(key + "pan", static_cast<int>(std::lround(track.pan * 1000.0f)));
        config.setInt(key + "muted", track.muted);
        config.setInt(key + "solo", track.solo);
        config.setInt(key + "locked", track.locked);
        config.setInt(key + "mask", track.generator.stepMask);
        config.setInt(key + "root", track.generator.rootNote);
        config.setInt(key + "scale", track.generator.scale);
        config.setInt(key + "velocity", track.generator.velocity);
        config.setInt(key + "enabled", track.generator.enabled);
        config.setInt(key + "tempo", static_cast<int>(std::lround(track.generator.tempoBpm * 100.0f)));
        config.setInt(key + "gate", static_cast<int>(std::lround(track.generator.gate * 1000.0f)));
        config.setInt(key + "division", track.generator.stepDivision);
        config.setInt(key + "groove.mode", track.generator.grooveMode);
        config.setInt(key + "groove.profile", track.generator.grooveProfile);
        config.setInt(key + "groove.timingMs", static_cast<int>(std::lround(track.generator.timingHumanizeMs * 100.0f)));
        config.setInt(key + "groove.velocity", track.generator.velocityHumanize);
        config.setInt(key + "groove.swing", track.generator.swingPercent);
    }
}

void MultiTrackArrangement::loadFromConfig(const ConfigService& config) noexcept
{
    for (int i = 0; i < trackCount; ++i)
    {
        const auto key = "arrangement.track." + juce::String(i) + ".";
        auto track = getTrack(i);
        track.instrument = config.getString(key + "instrument", track.instrument);
        track.volume = config.getInt(key + "volume", 800) / 1000.0f;
        track.pan = config.getInt(key + "pan", 0) / 1000.0f;
        track.muted = config.getInt(key + "muted", 0) != 0;
        track.solo = config.getInt(key + "solo", 0) != 0;
        track.locked = config.getInt(key + "locked", 0) != 0;
        track.generator.stepMask = static_cast<std::uint16_t>(config.getInt(key + "mask", track.generator.stepMask));
        track.generator.rootNote = juce::jlimit(0, 127, config.getInt(key + "root", track.generator.rootNote));
        track.generator.scale = juce::jlimit(0, 1, config.getInt(key + "scale", track.generator.scale));
        track.generator.velocity = juce::jlimit(1, 127, config.getInt(key + "velocity", track.generator.velocity));
        track.generator.enabled = config.getInt(key + "enabled", 1) != 0;
        track.generator.tempoBpm = juce::jlimit(30.0f, 300.0f, config.getInt(key + "tempo", 11000) / 100.0f);
        track.generator.gate = juce::jlimit(0.10f, 1.0f, config.getInt(key + "gate", 780) / 1000.0f);
        track.generator.stepDivision = config.getInt(key + "division", 4);
        track.generator.grooveMode = juce::jlimit(0, 2, config.getInt(key + "groove.mode", 1));
        track.generator.grooveProfile = juce::jlimit(0, 7, config.getInt(key + "groove.profile", i));
        track.generator.timingHumanizeMs = juce::jlimit(0.0f, 25.0f, config.getInt(key + "groove.timingMs", 400) / 100.0f);
        track.generator.velocityHumanize = juce::jlimit(0, 32, config.getInt(key + "groove.velocity", 8));
        track.generator.swingPercent = juce::jlimit(50, 75, config.getInt(key + "groove.swing", 50));
        setTrack(i, track);
    }

    // Rebuild defaults from the restored track state, then overlay saved section data.
    initialiseSectionPatterns();
    for (int section = 0; section < sectionCount; ++section)
    {
        const auto prefix = "song.section." + juce::String(section) + ".";
        sectionBars[static_cast<size_t>(section)] =
            juce::jlimit(1, 64, config.getInt(prefix + "bars", sectionBars[static_cast<size_t>(section)]));
        for (int track = 0; track < trackCount; ++track)
        {
            const auto key = prefix + "track." + juce::String(track) + ".mask";
            sectionMasks[static_cast<size_t>(section)][static_cast<size_t>(track)] =
                static_cast<std::uint16_t>(config.getInt(key,
                    sectionMasks[static_cast<size_t>(section)][static_cast<size_t>(track)]));
        }
    }

    activeSection = 0;
    const auto requestedSection = juce::jlimit(0, sectionCount - 1,
        config.getInt("song.activeSection", 0));
    setActiveSection(requestedSection);
}
}
