#include "Boss3ResearchEngine.h"
#include "MusicVidyaKnowledgeBase.h"
#include "ResearchEvidenceLedger.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace mbp::office
{
namespace
{
constexpr juce::int64 maximumMidiBytes = 16 * 1024 * 1024;
constexpr juce::int64 maximumStreamedSourceBytes = 400LL * 1024 * 1024;
ResearchFinding rejected(const juce::String& name, const juce::String& why)
{
    return { "Inspect source: " + name, "Source rejected: " + why, "Provide a supported local source.", "No content was interpreted." };
}
juce::String pdfLiteralText(const juce::String& data)
{
    juce::String output;
    bool inString = false, escaped = false;
    juce::String current;
    for (int i = 0; i < data.length(); ++i)
    {
        const auto c = data[i];
        if (!inString) { if (c == '(') { inString = true; current.clear(); } continue; }
        if (escaped) { current += c; escaped = false; continue; }
        if (c == '\\') { escaped = true; continue; }
        if (c == ')') { if (current.trim().length() > 1) output << current.trim() << "\n"; inString = false; continue; }
        if (c >= 32 && c <= 126) current += c;
        if (current.length() > 4096) { current.clear(); inString = false; }
    }
    return output.substring(0, 256 * 1024);
}
}
Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge) noexcept
    : OfficeWorker(office, MemberId::Boss3Research), knowledgeBase(knowledge) {}
ResearchFinding Boss3ResearchEngine::prepareResearch(const juce::String& question)
{
    return { question.trim(),
        "1) Convert the request into testable claims. 2) Identify primary sources or experiments. 3) Compare alternatives. 4) Record source, date, method and confidence. 5) Separate VERIFIED evidence, INFERENCE and OPEN questions.",
        "Prefer primary documentation, standards, source code, measured results and dated first-hand records.",
        "This local module does not browse the web or execute experiments. A plan is not a verified finding." };
}
ResearchFinding Boss3ResearchEngine::inspectMidiFile(const juce::File& file)
{
    if (!file.existsAsFile() || !(file.hasFileExtension(".mid") || file.hasFileExtension(".midi")))
        return rejected(file.getFileName(), "expected .mid or .midi");
    if (file.getSize() <= 0 || file.getSize() > maximumMidiBytes)
        return rejected(file.getFileName(), "file must be between 1 byte and 16 MiB");
    juce::FileInputStream input(file); juce::MidiFile midi;
    if (!input.openedOk() || !midi.readFrom(input) || midi.getNumTracks() <= 0)
        return rejected(file.getFileName(), "invalid Standard MIDI File");
    int noteOns=0, noteOffs=0, controllers=0, programs=0;
    std::array<int, 12> pitchClasses {};
    std::vector<double> noteOnTicks;
    int lowestPitch = 128, highestPitch = -1;
    for (int t=0;t<midi.getNumTracks();++t) if (auto* seq=midi.getTrack(t))
        for (int e=0;e<seq->getNumEvents();++e) if (auto* event=seq->getEventPointer(e))
        {
            const auto& m=event->message;
            if (m.isNoteOn())
            {
                ++noteOns;
                noteOnTicks.push_back(m.getTimeStamp());
                const int pitch = m.getNoteNumber();
                ++pitchClasses[static_cast<size_t>(pitch % 12)];
                lowestPitch = juce::jmin(lowestPitch, pitch);
                highestPitch = juce::jmax(highestPitch, pitch);
            }
            else if (m.isNoteOff()) ++noteOffs;
            else if (m.isController()) ++controllers;
            else if (m.isProgramChange()) ++programs;
        }

    static const std::array<const char*, 12> pitchNames {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    juce::String pitchProfile;
    int dominantPitchClass = -1, dominantCount = 0;
    for (int pitchClass = 0; pitchClass < 12; ++pitchClass)
    {
        if (pitchClasses[static_cast<size_t>(pitchClass)] > 0)
        {
            if (pitchProfile.isNotEmpty()) pitchProfile << ", ";
            pitchProfile << pitchNames[static_cast<size_t>(pitchClass)] << "="
                         << pitchClasses[static_cast<size_t>(pitchClass)];
        }
        if (pitchClasses[static_cast<size_t>(pitchClass)] > dominantCount)
        {
            dominantCount = pitchClasses[static_cast<size_t>(pitchClass)];
            dominantPitchClass = pitchClass;
        }
    }
    juce::String rhythmProfile = "unavailable (SMPTE timing or fewer than two note onsets)";
    if (midi.getTimeFormat() > 0 && noteOnTicks.size() > 1)
    {
        std::sort(noteOnTicks.begin(), noteOnTicks.end());
        std::array<int, 129> intervalCounts {};
        for (size_t i = 1; i < noteOnTicks.size(); ++i)
        {
            const double intervalBeats = (noteOnTicks[i] - noteOnTicks[i - 1])
                / static_cast<double>(midi.getTimeFormat());
            const int sixteenthUnits = juce::roundToInt(intervalBeats * 16.0);
            if (sixteenthUnits >= 1 && sixteenthUnits < static_cast<int>(intervalCounts.size()))
                ++intervalCounts[static_cast<size_t>(sixteenthUnits)];
        }
        int mostCommonUnits = 0, mostCommonCount = 0;
        for (int units = 1; units < static_cast<int>(intervalCounts.size()); ++units)
            if (intervalCounts[static_cast<size_t>(units)] > mostCommonCount)
            {
                mostCommonUnits = units;
                mostCommonCount = intervalCounts[static_cast<size_t>(units)];
            }
        if (mostCommonCount > 0)
            rhythmProfile = "most common inter-onset interval="
                + juce::String(mostCommonUnits / 16.0, 3) + " beats ("
                + juce::String(mostCommonCount) + " occurrences); grid resolution=1/16 beat";
        else
            rhythmProfile = "onset intervals did not fit the bounded 1/16-beat grid";
    }
    const auto pitchRange = noteOns > 0
        ? juce::String(lowestPitch) + "–" + juce::String(highestPitch)
        : juce::String("no note events");
    const auto dominantPitch = dominantPitchClass >= 0
        ? juce::String(pitchNames[static_cast<size_t>(dominantPitchClass)])
        : juce::String("undetermined");
    return { "Inspect MIDI: " + file.getFileName(),
        "Parsed tracks=" + juce::String(midi.getNumTracks()) + ", note-ons=" + juce::String(noteOns)
        + ", note-offs=" + juce::String(noteOffs) + ", controllers=" + juce::String(controllers)
        + ", program changes=" + juce::String(programs)
        + "\nPitch range (MIDI note numbers)=" + pitchRange
        + "\nPitch-class distribution=" + (pitchProfile.isNotEmpty() ? pitchProfile : juce::String("none"))
        + "\nMost frequent pitch class=" + dominantPitch + " (" + juce::String(dominantCount) + " note-ons)"
        + "\nRhythm profile=" + rhythmProfile,
        "Local source: " + file.getFullPathName() + "; " + juce::String(file.getSize()) + " bytes.",
        "Pitch and onset statistics are descriptive only. A dominant pitch class is not a detected key or raga; an onset interval is not a tala or tempo estimate, and stylistic identity is not inferred." };
}
ResearchFinding Boss3ResearchEngine::ingestTextFile(const juce::File& file)
{
    if (!file.existsAsFile() || file.getSize() <= 0 || file.getSize() > 2 * 1024 * 1024)
        return rejected(file.getFileName(), "text input must be 1 byte to 2 MiB");
    const auto ext=file.getFileExtension().toLowerCase();
    if (ext!=".txt" && ext!=".md" && ext!=".csv" && ext!=".json" && ext!=".xml" && ext!=".yaml" && ext!=".yml")
        return rejected(file.getFileName(), "unsupported text extension");
    const auto content=file.loadFileAsString();
    if (content.isEmpty()) return rejected(file.getFileName(), "empty or unreadable text");
    int lineCount = 1;
    for (int i = 0; i < content.length(); ++i) if (content[i] == '\n') ++lineCount;
    return { "Ingest text: " + file.getFileName(),
        "Read " + juce::String(content.length()) + " characters; lines=" + juce::String(lineCount)
        + "; preview:\n" + content.substring(0, 12000),
        "Source: " + file.getFullPathName() + "; preserve source text for later BOSS-2 review.",
        "Text is extracted verbatim; musical interpretation and factual verification are not automatic." };
}
ResearchFinding Boss3ResearchEngine::inspectPdfFile(const juce::File& file)
{
    if (!file.existsAsFile() || !file.hasFileExtension(".pdf")
        || file.getSize() < 8 || file.getSize() > maximumStreamedSourceBytes)
        return rejected(file.getFileName(), "PDF must be 8 bytes to 400 MiB");

    // Validate the signature with a tiny read. Large PDFs are never copied into
    // RAM: Poppler/Tesseract receives the original path and processes it locally.
    juce::FileInputStream input(file);
    char signature[5] {};
    if (!input.openedOk() || input.read(signature, 5) != 5
        || std::memcmp(signature, "%PDF-", 5) != 0)
        return rejected(file.getFileName(), "PDF signature is invalid");

    if (file.getSize() > maximumMidiBytes)
        return { "Inspect PDF: " + file.getFileName(),
                 "Large PDF accepted for bounded, local streaming extraction. Raw in-memory literal scanning was skipped.",
                 "Source: " + file.getFullPathName() + "; bytes=" + juce::String(file.getSize())
                     + "; maximum=" + juce::String(maximumStreamedSourceBytes),
                 "Text/OCR extraction requires the configured local Poppler/Tesseract provider; no full-file memory copy is made." };

    juce::MemoryBlock raw;
    if (!file.loadFileAsData(raw))
        return rejected(file.getFileName(), "PDF could not be read");
    const auto bytes=juce::String::fromUTF8(static_cast<const char*>(raw.getData()), static_cast<int>(raw.getSize()));
    const auto extracted=pdfLiteralText(bytes);
    if (extracted.isEmpty())
        return { "Inspect PDF: " + file.getFileName(), "PDF container recognized; no readable uncompressed literal text found.",
                 "Use a text-extractable PDF or provide a companion .txt file.",
                 "Compressed object streams, scanned pages/OCR, encrypted PDFs and font-encoded glyph maps are not decoded." };
    return { "Inspect PDF: " + file.getFileName(), "Extracted literal text fragments:\n" + extracted,
             "Source: " + file.getFullPathName() + "; bytes=" + juce::String(file.getSize()),
             "Best-effort extraction only; compressed streams, OCR, encrypted PDFs and font mapping are unsupported." };
}
ResearchFinding Boss3ResearchEngine::inspectAudioLecture(const juce::File& file)
{
    if (!file.existsAsFile() || file.getSize() <= 0 || file.getSize() > maximumStreamedSourceBytes)
        return rejected(file.getFileName(), "audio must be 1 byte to 400 MiB");
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader) return rejected(file.getFileName(), "unsupported or invalid audio format");
    const auto sidecar=file.getSiblingFile(file.getFileNameWithoutExtension()+".txt");
    juce::String transcript;
    if (sidecar.existsAsFile() && sidecar.getSize() <= 2 * 1024 * 1024)
        transcript=sidecar.loadFileAsString();
    const auto duration=reader->sampleRate > 0.0 ? reader->lengthInSamples / reader->sampleRate : 0.0;
    return { "Inspect audio lecture: " + file.getFileName(),
        "Audio metadata: " + juce::String(reader->numChannels) + " channels, "
        + juce::String(reader->sampleRate,1) + " Hz, duration " + juce::String(duration,1) + " s. "
        + (transcript.isNotEmpty() ? "Companion transcript:\n"+transcript.substring(0,12000) : "No companion transcript found."),
        "Audio source: " + file.getFullPathName() + (transcript.isNotEmpty() ? "; transcript: "+sidecar.getFileName() : ""),
        "Audio is not speech-transcribed or semantically analysed. Provide a same-name .txt transcript for language/content review." };
}
juce::String Boss3ResearchEngine::handleCommand(const OfficeMessage& command)
{
    const auto request = command.payload.trim();
    ResearchFinding finding;
    juce::File sourceFile;
    juce::String sourceType, extractionMethod;
    if (request.startsWithIgnoreCase("INGEST_MIDI:"))
    {
        sourceFile = juce::File(request.substring(12).trim()); sourceType = "MIDI";
        extractionMethod = "JUCE Standard MIDI File structural inspection"; finding = inspectMidiFile(sourceFile);
    }
    else if (request.startsWithIgnoreCase("INGEST_TEXT:"))
    {
        sourceFile = juce::File(request.substring(12).trim()); sourceType = "TEXT";
        extractionMethod = "UTF-8 text extraction"; finding = ingestTextFile(sourceFile);
    }
    else if (request.startsWithIgnoreCase("INGEST_PDF:"))
    {
        sourceFile = juce::File(request.substring(11).trim()); sourceType = "PDF";
        extractionMethod = "Best-effort PDF literal text extraction"; finding = inspectPdfFile(sourceFile);
        if (extractionProvider)
        {
            juce::String extracted, provider;
            if (extractionProvider->extractPdfText(sourceFile, extracted, provider) && extracted.isNotEmpty())
            {
                finding.methodology << "\nProvider OCR (" << provider << "):\n" << extracted.substring(0, 24000);
                finding.limitation = "OCR supplied by provider; verify page references and language accuracy.";
                extractionMethod = "PDF OCR provider: " + provider;
            }
            else
                finding.limitation << "\nConfigured local PDF extraction provider did not return usable text.";
        }
    }
    else if (request.startsWithIgnoreCase("INGEST_AUDIO:"))
    {
        sourceFile = juce::File(request.substring(13).trim()); sourceType = "AUDIO";
        extractionMethod = "Audio metadata inspection; no speech transcription backend configured";
        finding = inspectAudioLecture(sourceFile);
        if (extractionProvider)
        {
            juce::String transcript, language, provider;
            if (extractionProvider->transcribeAudio(sourceFile, transcript, language, provider) && transcript.isNotEmpty())
            {
                finding.methodology << "\nASR transcript (" << language << ", " << provider << "):\n" << transcript.substring(0, 24000);
                finding.limitation = "Transcription supplied by provider; verify names, lyrics and specialist terms.";
                extractionMethod = "Audio speech-to-text provider: " + provider + " (" + language + ")";
            }
            else
                finding.limitation << "\nConfigured local audio transcription provider did not return a usable transcript.";
        }
    }
    else finding = prepareResearch(request);

    juce::String result;
    result << "BOSS-3 RESEARCH INTAKE\nQuestion: " << finding.question << "\nMethod: " << finding.methodology
           << "\nProvenance: " << finding.evidenceNeeded << "\nLimitations: " << finding.limitation;
    if (knowledgeBase != nullptr && knowledgeBase->isReady())
        result << "\nMUSIC VIDYA DATA REVIEWED\n" << knowledgeBase->contextFor(request);
    if (evidenceLedger != nullptr && sourceFile.existsAsFile() && sourceType.isNotEmpty()
        && !finding.methodology.startsWith("Source rejected:"))
    {
        ResearchEvidenceRecord record;
        if (evidenceLedger->recordSource(sourceFile, sourceType, extractionMethod, finding.methodology, finding.limitation, &record))
            result << "\nEVIDENCE_LEDGER_ID: " << record.evidenceId;
        else result << "\nEVIDENCE_LEDGER: source could not be recorded.";
    }
    result << "\nVerification: BOSS-2 review required; never promote an unverified extraction to VERIFIED.";
    return result;
}
juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& command) const
{
    return "Research intake result: " + command.subject;
}
}
