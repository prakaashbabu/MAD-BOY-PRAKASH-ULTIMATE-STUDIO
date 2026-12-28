#include <JuceHeader.h>
#include <cstdint>
#include <cstring>
#include "../Source/Office/Future/OfficeRuntime.h"
#include "../Source/Office/Future/Boss3ResearchEngine.h"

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
    Boss3EvidenceProviderTests() : UnitTest("BOSS-3 evidence provider contract and ledger", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-BOSS3-Provider-Test");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        OfficeRuntime runtime(root.getChildFile("Assistant"), root.getChildFile("office-events.jsonl"));
        DeterministicExtractionProvider provider;
        const auto pdf = root.getChildFile("lecture.pdf");
        expect(pdf.replaceWithText("%PDF-1.4\n%%EOF"));
        const auto wave = root.getChildFile("lecture.wav");
        expect(writeSilentWave(wave));

        beginTest("Extraction provider contract returns source text and provider identity");
        juce::String extracted, pdfProvider;
        expect(provider.extractPdfText(pdf, extracted, pdfProvider));
        expect(extracted.contains("Odia rhythm and Dulduli tala"));
        expectEquals(pdfProvider, juce::String("test-pdf-extractor"));

        beginTest("Audio provider contract returns transcript, language and provider identity");
        juce::String transcript, language, audioProvider;
        expect(provider.transcribeAudio(wave, transcript, language, audioProvider));
        expect(transcript.contains("Sambalpuri folk rhythm"));
        expectEquals(language, juce::String("en"));
        expectEquals(audioProvider, juce::String("test-asr-provider"));

        beginTest("Extracted source is recorded and its review status is persisted");
        ResearchEvidenceRecord evidence;
        expect(runtime.evidenceLedger().recordSource(pdf, "pdf", pdfProvider, extracted,
            "Deterministic test provider; not a production PDF parser.", &evidence));
        expect(evidence.evidenceId.isNotEmpty());
        expect(runtime.evidenceLedger().setReviewStatus(evidence.evidenceId,
            EvidenceReviewStatus::Accepted, "Accepted by the test reviewer."));
        EvidenceReviewStatus status = EvidenceReviewStatus::Unreviewed;
        juce::String reviewNote;
        expect(runtime.evidenceLedger().latestReviewStatus(evidence.evidenceId, status, reviewNote));
        expect(status == EvidenceReviewStatus::Accepted);
        expect(reviewNote.contains("test reviewer"));

        beginTest("Configured extraction failure is surfaced without fabricated transcript text");
        FailingExtractionProvider failing;
        juce::String failedTranscript, failedLanguage, failedProvider;
        expect(!failing.transcribeAudio(wave, failedTranscript, failedLanguage, failedProvider));
        expect(failedTranscript.isEmpty());

        root.deleteRecursively();
    }
};

static Boss3EvidenceProviderTests boss3EvidenceProviderTests;
