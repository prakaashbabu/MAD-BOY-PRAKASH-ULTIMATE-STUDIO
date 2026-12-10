#include <JuceHeader.h>
#include "../Source/Office/Boss2IntelligentCore.h"
#include "../Source/Office/Future/Boss3ResearchEngine.h"

namespace
{
class DeterministicExtractionProvider final : public mbp::office::EvidenceExtractionProvider
{
public:
    bool extractPdfText(const juce::File& source, juce::String& text, juce::String& provider) override
    {
        if (!source.existsAsFile()) return false;
        text = "Extracted source paragraph: Odia rhythm and Dulduli tala. ଓଡ଼ିଆ";
        provider = "test-pdf-extractor";
        return true;
    }

    bool transcribeAudio(const juce::File& source, juce::String& transcript,
                         juce::String& language, juce::String& provider) override
    {
        if (!source.existsAsFile()) return false;
        transcript = "Local ASR transcript: Sambalpuri folk rhythm.";
        language = "en";
        provider = "test-asr-provider";
        return true;
    }
};
}

class Boss3EvidenceProviderTests final : public juce::UnitTest
{
public:
    Boss3EvidenceProviderTests() : UnitTest("BOSS-3 evidence extraction provider integration", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-BOSS3-Provider-Test");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        OfficeCore transport;
        Boss2IntelligentCore boss2(transport);
        Boss3ResearchEngine boss3(transport);
        DeterministicExtractionProvider provider;
        boss3.setExtractionProvider(&provider);

        beginTest("PDF extraction provider output is attached to the BOSS-2 review report");
        const auto pdf = root.getChildFile("lecture.pdf");
        expect(pdf.replaceWithText("%PDF-1.4\n1 0 obj\n<< /Length 22 >>\nstream\nBT (PDF fixture text) Tj ET\nendstream\nendobj\n%%EOF"));
        const auto taskId = boss2.delegateTask(MemberId::Boss3Research,
            "Ingest PDF lecture", "INGEST_PDF:" + pdf.getFullPathName());
        expect(taskId.isNotEmpty());
        expect(boss3.processPendingCommands() > 0);
        expectEquals(boss2.collectReports(), 1);
        const auto* task = boss2.findTask(taskId);
        expect(task != nullptr);
        if (task != nullptr)
        {
            expect(task->latestReport.contains("test-pdf-extractor"));
            expect(task->latestReport.contains("Odia rhythm and Dulduli tala"));
            expect(task->latestReport.contains("BOSS-2 review required"));
            expect(task->status == TaskStatus::AwaitingReview);
        }

        beginTest("ASR provider contract returns transcript, language and provider identity");
        juce::String transcript, language, asrProvider;
        expect(provider.transcribeAudio(pdf, transcript, language, asrProvider));
        expect(transcript.contains("Sambalpuri folk rhythm"));
        expectEquals(language, juce::String("en"));
        expectEquals(asrProvider, juce::String("test-asr-provider"));

        root.deleteRecursively();
    }
};

static Boss3EvidenceProviderTests boss3EvidenceProviderTests;
