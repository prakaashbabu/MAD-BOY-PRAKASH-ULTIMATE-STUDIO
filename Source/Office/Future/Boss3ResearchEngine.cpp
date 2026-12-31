#include "Boss3ResearchEngine.h"
#include "MusicVidyaKnowledgeBase.h"
#include "OfficeAdvancedServices.h"
#include "Boss3AdvancedMusicIntelligence.h"
#include "Boss3IndianClassicalIntelligence.h"
#include "Boss3RegionalMusicIntelligence.h"
#include "Boss3DocumentLearningIntelligence.h"
#include "Boss3ModelIntelligenceManager.h"
#include "Boss3EvidenceConfidenceValidator.h"
#include "Boss3MusicKnowledgeMemory.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdlib>
#include <juce_cryptography/juce_cryptography.h>
#include <utility>
#include <vector>

namespace mbp::office
{
namespace
{
bool loadBoss3AudioWindow(const juce::File& file, juce::AudioBuffer<float>& audio, double& sampleRate, juce::String& report)
{
    if (!file.existsAsFile() || file.getSize() <= 0
        || file.getSize() > Boss3InputManager::maximumInputBytes)
    {
        report = "Audio file is missing, empty or exceeds the 400 MB BOSS-3 intake limit.";
        return false;
    }
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels == 0 || reader->numChannels > 8 || reader->lengthInSamples < 4096)
    { report = "Unsupported audio format, channel count or audio duration."; return false; }
    const auto count = (int) juce::jmin<juce::int64>(reader->lengthInSamples, (juce::int64)(reader->sampleRate * 60.0));
    audio.setSize((int)reader->numChannels, count);
    if (!reader->read(&audio, 0, count, 0, true, true)) { report = "Could not decode the audio analysis window."; return false; }
    sampleRate = reader->sampleRate; return true;
}


Boss3ProcessingJob makeStagedVerificationJob(const Boss3InputDescriptor& descriptor)
{
    Boss3ProcessingJob job;
    job.jobId = "verify-" + descriptor.inputId;
    job.segmentCount = descriptor.segments.size();
    job.memoryHeavy = false;
    job.checkpointFile = descriptor.manifestFile.getParentDirectory().getChildFile("verify-checkpoint.json");
    std::vector<std::pair<juce::File, juce::String>> segments;
    for (int i = 0; i < descriptor.segments.size(); ++i)
    {
        const auto& segment = descriptor.segments.getReference(i);
        segments.emplace_back(segment.file, segment.sha256);
    }
    job.processSegment = [segments](int index, juce::String& error)
    {
        if (index < 0 || index >= static_cast<int>(segments.size()))
        {
            error = "Verification worker received an out-of-range segment index.";
            return false;
        }
        const auto& segment = segments[static_cast<size_t>(index)];
        if (!segment.first.existsAsFile()
            || juce::SHA256(segment.first).toHexString() != segment.second)
        {
            error = "Staged segment SHA-256 mismatch at index " + juce::String(index) + ".";
            return false;
        }
        return true;
    };
    return job;
}

juce::File defaultBoss3Root()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio")
        .getChildFile("Office").getChildFile("BOSS-3");
}

juce::File findExecutableOnPath(const juce::StringArray& names)
{
    const auto* rawPath = std::getenv("PATH");
    if (rawPath == nullptr || *rawPath == 0)
        return {};
#if JUCE_WINDOWS
    constexpr auto separator = ";";
#else
    constexpr auto separator = ":";
#endif
    juce::StringArray folders;
    folders.addTokens(juce::String(rawPath), separator, {});
    for (const auto& folder : folders)
        for (const auto& name : names)
        {
            const auto candidate = juce::File(folder).getChildFile(name);
            if (candidate.existsAsFile())
                return candidate;
        }
    return {};
}

bool executableOnPath(const juce::StringArray& names)
{
    return findExecutableOnPath(names).existsAsFile();
}

bool runStagedImageOcr(const juce::File& source, const juce::File& output, const juce::String& language, juce::String& report)
{
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > Boss3InputManager::maximumInputBytes)
    { report = "Reassembled image is missing or outside the 400 MB intake limit."; return false; }
    if (output.existsAsFile()) { report = "Refusing to overwrite an existing OCR text file."; return false; }
#if JUCE_WINDOWS
    const auto tool = findExecutableOnPath({ "tesseract.exe" });
#else
    const auto tool = findExecutableOnPath({ "tesseract" });
#endif
    if (!tool.existsAsFile()) { report = "Tesseract OCR is unavailable on PATH."; return false; }
    if (language.trim().isEmpty() || language.length() > 64
        || language.containsAnyOf(" \\t\\r\\n/\\\\|")
        || language.startsWithChar('-'))
    { report = "OCR language must be a short Tesseract language code or code list (for example eng+hin)."; return false; }
    const auto outputBase = output.getFullPathName().upToLastOccurrenceOf(".txt", false, false);
    juce::ChildProcess process;
    const bool started = process.start({ tool.getFullPathName(), source.getFullPathName(), outputBase, "-l", language.trim() });
    const bool finished = started && process.waitForProcessToFinish(120000);
    if (started && !finished) process.kill();
    if (!finished || process.getExitCode() != 0 || !output.existsAsFile()
        || output.getSize() <= 0 || output.getSize() > 16 * 1024 * 1024)
    {
        if (output.existsAsFile()) output.deleteFile();
        report = !started ? "Tesseract OCR is unavailable; install it and the requested language data."
            : (!finished ? "Image OCR exceeded the 120-second time limit."
                         : "Tesseract failed or returned empty / oversized text.");
        return false;
    }
    report = "Tesseract OCR extracted " + juce::String(output.getSize())
        + " bytes using language data: " + language + ".";
    return true;
}

bool runStagedAudioTranscription(const juce::File& source, const juce::File& model,
                                 const juce::File& output, juce::String& report)
{
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > Boss3InputManager::maximumInputBytes)
    { report = "Reassembled audio is missing or outside the 400 MB intake limit."; return false; }
    if (!model.existsAsFile() || model.getSize() <= 0)
    { report = "A valid local whisper.cpp model file is required; no transcription was attempted."; return false; }
    if (output.existsAsFile()) { report = "Refusing to overwrite an existing transcript file."; return false; }
#if JUCE_WINDOWS
    const auto tool = findExecutableOnPath({ "whisper-cli.exe", "whisper-cpp.exe", "main.exe" });
#else
    const auto tool = findExecutableOnPath({ "whisper-cli", "whisper-cpp", "main" });
#endif
    if (!tool.existsAsFile()) { report = "No supported whisper.cpp CLI executable was found on PATH."; return false; }
    const auto outputBase = output.getFullPathName().upToLastOccurrenceOf(".txt", false, false);
    juce::ChildProcess process;
    const bool started = process.start({ tool.getFullPathName(), "-m", model.getFullPathName(), "-f",
                                         source.getFullPathName(), "-otxt", "-of", outputBase });
    const bool finished = started && process.waitForProcessToFinish(600000);
    if (started && !finished) process.kill();
    if (!finished || process.getExitCode() != 0 || !output.existsAsFile()
        || output.getSize() <= 0 || output.getSize() > 16 * 1024 * 1024)
    {
        if (output.existsAsFile()) output.deleteFile();
        report = !started ? "whisper.cpp CLI is unavailable; install whisper-cli and a compatible local model."
            : (!finished ? "Audio transcription exceeded the 10-minute time limit."
                         : "whisper.cpp failed or returned empty / oversized transcript text.");
        return false;
    }
    report = "whisper.cpp extracted " + juce::String(output.getSize())
        + " bytes of transcript text using the supplied local model.";
    return true;
}

bool writeStagedLearningReview(const juce::File& extractedText, const juce::String& sourceName,
                               const juce::File& reportFile, juce::String& report)
{
    if (!extractedText.existsAsFile() || extractedText.getSize() <= 0
        || extractedText.getSize() > 16 * 1024 * 1024)
    { report = "Extracted text must exist and be between 1 byte and 16 MiB."; return false; }
    if (reportFile.existsAsFile())
    { report = "Refusing to overwrite an existing structured review report."; return false; }
    Boss3DocumentLearningResult result;
    const auto content = extractedText.loadFileAsString();
    if (content.trim().isEmpty())
    { report = "Extractor output is not readable non-empty UTF-8 text."; return false; }
    if (!Boss3DocumentLearningIntelligence::review(content, sourceName, result, report))
        return false;
    if (!Boss3DocumentLearningIntelligence::writeReport(result, reportFile, report))
        return false;
    report << "\nStructured glossary/script-count report: " << reportFile.getFullPathName();
    return true;
}


bool extractStagedDocumentText(const juce::File& source, const juce::File& destination,
                               bool isPdf, juce::String& report);

bool submitOrResumeProcessingJob(Boss3ProcessingEngine& engine,
                                   const Boss3ProcessingJob& job,
                                   juce::String& error)
{
    // Reuse a durable checkpoint after restart; otherwise create a fresh job.
    return job.checkpointFile.existsAsFile()
        ? engine.resume(job, error)
        : engine.submit(job, error);
}

Boss3ProcessingJob makeAudioAnalysisReportJob(const juce::String& jobId,
                                               const juce::File& audioFile,
                                               const juce::File& reportFile,
                                               std::function<bool(juce::String&)> analyse)
{
    Boss3ProcessingJob job;
    job.jobId = jobId;
    job.segmentCount = 1;
    job.memoryHeavy = true;
    job.checkpointFile = reportFile.getSiblingFile(jobId + ".checkpoint.json");
    job.processSegment = [audioFile, reportFile, analyse = std::move(analyse)](int, juce::String& error)
    {
        if (!audioFile.existsAsFile() || audioFile.getSize() <= 0)
        {
            error = "Audio source is missing or empty.";
            return false;
        }
        if (audioFile.getSize() > Boss3InputManager::maximumInputBytes)
        {
            error = "Audio analysis input exceeds the 400 MB BOSS-3 intake limit.";
            return false;
        }
        if (reportFile.getFullPathName().trim().isEmpty())
        {
            error = "Audio analysis requires a non-empty report path.";
            return false;
        }
        if (audioFile.getFullPathName() == reportFile.getFullPathName())
        {
            error = "Audio analysis report must not overwrite its source audio.";
            return false;
        }
        if (reportFile.exists())
        {
            error = "Refusing to overwrite an existing audio analysis report.";
            return false;
        }
        juce::String contents;
        if (!analyse(contents))
        {
            error = contents.isNotEmpty() ? contents : "Audio analysis did not produce a report.";
            return false;
        }
        if (!reportFile.getParentDirectory().createDirectory())
        {
            error = "Could not create the audio analysis report directory.";
            return false;
        }
        auto stream = reportFile.createOutputStream();
        if (stream == nullptr || !stream->openedOk())
        {
            error = "Could not create the audio analysis report file.";
            return false;
        }
        stream->writeText(contents, false, false, nullptr);
        stream->flush();
        if (!stream->getStatus().wasOk())
        {
            error = "Could not finish writing the audio analysis report.";
            return false;
        }
        return true;
    };
    return job;
}

Boss3ProcessingJob makeStagedDocumentExtractionJob(Boss3InputManager& intake,
                                                    const Boss3InputDescriptor& descriptor,
                                                    const juce::File& reportFile)
{
    Boss3ProcessingJob job;
    job.jobId = "extract-" + descriptor.inputId;
    job.segmentCount = 1;
    job.memoryHeavy = true;
    job.checkpointFile = descriptor.manifestFile.getParentDirectory()
        .getChildFile(job.jobId + ".checkpoint.json");
    const auto inputId = descriptor.inputId;
    const auto sourceName = descriptor.sourceName;
    auto* inputManager = &intake;
    job.processSegment = [inputManager, inputId, sourceName, reportFile](int, juce::String& error)
    {
        if (reportFile.existsAsFile())
        {
            error = "Refusing to overwrite an existing document review report.";
            return false;
        }
        Boss3InputDescriptor current;
        if (!inputManager->loadStagedDescriptor(inputId, current, error))
            return false;
        const bool isPdf = current.kind == Boss3InputKind::Pdf;
        const bool isDocx = current.kind == Boss3InputKind::Document && current.extension == "docx";
        if (!isPdf && !isDocx)
        {
            error = "Document extraction accepts staged PDF and DOCX files only.";
            return false;
        }
        juce::File source;
        if (!inputManager->reassembleStagedInput(inputId, source, error))
            return false;
        const auto extracted = source.getSiblingFile(source.getFileNameWithoutExtension() + ".extracted.txt");
        juce::String extraction;
        if (!extractStagedDocumentText(source, extracted, isPdf, extraction))
        {
            error = extraction;
            return false;
        }
        Boss3DocumentLearningResult result;
        if (!Boss3DocumentLearningIntelligence::review(extracted.loadFileAsString(), sourceName, result, error))
            return false;
        if (!Boss3DocumentLearningIntelligence::writeReport(result, reportFile, error))
            return false;
        return true;
    };
    return job;
}

Boss3ProcessingJob makeStagedImageOcrJob(Boss3InputManager& intake,
                                         const Boss3InputDescriptor& descriptor,
                                         const juce::File& reportFile,
                                         const juce::String& language)
{
    Boss3ProcessingJob job;
    job.jobId = "ocr-" + descriptor.inputId;
    job.segmentCount = 1;
    job.memoryHeavy = true;
    job.checkpointFile = descriptor.manifestFile.getParentDirectory()
        .getChildFile(job.jobId + ".checkpoint.json");
    const auto inputId = descriptor.inputId;
    const auto sourceName = descriptor.sourceName;
    auto* inputManager = &intake;
    job.processSegment = [inputManager, inputId, sourceName, reportFile, language](int, juce::String& error)
    {
        if (reportFile.existsAsFile())
        {
            error = "Refusing to overwrite an existing OCR review report.";
            return false;
        }
        Boss3InputDescriptor current;
        if (!inputManager->loadStagedDescriptor(inputId, current, error))
            return false;
        if (current.kind != Boss3InputKind::Image)
        {
            error = "OCR accepts staged image inputs only.";
            return false;
        }
        juce::File source;
        if (!inputManager->reassembleStagedInput(inputId, source, error))
            return false;
        const auto output = source.getSiblingFile(source.getFileNameWithoutExtension() + ".ocr.txt");
        juce::String extraction;
        if (!runStagedImageOcr(source, output, language, extraction))
        {
            error = extraction;
            return false;
        }
        if (!writeStagedLearningReview(output, sourceName, reportFile, error))
            return false;
        return true;
    };
    return job;
}

Boss3ProcessingJob makeStagedAudioTranscriptionJob(Boss3InputManager& intake,
                                                    const Boss3InputDescriptor& descriptor,
                                                    const juce::File& model,
                                                    const juce::File& reportFile)
{
    Boss3ProcessingJob job;
    job.jobId = "transcribe-" + descriptor.inputId;
    job.segmentCount = 1;
    job.memoryHeavy = true;
    job.checkpointFile = descriptor.manifestFile.getParentDirectory()
        .getChildFile(job.jobId + ".checkpoint.json");
    const auto inputId = descriptor.inputId;
    const auto sourceName = descriptor.sourceName;
    auto* inputManager = &intake;
    job.processSegment = [inputManager, inputId, sourceName, model, reportFile](int, juce::String& error)
    {
        if (reportFile.existsAsFile())
        {
            error = "Refusing to overwrite an existing transcription review report.";
            return false;
        }
        Boss3InputDescriptor current;
        if (!inputManager->loadStagedDescriptor(inputId, current, error))
            return false;
        if (current.kind != Boss3InputKind::Audio)
        {
            error = "Transcription accepts staged audio inputs only.";
            return false;
        }
        juce::File source;
        if (!inputManager->reassembleStagedInput(inputId, source, error))
            return false;
        const auto output = source.getSiblingFile(source.getFileNameWithoutExtension() + ".transcript.txt");
        juce::String extraction;
        if (!runStagedAudioTranscription(source, model, output, extraction))
        {
            error = extraction;
            return false;
        }
        if (!writeStagedLearningReview(output, sourceName, reportFile, error))
            return false;
        return true;
    };
    return job;
}

bool extractStagedDocumentText(const juce::File& source, const juce::File& destination,
                               bool isPdf, juce::String& report)
{
    if (!source.existsAsFile() || source.getSize() <= 0
        || source.getSize() > Boss3InputManager::maximumInputBytes)
    {
        report = "Reassembled document is missing or outside the 400 MB intake limit.";
        return false;
    }
    if (destination.exists())
    {
        report = "Refusing to overwrite an existing extracted-text file.";
        return false;
    }
#if JUCE_WINDOWS
    const juce::String tool = isPdf ? "pdftotext.exe" : "pandoc.exe";
#else
    const juce::String tool = isPdf ? "pdftotext" : "pandoc";
#endif
    juce::ChildProcess process;
    const juce::StringArray arguments = isPdf
        ? juce::StringArray { tool, "-enc", "UTF-8", "-nopgbrk",
                              source.getFullPathName(), destination.getFullPathName() }
        : juce::StringArray { tool, source.getFullPathName(), "-t", "plain",
                              "-o", destination.getFullPathName() };
    const bool started = process.start(arguments);
    const bool finished = started && process.waitForProcessToFinish(120000);
    if (started && !finished)
        process.kill();
    if (!finished || process.getExitCode() != 0 || !destination.existsAsFile()
        || destination.getSize() <= 0 || destination.getSize() > 16 * 1024 * 1024)
    {
        if (destination.existsAsFile())
            destination.deleteFile();
        report = !started
            ? "Could not start the required local extractor. Install Poppler (PDF) or Pandoc (DOCX)."
            : (!finished ? "Local document extraction exceeded the 120-second time limit."
                         : "Extractor failed or produced empty text / output above the 16 MiB review limit.");
        return false;
    }
    const auto text = destination.loadFileAsString();
    if (text.trim().isEmpty())
    {
        destination.deleteFile();
        report = "Extractor output is not readable non-empty UTF-8 text.";
        return false;
    }
    report = juce::String(isPdf ? "Poppler pdftotext" : "Pandoc")
        + " extracted " + juce::String(destination.getSize()) + " bytes of UTF-8 text.";
    return true;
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
                                         juce::File dataRoot) noexcept
    : OfficeWorker(office, MemberId::Boss3Research), knowledgeBase(knowledge),
      boss3Core(dataRoot == juce::File() ? defaultBoss3Root() : dataRoot),
      inputManager(boss3Core.config().stagingDirectory), processingPipeline(boss3Core.speedController()),
      knowledgeMemory((dataRoot == juce::File() ? defaultBoss3Root() : dataRoot).getChildFile("Knowledge"))
{
    juce::String error;
    coreReady = boss3Core.initialise(error);
    if (coreReady)
    {
        // Settings may override the staging directory during core initialization.
        inputManager.setStagingRoot(boss3Core.config().stagingDirectory);
        inputReady = inputManager.initialise(error);
    }
    if (coreReady && inputReady)
        processingReady = processingPipeline.start(error);

    if (!coreReady || !inputReady || !processingReady)
    {
        coreInitialisationError = error.isNotEmpty() ? error : "Unknown BOSS-3 runtime initialisation failure.";
        juce::Logger::writeToLog("PRO VIDYA runtime initialisation failed: " + coreInitialisationError);
    }
}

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
    if (!coreReady && (fields.isEmpty() || !fields[0].equalsIgnoreCase("BOSS3_STATUS")))
    {
        operation = "Core unavailable";
        report = "PRO VIDYA commands are blocked because BOSS-3 core initialisation failed: " + coreInitialisationError;
        executed = false;
    }
    else if (fields.size() >= 1 && fields[0].equalsIgnoreCase("BOSS3_STATUS"))
    {
        operation = "Core status";
        report = coreReady ? boss3Core.statusSummary()
                           : "PRO VIDYA Core initialization FAILED: " + coreInitialisationError;
        executed = coreReady;
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("ANALYSE_AUDIO"))
    {
        operation = "Queued audio pitch/rhythm analysis";
        const auto audioFile = juce::File(fields[1].trim());
        const auto reportFile = juce::File(fields[2].trim());
        auto job = makeAudioAnalysisReportJob("audio-basic-" + reportFile.getFileNameWithoutExtension(),
            audioFile, reportFile, [audioFile](juce::String& output)
            {
                AudioAnalysisResult analysis;
                return OfficeAudioAnalyzer::analyseAudioFile(audioFile, analysis, output);
            });
        const auto jobId = job.jobId;
        executed = submitOrResumeProcessingJob(processingPipeline, job, report);
        if (executed)
            report = "Audio analysis queued on the bounded BOSS-3 worker pool. Job: " + jobId
                + "\nReport target: " + reportFile.getFullPathName()
                + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress.";
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("ADVANCED_AUDIO_ANALYSIS"))
    {
        operation = "Queued advanced harmony, motif and arrangement analysis";
        const auto audioFile = juce::File(fields[1].trim());
        const auto reportFile = juce::File(fields[2].trim());
        auto job = makeAudioAnalysisReportJob("audio-advanced-" + reportFile.getFileNameWithoutExtension(),
            audioFile, reportFile, [audioFile](juce::String& output)
            {
                juce::AudioBuffer<float> audio; double sampleRate = 0.0;
                if (!loadBoss3AudioWindow(audioFile, audio, sampleRate, output))
                    return false;
                const auto analysis = Boss3AdvancedMusicIntelligence::analyse(audio, sampleRate);
                output = analysis.summary();
                for (int i = 0; i < juce::jmin(8, analysis.harmony.size()); ++i)
                {
                    const auto& chord = analysis.harmony.getReference(i);
                    output << "\nChord " << chord.chordName << " at " << juce::String(chord.startSeconds, 1)
                           << "s (confidence " << juce::String(chord.confidence, 2) << ")";
                }
                for (int i = 0; i < juce::jmin(6, analysis.repeatedMotifs.size()); ++i)
                {
                    const auto& motif = analysis.repeatedMotifs.getReference(i);
                    output << "\nMotif " << motif.intervalFingerprint << " at " << juce::String(motif.startSeconds, 1) << "s";
                }
                for (int i = 0; i < juce::jmin(6, analysis.arrangement.size()); ++i)
                {
                    const auto& region = analysis.arrangement.getReference(i);
                    output << "\nRegion " << juce::String(region.startSeconds, 1) << "-" << juce::String(region.endSeconds, 1)
                           << "s: " << region.interpretation;
                }
                return true;
            });
        const auto jobId = job.jobId;
        executed = submitOrResumeProcessingJob(processingPipeline, job, report);
        if (executed)
            report = "Advanced audio analysis queued. Job: " + jobId + "\nReport target: "
                + reportFile.getFullPathName() + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress.";
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("REGIONAL_MUSIC_ANALYSIS"))
    {
        operation = "Queued Odia/Sambalpuri regional descriptor analysis";
        const auto audioFile = juce::File(fields[1].trim());
        const auto profilesFile = juce::File(fields[2].trim());
        const auto reportFile = juce::File(fields[3].trim());
        auto job = makeAudioAnalysisReportJob("audio-regional-" + reportFile.getFileNameWithoutExtension(),
            audioFile, reportFile, [audioFile, profilesFile](juce::String& output)
            {
                juce::AudioBuffer<float> audio; double sampleRate = 0.0;
                if (!loadBoss3AudioWindow(audioFile, audio, sampleRate, output))
                    return false;
                juce::Array<RegionalMusicProfile> profiles;
                if (profilesFile != juce::File())
                {
                    juce::String profileReport;
                    if (!Boss3RegionalMusicIntelligence::loadProfiles(profilesFile, profiles, profileReport))
                    {
                        output = profileReport;
                        return false;
                    }
                    output = profileReport + "\n";
                }
                const auto result = Boss3RegionalMusicIntelligence::analyseAudio(audio, sampleRate, profiles);
                output << "Duration: " << juce::String(result.audio.durationSeconds, 2)
                       << "s; RMS: " << juce::String(result.audio.rms, 4)
                       << "; spectral centroid: " << juce::String(result.audio.spectralCentroidHz, 1)
                       << " Hz; onset-rate proxy: " << juce::String(result.audio.onsetRatePerSecond, 2)
                       << "/s; low/mid/high spectral ratios: "
                       << juce::String(result.audio.lowBandEnergy, 2) << "/"
                       << juce::String(result.audio.midBandEnergy, 2) << "/"
                       << juce::String(result.audio.highBandEnergy, 2)
                       << "; rough pulse: " << juce::String(result.audio.estimatedTempoBpm, 1) << " BPM.";
                if (result.matches.isEmpty())
                    output << "\nNo eligible reviewed regional profile matched. No Odia/Sambalpuri style label was assigned.";
                for (int i = 0; i < juce::jmin(5, result.matches.size()); ++i)
                {
                    const auto& match = result.matches.getReference(i);
                    output << "\nCandidate " << match.tradition << " / " << match.styleName
                           << " (profile " << match.profileId << ", descriptor similarity "
                           << juce::String(match.confidence, 2) << ") (not a probability): " << match.evidence;
                }
                return true;
            });
        const auto jobId = job.jobId;
        executed = submitOrResumeProcessingJob(processingPipeline, job, report);
        if (executed)
            report = "Regional audio analysis queued. Job: " + jobId + "\nReport target: "
                + reportFile.getFullPathName() + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress.";
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("INDIAN_CLASSICAL_ANALYSIS"))
    {
        operation = "Queued Indian classical tonic/swara analysis";
        const auto audioFile = juce::File(fields[1].trim());
        const int tonicHint = fields[2].trim().getIntValue();
        const auto reportFile = juce::File(fields[3].trim());
        auto job = makeAudioAnalysisReportJob("audio-indian-classical-" + reportFile.getFileNameWithoutExtension(),
            audioFile, reportFile, [audioFile, tonicHint](juce::String& output)
            {
                juce::AudioBuffer<float> audio; double sampleRate = 0.0;
                if (!loadBoss3AudioWindow(audioFile, audio, sampleRate, output))
                    return false;
                juce::Array<IndianRagaProfile> reviewedRagaProfiles;
                juce::Array<IndianTalaProfile> reviewedTalaProfiles;
                const auto result = Boss3IndianClassicalIntelligence::analyse(
                    audio, sampleRate, tonicHint, reviewedRagaProfiles, reviewedTalaProfiles);
                output = result.summary();
                output << "\nSwara sequence: " << result.swaraSequence.joinIntoString(" ");
                output << "\nNamed raga/tala identification requires reviewed profiles; none were supplied by this command.";
                return true;
            });
        const auto jobId = job.jobId;
        executed = submitOrResumeProcessingJob(processingPipeline, job, report);
        if (executed)
            report = "Indian classical audio analysis queued. Job: " + jobId + "\nReport target: "
                + reportFile.getFullPathName() + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress.";
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("REASSEMBLE_STAGED_INPUT"))
    {
        operation = "Reassemble staged source";
        juce::File outputFile;
        executed = inputManager.reassembleStagedInput(fields[1], outputFile, report);
        if (executed)
            report = "Staged source reassembled and verified.\nOutput: " + outputFile.getFullPathName();
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("VERIFY_STAGED_INPUT"))
    {
        operation = "Staged input integrity verification";
        Boss3InputDescriptor descriptor;
        executed = inputManager.loadStagedDescriptor(fields[1], descriptor, report);
        if (executed)
        {
            auto job = makeStagedVerificationJob(descriptor);
            const auto jobId = job.jobId;
            executed = submitOrResumeProcessingJob(processingPipeline, job, report);
            if (executed)
                report = "Integrity verification queued. Job: " + jobId
                    + "\nSegments queued: " + juce::String(job.segmentCount)
                    + "\nEach segment will be SHA-256 checked by the bounded BOSS-3 worker pool.";
        }
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("RESUME_STAGED_VERIFY"))
    {
        operation = "Resume staged input integrity verification";
        Boss3InputDescriptor descriptor;
        executed = inputManager.loadStagedDescriptor(fields[1], descriptor, report);
        if (executed)
        {
            auto job = makeStagedVerificationJob(descriptor);
            const auto jobId = job.jobId;
            executed = processingPipeline.resume(job, report);
            if (executed)
                report = "Integrity verification resumed. Job: " + jobId
                    + "\nSegments: " + juce::String(job.segmentCount);
        }
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("PROCESS_STATUS"))
    {
        operation = "Processing job status";
        const auto state = processingPipeline.status(fields[1].trim());
        report = "Job: " + state.jobId
            + "\nSegments: " + juce::String(state.completedSegments) + "/" + juce::String(state.totalSegments)
            + "\nFailed segments: " + juce::String(state.failedSegments)
            + "\nComplete: " + juce::String(state.complete ? "yes" : "no")
            + (state.lastError.isNotEmpty() ? "\nLast error: " + state.lastError : juce::String());
        executed = state.lastError != "Unknown job ID.";
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("STAGE_INPUT"))
    {
        operation = "Universal input staging";
        Boss3InputDescriptor descriptor;
        executed = inputManager.stage(juce::File(fields[1].trim()), descriptor, report);
        if (executed)
        {
            report = "Input ID: " + descriptor.inputId
                + "\nType: " + Boss3InputManager::kindName(descriptor.kind)
                + "\nSource: " + descriptor.sourceName
                + "\nSize: " + juce::String(descriptor.byteSize) + " bytes"
                + "\nSHA-256: " + descriptor.sha256
                + "\nSegments: " + juce::String(descriptor.segments.size())
                + "\nManifest: " + descriptor.manifestFile.getFullPathName()
                + "\nStaging completed only; decoding and musical interpretation are separate steps.";
        }
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("ANALYSE_AUDIO"))
    {
        operation = "Audio pitch/rhythm analysis";
        AudioAnalysisResult analysis;
        executed = OfficeAudioAnalyzer::analyseAudioFile(juce::File(fields[1]), analysis, report);
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("ADVANCED_AUDIO_ANALYSIS"))
    {
        operation = "Advanced harmony, motif and arrangement analysis";
        juce::AudioBuffer<float> audio; double sampleRate = 0.0;
        executed = loadBoss3AudioWindow(juce::File(fields[1].trim()), audio, sampleRate, report);
        if (executed)
        {
            const auto analysis = Boss3AdvancedMusicIntelligence::analyse(audio, sampleRate);
            report = analysis.summary();
            for (int i = 0; i < juce::jmin(8, analysis.harmony.size()); ++i)
            {
                const auto& chord = analysis.harmony.getReference(i);
                report << "\nChord " << chord.chordName << " at " << juce::String(chord.startSeconds, 1)
                       << "s (confidence " << juce::String(chord.confidence, 2) << ")";
            }
            for (int i = 0; i < juce::jmin(6, analysis.repeatedMotifs.size()); ++i)
            {
                const auto& motif = analysis.repeatedMotifs.getReference(i);
                report << "\nMotif " << motif.intervalFingerprint << " at " << juce::String(motif.startSeconds, 1) << "s";
            }
            for (int i = 0; i < juce::jmin(6, analysis.arrangement.size()); ++i)
            {
                const auto& region = analysis.arrangement.getReference(i);
                report << "\nRegion " << juce::String(region.startSeconds, 1) << "-" << juce::String(region.endSeconds, 1)
                       << "s: " << region.interpretation;
            }
        }
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("REGIONAL_MUSIC_ANALYSIS"))
    {
        operation = "Odia/Sambalpuri regional music descriptor analysis";
        juce::AudioBuffer<float> audio; double sampleRate = 0.0;
        executed = loadBoss3AudioWindow(juce::File(fields[1].trim()), audio, sampleRate, report);
        if (executed)
        {
            juce::Array<RegionalMusicProfile> profiles;
            if (fields.size() >= 3 && fields[2].trim().isNotEmpty())
            {
                juce::String profileReport;
                Boss3RegionalMusicIntelligence::loadProfiles(juce::File(fields[2].trim()), profiles, profileReport);
                report = profileReport + "\n";
            }
            const auto result = Boss3RegionalMusicIntelligence::analyseAudio(audio, sampleRate, profiles);
            report << "Duration: " << juce::String(result.audio.durationSeconds, 2)
                   << "s; RMS: " << juce::String(result.audio.rms, 4)
                   << "; spectral centroid: " << juce::String(result.audio.spectralCentroidHz, 1)
                   << " Hz; onset-rate proxy: " << juce::String(result.audio.onsetRatePerSecond, 2)
                   << "/s; low/mid/high spectral ratios: "
                   << juce::String(result.audio.lowBandEnergy, 2) << "/"
                   << juce::String(result.audio.midBandEnergy, 2) << "/"
                   << juce::String(result.audio.highBandEnergy, 2)
                   << "; rough pulse: " << juce::String(result.audio.estimatedTempoBpm, 1) << " BPM.";
            if (result.matches.isEmpty())
                report << "\nNo eligible reviewed regional profile matched. No Odia/Sambalpuri style label was assigned.";
            for (int i = 0; i < juce::jmin(5, result.matches.size()); ++i)
            {
                const auto& match = result.matches.getReference(i);
                report << "\nCandidate " << match.tradition << " / " << match.styleName
                       << " (profile " << match.profileId << ", descriptor similarity "
                       << juce::String(match.confidence, 2) << ") (not a probability): " << match.evidence;
            }
        }
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("REGIONAL_TEXT_REVIEW"))
    {
        operation = "Regional source-text script review";
        const auto source = juce::File(fields[1].trim());
        if (source.existsAsFile() && source.getSize() > 0 && source.getSize() <= 4 * 1024 * 1024)
        {
            const auto review = Boss3RegionalMusicIntelligence::reviewText(source.loadFileAsString());
            report = review.summary();
            executed = true;
        }
        else report = "Text source must exist and be between 1 byte and 4 MiB.";
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("INDIAN_CLASSICAL_ANALYSIS"))
    {
        operation = "Indian classical tonic and swara analysis";
        juce::AudioBuffer<float> audio; double sampleRate = 0.0;
        executed = loadBoss3AudioWindow(juce::File(fields[1].trim()), audio, sampleRate, report);
        if (executed)
        {
            const int tonicHint = fields.size() >= 3 ? fields[2].trim().getIntValue() : -1;
            juce::Array<IndianRagaProfile> reviewedRagaProfiles;
            juce::Array<IndianTalaProfile> reviewedTalaProfiles;
            const auto result = Boss3IndianClassicalIntelligence::analyse(
                audio, sampleRate, tonicHint, reviewedRagaProfiles, reviewedTalaProfiles);
            report = result.summary();
            report << "\nSwara sequence: " << result.swaraSequence.joinIntoString(" ");
            report << "\nNamed raga/tala identification requires reviewed profiles; none were supplied by this command.";
        }
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("AUDIO_TO_MIDI"))
    {
        operation = "Heuristic audio-to-MIDI draft";
        juce::AudioBuffer<float> audio; double sampleRate = 0.0;
        executed = loadBoss3AudioWindow(juce::File(fields[1].trim()), audio, sampleRate, report);
        if (executed) executed = Boss3AdvancedMusicIntelligence::exportAudioToMidi(
            audio, sampleRate, juce::File(fields[2].trim()), report);
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("EVIDENCE_VALIDATE"))
    {
        operation = "Evidence and confidence validation";
        Boss3EvidenceValidationReport validation;
        executed = Boss3EvidenceConfidenceValidator::validateFile(
            juce::File(fields[1].trim()), validation, report);
        if (executed && !Boss3EvidenceConfidenceValidator::writeReport(
                validation, juce::File(fields[2].trim()), report))
            executed = false;
        if (executed) report << "\nEvidence decision report: " << fields[2].trim();
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("KNOWLEDGE_ADD"))
    {
        operation = "Music knowledge memory append";
        const auto source = juce::File(fields[1].trim());
        if (source.existsAsFile() && source.getSize() > 0 && source.getSize() <= 1024 * 1024)
        {
            const auto parsed = juce::JSON::parse(source.loadFileAsString());
            auto* object = parsed.getDynamicObject();
            if (object != nullptr)
            {
                Boss3KnowledgeFact fact;
                fact.topic = object->getProperty("topic").toString();
                fact.content = object->getProperty("content").toString();
                fact.sourceHash = object->getProperty("sourceHash").toString();
                fact.sourceRef = object->getProperty("sourceRef").toString();
                fact.method = object->getProperty("method").toString();
                fact.evidenceScore = (double)object->getProperty("evidenceScore");
                // Direct ingestion is retained only as a blocked legacy command; facts require evidence linkage.
                report = "Direct KNOWLEDGE_ADD is disabled. Use KNOWLEDGE_ADD_FROM_EVIDENCE|fact.json|evidence-report.json|claim-id.";
                fact.boss2Approved = false;
                fact.approvedBy.clear();
                executed = false;
            }
            else report = "Knowledge fact JSON must be an object.";
        }
        else report = "Knowledge fact JSON must exist and be <=1 MiB.";
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("KNOWLEDGE_ADD_FROM_EVIDENCE"))
    {
        operation = "Evidence-linked music knowledge append";
        const juce::File factFile(fields[1].trim());
        if (factFile.existsAsFile() && factFile.getSize() > 0 && factFile.getSize() <= 1024 * 1024)
        {
            const auto parsed = juce::JSON::parse(factFile.loadFileAsString());
            auto* object = parsed.getDynamicObject();
            if (object != nullptr)
            {
                Boss3KnowledgeFact fact;
                fact.topic = object->getProperty("topic").toString();
                fact.content = object->getProperty("content").toString();
                fact.sourceHash = object->getProperty("sourceHash").toString();
                fact.sourceRef = object->getProperty("sourceRef").toString();
                fact.method = object->getProperty("method").toString();
                fact.evidenceScore = (double)object->getProperty("evidenceScore");
                executed = knowledgeMemory.addFactFromEvidence(fact, juce::File(fields[2].trim()), fields[3].trim(), report);
            }
            else report = "Knowledge fact JSON must be an object.";
        }
        else report = "Knowledge fact JSON must exist and be <=1 MiB.";
    }
    else if (fields.size() >= 6 && fields[0].equalsIgnoreCase("KNOWLEDGE_APPROVE"))
    {
        operation = "BOSS-2 approved knowledge promotion";
        executed = knowledgeMemory.approveFact(fields[1].trim(), fields[2].trim(), fields[3].trim(), fields[4].trim(), juce::File(fields[5].trim()), report);
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("KNOWLEDGE_SEARCH"))
    {
        operation = "Music knowledge memory search";
        const auto facts = knowledgeMemory.search(fields[1].trim());
        report = "Matching active facts: " + juce::String(facts.size());
        for (const auto& fact : facts)
            report << "\n[" << (fact.boss2Approved ? "BOSS-2 APPROVED" : "RESEARCH ONLY")
                   << "] " << fact.topic << " v" << juce::String(fact.version)
                   << " — " << fact.content.substring(0, 500)
                   << "\nEvidence report SHA-256: " << fact.evidenceReportHash
                   << "; claim: " << fact.evidenceClaimId << "; tier: " << fact.evidenceTier
                   << "; independent evidence IDs: " << fact.independentEvidenceIds.joinIntoString(", ");
        executed = true;
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("KNOWLEDGE_EXPORT"))
    {
        operation = "Music knowledge memory export";
        executed = knowledgeMemory.exportSnapshot(juce::File(fields[1].trim()), report);
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("KNOWLEDGE_IMPORT"))
    {
        operation = "Music knowledge memory import";
        executed = knowledgeMemory.importSnapshot(juce::File(fields[1].trim()), report);
    }
    else if (fields.size() >= 1 && fields[0].equalsIgnoreCase("KNOWLEDGE_STATUS"))
    {
        operation = "Music knowledge memory status";
        juce::String ready; executed = knowledgeMemory.isReady(ready);
        report = ready + "\n" + knowledgeMemory.status().summary();
    }
    else if (fields.size() >= 1 && fields[0].equalsIgnoreCase("MODEL_MANAGER_STATUS"))
    {
        operation = "AI model intelligence manager status";
        report = Boss3ModelIntelligenceManager::catalogSummary(boss3Core.models(), boss3Core.hardware());
        executed = true;
    }
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("MODEL_PACKAGE_INSPECT"))
    {
        operation = "Local AI model package inspection";
        Boss3ModelPackageInfo packageInfo;
        executed = Boss3ModelIntelligenceManager::inspectPackageManifest(
            juce::File(fields[1].trim()), packageInfo, report);
        if (executed) report << "\nPackage metadata inspected only. No weights were loaded, downloaded or executed.";
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("EXTRACT_STAGED_DOCUMENT"))
    {
        operation = "Queue staged PDF/DOCX extraction and review";
        Boss3InputDescriptor descriptor;
        executed = inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report);
        if (executed)
        {
            const bool supported = descriptor.kind == Boss3InputKind::Pdf
                || (descriptor.kind == Boss3InputKind::Document && descriptor.extension == "docx");
            if (!supported)
            {
                report = "EXTRACT_STAGED_DOCUMENT accepts staged PDF and DOCX files only.";
                executed = false;
            }
            else
            {
                auto job = makeStagedDocumentExtractionJob(inputManager, descriptor, juce::File(fields[2].trim()));
                const auto jobId = job.jobId;
                executed = submitOrResumeProcessingJob(processingPipeline, job, report);
                if (executed)
                    report = "Document extraction queued on the bounded BOSS-3 worker pool. Job: " + jobId
                        + "\nReview report target: " + fields[2].trim()
                        + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress and any processing error.";
            }
        }
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("OCR_STAGED_IMAGE"))
    {
        operation = "Queue staged image OCR and review";
        Boss3InputDescriptor descriptor;
        executed = inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report);
        if (executed)
        {
            if (descriptor.kind != Boss3InputKind::Image)
            {
                report = "OCR_STAGED_IMAGE accepts staged image inputs only.";
                executed = false;
            }
            else
            {
                auto job = makeStagedImageOcrJob(inputManager, descriptor, juce::File(fields[2].trim()), fields[3].trim());
                const auto jobId = job.jobId;
                executed = submitOrResumeProcessingJob(processingPipeline, job, report);
                if (executed)
                    report = "Image OCR queued on the bounded BOSS-3 worker pool. Job: " + jobId
                        + "\nReview report target: " + fields[2].trim()
                        + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress and any processing error.";
            }
        }
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("TRANSCRIBE_STAGED_AUDIO"))
    {
        operation = "Queue staged audio transcription and review";
        Boss3InputDescriptor descriptor;
        executed = inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report);
        if (executed)
        {
            if (descriptor.kind != Boss3InputKind::Audio)
            {
                report = "TRANSCRIBE_STAGED_AUDIO accepts staged audio inputs only.";
                executed = false;
            }
            else
            {
                auto job = makeStagedAudioTranscriptionJob(inputManager, descriptor,
                    juce::File(fields[2].trim()), juce::File(fields[3].trim()));
                const auto jobId = job.jobId;
                executed = submitOrResumeProcessingJob(processingPipeline, job, report);
                if (executed)
                    report = "Audio transcription queued on the bounded BOSS-3 worker pool. Job: " + jobId
                        + "\nReview report target: " + fields[3].trim()
                        + "\nUse PROCESS_STATUS|" + jobId + " to inspect progress and any processing error.";
            }
        }
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("REVIEW_STAGED_TEXT"))
    {
        operation = "Staged text and music-theory review";
        Boss3InputDescriptor descriptor;
        if (inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report))
        {
            if (descriptor.kind != Boss3InputKind::Text)
                report = "REVIEW_STAGED_TEXT accepts only staged UTF-8 text files. Extract PDF/DOCUMENT/OCR/TRANSCRIBE sources to text first.";
            else if (descriptor.byteSize <= 0 || descriptor.byteSize > 16 * 1024 * 1024)
                report = "Staged text exceeds the 16 MiB document-learning review limit.";
            else
            {
                juce::File reassembledText;
                if (inputManager.reassembleStagedInput(descriptor.inputId, reassembledText, report))
                {
                    const auto extractedText = reassembledText.loadFileAsString();
                    Boss3DocumentLearningResult result;
                    executed = Boss3DocumentLearningIntelligence::review(
                        extractedText, descriptor.sourceName, result, report);
                    if (executed && !Boss3DocumentLearningIntelligence::writeReport(
                            result, juce::File(fields[2].trim()), report))
                        executed = false;
                    if (executed)
                        report << "\nOriginal source SHA-256: " << descriptor.sha256
                               << "\nStructured evidence report: " << juce::File(fields[2].trim()).getFullPathName()
                               << "\nBoundary: glossary matches and script counts only; no semantic conclusion or automatic approval.";
                }
            }
        }
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("DOCUMENT_MUSIC_THEORY_REVIEW"))
    {
        operation = "Document and music-theory evidence review";
        const auto source = juce::File(fields[1].trim());
        const auto destination = juce::File(fields[2].trim());
        if (source.existsAsFile() && source.getSize() > 0 && source.getSize() <= 16 * 1024 * 1024)
        {
            const auto extractedText = source.loadFileAsString();
            Boss3DocumentLearningResult result;
            executed = Boss3DocumentLearningIntelligence::review(extractedText, source.getFileName(), result, report);
            if (executed && !Boss3DocumentLearningIntelligence::writeReport(result, destination, report))
                executed = false;
            if (executed) report << "\nStructured evidence report: " << destination.getFullPathName();
        }
        else report = "Extracted UTF-8 text must exist and be between 1 byte and 16 MiB. Run PDF/DOCUMENT extraction first.";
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
        const auto source = juce::File(fields[1].trim());
        juce::FileInputStream stream(source);
        juce::MidiFile midi;
        if (source.existsAsFile() && source.getSize() > 0 && source.getSize() <= 64 * 1024 * 1024 && stream.openedOk() && midi.readFrom(stream))
        {
            int totalNotes = 0; juce::String details;
            for (int track = 0; track < midi.getNumTracks(); ++track)
            {
                const auto* sequence = midi.getTrack(track);
                int notes = 0, minNote = 127, maxNote = 0;
                for (int event = 0; event < sequence->getNumEvents(); ++event)
                {
                    const auto& message = sequence->getEventPointer(event)->message;
                    if (message.isNoteOn()) { ++notes; ++totalNotes; minNote = juce::jmin(minNote, message.getNoteNumber()); maxNote = juce::jmax(maxNote, message.getNoteNumber()); }
                }
                details << "\nTrack " << (track + 1) << ": " << notes << " note-ons";
                if (notes > 0) details << ", MIDI range " << minNote << "–" << maxNote;
            }
            report = "Source: " + source.getFileName() + "\nTracks: " + juce::String(midi.getNumTracks()) + "\nTotal note-ons: " + juce::String(totalNotes) + details + "\nEvidence boundary: structural MIDI facts only; style, tala and tradition are not inferred.";
            executed = totalNotes > 0;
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
        auto* envelope = new juce::DynamicObject();
        envelope->setProperty("schemaVersion", 1);
        envelope->setProperty("component", "BOSS-3/PRO VIDYA");
        envelope->setProperty("operation", operation);
        envelope->setProperty("success", executed);
        envelope->setProperty("correlationId", command.correlationId);
        envelope->setProperty("generatedAt", juce::Time::getCurrentTime().toISO8601(true));
        envelope->setProperty("reviewRequired", true);
        envelope->setProperty("automaticApproval", false);
        envelope->setProperty("reportText", report);
        return juce::JSON::toString(juce::var(envelope), true);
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
           << "Core command: BOSS3_STATUS. Ingestion commands: STAGE_INPUT|source-file, EXTRACT_STAGED_DOCUMENT|input-id|report.json, OCR_STAGED_IMAGE|input-id|report.json|language, TRANSCRIBE_STAGED_AUDIO|input-id|whisper-model|report.json, PDF|input.pdf|output.txt, OCR|image|output.txt, "
           << "TRANSCRIBE|audio|whisper-model|output.txt and ANALYSE_AUDIO|audio-file. "
           << "These execute configured local tools on explicit requests; Poppler, Tesseract, whisper-cli "
           << "and a compatible Whisper model must be installed.\n"
           << "Limitation: " << finding.limitation;
    auto* envelope = new juce::DynamicObject();
    envelope->setProperty("schemaVersion", 1);
    envelope->setProperty("component", "BOSS-3/PRO VIDYA");
    envelope->setProperty("operation", "Research plan");
    envelope->setProperty("success", true);
    envelope->setProperty("correlationId", command.correlationId);
    envelope->setProperty("generatedAt", juce::Time::getCurrentTime().toISO8601(true));
    envelope->setProperty("reviewRequired", true);
    envelope->setProperty("automaticApproval", false);
    envelope->setProperty("reportText", result);
    return juce::JSON::toString(juce::var(envelope), true);
}

juce::String Boss3ResearchEngine::reportSubject(const OfficeMessage& command) const
{
    return "Research protocol prepared: " + command.subject;
}
}
