#include <JuceHeader.h>
#include "../Source/Office/Future/OfflineEvidenceExtractionProvider.h"

class OfflineEvidenceExtractionProviderTests final : public juce::UnitTest
{
public:
    OfflineEvidenceExtractionProviderTests()
        : UnitTest("BOSS-3 offline evidence provider validation", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;
        OfflineEvidenceExtractionProvider provider;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-OfflineEvidenceProvider-Validation");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        beginTest("Rejects non-PDF input without invoking external tools");
        const auto textFile = root.getChildFile("not-a-pdf.txt");
        expect(textFile.replaceWithText("plain text"));
        juce::String extracted, providerName;
        expect(!provider.extractPdfText(textFile, extracted, providerName));
        expect(extracted.isEmpty());

        beginTest("Rejects missing audio source without claiming ASR");
        const auto missingAudio = root.getChildFile("missing.wav");
        juce::String transcript, language, asrName;
        expect(!provider.transcribeAudio(missingAudio, transcript, language, asrName));
        expect(transcript.isEmpty());

        root.deleteRecursively();
    }
};

static OfflineEvidenceExtractionProviderTests offlineEvidenceExtractionProviderTests;
