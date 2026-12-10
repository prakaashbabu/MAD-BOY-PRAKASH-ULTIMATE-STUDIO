#include "Boss3ResearchEngine.h"
#include "MusicVidyaKnowledgeBase.h"
#include "OfficeAdvancedServices.h"
#include <cstdlib>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>
#include <utility>

namespace mbp::office
{
namespace
{
bool executableOnPath(const juce::StringArray& names)
{
    const auto* rawPath = std::getenv("PATH");
    if (rawPath == nullptr || *rawPath == 0)
        return false;
#if JUCE_WINDOWS
    constexpr auto separator = ";";
#else
    constexpr auto separator = ":";
#endif
    juce::StringArray folders;
    folders.addTokens(juce::String(rawPath), separator, {});
    for (const auto& folder : folders)
        for (const auto& name : names)
            if (juce::File(folder).getChildFile(name).existsAsFile())
                return true;
    return false;
}
}

juce::String ResearchToolchainStatus::summary() const
{
    return juce::String("Local ingestion tools — Poppler pdftotext: ")
        + (popplerPdfText ? "available" : "missing")
        + "; Tesseract OCR: " + (tesseractOcr ? "available" : "missing")
        + "; whisper.cpp CLI: " + (whisperCpp ? "available" : "missing")
        + "; Pandoc document converter: " + (pandocDocument ? "available" : "missing") + ".";
}

ResearchToolchainStatus Boss3ResearchEngine::detectLocalToolchain()
{
    ResearchToolchainStatus status;
#if JUCE_WINDOWS
    const juce::StringArray popplerNames { "pdftotext.exe" };
    const juce::StringArray tesseractNames { "tesseract.exe" };
    const juce::StringArray whisperNames { "whisper-cli.exe", "whisper-cpp.exe", "main.exe" };
    const juce::StringArray pandocNames { "pandoc.exe" };
#else
    const juce::StringArray popplerNames { "pdftotext" };
    const juce::StringArray tesseractNames { "tesseract" };
    const juce::StringArray whisperNames { "whisper-cli", "whisper-cpp", "main" };
    const juce::StringArray pandocNames { "pandoc" };
#endif
    status.popplerPdfText = executableOnPath(popplerNames);
    status.tesseractOcr = executableOnPath(tesseractNames);
    status.whisperCpp = executableOnPath(whisperNames);
    status.pandocDocument = executableOnPath(pandocNames);
    return status;
}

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

bool Boss3ResearchEngine::analyseMidiFile(const juce::File& source, juce::String& report)
{
    juce::FileInputStream stream(source);
    juce::MidiFile midi;
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > 64 * 1024 * 1024
        || !stream.openedOk() || !midi.readFrom(stream))
    {
        report = "Could not parse MIDI file (valid MIDI required, maximum 64 MB).";
        return false;
    }

    midi.convertTimestampTicksToSeconds();
    int totalNotes = 0;
    juce::String details;
    const juce::StringArray noteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    std::array<int, 12> pitchClasses {};
    std::array<int, 16> onsetGrid {};
    std::vector<std::pair<double, int>> noteTimeline;
    double tempoBpm = 120.0;
    bool tempoFound = false;
    for (int track = 0; track < midi.getNumTracks() && !tempoFound; ++track)
    {
        const auto* sequence = midi.getTrack(track);
        if (sequence == nullptr) continue;
        for (int event = 0; event < sequence->getNumEvents(); ++event)
        {
            const auto& message = sequence->getEventPointer(event)->message;
            if (message.isTempoMetaEvent())
            {
                const auto seconds = message.getTempoSecondsPerQuarterNote();
                if (std::isfinite(seconds) && seconds > 0.0)
                { tempoBpm = juce::jlimit(20.0, 300.0, 60.0 / seconds); tempoFound = true; break; }
            }
        }
    }
    for (int track = 0; track < midi.getNumTracks(); ++track)
    {
        const auto* sequence = midi.getTrack(track);
        if (sequence == nullptr) continue;
        int notes = 0, minNote = 127, maxNote = 0;
        for (int event = 0; event < sequence->getNumEvents(); ++event)
        {
            const auto* item = sequence->getEventPointer(event);
            if (item == nullptr || !item->message.isNoteOn()) continue;
            const int pitch = item->message.getNoteNumber();
            const double seconds = item->message.getTimeStamp();
            if (!std::isfinite(seconds) || seconds < 0.0) continue;
            ++notes; ++totalNotes;
            minNote = juce::jmin(minNote, pitch); maxNote = juce::jmax(maxNote, pitch);
            ++pitchClasses[static_cast<size_t>(pitch % 12)];
            const double beat = seconds * tempoBpm / 60.0;
            const int grid = juce::jlimit(0, 15, juce::roundToInt((beat - std::floor(beat)) * 16.0));
            ++onsetGrid[static_cast<size_t>(grid)];
            noteTimeline.emplace_back(seconds, pitch);
        }
        details << "\nTrack " << (track + 1) << ": " << notes << " note-ons";
        if (notes > 0) details << ", MIDI range " << minNote << "–" << maxNote;
    }
    juce::String pitchProfile, rhythmProfile, intervals;
    for (int i = 0; i < 12; ++i)
        if (pitchClasses[static_cast<size_t>(i)] > 0)
            pitchProfile << noteNames[i] << ":" << pitchClasses[static_cast<size_t>(i)] << " ";
    for (int i = 0; i < 16; ++i)
        if (onsetGrid[static_cast<size_t>(i)] > 0)
            rhythmProfile << i << "/16=" << onsetGrid[static_cast<size_t>(i)] << " ";
    std::stable_sort(noteTimeline.begin(), noteTimeline.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 1; i < noteTimeline.size() && i <= 24; ++i)
    {
        const int delta = noteTimeline[i].second - noteTimeline[i - 1].second;
        if (intervals.isNotEmpty()) intervals << ", ";
        intervals << (delta > 0 ? "+" : "") << delta;
    }
    report = "Source: " + source.getFileName()
        + "\nTracks: " + juce::String(midi.getNumTracks())
        + "\nTotal note-ons: " + juce::String(totalNotes)
        + "\nTempo metadata: " + (tempoFound ? juce::String(tempoBpm, 2) + " BPM" : "not present; 120 BPM used only as a timing reference")
        + details + "\nPitch-class counts (not a key estimate): " + (pitchProfile.isEmpty() ? "none" : pitchProfile)
        + "\n16-step onset-position counts (not a tala classification): " + (rhythmProfile.isEmpty() ? "none" : rhythmProfile)
        + "\nFirst melodic interval sequence (sequential note-ons, not voice-separated): " + (intervals.isEmpty() ? "none" : intervals)
        + "\nEvidence boundary: structural MIDI observations only; these profiles do not identify raga, scale, tala, style or instrument.";
    if (totalNotes == 0) report << "\nNo note-on events found.";
    return totalNotes > 0;
}

juce::String Boss3ResearchEngine::handleCommand(const OfficeMessage& command)
{
    juce::StringArray fields;
    fields.addTokens(command.payload, "|", {});
    juce::String operation;
    juce::String report;
    bool executed = false;
    if (fields.size() >= 2 && fields[0].equalsIgnoreCase("ANALYSE_AUDIO"))
    {
        operation = "Audio pitch/rhythm analysis";
        AudioAnalysisResult analysis;
        executed = OfficeAudioAnalyzer::analyseAudioFile(juce::File(fields[1]), analysis, report);
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("PDF"))
    {
        operation = "PDF text extraction";
        executed = Boss3IngestionService::extractPdfText(juce::File(fields[1]), juce::File(fields[2]), report);
        if (executed) report << "\nExtracted source text:\n" << juce::File(fields[2]).loadFileAsString().substring(0, 80000);
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("MIDI"))
    {
        operation = "MIDI structure analysis";
        executed = analyseMidiFile(juce::File(fields[1].trim()), report);
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("DOCUMENT"))
    {
        operation = "Document text extraction";
        const auto source = juce::File(fields[1].trim());
        const auto outputFile = juce::File(fields[2].trim());
#if JUCE_WINDOWS
        const juce::String tool = "pandoc.exe";
#else
        const juce::String tool = "pandoc";
#endif
        juce::ChildProcess process;
        if (source.existsAsFile() && process.start({ tool, source.getFullPathName(), "-t", "plain", "-o", outputFile.getFullPathName() })
            && process.waitForProcessToFinish(120000) && process.getExitCode() == 0 && outputFile.existsAsFile())
        { report = "Document converted with Pandoc: " + outputFile.getFullPathName() + "\nExtracted text:\n" + outputFile.loadFileAsString().substring(0, 80000); executed = true; }
        else report = "Pandoc extraction failed. Install Pandoc and verify the document format; content was not guessed.";
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("TEXT"))
    {
        operation = "Text material analysis";
        const auto source = juce::File(fields[1].trim());
        if (source.existsAsFile() && source.getSize() > 0 && source.getSize() <= 2 * 1024 * 1024)
        {
            const auto extracted = source.loadFileAsString();
            if (extracted.isNotEmpty())
            {
                report = "Source: " + source.getFileName() + "\n"
                    + "Bytes: " + juce::String(source.getSize()) + "\n"
                    + "Extracted UTF-8 text:\n" + extracted.substring(0, 80000)
                    + "\n\nEvidence boundary: source text was extracted locally; musical claims still require BOSS-2 review and corroboration.";
                executed = true;
            }
            else report = "Text file is empty or could not be decoded as UTF-8.";
        }
        else report = "Text source must exist and be between 1 byte and 2 MB.";
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("OCR"))
    {
        operation = "Image OCR";
        executed = Boss3IngestionService::runImageOcr(juce::File(fields[1]), juce::File(fields[2]), report);
        if (executed) report << "\nOCR text:\n" << juce::File(fields[2]).loadFileAsString().substring(0, 80000);
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("TRANSCRIBE"))
    {
        operation = "Audio transcription";
        executed = Boss3IngestionService::transcribeAudio(juce::File(fields[1]), juce::File(fields[2]), juce::File(fields[3]), report);
        if (executed) report << "\nTranscription:\n" << juce::File(fields[3]).loadFileAsString().substring(0, 80000);
    }
    if (operation.isNotEmpty())
        return "BOSS-3 " + operation + (executed ? " succeeded: " : " failed: ") + report;

    const auto finding = prepareResearch(command.payload);
    const auto tools = detectLocalToolchain();
    juce::String result;
    result << "BOSS-3 RESEARCH PLAN\n"
           << "Question: " << finding.question << "\n"
           << "Method: " << finding.methodology << "\n"
           << "Evidence required: " << finding.evidenceNeeded << "\n"
           << tools.summary() << "\n";
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "MUSIC VIDYA DATA REVIEWED\n" << knowledgeBase->contextFor(command.payload) << "\n";
    else
        result << "MUSIC VIDYA: unavailable; curriculum review not performed.\n";
    result << "Verification rule: label each statement VERIFIED, INFERENCE or OPEN; "
           << "never treat a plan as a finding.\n"
           << "Ingestion commands: PDF|input.pdf|output.txt, OCR|image|output.txt, "
           << "TRANSCRIBE|audio|whisper-model|output.txt and ANALYSE_AUDIO|audio-file. "
           << "These execute configured local tools on explicit requests; Poppler, Tesseract, whisper-cli "
           << "and a compatible Whisper model must be installed.\n"
           << "Limitation: " << finding.limitation;
    return result;
}

juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& command) const
{
    return "Research protocol prepared: " + command.subject;
}
}
