#include "Boss3ResearchEngine.h"
#include "MusicVidyaKnowledgeBase.h"\n#include <memory>

namespace mbp::office
{
Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge) noexcept
    : OfficeWorker(office, MemberId::Boss3Research), knowledgeBase(knowledge) {}

ResearchFinding Boss3ResearchEngine::prepareResearch(const juce::String& question)
{
    ResearchFinding finding;
    finding.question = question.trim();
    finding.methodology =
        "1) Convert the request into testable claims. 2) Identify primary sources or experiments. "
        "3) Compare alternatives. 4) Record source, date, method and confidence. "
        "5) Separate VERIFIED evidence, INFERENCE and OPEN questions.";
    finding.evidenceNeeded =
        "Prefer primary documentation, standards, source code, measured results and dated first-hand records. "
        "Record the exact claim supported and corroborate important claims independently.";
    finding.limitation =
        "This local module does not browse the web or execute experiments. No claim becomes VERIFIED "
        "until an actual source or test result is attached.";
    return finding;
}

ResearchFinding Boss3ResearchEngine::inspectMidiFile(const juce::File& file)
{
    ResearchFinding finding;
    finding.question = "Inspect local MIDI source: " + file.getFileName();
    if (!file.existsAsFile() || !(file.hasFileExtension(".mid") || file.hasFileExtension(".midi")))
    {
        finding.methodology = "MIDI inspection rejected.";
        finding.evidenceNeeded = "Provide an existing .mid or .midi file.";
        finding.limitation = "No source was parsed.";
        return finding;
    }
    constexpr juce::int64 maximumMidiBytes = 16 * 1024 * 1024;
    if (file.getSize() <= 0 || file.getSize() > maximumMidiBytes)
    {
        finding.methodology = "MIDI inspection rejected.";
        finding.evidenceNeeded = "File must be between 1 byte and 16 MiB.";
        finding.limitation = "Input size is outside the bounded local parser limit.";
        return finding;
    }

    juce::FileInputStream input(file);
    juce::MidiFile midi;
    if (!input.openedOk() || !midi.readFrom(input) || midi.getNumTracks() <= 0)
    {
        finding.methodology = "MIDI parsing failed.";
        finding.evidenceNeeded = "Provide a valid Standard MIDI File.";
        finding.limitation = "The file could not be parsed; no musical claims were produced.";
        return finding;
    }

    int noteOns = 0;
    int noteOffs = 0;
    int controllers = 0;
    int programChanges = 0;
    int maximumChannel = 0;
    for (int trackIndex = 0; trackIndex < midi.getNumTracks(); ++trackIndex)
    {
        const auto* sequence = midi.getTrack(trackIndex);
        if (sequence == nullptr) continue;
        for (int eventIndex = 0; eventIndex < sequence->getNumEvents(); ++eventIndex)
        {
            const auto* event = sequence->getEventPointer(eventIndex);
            if (event == nullptr) continue;
            const auto& message = event->message;
            if (message.isNoteOn()) ++noteOns;
            else if (message.isNoteOff()) ++noteOffs;
            else if (message.isController()) ++controllers;
            else if (message.isProgramChange()) ++programChanges;
            if (message.getChannel() > 0)
                maximumChannel = juce::jmax(maximumChannel, message.getChannel());
        }
    }

    finding.methodology = "Parsed locally with JUCE Standard MIDI File reader; tracks="
        + juce::String(midi.getNumTracks()) + ", note-ons=" + juce::String(noteOns)
        + ", note-offs=" + juce::String(noteOffs) + ", controller events="
        + juce::String(controllers) + ", program changes=" + juce::String(programChanges)
        + ", highest channel=" + juce::String(maximumChannel) + ".";
    finding.evidenceNeeded = "Source file: " + file.getFileName()
        + "; bytes=" + juce::String(static_cast<juce::int64>(file.getSize()))
        + ". Counts are structural observations, not genre or performance interpretations.";
    finding.limitation = "Local MIDI structure was inspected. No PDF, audio transcription, "
        "tempo inference, key inference or external-source verification was performed.";
    return finding;
}

juce::String Boss3ResearchEngine::handleCommand(const OfficeMessage& command)
{
    if (command.payload.startsWithIgnoreCase("INGEST_MIDI:"))
    {
        const auto path = command.payload.substring(12).trim();
        const auto finding = inspectMidiFile(juce::File(path));
        juce::String result;
        result << "BOSS-3 LOCAL MIDI INTAKE\\n"
               << "Source: " << finding.question << "\\n"
               << "Parser result: " << finding.methodology << "\\n"
               << "Provenance: " << finding.evidenceNeeded << "\\n"
               << "Limitations: " << finding.limitation;
        return result;
    }
    const auto finding = prepareResearch(command.payload);
    juce::String result;
    result << "BOSS-3 RESEARCH PLAN\n"
           << "Question: " << finding.question << "\n"
           << "Method: " << finding.methodology << "\n"
           << "Evidence required: " << finding.evidenceNeeded << "\n";
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "MUSIC VIDYA DATA REVIEWED\n" << knowledgeBase->contextFor(command.payload) << "\n";
    else
        result << "MUSIC VIDYA: unavailable; curriculum review not performed.\n";
    result << "Verification rule: label each statement VERIFIED, INFERENCE or OPEN; "
           << "never treat a plan as a finding.\n"
           << "Limitation: " << finding.limitation;
    return result;
}

juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& command) const
{
    return "Research protocol prepared: " + command.subject;
}
}
