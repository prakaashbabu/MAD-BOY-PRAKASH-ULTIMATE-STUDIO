#include "Boss3ResearchEngine.h"
#include "OfflineEvidenceExtractionProvider.h"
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
    if (!file.existsAsFile()) { report = "Audio file does not exist."; return false; }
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

juce::File configuredExecutable(const char* environmentVariable, const juce::StringArray& names)
{
    if (const auto* configured = std::getenv(environmentVariable))
    {
        if (*configured != 0)
        {
            const juce::File explicitPath(configured);
            if (explicitPath.existsAsFile())
                return explicitPath;
        }
    }
    return findExecutableOnPath(names);
}

bool runStagedImageOcr(const juce::File& source, const juce::File& output, const juce::String& language, juce::String& report)
{
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > Boss3InputManager::maximumInputBytes)
    { report = "Reassembled image is missing or outside the 400 MB intake limit."; return false; }
    if (output.existsAsFile()) { report = "Refusing to overwrite an existing OCR text file."; return false; }
#if JUCE_WINDOWS
    const juce::StringArray tesseractNames { "tesseract.exe" };
#else
    const juce::StringArray tesseractNames { "tesseract" };
#endif
    const auto tool = configuredExecutable("MBP_TESSERACT", tesseractNames);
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
    { report = "Reassembled audio is missing or outside the 400 MiB intake limit."; return false; }
    if (!model.existsAsFile() || model.getSize() <= 0)
    { report = "A valid local whisper.cpp model file is required; no transcription was attempted."; return false; }
    if (output.existsAsFile()) { report = "Refusing to overwrite an existing transcript file."; return false; }
    OfflineEvidenceExtractionProvider provider(model.getFullPathName());
    juce::String transcript, language, providerName;
    if (!provider.transcribeAudio(source, transcript, language, providerName) || transcript.trim().isEmpty())
    { report = "Local whisper.cpp transcription failed. Check MBP_WHISPER_CLI, the supplied model and the local runtime."; return false; }
    if (!output.replaceWithText(transcript))
    { report = "Transcription completed but the transcript sidecar could not be written."; return false; }
    report = providerName + " transcribed " + juce::String(transcript.length())
        + " characters; language: " + language + ". Review Odia/Hindi and music terminology before approval.";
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

void appendDocumentLearningSummary(const juce::String& text, const juce::String& sourceName,
                                    juce::String& report)
{
    Boss3DocumentLearningResult result;
    juce::String review;
    if (Boss3DocumentLearningIntelligence::review(text, sourceName, result, review))
        report << "\n" << review
               << "\nBoundary: glossary matches and script counts only; no semantic conclusion or automatic approval.";
    else
        report << "\nStructured learning review unavailable: " << review;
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
    if (isPdf)
    {
        OfflineEvidenceExtractionProvider provider;
        juce::String extracted, providerName;
        if (!provider.extractPdfText(source, extracted, providerName) || extracted.trim().isEmpty())
        {
            report = "Local Poppler/Tesseract PDF extraction failed. Check the installed executables and language data.";
            return false;
        }
        if (!destination.replaceWithText(extracted))
        {
            report = "PDF text was extracted but the review sidecar could not be written.";
            return false;
        }
        report = providerName + " extracted " + juce::String(destination.getSize())
            + " bytes of UTF-8 text (bounded preview).";
        return true;
    }
#if JUCE_WINDOWS
    const juce::StringArray pandocNames { "pandoc.exe" };
#else
    const juce::StringArray pandocNames { "pandoc" };
#endif
    const auto tool = configuredExecutable("MBP_PANDOC", pandocNames);
    if (!tool.existsAsFile())
    {
        report = "Pandoc is unavailable. Install it or set MBP_PANDOC to its executable path.";
        return false;
    }
    juce::ChildProcess process;
    const juce::StringArray arguments { tool.getFullPathName(), source.getFullPathName(), "-t", "plain",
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
    report = "Pandoc extracted " + juce::String(destination.getSize()) + " bytes of UTF-8 text.";
    return true;
}
}

juce::String ResearchToolchainStatus::summary() const
{
    return juce::String("Local ingestion tools — Poppler pdftotext: ")
        + (popplerPdfText ? "available" : "missing")
        + "; Tesseract OCR: " + (tesseractOcr ? "available" : "missing")
        + "; whisper.cpp CLI: " + (whisperCpp ? "available" : "missing")
        + "; Whisper model: " + (whisperModel ? "available" : "not configured / missing")
        + "; audio transcription: " + (hasAudioTranscription() ? "ready" : "not ready")
        + "; Pandoc document converter: " + (pandocDocument ? "available" : "missing") + ".";
}

ResearchToolchainStatus Boss3ResearchEngine::detectLocalToolchain(const juce::File& selectedWhisperModel)
{
    ResearchToolchainStatus status;
#if JUCE_WINDOWS
    const juce::StringArray popplerNames { "pdftotext.exe" };
    const juce::StringArray pdfImageNames { "pdftoppm.exe" };
    const juce::StringArray tesseractNames { "tesseract.exe" };
    const juce::StringArray whisperNames { "whisper-cli.exe", "whisper-cpp.exe", "main.exe" };
    const juce::StringArray pandocNames { "pandoc.exe" };
#else
    const juce::StringArray popplerNames { "pdftotext" };
    const juce::StringArray pdfImageNames { "pdftoppm" };
    const juce::StringArray tesseractNames { "tesseract" };
    const juce::StringArray whisperNames { "whisper-cli", "whisper-cpp", "main" };
    const juce::StringArray pandocNames { "pandoc" };
#endif
    const bool tesseractReady = configuredExecutable("MBP_TESSERACT", tesseractNames).existsAsFile();
    status.popplerPdfText = configuredExecutable("MBP_PDFTOTEXT", popplerNames).existsAsFile()
        || (configuredExecutable("MBP_PDFTOPPM", pdfImageNames).existsAsFile() && tesseractReady);
    status.tesseractOcr = tesseractReady;
    status.whisperCpp = configuredExecutable("MBP_WHISPER_CLI", whisperNames).existsAsFile();
    const auto modelPath = juce::SystemStats::getEnvironmentVariable("MBP_WHISPER_MODEL", {}).trim();
    const juce::File modelFile = selectedWhisperModel == juce::File()
        ? juce::File(modelPath) : selectedWhisperModel;
    status.whisperModel = modelFile.existsAsFile() && modelFile.getSize() > 0;
    status.pandocDocument = configuredExecutable("MBP_PANDOC", pandocNames).existsAsFile();
    return status;
}

Boss3ResearchEngine::Boss3ResearchEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge,
                                                     juce::File dataRoot) noexcept
    : OfficeWorker(office, MemberId::Boss3Research), knowledgeBase(knowledge),
      boss3Core(dataRoot == juce::File() ? defaultBoss3Root() : dataRoot),
      inputManager(boss3Core.config().stagingDirectory),
      processingPipeline(boss3Core.speedController()),
      knowledgeMemory((dataRoot == juce::File() ? defaultBoss3Root() : dataRoot).getChildFile("Knowledge"))
{
    juce::Logger::writeToLog("Boss3ResearchEngine: member construction complete");
    juce::String error;
    coreReady = boss3Core.initialise(error);
    juce::Logger::writeToLog("Boss3ResearchEngine: core initialisation complete");
    if (coreReady)
    {
        // Settings may override the default staging directory during core
        // initialization; keep intake pointed at the resolved persisted path.
        inputManager.setStagingRoot(boss3Core.config().stagingDirectory);
        coreReady = inputManager.initialise(error);
    }
    if (!coreReady)
    {
        coreInitialisationError = error.isNotEmpty() ? error : "Unknown BOSS-3 core initialisation failure.";
        juce::Logger::writeToLog("PRO VIDYA core initialisation failed: " + coreInitialisationError);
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
            executed = processingPipeline.submit(job, report);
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
    else if (fields.size() >= 2 && fields[0].equalsIgnoreCase("RETRY_STAGED_VERIFY"))
    {
        operation = "Retry failed staged input integrity verification";
        Boss3InputDescriptor descriptor;
        executed = inputManager.loadStagedDescriptor(fields[1], descriptor, report);
        if (executed)
        {
            auto job = makeStagedVerificationJob(descriptor);
            const auto jobId = job.jobId;
            executed = processingPipeline.retryFailed(job, report);
            if (executed)
                report = "Failed integrity verification retried from its durable checkpoint. Job: " + jobId
                    + "\nSegments: " + juce::String(job.segmentCount)
                    + "\nPreviously verified segments are not repeated.";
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
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("PROCESS_LEARNING_MATERIAL"))
    {
        operation = "PRO VIDYA unified staged learning workflow";
        const auto original = juce::File(fields[1].trim());
        const auto modelPath = fields[2].trim();
        const auto reportFile = juce::File(fields[3].trim());
        Boss3InputDescriptor descriptor;
        if (!reportFile.existsAsFile() && inputManager.stage(original, descriptor, report))
        {
            juce::File stagedSource;
            if (inputManager.reassembleStagedInput(descriptor.inputId, stagedSource, report))
            {
                juce::String extractionReport;
                juce::File extractedText;
                bool reviewed = false;
                if (descriptor.kind == Boss3InputKind::Pdf || descriptor.kind == Boss3InputKind::Document)
                {
                    extractedText = stagedSource.getSiblingFile(stagedSource.getFileNameWithoutExtension() + ".extracted.txt");
                    const bool isPdf = descriptor.kind == Boss3InputKind::Pdf;
                    if (extractStagedDocumentText(stagedSource, extractedText, isPdf, extractionReport))
                    {
                        if (extractedText.getSize() <= 16 * 1024 * 1024)
                        {
                            Boss3DocumentLearningResult result;
                            reviewed = Boss3DocumentLearningIntelligence::review(
                                extractedText.loadFileAsString(), descriptor.sourceName, result, report);
                            if (reviewed && !Boss3DocumentLearningIntelligence::writeReport(result, reportFile, report))
                                reviewed = false;
                        }
                        else report = "Extracted document exceeds the 16 MiB structured-review limit; source extraction was retained for manual review.";
                    }
                    else report = extractionReport;
                }
                else if (descriptor.kind == Boss3InputKind::Image)
                {
                    extractedText = stagedSource.getSiblingFile(stagedSource.getFileNameWithoutExtension() + ".ocr.txt");
                    const auto* configuredOcrLanguage = std::getenv("MBP_TESSERACT_LANG");
                    const auto ocrLanguage = configuredOcrLanguage != nullptr && *configuredOcrLanguage != 0
                        ? juce::String(configuredOcrLanguage) : juce::String("eng+hin+ori");
                    if (runStagedImageOcr(stagedSource, extractedText, ocrLanguage, extractionReport))
                        reviewed = writeStagedLearningReview(extractedText, descriptor.sourceName, reportFile, report);
                    else report = extractionReport;
                }
                else if (descriptor.kind == Boss3InputKind::Audio)
                {
                    AudioAnalysisResult audioAnalysis;
                    juce::String audioReport, advancedReport, classicalReport, regionalReport;
                    reviewed = OfficeAudioAnalyzer::analyseAudioFile(stagedSource, audioAnalysis, audioReport);
                    report = audioReport;
                    juce::AudioBuffer<float> audioWindow;
                    double sampleRate = 0.0;
                    if (reviewed && loadBoss3AudioWindow(stagedSource, audioWindow, sampleRate, advancedReport))
                    {
                        const auto advanced = Boss3AdvancedMusicIntelligence::analyse(audioWindow, sampleRate);
                        advancedReport = advanced.summary();
                        for (int i = 0; i < juce::jmin(8, advanced.harmony.size()); ++i)
                        {
                            const auto& chord = advanced.harmony.getReference(i);
                            advancedReport << "\nChord candidate: " << chord.chordName << " at "
                                << juce::String(chord.startSeconds, 1) << "s (confidence "
                                << juce::String(chord.confidence, 2) << ")";
                        }
                        for (int i = 0; i < juce::jmin(6, advanced.repeatedMotifs.size()); ++i)
                        {
                            const auto& motif = advanced.repeatedMotifs.getReference(i);
                            advancedReport << "\nRepeated motif candidate: " << motif.intervalFingerprint
                                << " at " << juce::String(motif.startSeconds, 1) << "s";
                        }
                        juce::Array<IndianRagaProfile> ragaProfiles;
                        juce::Array<IndianTalaProfile> talaProfiles;
                        const auto classical = Boss3IndianClassicalIntelligence::analyse(
                            audioWindow, sampleRate, -1, ragaProfiles, talaProfiles);
                        classicalReport = classical.summary()
                            + "\nObserved swara sequence: " + classical.swaraSequence.joinIntoString(" ")
                            + "\nNamed raga/tala identification requires reviewed reference profiles; none were supplied.";
                        juce::Array<RegionalMusicProfile> regionalProfiles;
                        const auto regional = Boss3RegionalMusicIntelligence::analyseAudio(
                            audioWindow, sampleRate, regionalProfiles);
                        regionalReport = regional.summary()
                            + "\nNo Odia/Sambalpuri style label is assigned without a reviewed regional reference profile.";
                        report << "\nADVANCED ANALYSIS (first 60 seconds maximum):\n" << advancedReport
                               << "\nINDIAN CLASSICAL DESCRIPTORS:\n" << classicalReport
                               << "\nREGIONAL DESCRIPTORS:\n" << regionalReport
                               << "\nAll pitch, chord, swara, tempo and motif outputs are heuristic candidates, not verified musical facts.";
                    }
                    if (reviewed)
                    {
                        auto* audioJson = new juce::DynamicObject();
                        audioJson->setProperty("schemaVersion", 1);
                        audioJson->setProperty("sourceName", descriptor.sourceName);
                        audioJson->setProperty("sourceSha256", descriptor.sha256);
                        audioJson->setProperty("durationSeconds", audioAnalysis.durationSeconds);
                        audioJson->setProperty("rms", audioAnalysis.rms);
                        audioJson->setProperty("peak", audioAnalysis.peak);
                        audioJson->setProperty("estimatedPitchHz", audioAnalysis.estimatedPitchHz);
                        audioJson->setProperty("pitchConfidence", audioAnalysis.pitchConfidence);
                        audioJson->setProperty("estimatedTempoBpm", audioAnalysis.estimatedTempoBpm);
                        audioJson->setProperty("tempoConfidence", audioAnalysis.tempoConfidence);
                        audioJson->setProperty("estimatedKey", audioAnalysis.estimatedKey);
                        audioJson->setProperty("keyConfidence", audioAnalysis.keyConfidence);
                        audioJson->setProperty("advancedAnalysis", advancedReport);
                        audioJson->setProperty("indianClassicalDescriptors", classicalReport);
                        audioJson->setProperty("regionalDescriptors", regionalReport);
                        audioJson->setProperty("analysisWindow", "first 60 seconds maximum");
                        audioJson->setProperty("evidenceBoundary", "Heuristic audio descriptors; not verified raga/tala/style identification.");
                        reviewed = reportFile.getParentDirectory().createDirectory()
                            && reportFile.replaceWithText(juce::JSON::toString(juce::var(audioJson), true));
                    }
                    if (reviewed && modelPath.isNotEmpty() && modelPath != "NONE")
                    {
                        const auto transcriptFile = stagedSource.getSiblingFile(stagedSource.getFileNameWithoutExtension() + ".transcript.txt");
                        const auto transcriptReportFile = stagedSource.getSiblingFile(stagedSource.getFileNameWithoutExtension() + ".transcript-review.json");
                        juce::String transcript, language, providerName, transcriptionReport;
                        OfflineEvidenceExtractionProvider provider(modelPath);
                        if (provider.transcribeAudio(stagedSource, transcript, language, providerName)
                            && transcriptFile.replaceWithText(transcript))
                        {
                            Boss3DocumentLearningResult result;
                            if (Boss3DocumentLearningIntelligence::review(transcript, descriptor.sourceName, result, transcriptionReport)
                                && Boss3DocumentLearningIntelligence::writeReport(result, transcriptReportFile, transcriptionReport))
                                report << "\n" << providerName << " transcription (" << language << "): "
                                       << transcript.substring(0, 12000) << "\n" << transcriptionReport
                                       << "\nTranscript review: " << transcriptReportFile.getFullPathName();
                            else report << "\nTranscription completed, but structured transcript review failed: " << transcriptionReport;
                        }
                        else report << "\nOptional Whisper transcription unavailable; bounded audio analysis completed without a transcript.";
                    }
                    else if (reviewed)
                        report << "\nWhisper model not selected; speech transcription was skipped. Audio analysis is not speech transcription.";
                }
                else if (descriptor.kind == Boss3InputKind::Text)
                {
                    if (descriptor.byteSize <= 16 * 1024 * 1024)
                    {
                        extractedText = stagedSource;
                        Boss3DocumentLearningResult result;
                        reviewed = Boss3DocumentLearningIntelligence::review(
                            extractedText.loadFileAsString(), descriptor.sourceName, result, report);
                        if (reviewed && !Boss3DocumentLearningIntelligence::writeReport(result, reportFile, report))
                            reviewed = false;
                    }
                    else report = "Text source exceeds the 16 MiB structured-review limit; staged source remains intact for manual/chunked review.";
                }
                else if (descriptor.kind == Boss3InputKind::Midi)
                {
                    juce::FileInputStream stream(stagedSource);
                    juce::MidiFile midi;
                    if (descriptor.byteSize <= 64 * 1024 * 1024 && stream.openedOk() && midi.readFrom(stream))
                    {
                        int totalNotes = 0;
                        juce::String details;
                        for (int track = 0; track < midi.getNumTracks(); ++track)
                        {
                            const auto* sequence = midi.getTrack(track);
                            int notes = 0, minimum = 127, maximum = 0;
                            for (int event = 0; event < sequence->getNumEvents(); ++event)
                            {
                                const auto& message = sequence->getEventPointer(event)->message;
                                if (message.isNoteOn())
                                {
                                    ++notes; ++totalNotes;
                                    minimum = juce::jmin(minimum, message.getNoteNumber());
                                    maximum = juce::jmax(maximum, message.getNoteNumber());
                                }
                            }
                            details << "\nTrack " << (track + 1) << ": " << notes << " note-ons";
                            if (notes > 0) details << ", MIDI range " << minimum << "–" << maximum;
                        }
                        report = "MIDI source: " + descriptor.sourceName + "\nTracks: " + juce::String(midi.getNumTracks())
                            + "\nTotal note-ons: " + juce::String(totalNotes) + details
                            + "\nVerified source SHA-256: " + descriptor.sha256
                            + "\nEvidence boundary: structural MIDI facts only; raga, tala and style require validated analysis.";
                        reviewed = totalNotes > 0;
                        if (reviewed)
                        {
                            auto* json = new juce::DynamicObject();
                            json->setProperty("schemaVersion", 1);
                            json->setProperty("sourceName", descriptor.sourceName);
                            json->setProperty("sourceSha256", descriptor.sha256);
                            json->setProperty("tracks", midi.getNumTracks());
                            json->setProperty("noteOns", totalNotes);
                            json->setProperty("evidenceBoundary", "Structural MIDI facts only; no style, raga or tala inference.");
                            reviewed = reportFile.getParentDirectory().createDirectory()
                                && reportFile.replaceWithText(juce::JSON::toString(juce::var(json), true));
                        }
                    }
                    else report = "MIDI analysis requires a valid MIDI file up to 64 MiB; staging and source verification succeeded.";
                }
                else report = "No supported PRO VIDYA processor is registered for this input type.";
                if (reviewed)
                    report << "\nStaged and SHA-256 verified: " << descriptor.sourceName
                           << "\nSource SHA-256: " << descriptor.sha256
                           << "\nStructured review: " << (reportFile.existsAsFile() ? reportFile.getFullPathName() : "not generated for audio-only analysis")
                           << "\nResearch boundary: automated extraction and structural analysis are provisional; no automatic musical or semantic approval.";
                executed = reviewed;
            }
        }
        else if (reportFile.existsAsFile())
            report = "Refusing to overwrite an existing PRO VIDYA structured review report.";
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
                       << juce::String(match.confidence, 2) << "): " << match.evidence;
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
            juce::File(fields[1].trim()), validation, report, boss3Core.config().confidenceThreshold);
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
        operation = "Staged PDF/DOCX extraction and music-theory review";
        Boss3InputDescriptor descriptor;
        if (inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report))
        {
            const bool isPdf = descriptor.kind == Boss3InputKind::Pdf;
            const bool isDocx = descriptor.kind == Boss3InputKind::Document
                && descriptor.extension == "docx";
            if (!isPdf && !isDocx)
                report = "EXTRACT_STAGED_DOCUMENT accepts staged PDF and DOCX files only. Use the dedicated OCR/transcription command for images/audio.";
            else
            {
                juce::File reassembledSource;
                if (inputManager.reassembleStagedInput(descriptor.inputId, reassembledSource, report))
                {
                    const auto extractedFile = reassembledSource.getSiblingFile(
                        reassembledSource.getFileNameWithoutExtension() + ".extracted.txt");
                    juce::String extractionReport;
                    if (extractStagedDocumentText(reassembledSource, extractedFile, isPdf, extractionReport))
                    {
                        Boss3DocumentLearningResult result;
                        const auto extractedText = extractedFile.loadFileAsString();
                        executed = Boss3DocumentLearningIntelligence::review(
                            extractedText, descriptor.sourceName, result, report);
                        if (executed && !Boss3DocumentLearningIntelligence::writeReport(
                                result, juce::File(fields[2].trim()), report))
                            executed = false;
                        if (executed)
                            report << "\n" << extractionReport
                                   << "\nVerified original source SHA-256: " << descriptor.sha256
                                   << "\nExtracted text: " << extractedFile.getFullPathName()
                                   << "\nStructured review: " << juce::File(fields[2].trim()).getFullPathName()
                                   << "\nBoundary: multilingual glossary and script-count evidence only; no semantic conclusion or automatic approval.";
                    }
                    else report = extractionReport;
                }
            }
        }
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("OCR_STAGED_IMAGE"))
    {
        operation = "Staged image OCR and music-theory review";
        Boss3InputDescriptor descriptor;
        if (inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report))
        {
            if (descriptor.kind != Boss3InputKind::Image)
                report = "OCR_STAGED_IMAGE accepts staged image inputs only.";
            else
            {
                juce::File source;
                if (inputManager.reassembleStagedInput(descriptor.inputId, source, report))
                {
                    const auto output = source.getSiblingFile(source.getFileNameWithoutExtension() + ".ocr.txt");
                    juce::String extraction;
                    if (runStagedImageOcr(source, output, fields[3].trim(), extraction))
                    {
                        executed = writeStagedLearningReview(output, descriptor.sourceName,
                            juce::File(fields[2].trim()), report);
                        if (executed) report = extraction + "\n" + report
                            + "\nOriginal source SHA-256 verified: " + descriptor.sha256
                            + "\nBoundary: OCR and glossary/script counts only; image meaning is not inferred.";
                    }
                    else report = extraction;
                }
            }
        }
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("TRANSCRIBE_STAGED_AUDIO"))
    {
        operation = "Staged audio transcription and music-theory review";
        Boss3InputDescriptor descriptor;
        if (inputManager.loadStagedDescriptor(fields[1].trim(), descriptor, report))
        {
            if (descriptor.kind != Boss3InputKind::Audio)
                report = "TRANSCRIBE_STAGED_AUDIO accepts staged audio inputs only.";
            else
            {
                juce::File source;
                if (inputManager.reassembleStagedInput(descriptor.inputId, source, report))
                {
                    const auto output = source.getSiblingFile(source.getFileNameWithoutExtension() + ".transcript.txt");
                    juce::String extraction;
                    if (runStagedAudioTranscription(source, juce::File(fields[2].trim()), output, extraction))
                    {
                        executed = writeStagedLearningReview(output, descriptor.sourceName,
                            juce::File(fields[3].trim()), report);
                        if (executed) report = extraction + "\n" + report
                            + "\nOriginal source SHA-256 verified: " + descriptor.sha256
                            + "\nBoundary: transcript text and glossary/script counts only; no musical transcription or semantic approval is implied.";
                    }
                    else report = extraction;
                }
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
        OfflineEvidenceExtractionProvider provider;
        juce::String extracted, providerName;
        const auto source = juce::File(fields[1].trim());
        const auto destination = juce::File(fields[2].trim());
        if (destination.existsAsFile())
            report = "Refusing to overwrite an existing PDF extraction file.";
        else if (provider.extractPdfText(source, extracted, providerName) && extracted.trim().isNotEmpty())
        {
            executed = destination.replaceWithText(extracted);
            report = executed ? providerName + " extracted " + juce::String(destination.getSize())
                + " bytes of UTF-8 text.\nExtracted source text:\n" + extracted.substring(0, 80000)
                : "PDF text was extracted but the destination file could not be written.";
            if (executed) appendDocumentLearningSummary(extracted, source.getFileName(), report);
        }
        else report = "Local Poppler/Tesseract PDF extraction failed. Check the installed executables and OCR language packs.";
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
        {
            const auto extracted = outputFile.loadFileAsString();
            report = "Document converted with Pandoc: " + outputFile.getFullPathName()
                + "\nExtracted text:\n" + extracted.substring(0, 80000);
            appendDocumentLearningSummary(extracted, source.getFileName(), report);
            executed = true;
        }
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
                appendDocumentLearningSummary(extracted, source.getFileName(), report);
                executed = true;
            }
            else report = "Text file is empty or could not be decoded as UTF-8.";
        }
        else report = "Text source must exist and be between 1 byte and 2 MB.";
    }
    else if (fields.size() >= 3 && fields[0].equalsIgnoreCase("OCR"))
    {
        operation = "Image OCR";
        const auto source = juce::File(fields[1].trim());
        const auto output = juce::File(fields[2].trim());
        executed = Boss3IngestionService::runImageOcr(source, output, report);
        if (executed)
        {
            const auto extracted = output.loadFileAsString();
            report << "\nOCR text:\n" << extracted.substring(0, 80000);
            appendDocumentLearningSummary(extracted, source.getFileName(), report);
        }
    }
    else if (fields.size() >= 4 && fields[0].equalsIgnoreCase("TRANSCRIBE"))
    {
        operation = "Audio transcription";
        OfflineEvidenceExtractionProvider provider(fields[2].trim());
        const auto source = juce::File(fields[1].trim());
        const auto destination = juce::File(fields[3].trim());
        juce::String transcript, language, providerName;
        if (destination.existsAsFile())
            report = "Refusing to overwrite an existing transcript file.";
        else if (provider.transcribeAudio(source, transcript, language, providerName) && transcript.trim().isNotEmpty())
        {
            executed = destination.replaceWithText(transcript);
            report = executed ? providerName + " transcribed " + juce::String(transcript.length())
                + " characters; language: " + language + ".\nTranscription:\n" + transcript.substring(0, 80000)
                : "Transcription completed but the transcript file could not be written.";
            if (executed) appendDocumentLearningSummary(transcript, source.getFileName(), report);
        }
        else report = "Local whisper.cpp transcription failed. Check the executable and supplied model file.";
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
