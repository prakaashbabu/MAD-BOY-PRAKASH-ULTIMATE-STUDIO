#include <JuceHeader.h>
#include <cstdint>
#include <cstring>
#include "../Source/Office/Boss2IntelligentCore.h"
#include "../Source/Office/Future/Boss3ResearchEngine.h"
#include "../Source/Office/Future/OfficeRuntime.h"

namespace
{
void putLe16(juce::uint8* bytes, int offset, std::uint16_t value)
{
    bytes[offset] = static_cast<juce::uint8>(value & 0xff);
    bytes[offset + 1] = static_cast<juce::uint8>((value >> 8) & 0xff);
}
void putLe32(juce::uint8* bytes, int offset, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<juce::uint8>((value >> (i * 8)) & 0xff);
}
bool writeSilentWave(const juce::File& file)
{
    constexpr int sampleRate = 16000;
    constexpr int sampleCount = 1600;
    constexpr int dataBytes = sampleCount * 2;
    juce::MemoryBlock wav(static_cast<size_t>(44 + dataBytes), true);
    auto* b = static_cast<juce::uint8*>(wav.getData());
    std::memcpy(b, "RIFF", 4); putLe32(b, 4, 36 + dataBytes);
    std::memcpy(b + 8, "WAVEfmt ", 8); putLe32(b, 16, 16);
    putLe16(b, 20, 1); putLe16(b, 22, 1); putLe32(b, 24, sampleRate);
    putLe32(b, 28, sampleRate * 2); putLe16(b, 32, 2); putLe16(b, 34, 16);
    std::memcpy(b + 36, "data", 4); putLe32(b, 40, dataBytes);
    return file.replaceWithData(wav.getData(), wav.getSize());
}
}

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

class FailingExtractionProvider final : public mbp::office::EvidenceExtractionProvider
{
public:
    bool extractPdfText(const juce::File&, juce::String&, juce::String&) override { return false; }
    bool transcribeAudio(const juce::File&, juce::String&, juce::String&, juce::String&) override { return false; }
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

        OfficeRuntime runtime(root.getChildFile("Assistant"), root.getChildFile("office-events.jsonl"));
        auto& boss2 = runtime.boss2();
        auto& boss3 = runtime.coordinator().boss3();
        DeterministicExtractionProvider provider;
        boss3.setExtractionProvider(&provider);

        beginTest("PDF extraction provider output is attached to the BOSS-2 review report");
        const auto pdf = root.getChildFile("lecture.pdf");
        expect(pdf.replaceWithText("%PDF-1.4\n1 0 obj\n<< /Length 22 >>\nstream\nBT (PDF fixture text) Tj ET\nendstream\nendobj\n%%EOF"));
        const auto taskId = boss2.delegateTask(MemberId::Boss3Research,
            "Ingest PDF lecture", "INGEST_PDF:" + pdf.getFullPathName());
        expect(taskId.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* task = boss2.findTask(taskId);
        expect(task != nullptr);
        if (task != nullptr)
        {
            expect(task->latestReport.contains("test-pdf-extractor"));
            expect(task->latestReport.contains("Odia rhythm and Dulduli tala"));
            expect(task->latestReport.contains("BOSS-2 review required"));
            expect(task->status == TaskStatus::AwaitingReview);
        }
        expect(boss2.reviewTask(taskId, true, "PDF evidence accepted after review."));
        const auto pdfLedger = runtime.coordinator().evidenceLedger().loadRecords();
        bool pdfEvidenceAccepted = false;
        for (const auto& item : pdfLedger)
            if (item.getProperty("recordType", {}).toString() == "evidence-review"
                && item.getProperty("reviewStatus", 0).toString().getIntValue() == static_cast<int>(EvidenceReviewStatus::Accepted))
                pdfEvidenceAccepted = true;
        expect(pdfEvidenceAccepted);

        beginTest("A 400 MiB PDF is accepted without loading the full source into memory");
        const auto largePdf = root.getChildFile("large-lecture.pdf");
        {
            auto output = largePdf.createOutputStream();
            expect(output != nullptr);
            if (output != nullptr)
            {
                const char header[] = "%PDF-1.7";
                expect(output->write(header, 8));
                expect(output->setPosition(400LL * 1024 * 1024 - 1));
                output->writeByte('\n');
                output->flush();
            }
        }
        expectEquals(largePdf.getSize(), static_cast<juce::int64>(400LL * 1024 * 1024));
        const auto largePdfTask = boss2.delegateTask(MemberId::Boss3Research,
            "Ingest large PDF lecture", "INGEST_PDF:" + largePdf.getFullPathName());
        expect(largePdfTask.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* largePdfReport = boss2.findTask(largePdfTask);
        expect(largePdfReport != nullptr);
        if (largePdfReport != nullptr)
        {
            expect(largePdfReport->latestReport.contains("test-pdf-extractor"));
            expect(largePdfReport->latestReport.contains("Large PDF accepted"));
        }

        beginTest("Audio lecture reaches ASR provider and attaches transcript to BOSS-2 report");
        const auto wave = root.getChildFile("lecture.wav");
        expect(writeSilentWave(wave));
        const auto audioTask = boss2.delegateTask(MemberId::Boss3Research,
            "Transcribe audio lecture", "INGEST_AUDIO:" + wave.getFullPathName());
        expect(audioTask.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* audioReport = boss2.findTask(audioTask);
        expect(audioReport != nullptr);
        if (audioReport != nullptr)
        {
            expect(audioReport->latestReport.contains("test-asr-provider"));
            expect(audioReport->latestReport.contains("Sambalpuri folk rhythm"));
            expect(audioReport->latestReport.contains("ASR transcript"));
        }
        expect(boss2.reviewTask(audioTask, false, "Audio transcript needs specialist terminology review."));
        const auto audioLedger = runtime.coordinator().evidenceLedger().loadRecords();
        bool audioNeedsFollowUp = false;
        for (const auto& item : audioLedger)
            if (item.getProperty("recordType", {}).toString() == "evidence-review"
                && item.getProperty("reviewStatus", 0).toString().getIntValue() == static_cast<int>(EvidenceReviewStatus::NeedsFollowUp))
                audioNeedsFollowUp = true;
        expect(audioNeedsFollowUp);

        beginTest("ASR provider contract returns transcript, language and provider identity");
        juce::String transcript, language, asrProvider;
        expect(provider.transcribeAudio(wave, transcript, language, asrProvider));
        expect(transcript.contains("Sambalpuri folk rhythm"));
        expectEquals(language, juce::String("en"));
        expectEquals(asrProvider, juce::String("test-asr-provider"));

        beginTest("Configured extraction failure is disclosed instead of implying successful transcription");
        FailingExtractionProvider failingProvider;
        boss3.setExtractionProvider(&failingProvider);
        const auto failedAsrTask = boss2.delegateTask(MemberId::Boss3Research,
            "Transcription provider failure", "INGEST_AUDIO:" + wave.getFullPathName());
        expect(failedAsrTask.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* failedAsrReport = boss2.findTask(failedAsrTask);
        expect(failedAsrReport != nullptr);
        if (failedAsrReport != nullptr)
        {
            expect(failedAsrReport->latestReport.contains(
                "Configured local audio transcription provider did not return a usable transcript."));
            expect(failedAsrReport->latestReport.contains("Audio metadata"));
            expect(!failedAsrReport->latestReport.contains("ASR transcript ("));
        }

        root.deleteRecursively();
    }
};

static Boss3EvidenceProviderTests boss3EvidenceProviderTests;
