#include <JuceHeader.h>
#include "../Source/Office/Future/ResearchEvidenceLedger.h"

class ResearchEvidenceLedgerTests final : public juce::UnitTest
{
public:
    ResearchEvidenceLedgerTests()
        : UnitTest("BOSS-3 Research Evidence Ledger", "Office-BOSS3")
    {
    }

    void runTest() override
    {
        using namespace mbp::office;
        beginTest("Evidence captures source hash, extraction and review events");

        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("MBP_EvidenceLedgerTest");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        auto source = root.getChildFile("lecture.txt");
        expect(source.replaceWithText("Dulduli rhythm and tala."));

        ResearchEvidenceLedger ledger(root.getChildFile("evidence.jsonl"));
        ResearchEvidenceRecord record;
        expect(ledger.recordSource(source, "text", "UTF-8 extraction",
                                   "Dulduli rhythm and tala.",
                                   "No automated cultural verification.", &record));
        expect(record.evidenceId.isNotEmpty());
        expectEquals(record.sha256.length(), 64);
        expectEquals(record.byteSize, source.getSize());

        beginTest("SHA-256 matches the standard known-answer vector");
        auto knownAnswer = root.getChildFile("sha256-known-answer.txt");
        expect(knownAnswer.replaceWithText("abc"));
        ResearchEvidenceRecord knownRecord;
        expect(ledger.recordSource(knownAnswer, "text", "UTF-8 extraction",
                                   "abc", "Known-answer fixture.", &knownRecord));
        expectEquals(knownRecord.sha256,
                     juce::String("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

        beginTest("BOSS-2 review is appended without mutating source evidence");
        expect(ledger.setReviewStatus(record.evidenceId, EvidenceReviewStatus::Accepted,
                                      "BOSS-2 reviewed."));
        const auto rows = ledger.loadRecords();
        expectEquals(rows.size(), 3);
        expectEquals(rows[0].getProperty("sha256", {}).toString(), record.sha256);
        expectEquals(static_cast<int>(rows[2].getProperty("reviewStatus", -1)),
                     static_cast<int>(EvidenceReviewStatus::Accepted));
        expect(!ledger.setReviewStatus(record.evidenceId,
                                       EvidenceReviewStatus::Accepted, {}));
        root.deleteRecursively();
    }
};

static ResearchEvidenceLedgerTests researchEvidenceLedgerTests;
