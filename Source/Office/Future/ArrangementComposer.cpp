#include "ArrangementComposer.h"
#include <algorithm>
#include <cmath>

namespace mbp::office
{
namespace
{
constexpr int folkDegrees[] = { 0, 2, 4, 2, 1, 3, 5, 3, 0, 4, 5, 4, 2, 1, 3, 2 };
constexpr int classicalDegrees[] = { 0, 1, 2, 4, 3, 2, 1, 0, 2, 3, 4, 5, 4, 2, 1, 0 };
constexpr int rockDegrees[] = { 0, 0, 4, 4, 5, 5, 4, 4, 0, 0, 3, 3, 4, 4, 3, 3 };
constexpr int electronicDegrees[] = { 0, 0, 4, 0, 5, 0, 4, 0, 0, 0, 3, 0, 5, 0, 4, 0 };
constexpr int generalDegrees[] = { 0, 2, 4, 2, 1, 3, 5, 3 };
constexpr int progressions[][4] = {
    { 0, 4, 5, 3 }, { 0, 5, 3, 4 }, { 0, 3, 4, 0 }, { 0, 5, 0, 4 }
};

int velocityWithOffset(int velocity, int offset)
{
    return juce::jlimit(1, 127, velocity + offset);
}

int scalePitch(int root, int degree, const juce::Array<int>& scale)
{
    // With no declared scale, interpret the style's degree contour as explicit
    // semitone intervals. This creates an editable motif without silently
    // imposing Major (or any other named scale) on an unknown tradition.
    if (scale.isEmpty()) return juce::jlimit(0, 127, root + degree);
    const int octave = degree / scale.size();
    return juce::jlimit(0, 127, root + octave * 12 + scale[degree % scale.size()]);
}
}

juce::String ArrangementComposer::styleName(Style style)
{
    switch (style)
    {
        case Style::OdiaSambalpuriFolk: return "Odia/Sambalpuri Folk";
        case Style::IndianClassical: return "Indian Classical";
        case Style::Rock: return "Rock";
        case Style::Electronic: return "Electronic";
        case Style::General: return "General";
    }
    return "General";
}

ArrangementComposer::Arrangement ArrangementComposer::compose(const Settings& input)
{
    Arrangement result;
    result.settings = input;
    auto& s = result.settings;
    s.bpm = juce::jlimit(30, 300, s.bpm);
    s.rootNote = juce::jlimit(24, 96, s.rootNote);
    s.meterNumerator = juce::jlimit(1, 12, s.meterNumerator);
    s.meterDenominator = (s.meterDenominator == 2 || s.meterDenominator == 8 || s.meterDenominator == 16) ? s.meterDenominator : 4;
    s.barsPerSection = juce::jlimit(1, 32, s.barsPerSection);
    s.sectionCount = juce::jlimit(1, 8, s.sectionCount);
    s.velocity = juce::jlimit(1, 127, s.velocity);

    const double beatsPerBar = static_cast<double>(s.meterNumerator) * 4.0 / s.meterDenominator;
    const double sectionLength = beatsPerBar * s.barsPerSection;
    juce::Array<int> scale;
    if (s.minor && s.scalePitchClasses.isEmpty()) scale.addArray({ 0, 2, 3, 5, 7, 8, 10 });
    else for (const auto pitchClass : s.scalePitchClasses)
    {
        const int normalized = (pitchClass % 12 + 12) % 12;
        if (!scale.contains(normalized)) scale.add(normalized);
    }
    const int* degrees = generalDegrees;
    int degreeCount = 8;
    switch (s.style)
    {
        case Style::OdiaSambalpuriFolk: degrees = folkDegrees; degreeCount = 16; break;
        case Style::IndianClassical: degrees = classicalDegrees; degreeCount = 16; break;
        case Style::Rock: degrees = rockDegrees; degreeCount = 16; break;
        case Style::Electronic: degrees = electronicDegrees; degreeCount = 16; break;
        case Style::General: break;
    }

    result.sections.reserve(static_cast<size_t>(s.sectionCount));
    static const char* sectionNames[] = { "Intro", "Theme A", "Theme B", "Development", "Theme A2", "Bridge", "Finale", "Outro" };
    for (int section = 0; section < s.sectionCount; ++section)
        result.sections.push_back({ sectionNames[section], section * sectionLength, sectionLength });

    Track melody { Role::Melody, "Main Melody", 1, {} };
    Track bass { Role::Bass, "Bass", 2, {} };
    Track chords { Role::Chords,
        s.style == Style::IndianClassical ? "Tonic Drone (no chord progression)" : "Harmony", 3, {} };
    Track rhythm { Role::Rhythm,
        s.style == Style::OdiaSambalpuriFolk ? "Folk Percussion Guide"
            : (s.style == Style::IndianClassical ? "Tala Pulse Guide (GM placeholder)" : "Percussion Guide"),
        10, {} };
    const int totalBars = s.barsPerSection * s.sectionCount;

    for (int bar = 0; bar < totalBars; ++bar)
    {
        const int section = bar / s.barsPerSection;
        const int barInSection = bar % s.barsPerSection;
        const int progressionOffset = section
            + (s.style == Style::Rock ? 2 : (s.style == Style::Electronic ? 1 : 0));
        const int progressionIndex = s.style == Style::IndianClassical ? 0 : progressionOffset % 4;
        const int tonicDegree = s.style == Style::IndianClassical
            ? 0 : progressions[progressionIndex][bar % 4];
        const int chordRoot = scalePitch(s.rootNote, tonicDegree, scale);
        const double barStart = bar * beatsPerBar;

        // Indian classical drafts hold a tonic/fifth drone; they do not invent
        // a Western triadic chord progression for an unspecified raga.
        // An unidentified Indian raga must not silently acquire Pa (Pancham).
    // Keep the draft at Sa until a reviewed raga/scale explicitly supplies its notes.
    const int fifth = scale.isEmpty()
        ? (s.style == Style::IndianClassical ? -1 : juce::jlimit(0, 127, chordRoot + 7))
        : scalePitch(s.rootNote, tonicDegree + 4, scale);
        const int third = scale.isEmpty() ? -1 : scalePitch(s.rootNote, tonicDegree + 2, scale);
        const double chordGate = s.style == Style::Rock ? beatsPerBar * 0.72 : beatsPerBar * 0.94;
        if (s.style == Style::IndianClassical)
        {
            if (barInSection == 0)
            {
                chords.notes.push_back({ chordRoot, velocityWithOffset(s.velocity, -8), barStart, sectionLength });
                if (fifth >= 0)
                    chords.notes.push_back({ fifth, velocityWithOffset(s.velocity, -12), barStart, sectionLength });
                bass.notes.push_back({ juce::jlimit(0, 127, chordRoot - 24), s.velocity, barStart, sectionLength });
            }
        }
        else
        {
            chords.notes.push_back({ chordRoot, velocityWithOffset(s.velocity, -8), barStart, chordGate });
            if (third >= 0)
                chords.notes.push_back({ third, velocityWithOffset(s.velocity, -14), barStart, chordGate });
            chords.notes.push_back({ fifth, velocityWithOffset(s.velocity, -12), barStart, chordGate });
            bass.notes.push_back({ juce::jlimit(0, 127, chordRoot - 24), s.velocity, barStart, beatsPerBar * 0.82 });
            if (s.style == Style::Electronic || s.style == Style::Rock)
                bass.notes.push_back({ juce::jlimit(0, 127, chordRoot - 12),
                    velocityWithOffset(s.velocity, -10), barStart + beatsPerBar * 0.5,
                    beatsPerBar * 0.35 });
        }

        const int stepsPerBar = juce::jmax(4, s.meterNumerator * 4);
        const double step = beatsPerBar / stepsPerBar;
        for (int stepIndex = 0; stepIndex < stepsPerBar; ++stepIndex)
        {
            int patternIndex = (barInSection * stepsPerBar + stepIndex) % degreeCount;
            // Theme B rotates the motif; Development and Bridge introduce
            // controlled interval changes; the Outro resolves to the tonic.
            if (section == 2) patternIndex = (patternIndex + degreeCount / 4) % degreeCount;
            int degree = degrees[patternIndex];
            if (section == 3 || section == 5)
                degree = (degree + (stepIndex % 2 == 0 ? 1 : 0)) % 7;
            if (section == 7 && stepIndex > stepsPerBar / 2)
                degree = 0;
            const int octave = (s.style == Style::IndianClassical && stepIndex % 8 == 7) ? 12 : 0;
            const int pitch = s.style == Style::IndianClassical && scale.isEmpty()
                ? juce::jlimit(0, 127, s.rootNote + octave)
                : scalePitch(s.rootNote + octave, degree, scale);
            double gate = s.style == Style::Rock ? 0.44
                : (s.style == Style::IndianClassical ? 0.92 : 0.78);
            if (section == 0 || section == 7) gate *= 0.72;
            if (section == 5) gate *= 0.82;
            int velocity = s.velocity;
            if (section == 0 || section == 7) velocity = juce::jmax(1, velocity - 14);
            if (section == 6) velocity = juce::jmin(127, velocity + 8);
            if (s.style == Style::Electronic && stepIndex % 2 != 0)
                velocity = juce::jmax(1, velocity - 24);
            if (stepIndex % 4 == 0) velocity = juce::jmin(127, velocity + 8);
            melody.notes.push_back({ pitch, velocity, barStart + stepIndex * step, step * gate });
        }

        // General-purpose GM guides only: regional bols and tala grammar still
        // require a reviewed tradition-specific pattern before production use.
        for (int beat = 0; beat < s.meterNumerator; ++beat)
        {
            const double at = barStart + beat * (4.0 / s.meterDenominator);
            if (s.style == Style::OdiaSambalpuriFolk)
            {
                rhythm.notes.push_back({ beat == 0 ? 45 : 47, beat == 0 ? 112 : 88, at, 0.14 });
                if (beat % 2 == 1)
                    rhythm.notes.push_back({ 50, 76, at + 0.5 * step, 0.10 });
                rhythm.notes.push_back({ 54, beat == 0 ? 82 : 62, at, 0.08 });
            }
            else if (s.style == Style::IndianClassical)
            {
                // A neutral pulse marker, not a tabla/pakhawaj bols transcription.
                rhythm.notes.push_back({ 37, beat == 0 ? 94 : 66, at, 0.10 });
            }
            else
            {
                rhythm.notes.push_back({ 36, beat == 0 ? 118 : 92, at, 0.12 });
                if (beat == 1 || beat == 3)
                    rhythm.notes.push_back({ 38, 92, at, 0.12 });
                rhythm.notes.push_back({ 42, beat % 2 == 0 ? 74 : 58, at, 0.08 });
            }
        }
    }

    result.tracks = { std::move(melody), std::move(bass), std::move(chords), std::move(rhythm) };
    result.valid = validate(result, &result.validationMessage);
    return result;
}

bool ArrangementComposer::validate(const Arrangement& arrangement, juce::String* reason)
{
    const auto fail = [reason](const juce::String& message)
    {
        if (reason != nullptr) *reason = message;
        return false;
    };
    if (arrangement.tracks.size() != 4 || arrangement.sections.empty() || arrangement.sections.size() > 8)
        return fail("Arrangement must contain four role tracks and one to eight sections.");
    double previousEnd = 0.0;
    for (const auto& section : arrangement.sections)
    {
        if (!std::isfinite(section.startBeat) || !std::isfinite(section.lengthBeats)
            || section.lengthBeats <= 0.0 || section.startBeat < previousEnd)
            return fail("Section map contains invalid or overlapping timing.");
        previousEnd = section.startBeat + section.lengthBeats;
    }
    for (const auto& track : arrangement.tracks)
    {
        if (track.notes.empty() || track.midiChannel < 1 || track.midiChannel > 16)
            return fail("A role track is empty or has an invalid MIDI channel.");
        double lastStart = -1.0;
        for (const auto& note : track.notes)
        {
            if (note.pitch < 0 || note.pitch > 127 || note.velocity < 1 || note.velocity > 127
                || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
                || note.startBeat < lastStart || note.lengthBeats <= 0.0)
                return fail("Note data contains an invalid pitch, velocity or timing value.");
            lastStart = note.startBeat;
        }
    }
    if (reason != nullptr) *reason = "Valid multi-role arrangement.";
    return true;
}
}
