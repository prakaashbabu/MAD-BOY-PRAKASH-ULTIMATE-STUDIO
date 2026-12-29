#include "OfflineEvidenceExtractionProvider.h"
#include <algorithm>
#include <vector>
#include <string>

namespace mbp::office
{
namespace
{
juce::String env(const char* name, const juce::String& fallback = {})
{
    return juce::SystemStats::getEnvironmentVariable(name, fallback).trim();
}

bool runTool(const juce::StringArray& arguments, juce::String& output,
             int timeoutMs = 120000)
{
    if (arguments.isEmpty() || arguments[0].trim().isEmpty())
        return false;

    juce::ChildProcess process;
    if (!process.start(arguments, juce::ChildProcess::wantStdOut))
        return false;

    std::string captured;
    captured.reserve(8192);
    char buffer[4096] {};
    const auto startedAt = juce::Time::getMillisecondCounter();
    while (process.isRunning())
    {
        const int bytes = process.readProcessOutput(buffer, static_cast<int>(sizeof(buffer)));
        if (bytes > 0 && captured.size() < 512u * 1024u)
            captured.append(buffer, static_cast<size_t>(juce::jmin(bytes,
                static_cast<int>(512u * 1024u - captured.size()))));

        if (juce::Time::getMillisecondCounter() - startedAt > static_cast<juce::uint32>(timeoutMs))
        {
            process.kill();
            return false;
        }
        juce::Thread::sleep(10);
    }

    int bytes = 0;
    while ((bytes = process.readProcessOutput(buffer, static_cast<int>(sizeof(buffer)))) > 0
           && captured.size() < 512u * 1024u)
        captured.append(buffer, static_cast<size_t>(juce::jmin(bytes,
            static_cast<int>(512u * 1024u - captured.size()))));

    // Decode only after all bytes have been collected so a UTF-8 code point
    // split across pipe reads (Hindi/Odia text) is never decoded mid-sequence.
    output = juce::String::fromUTF8(captured.data(), static_cast<int>(captured.size()));
    return process.getExitCode() == 0;
}

bool isToolAvailable(const juce::String& executable)
{
    const auto command = executable.trim();
    if (command.isEmpty())
        return false;

    const juce::File direct(command);
    if (direct.existsAsFile())
        return true;

    const auto path = env("PATH");
    juce::StringArray directories;
#if JUCE_WINDOWS
    directories.addTokens(path, ";", "\\\"");
    const juce::StringArray extensions { ".exe", ".com", ".bat", ".cmd" };
#else
    directories.addTokens(path, ":", "\\\"");
    const juce::StringArray extensions { "" };
#endif

    if (command.containsChar(juce::File::getSeparatorChar()))
        return false;

    juce::StringArray candidateNames;
    candidateNames.add(command);
#if JUCE_WINDOWS
    const bool alreadyHasExecutableExtension =
        command.endsWithIgnoreCase(".exe") || command.endsWithIgnoreCase(".com")
        || command.endsWithIgnoreCase(".bat") || command.endsWithIgnoreCase(".cmd");
    if (!alreadyHasExecutableExtension)
        for (const auto& extension : extensions)
            candidateNames.add(command + extension);
#endif

    for (const auto& directory : directories)
    {
        if (directory.trim().isEmpty())
            continue;

        const auto folder = juce::File(directory.trim().unquoted());
        for (const auto& candidateName : candidateNames)
            if (folder.getChildFile(candidateName).existsAsFile())
                return true;
    }
    return false;
}

juce::String readTextLimited(const juce::File& file, juce::int64 maximumBytes)
{
    if (!file.existsAsFile() || file.getSize() <= 0 || file.getSize() > maximumBytes)
        return {};
    return file.loadFileAsString().substring(0, 256 * 1024);
}
}

OfflineEvidenceExtractionProvider::OfflineEvidenceExtractionProvider(const juce::String& whisperModelOverride)
    : pdfToTextExecutable(env("MBP_PDFTOTEXT", "pdftotext")),
      pdfToImageExecutable(env("MBP_PDFTOPPM", "pdftoppm")),
      tesseractExecutable(env("MBP_TESSERACT", "tesseract")),
      tesseractLanguages(env("MBP_TESSERACT_LANG", "eng+hin+ori")),
      whisperExecutable(env("MBP_WHISPER_CLI", "whisper-cli")),
      whisperModel(whisperModelOverride.trim().isNotEmpty() ? whisperModelOverride.trim() : env("MBP_WHISPER_MODEL")) {}

bool OfflineEvidenceExtractionProvider::isPdfExtractionConfigured() const noexcept
{
    return isToolAvailable(pdfToTextExecutable)
        || (isToolAvailable(pdfToImageExecutable) && isToolAvailable(tesseractExecutable));
}

bool OfflineEvidenceExtractionProvider::isAudioTranscriptionConfigured() const noexcept
{
    const juce::File modelFile(whisperModel);
    return isToolAvailable(whisperExecutable) && whisperModel.isNotEmpty()
        && modelFile.existsAsFile() && modelFile.getSize() > 0;
}

bool OfflineEvidenceExtractionProvider::extractPdfText(const juce::File& source,
    juce::String& text, juce::String& provider)
{
    text.clear();
    provider.clear();
    if (!source.existsAsFile() || !source.hasFileExtension(".pdf")
        || source.getSize() < 8 || source.getSize() > 400LL * 1024 * 1024)
        return false;

    juce::String toolOutput;
    juce::StringArray args;
    args.add(pdfToTextExecutable);
    args.add("-layout");
    args.add(source.getFullPathName());
    args.add("-");
    if (runTool(args, toolOutput) && toolOutput.trim().length() > 16)
    {
        text = toolOutput.substring(0, 24000);
        provider = "Poppler pdftotext (local)";
        return true;
    }

    // Scanned-page fallback: rasterize a bounded number of pages, then OCR each page.
    if (pdfToImageExecutable.isEmpty() || tesseractExecutable.isEmpty())
        return false;

    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("MBP-BOSS3-OCR-" + juce::Uuid().toString());
    if (!tempRoot.createDirectory())
        return false;

    const auto prefix = tempRoot.getChildFile("page");
    juce::StringArray rasterArgs;
    rasterArgs.add(pdfToImageExecutable);
    rasterArgs.add("-f"); rasterArgs.add("1");
    rasterArgs.add("-l"); rasterArgs.add("40");
    rasterArgs.add("-r"); rasterArgs.add("180");
    // Bound raster dimensions as well as page count: a single unusually large
    // page must not expand into an unbounded temporary image during OCR.
    rasterArgs.add("-scale-to"); rasterArgs.add("2200");
    rasterArgs.add("-png");
    rasterArgs.add(source.getFullPathName());
    rasterArgs.add(prefix.getFullPathName());

    const bool rasterSucceeded = runTool(rasterArgs, toolOutput, 180000);
    juce::Array<juce::File> pageArray;
    if (rasterSucceeded)
        tempRoot.findChildFiles(pageArray, juce::File::findFiles, false, "page-*.png");
    std::vector<juce::File> pages;
    for (const auto& page : pageArray)
        pages.push_back(page);
    // Compare the numeric page suffix, not the filename text: lexical order
    // would place page-10 before page-2 and scramble long scanned documents.
    std::sort(pages.begin(), pages.end(), [](const juce::File& a, const juce::File& b)
    {
        const auto pageA = a.getFileNameWithoutExtension().getTrailingIntValue();
        const auto pageB = b.getFileNameWithoutExtension().getTrailingIntValue();
        return pageA == pageB ? a.getFileName() < b.getFileName() : pageA < pageB;
    });

    // A single damaged page or missing language pack must not discard text
    // already recovered from other pages. Keep page-level success separate
    // from the overall extraction result and accept any useful recovered text.
    juce::String combined;
    for (int i = 0; rasterSucceeded && i < juce::jmin(40, static_cast<int>(pages.size())); ++i)
    {
        juce::StringArray ocrArgs;
        ocrArgs.add(tesseractExecutable);
        ocrArgs.add(pages[static_cast<size_t>(i)].getFullPathName());
        ocrArgs.add("stdout");
        ocrArgs.add("-l");
        ocrArgs.add(tesseractLanguages);
        juce::String pageText;
        const bool primarySucceeded = runTool(ocrArgs, pageText, 90000);
        const bool primaryHasText = primarySucceeded && pageText.trim().isNotEmpty();

        // Tesseract can exit successfully while producing no usable text (for
        // example, when the combined language data is incomplete or the page
        // contains no recognized glyphs). Treat empty output like a failed
        // combined-language attempt so installed individual packs can still help.
        juce::StringArray fallbackLanguages;
        fallbackLanguages.addTokens(tesseractLanguages, "+", "\\\"");
        fallbackLanguages.removeEmptyStrings();
        fallbackLanguages.removeDuplicates(true);
        if (!primaryHasText && fallbackLanguages.size() > 1)
        {
            // Retry configured language packs individually when the combined
            // model is incomplete or produces no usable text for this page.
            pageText.clear();
            for (const auto& language : fallbackLanguages)
            {
                juce::StringArray fallbackArgs;
                fallbackArgs.add(tesseractExecutable);
                fallbackArgs.add(pages[static_cast<size_t>(i)].getFullPathName());
                fallbackArgs.add("stdout");
                fallbackArgs.add("-l");
                fallbackArgs.add(language);
                juce::String fallbackText;
                if (runTool(fallbackArgs, fallbackText, 90000) && fallbackText.trim().isNotEmpty())
                {
                    if (pageText.isNotEmpty()) pageText << "\n";
                    pageText << "[" << language << "]\n" << fallbackText;
                }
            }
        }
        if (pageText.trim().isNotEmpty())
        {
            const auto sourcePageNumber = pages[static_cast<size_t>(i)]
                .getFileNameWithoutExtension().getTrailingIntValue();
            const auto pageNumber = sourcePageNumber > 0 ? sourcePageNumber : i + 1;
            combined << "\n[Page " << pageNumber << "]\n"
                     << pageText.substring(0, 24000 - combined.length());
        }
        if (combined.length() >= 24000) break;
    }

    tempRoot.deleteRecursively();
    if (combined.trim().isEmpty())
        return false;

    text = combined.substring(0, 24000);
    provider = "Poppler pdftoppm + Tesseract OCR (local; " + tesseractLanguages + ")";
    return true;
}

bool OfflineEvidenceExtractionProvider::transcribeAudio(const juce::File& source,
    juce::String& transcript, juce::String& language, juce::String& provider)
{
    transcript.clear();
    language.clear();
    provider.clear();
    if (!source.existsAsFile() || source.getSize() <= 0 || source.getSize() > 400LL * 1024 * 1024
        || !isAudioTranscriptionConfigured())
        return false;

    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("MBP-BOSS3-ASR-" + juce::Uuid().toString());
    if (!tempRoot.createDirectory())
        return false;

    const auto outputPrefix = tempRoot.getChildFile("transcript");
    juce::StringArray args;
    args.add(whisperExecutable);
    args.add("-m"); args.add(whisperModel);
    args.add("-f"); args.add(source.getFullPathName());
    args.add("-otxt");
    args.add("-of"); args.add(outputPrefix.getFullPathName());
    args.add("-l"); args.add("auto");

    juce::String toolOutput;
    const bool ran = runTool(args, toolOutput, 15 * 60 * 1000);
    const auto transcriptFile = tempRoot.getChildFile("transcript.txt");
    const auto extracted = ran ? readTextLimited(transcriptFile, 2 * 1024 * 1024) : juce::String();
    tempRoot.deleteRecursively();
    if (extracted.trim().isEmpty())
        return false;

    transcript = extracted.substring(0, 24000);
    language = "auto-detected by whisper.cpp";
    provider = "whisper.cpp local ASR";
    return true;
}
}
