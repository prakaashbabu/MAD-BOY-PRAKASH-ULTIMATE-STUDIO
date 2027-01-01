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

        beginTest("Research protocol does not claim evidence before a source is attached");
        const auto finding = Boss3ResearchEngine::prepareResearch("Analyse an Odia folk lecture recording.");
        expect(finding.methodology.contains("testable claims"));
        expect(finding.limitation.contains("No claim becomes VERIFIED"));
    }
};

static Boss3ToolchainTests boss3ToolchainTests;
