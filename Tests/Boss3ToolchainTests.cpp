#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3ResearchEngine.h"
#include "../Source/Office/Future/ResearchEvidenceLedger.h"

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

        beginTest("Successful local research extraction is captured in the evidence ledger");
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP_Boss3EvidenceCaptureTests");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());
        const auto source = root.getChildFile("regional-notes.txt");
        expect(source.replaceWithText("Dulduli rhythm notes; source text only, not a verified tala claim."));
        OfficeCore office;
        ResearchEvidenceLedger ledger(root.getChildFile("research-evidence.jsonl"));
        Boss3ResearchEngine research(office, nullptr, &ledger);
        const auto command = "TEXT|" + source.getFullPathName();
        expect(office.send(MemberId::Boss2IntelligentCore, MemberId::Boss3Research,
                           MessageKind::Command, "Read source notes", command, "boss3-evidence-test"));
        expectEquals(research.processPendingCommands(), 1);
        OfficeMessage response;
        expect(office.tryReceive(MemberId::Boss2IntelligentCore, response));
        expect(response.payload.contains("Evidence ledger record:"));
        const auto records = ledger.loadRecords();
        expectEquals(records.size(), 1);
        if (records.size() == 1)
        {
            const auto evidenceId = records[0].getProperty("evidenceId", {}).toString();
            juce::String integrity;
            expect(ledger.verifySourceIntegrity(evidenceId, integrity));
        }
        root.deleteRecursively();
    }
};

static Boss3ToolchainTests boss3ToolchainTests;
