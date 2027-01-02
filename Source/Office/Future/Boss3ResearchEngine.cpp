#include "Boss3ResearchEngine.h"
#include "Boss2MusicRuleEngine.h"
#include "MusicVidyaKnowledgeBase.h"
#include "OfficeAdvancedServices.h"
#include "ResearchEvidenceLedger.h"
#include <cstdlib>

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

Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge,
                                         ResearchEvidenceLedger* ledger) noexcept
    : OfficeWorker(office, MemberId::Boss3Research), knowledgeBase(knowledge), evidenceLedger(ledger) {}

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
        operation = "MIDI / PRO VIDYA music analysis";
        const auto source = juce::File(fields[1].trim());
        juce::FileInputStream stream(source);
        juce::MidiFile midi;
        if (source.existsAsFile() && source.getSize() > 0 && source.getSize() <= 64 * 1024 * 1024
            && stream.openedOk() && midi.readFrom(stream))
        {
            int totalNotes = 0, melodicNotes = 0, percussionNotes = 0;
            int minimumNote = 127, maximumNote = 0;
            juce::String details;
            std::vector<MusicNoteEvent> melody, percussion;
            const int ticksPerQuarter = midi.getTimeFormat();
            for (int track = 0; track < midi.getNumTracks(); ++track)
            {
                const auto* sequence = midi.getTrack(track);
                int trackNotes = 0, trackMin = 127, trackMax = 0;
                for (int event = 0; event < sequence->getNumEvents(); ++event)
                {
                    const auto& message = sequence->getEventPointer(event)->message;
                    if (!message.isNoteOn()) continue;
                    ++totalNotes; ++trackNotes;
                    trackMin = juce::jmin(trackMin, message.getNoteNumber());
                    trackMax = juce::jmax(trackMax, message.getNoteNumber());
                    minimumNote = juce::jmin(minimumNote, message.getNoteNumber());
                    maximumNote = juce::jmax(maximumNote, message.getNoteNumber());
                    if (ticksPerQuarter > 0)
                    {
                        const double beat = message.getTimeStamp() / static_cast<double>(ticksPerQuarter);
                        MusicNoteEvent note { message.getNoteNumber(), beat, 0.25, message.getVelocity() };
                        if (message.getChannel() == 10) { percussion.push_back(note); ++percussionNotes; }
                        else { melody.push_back(note); ++melodicNotes; }
                    }
                }
                details << "\nTrack " << (track + 1) << ": " << trackNotes << " note-ons";
                if (trackNotes > 0) details << ", MIDI range " << trackMin << "–" << trackMax;
            }
            report = "Source: " + source.getFileName() + "\nTracks: " + juce::String(midi.getNumTracks())
                + "\nTotal note-ons: " + juce::String(totalNotes) + details;
            executed = totalNotes > 0;
            if (totalNotes > 0)
                report << "\nOverall MIDI range: " << minimumNote << "–" << maximumNote;
            if (ticksPerQuarter > 0)
            {
                report << "\nMelodic note-ons: " << melodicNotes
                       << "\nChannel-10 percussion note-ons: " << percussionNotes;
                Boss2MusicRuleEngine recognizer;
                if (fields.size() >= 3)
                {
                    auto tonicText = fields[2].trim();
                    if (tonicText.contains("=")) tonicText = tonicText.fromFirstOccurrenceOf("=", false, false);
                    const int tonic = tonicText.containsOnly("0123456789")
                        ? tonicText.getIntValue() : -1;
                    if (tonic >= 0 && tonic <= 11 && melodicNotes >= 12)
                    {
                        const auto scale = recognizer.recognizeRagaScaleCandidate(melody, tonic);
                        const auto grammar = recognizer.recognizeRagaGrammar(melody, tonic);
                        report << "\n\nPRO VIDYA RAGA / SWARA ANALYSIS (tonic pitch class " << tonic << ")"
                               << "\nScale candidate: " << (scale.candidateAvailable ? scale.candidateName : "UNCLASSIFIED")
                               << " • confidence " << juce::String(scale.confidence * 100.0, 1) << "%"
                               << "\nGrammar candidate: " << (grammar.candidateAvailable ? grammar.candidateName : "UNCLASSIFIED")
                               << " • confidence " << juce::String(grammar.confidence * 100.0, 1) << "%"
                               << "\nAroha " << juce::String(grammar.arohaCoverage * 100.0, 1)
                               << "% • Avaroha " << juce::String(grammar.avarohaCoverage * 100.0, 1)
                               << "% • Pakad " << juce::String(grammar.pakadMatch * 100.0, 1) << "%"
                               << "\nRaga limitation: " << grammar.limitation;
                    }
                    else report << "\nRaga analysis skipped: supply tonic pitch class 0..11 and at least 12 melodic note-ons.";
                }
                else report << "\nRaga analysis not attempted: supply an explicit tonic pitch class with MIDI|file.mid|TONIC=0.";
                if (!percussion.empty())
                {
                    const auto tala = recognizer.recognizeTalaFromPercussion(percussion);
                    const auto layakari = recognizer.recognizeLayakari(percussion);
                    report << "\n\nPRO VIDYA TALA / LAYAKARI ANALYSIS"
                           << "\nTala candidate: " << (tala.recognized ? tala.talaName : "UNCLASSIFIED")
                           << " • " << tala.matras << " matras • confidence "
                           << juce::String(tala.confidence * 100.0, 1) << "%"
                           << "\nVibhag starts (zero-based): ";
                    for (int i = 0; i < tala.vibhagStarts.size(); ++i)
                        report << (i == 0 ? "" : ", ") << tala.vibhagStarts[i];
                    report << "\nTaali (zero-based): ";
                    for (int i = 0; i < tala.taaliMatras.size(); ++i)
                        report << (i == 0 ? "" : ", ") << tala.taaliMatras[i];
                    report << "\nKhali (zero-based): " << tala.khaliMatra
                           << "\nLayakari: " << (layakari.recognized
                                ? (layakari.kind == LayakariKind::Barabar ? "Barabar"
                                   : layakari.kind == LayakariKind::Dugun ? "Dugun"
                                   : layakari.kind == LayakariKind::Tigun ? "Tigun" : "Chaugun")
                                : "UNCLASSIFIED")
                           << " • " << juce::String(layakari.confidence * 100.0, 1) << "%"
                           << "\nRhythm limitation: " << tala.limitation << " " << layakari.limitation;
                }
                else report << "\nTala/layakari analysis skipped: no channel-10 percussion events were found.";
                report << "\nEvidence reference: NCERT Fine Arts, Raga and Tala (2026-27), https://ncert.nic.in/textbook/pdf/iemr108.pdf"
                       << "\nEvidence boundary: deterministic MIDI candidate analysis; not an audio transcription or expert-verified tradition identification.";
            }
            else report << "\nRhythmic/melodic recognition skipped: this MIDI file uses SMPTE timing rather than ticks-per-quarter.";
            if (!executed) report << "\nNo note-on events found.";
        }
        else report = "Could not parse MIDI file (valid MIDI required, maximum 64 MB).";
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
    {
        if (executed && evidenceLedger != nullptr && fields.size() >= 2)
        {
            const juce::File evidenceSource(fields[1].trim());
            ResearchEvidenceRecord evidence;
            const auto extractionMethod = "BOSS-3 local operation: " + operation;
            const auto limitations = "Original source path: " + evidenceSource.getFullPathName()
                + ". Captured output is a local extraction or analysis report; it does not independently validate musical claims.";
            if (evidenceLedger->recordSource(evidenceSource, operation, extractionMethod,
                                             report, limitations, &evidence))
                report << "\nEvidence ledger record: " << evidence.evidenceId
                       << " (SHA-256 " << evidence.sha256 << ").";
            else
                report << "\nEvidence ledger capture skipped: original source must be readable and no larger than 64 MiB, and ledger storage must be available.";
        }
        return "BOSS-3 " + operation + (executed ? " succeeded: " : " failed: ") + report;
    }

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
