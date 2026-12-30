#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ResearchEngine.h"
#include "../Source/Office/Future/Boss3DocumentLearningIntelligence.h"

class Boss3ToolchainTests final : public juce::UnitTest
{
public:
    Boss3ToolchainTests() : UnitTest("BOSS-3 Local Research Toolchain Discovery", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("Toolchain report identifies each optional local dependency");
        const auto status = Boss3ResearchEngine::detectLocalToolchain();
        const auto report = status.summary();
        expect(report.contains("Poppler pdftotext"));
        expect(report.contains("Tesseract OCR"));
        expect(report.contains("whisper.cpp CLI"));
        expect(report.contains("Whisper model"));
        expect(report.contains("audio transcription"));
        expect(status.hasAudioTranscription() == (status.whisperCpp && status.whisperModel));
        expect(report.contains("Pandoc document converter"));
        // Availability is machine-specific; absence must be reported, not treated as a test failure.

        beginTest("A model selected in the application is recognized without an environment variable");
        const auto selectedModel = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-selected-whisper-" + juce::Uuid().toString().removeCharacters("{}-") + ".bin");
        expect(selectedModel.replaceWithText("local model placeholder"));
        const auto selectedStatus = Boss3ResearchEngine::detectLocalToolchain(selectedModel);
        expect(selectedStatus.whisperModel);
        expect(selectedStatus.hasAudioTranscription() == selectedStatus.whisperCpp);
        expect(selectedModel.deleteFile());

        beginTest("Staged OCR and transcription commands are distinct from raw file extraction");
        expect(Boss3InputManager::classifyExtension("png") == Boss3InputKind::Image);
        expect(Boss3InputManager::classifyExtension("wav") == Boss3InputKind::Audio);
        expect(report.contains("Tesseract OCR"));
        expect(report.contains("whisper.cpp CLI"));

        beginTest("Pandoc alone qualifies as a document extraction tool");
        ResearchToolchainStatus pandocOnly;
        pandocOnly.pandocDocument = true;
        expect(pandocOnly.hasDocumentExtraction());
        ResearchToolchainStatus noDocumentTools;
        noDocumentTools.whisperCpp = true;
        expect(!noDocumentTools.hasDocumentExtraction());

        beginTest("Universal input classifies supported music and learning materials");
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension("wav")), static_cast<int>(Boss3InputKind::Audio));
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension(".MIDI")), static_cast<int>(Boss3InputKind::Midi));
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension("pdf")), static_cast<int>(Boss3InputKind::Pdf));
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension("docx")), static_cast<int>(Boss3InputKind::Document));
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension("txt")), static_cast<int>(Boss3InputKind::Text));
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension("png")), static_cast<int>(Boss3InputKind::Image));
        expectEquals(static_cast<int>(Boss3InputManager::classifyExtension("exe")), static_cast<int>(Boss3InputKind::Unknown));

        beginTest("Universal intake limits and overlap are explicit and bounded");
        expectEquals(Boss3InputManager::maximumInputBytes, (juce::int64) 400 * 1024 * 1024);
        expectEquals(Boss3InputManager::segmentBytes, (juce::int64) 8 * 1024 * 1024);
        expectEquals(Boss3InputManager::overlapBytes, (juce::int64) 1 * 1024 * 1024);
        expect(Boss3InputManager::segmentBytes > Boss3InputManager::overlapBytes);

        beginTest("Staged input manifest can be reopened for bounded worker processing");
        const auto stagingRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP_Boss3InputReload_" + juce::Uuid().toString().removeCharacters("{}-"));
        expect(stagingRoot.createDirectory().wasOk());
        const auto source = stagingRoot.getChildFile("small-lecture.txt");
        expect(source.replaceWithText("A short Odia music theory note for staging."));
        Boss3InputManager inputManager(stagingRoot.getChildFile("Staging"));
        Boss3InputDescriptor staged;
        juce::String stagingError;
        expect(inputManager.stage(source, staged, stagingError), stagingError);
        Boss3InputDescriptor reloaded;
        expect(inputManager.loadStagedDescriptor(staged.inputId, reloaded, stagingError), stagingError);
        expectEquals(reloaded.inputId, staged.inputId);
        expectEquals(reloaded.segments.size(), staged.segments.size());
        expectEquals(reloaded.sha256, staged.sha256);
        juce::File reassembled;
        expect(inputManager.reassembleStagedInput(staged.inputId, reassembled, stagingError), stagingError);
        expectEquals(reassembled.loadFileAsString(), source.loadFileAsString());
        juce::File duplicateOutput;
        expect(!inputManager.reassembleStagedInput(staged.inputId, duplicateOutput, stagingError),
               "Reassembly must not overwrite an existing output file.");
        const auto largeSource = stagingRoot.getChildFile("large-lecture.txt");
        juce::MemoryBlock largeBytes(static_cast<size_t>(Boss3InputManager::segmentBytes + 257));
        auto* rawBytes = static_cast<juce::uint8*>(largeBytes.getData());
        for (size_t i = 0; i < largeBytes.getSize(); ++i)
            rawBytes[i] = static_cast<juce::uint8>((i * 37u + 11u) % 251u);
        expect(largeSource.replaceWithData(largeBytes.getData(), largeBytes.getSize()));
        Boss3InputDescriptor largeStaged;
        expect(inputManager.stage(largeSource, largeStaged, stagingError), stagingError);
        expectEquals(largeStaged.segments.size(), 2);
        juce::File largeReassembled;
        expect(inputManager.reassembleStagedInput(largeStaged.inputId, largeReassembled, stagingError), stagingError);
        expectEquals(juce::SHA256(largeReassembled).toHexString(), largeStaged.sha256);
        expectEquals(largeReassembled.getSize(), largeSource.getSize());

        beginTest("Staged UTF-8 text feeds the bounded music-theory learning index");
        const auto theorySource = stagingRoot.getChildFile("odia-theory.txt");
        expect(theorySource.replaceWithText("ଏହି ପାଠରେ ରାଗ, ତାଳ ଓ ଆଲାପ ବିଷୟରେ ଆଲୋଚନା ଅଛି।\n"));
        Boss3InputDescriptor theoryStaged;
        expect(inputManager.stage(theorySource, theoryStaged, stagingError), stagingError);
        juce::File theoryReassembled;
        expect(inputManager.reassembleStagedInput(theoryStaged.inputId, theoryReassembled, stagingError), stagingError);
        Boss3DocumentLearningResult theoryResult;
        juce::String theoryReport;
        expect(Boss3DocumentLearningIntelligence::review(
            theoryReassembled.loadFileAsString(), theoryStaged.sourceName, theoryResult, theoryReport), theoryReport);
        expect(theoryResult.totalMatches >= 3);
        expect(theoryResult.sourceSha256.isNotEmpty());
        const auto theoryJson = stagingRoot.getChildFile("theory-review.json");
        expect(Boss3DocumentLearningIntelligence::writeReport(theoryResult, theoryJson, theoryReport), theoryReport);
        expect(theoryJson.existsAsFile());
        const auto oversizedManifestFolder = stagingRoot.getChildFile("Staging")
            .getChildFile("0123456789abcdef0123456789abcdef_oversized");
        expect(oversizedManifestFolder.createDirectory().wasOk());
        const auto oversizedManifest = oversizedManifestFolder.getChildFile("input-manifest.json");
        juce::MemoryBlock oversizedManifestBytes(1024 * 1024 + 1);
        expect(oversizedManifest.replaceWithData(oversizedManifestBytes.getData(), oversizedManifestBytes.getSize()));
        const auto recovery = juce::JSON::parse(inputManager.inspectStagingRecovery());
        auto* recoveryObject = recovery.getDynamicObject();
        expect(recoveryObject != nullptr);
        if (recoveryObject != nullptr)
        {
            expectEquals(static_cast<int>(recoveryObject->getProperty("completeCount")), 3,
                "Reassembled outputs must not be mistaken for unexpected files in staging folders.");
            expectEquals(static_cast<int>(recoveryObject->getProperty("invalidCount")), 1,
                "Oversized manifests must be classified invalid without being loaded into memory.");
        }
        expect(stagingRoot.deleteRecursively());

        beginTest("Research protocol does not claim evidence before a source is attached");
        const auto finding = Boss3ResearchEngine::prepareResearch("Analyse an Odia folk lecture recording.");
        expect(finding.methodology.contains("testable claims"));
        expect(finding.limitation.contains("No claim becomes VERIFIED"));
    }
};

static Boss3ToolchainTests boss3ToolchainTests;
