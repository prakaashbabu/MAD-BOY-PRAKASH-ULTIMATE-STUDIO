#include "Boss1ComposerEngine.h"
#include "MusicVidyaKnowledgeBase.h"
#include <algorithm>
#include <cmath>

namespace mbp::office
{
namespace
{
bool mentions(const juce::String& text, const juce::String& term) { return text.containsIgnoreCase(term); }
int readIntegerAfter(const juce::String& text, const juce::String& marker, int fallback)
{
    const int at = text.indexOfIgnoreCase(marker);
    if (at < 0) return fallback;
    int start = at + marker.length();
    while (start < text.length() && !juce::CharacterFunctions::isDigit(text[start])) ++start;
    int end = start;
    while (end < text.length() && juce::CharacterFunctions::isDigit(text[end])) ++end;
    return end > start ? text.substring(start, end).getIntValue() : fallback;
}
}
Boss1ComposerEngine::Boss1ComposerEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge) noexcept
    : OfficeWorker(office, MemberId::Boss1Composer), knowledgeBase(knowledge) {}

CompositionBrief Boss1ComposerEngine::analyseBrief(const juce::String& instructions)
{
    CompositionBrief brief;
    const auto text = instructions.trim();
    brief.objective = text;
    brief.style = "Not specified - classify the requested genre before arranging.";
    brief.constraints = "Preserve stated BPM, key/scale, tala/meter, language, vocal range and instrument restrictions; do not invent missing facts.";
    brief.deliverable = "Offline note phrase, MIDI file export, section map and instrument-role proposal.";
    if (mentions(text, "sambalpuri") || mentions(text, "kosli") || mentions(text, "odia"))
        brief.style = "Regional Odia/Sambalpuri folk context; preserve dialect, call-and-response and local variants.";
    else if (mentions(text, "classical") || mentions(text, "raga") || mentions(text, "raag"))
        brief.style = "Indian classical context; identify raga grammar, tala and laya before composition.";
    else if (mentions(text, "rock") || mentions(text, "metal"))
        brief.style = "Band-oriented context; define guitar, bass and drum roles.";
    else if (mentions(text, "electronic") || mentions(text, "edm"))
        brief.style = "Electronic context; define pulse, sound palette and transitions.";
    return brief;
}

std::vector<ComposerNote> Boss1ComposerEngine::composeNotes(const juce::String& instructions, int maximumNotes)
{
    const int count = juce::jlimit(1, 2048, maximumNotes);
    const int root = juce::jlimit(0, 119, readIntegerAfter(instructions, "root", 60));
    const int bars = juce::jlimit(1, 16, readIntegerAfter(instructions, "bars", 2));
    const bool minor = mentions(instructions, "minor") || mentions(instructions, "raag");
    const int scaleMajor[] = {0,2,4,5,7,9,11};
    const int scaleMinor[] = {0,2,3,5,7,8,10};
    const auto* scale = minor ? scaleMinor : scaleMajor;
    const int scaleCount = 7;
    const int stepsPerBar = 8;
    std::vector<ComposerNote> notes;
    notes.reserve(static_cast<size_t>(juce::jmin(count, bars * stepsPerBar)));
    for (int i = 0; i < bars * stepsPerBar && static_cast<int>(notes.size()) < count; ++i)
    {
        const int degreePattern[] = {0,2,4,2,1,3,5,3};
        const int degree = degreePattern[i % 8];
        const int octave = (i % 16 >= 8 && (i % 4 == 2)) ? 12 : 0;
        const double beat = static_cast<double>(i) * 0.5;
        notes.push_back({ juce::jlimit(0,127,root + scale[degree % scaleCount] + octave),
                          (i % 4 == 0 ? 108 : 88), beat, 0.42 });
    }
    return notes;
}

bool Boss1ComposerEngine::writeMidiFile(const juce::File& destination,
    const std::vector<ComposerNote>& notes, int midiChannel, int ticksPerQuarterNote)
{
    if (notes.empty() || notes.size() > 2048 || destination == juce::File()
        || ticksPerQuarterNote < 24 || ticksPerQuarterNote > 9600)
        return false;
    juce::MidiMessageSequence sequence;
    const int channel = juce::jlimit(1,16,midiChannel);
    for (const auto& note : notes)
    {
        if (note.pitch < 0 || note.pitch > 127 || note.velocity < 1 || note.velocity > 127
            || !std::isfinite(note.startBeat) || !std::isfinite(note.lengthBeats)
            || note.startBeat < 0.0 || note.lengthBeats <= 0.0) return false;
        const double start = note.startBeat * ticksPerQuarterNote;
        const double end = (note.startBeat + note.lengthBeats) * ticksPerQuarterNote;
        auto on = juce::MidiMessage::noteOn(channel, note.pitch, static_cast<juce::uint8>(note.velocity));
        auto off = juce::MidiMessage::noteOff(channel, note.pitch);
        on.setTimeStamp(start); off.setTimeStamp(end);
        sequence.addEvent(on); sequence.addEvent(off);
    }
    sequence.updateMatchedPairs();
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(ticksPerQuarterNote);
    midi.addTrack(sequence);
    auto output = destination.createOutputStream();
    if (output == nullptr || !midi.writeTo(*output, 1)) return false;
    output->flush();
    return true;
}

juce::String Boss1ComposerEngine::handleCommand(const OfficeMessage& command)
{
    const auto brief = analyseBrief(command.payload);
    const auto notes = composeNotes(command.payload);
    juce::String result;
    result << "BOSS-1 COMPOSITION RESULT\nObjective: " << brief.objective
           << "\nStyle: " << brief.style << "\nConstraints: " << brief.constraints
           << "\nMIDI_NOTE_DATA_V1\n";
    for (const auto& note : notes)
        result << note.pitch << "," << note.velocity << "," << juce::String(note.startBeat, 4)
               << "," << juce::String(note.lengthBeats, 4) << "\n";
    result << "MIDI_NOTE_DATA_END\nProposed notes: " << static_cast<int>(notes.size())
           << ". This is an offline deterministic seed phrase, not a finished culturally verified arrangement. ";
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "MUSIC VIDYA CONTEXT USED\n" << knowledgeBase->contextFor(command.payload) << "\n";
    else result << "MUSIC VIDYA: unavailable; regional claims remain unverified.\n";
    result << "BOSS-2 approval is required before FI applies this note data.";
    return result;
}
juce::String Boss1ComposerEngine::reportSubject(const OfficeMessage& command) const
{
    return "Composer MIDI proposal prepared: " + command.subject;
}
}
