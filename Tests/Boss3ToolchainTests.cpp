#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ResearchEngine.h"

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
        expect(report.contains("Pandoc document converter"));
        // Availability is machine-specific; absence must be reported, not treated as a test failure.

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

        beginTest("Research protocol does not claim evidence before a source is attached");
        const auto finding = Boss3ResearchEngine::prepareResearch("Analyse an Odia folk lecture recording.");
        expect(finding.methodology.contains("testable claims"));
        expect(finding.limitation.contains("No claim becomes VERIFIED"));
    }
};

static Boss3ToolchainTests boss3ToolchainTests;
