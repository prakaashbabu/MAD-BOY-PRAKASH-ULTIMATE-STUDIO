#include "StepMidiGenerator.h"
#include <algorithm>
#include <cmath>

namespace mbp
{
void StepMidiGenerator::setParameters(const Parameters& p) noexcept
{
    tempoBpm.store(juce::jlimit(30.0f, 300.0f, p.tempoBpm), std::memory_order_relaxed);
    rootNote.store(juce::jlimit(0, 127, p.rootNote), std::memory_order_relaxed);
    scale.store(juce::jlimit(0, 1, p.scale), std::memory_order_relaxed);
    stepMask.store(static_cast<std::uint32_t>(p.stepMask), std::memory_order_relaxed);
    gate.store(juce::jlimit(0.10f, 1.0f, p.gate), std::memory_order_relaxed);
    velocity.store(juce::jlimit(1, 127, p.velocity), std::memory_order_relaxed);
    midiChannel.store(juce::jlimit(1, 16, p.midiChannel), std::memory_order_relaxed);
    const auto division = p.stepDivision <= 1 ? 1 : (p.stepDivision <= 2 ? 2 : 4);
    stepDivision.store(division, std::memory_order_relaxed);
    grooveMode.store(juce::jlimit(0, 2, p.grooveMode), std::memory_order_relaxed);
    grooveProfile.store(juce::jlimit(0, 7, p.grooveProfile), std::memory_order_relaxed);
    timingHumanizeMs.store(juce::jlimit(0.0f, 25.0f, p.timingHumanizeMs), std::memory_order_relaxed);
    velocityHumanize.store(juce::jlimit(0, 32, p.velocityHumanize), std::memory_order_relaxed);
    swingPercent.store(juce::jlimit(50, 75, p.swingPercent), std::memory_order_relaxed);
    enabled.store(p.enabled, std::memory_order_relaxed);
}

StepMidiGenerator::Parameters StepMidiGenerator::getParameters() const noexcept
{
    Parameters p;
    p.tempoBpm = tempoBpm.load(std::memory_order_relaxed);
    p.rootNote = rootNote.load(std::memory_order_relaxed);
    p.scale = scale.load(std::memory_order_relaxed);
    p.stepMask = static_cast<std::uint16_t>(stepMask.load(std::memory_order_relaxed));
    p.gate = gate.load(std::memory_order_relaxed);
    p.velocity = velocity.load(std::memory_order_relaxed);
    p.midiChannel = midiChannel.load(std::memory_order_relaxed);
    p.stepDivision = stepDivision.load(std::memory_order_relaxed);
    p.grooveMode = grooveMode.load(std::memory_order_relaxed);
    p.grooveProfile = grooveProfile.load(std::memory_order_relaxed);
    p.timingHumanizeMs = timingHumanizeMs.load(std::memory_order_relaxed);
    p.velocityHumanize = velocityHumanize.load(std::memory_order_relaxed);
    p.swingPercent = swingPercent.load(std::memory_order_relaxed);
    p.enabled = enabled.load(std::memory_order_relaxed);
    return p;
}

void StepMidiGenerator::prepare(double sampleRate) noexcept
{
    currentSampleRate = sampleRate > 1000.0 ? sampleRate : 44100.0;
    reset();
}

void StepMidiGenerator::setHostTransport(bool available, bool playing, double bpm,
                                          double ppqPosition, bool ppqAvailable) noexcept
{
    hostTransportAvailable.store(available, std::memory_order_relaxed);
    hostTransportPlaying.store(playing, std::memory_order_relaxed);
    if (std::isfinite(bpm) && bpm >= 30.0 && bpm <= 300.0)
        hostTempoBpm.store(bpm, std::memory_order_relaxed);
    hostPpqAvailable.store(available && ppqAvailable && std::isfinite(ppqPosition),
                           std::memory_order_relaxed);
    if (available && ppqAvailable && std::isfinite(ppqPosition))
        hostPpqPosition.store(ppqPosition, std::memory_order_relaxed);
}

void StepMidiGenerator::reset() noexcept
{
    currentStep = 0;
    wasHostTransportPlaying = false;
    hasLastHostPpqPosition = false;
    expectedNextHostPpqPosition = 0.0;
    activeNote = -1;
    activeNoteChannel = 1;
    samplesUntilStep = 0.0;
    samplesUntilNoteOff = -1.0;
    lastTempoBpm = tempoBpm.load(std::memory_order_relaxed);
    lastStepDivision = stepDivision.load(std::memory_order_relaxed);
    samplesPerStep = currentSampleRate * 60.0
        / (static_cast<double>(lastTempoBpm) * lastStepDivision);
}

int StepMidiGenerator::getPitchForStep(int step, int root, int scaleType) const noexcept
{
    static constexpr int major[] = { 0, 2, 4, 5, 7, 9, 11 };
    static constexpr int minor[] = { 0, 2, 3, 5, 7, 8, 10 };
    const auto degree = (step / 2) % 7;
    const auto interval = scaleType == 1 ? minor[degree] : major[degree];
    return juce::jlimit(0, 127, root + interval);
}

void StepMidiGenerator::generateMidi(juce::MidiBuffer& destination, int numSamples)
{
    if (numSamples <= 0)
        return;

    const bool hasHostTransport = hostTransportAvailable.load(std::memory_order_relaxed);
    const bool hostIsPlaying = hostTransportPlaying.load(std::memory_order_relaxed);
    if (hasHostTransport && !hostIsPlaying)
    {
        if (activeNote >= 0)
            destination.addEvent(juce::MidiMessage::noteOff(activeNoteChannel, activeNote), 0);
        activeNote = -1;
        samplesUntilNoteOff = -1.0;
        wasHostTransportPlaying = false;
        hasLastHostPpqPosition = false;
        return;
    }

    if (hasHostTransport && !wasHostTransportPlaying)
    {
        currentStep = 0;
        samplesUntilStep = 0.0;
        samplesUntilNoteOff = -1.0;
        wasHostTransportPlaying = true;
        hasLastHostPpqPosition = false;
    }
    else if (!hasHostTransport)
    {
        wasHostTransportPlaying = false;
    }

    const auto bpm = hasHostTransport
        ? static_cast<float>(hostTempoBpm.load(std::memory_order_relaxed))
        : tempoBpm.load(std::memory_order_relaxed);
    const auto currentDivision = stepDivision.load(std::memory_order_relaxed);
    if (std::abs(bpm - lastTempoBpm) > 0.001f || currentDivision != lastStepDivision)
    {
        const auto oldStepLength = samplesPerStep;
        lastTempoBpm = bpm;
        lastStepDivision = currentDivision;
        samplesPerStep = currentSampleRate * 60.0
            / (static_cast<double>(bpm) * currentDivision);
        if (oldStepLength > 0.0)
            samplesUntilStep *= samplesPerStep / oldStepLength;
    }

    // Align the step clock to the host's quarter-note position. If the host
    // jumps (seek/loop), release the old note and re-anchor the pattern.
    const bool hasPpq = hasHostTransport && hostPpqAvailable.load(std::memory_order_relaxed);
    if (hasPpq)
    {
        const auto ppq = hostPpqPosition.load(std::memory_order_relaxed);
        const auto blockPpq = static_cast<double>(numSamples) * bpm / (60.0 * currentSampleRate);
        const bool firstAnchor = !hasLastHostPpqPosition;
        const bool hostJumped = hasLastHostPpqPosition
            && std::abs(ppq - expectedNextHostPpqPosition) > juce::jmax(0.25, blockPpq * 2.0);
        if (firstAnchor || hostJumped)
        {
            if (hostJumped && activeNote >= 0)
                destination.addEvent(juce::MidiMessage::noteOff(activeNoteChannel, activeNote), 0);
            if (hostJumped) { activeNote = -1; samplesUntilNoteOff = -1.0; }
            const auto division = stepDivision.load(std::memory_order_relaxed);
            const auto gridPosition = ppq * static_cast<double>(division);
            const auto wholeGridStep = static_cast<int>(std::floor(gridPosition));
            const auto phase = gridPosition - std::floor(gridPosition);
            const auto nextStep = wholeGridStep + (phase > 0.000001 ? 1 : 0);
            currentStep = ((nextStep % 16) + 16) % 16;
            samplesUntilStep = phase > 0.000001 ? (1.0 - phase) * samplesPerStep : 0.0;
        }
        // Preserve the local groove clock between blocks; re-anchoring each block erases swing.
        expectedNextHostPpqPosition = ppq
            + static_cast<double>(numSamples) * bpm / (60.0 * currentSampleRate);
        hasLastHostPpqPosition = true;
    }
    else
    {
        hasLastHostPpqPosition = false;
    }

    const auto root = rootNote.load(std::memory_order_relaxed);
    const auto scaleType = scale.load(std::memory_order_relaxed);
    const auto mask = stepMask.load(std::memory_order_relaxed);
    const auto noteVelocity = velocity.load(std::memory_order_relaxed);
    GrooveEngine::Settings groove;
    groove.mode = grooveMode.load(std::memory_order_relaxed);
    groove.profile = grooveProfile.load(std::memory_order_relaxed);
    groove.timingHumanizeMs = timingHumanizeMs.load(std::memory_order_relaxed);
    groove.velocityHumanize = velocityHumanize.load(std::memory_order_relaxed);
    groove.swingPercent = swingPercent.load(std::memory_order_relaxed);
    groove.seed = static_cast<std::uint32_t>(root * 131 + outputChannel * 977);
    const auto outputChannel = midiChannel.load(std::memory_order_relaxed);
    const auto noteGate = static_cast<double>(gate.load(std::memory_order_relaxed));
    const auto isEnabled = enabled.load(std::memory_order_relaxed);

    // Disabling the generator must release any note it previously started.
    // Emit the note-off at the first sample of this block to avoid stuck notes.
    if (!isEnabled && activeNote >= 0)
    {
        destination.addEvent(juce::MidiMessage::noteOff(activeNoteChannel, activeNote), 0);
        activeNote = -1;
        samplesUntilNoteOff = -1.0;
    }

    int cursor = 0;
    while (cursor < numSamples)
    {
        if (activeNote >= 0 && samplesUntilNoteOff <= 0.0)
        {
            destination.addEvent(juce::MidiMessage::noteOff(activeNoteChannel, activeNote), cursor);
            activeNote = -1;
            samplesUntilNoteOff = -1.0;
        }

        if (samplesUntilStep <= 0.0)
        {
            if (activeNote >= 0)
            {
                destination.addEvent(juce::MidiMessage::noteOff(activeNoteChannel, activeNote), cursor);
                activeNote = -1;
                samplesUntilNoteOff = -1.0;
            }

            const auto step = currentStep;
            currentStep = (currentStep + 1) & 15;
            if (isEnabled && (mask & (1u << static_cast<unsigned int>(step))) != 0u)
            {
                activeNote = getPitchForStep(step, root, scaleType);
                activeNoteChannel = outputChannel;
                const auto variedVelocity = GrooveEngine::velocityForStep(noteVelocity, step, groove);
                destination.addEvent(juce::MidiMessage::noteOn(
                    outputChannel, activeNote, static_cast<juce::uint8>(variedVelocity)), cursor);
                samplesUntilNoteOff = samplesPerStep * noteGate;
            }
            samplesUntilStep = GrooveEngine::stepDurationSamples(
                samplesPerStep, currentStep == 0 ? 15 : currentStep - 1,
                currentSampleRate, groove);
        }

        const auto remaining = numSamples - cursor;
        auto nextEventIn = samplesUntilStep;
        if (activeNote >= 0)
            nextEventIn = std::min(nextEventIn, samplesUntilNoteOff);

        const auto advance = juce::jlimit(1, remaining,
            static_cast<int>(std::ceil(std::max(1.0, nextEventIn))));
        cursor += advance;
        samplesUntilStep -= static_cast<double>(advance);
        if (activeNote >= 0)
            samplesUntilNoteOff -= static_cast<double>(advance);
    }
}
}
