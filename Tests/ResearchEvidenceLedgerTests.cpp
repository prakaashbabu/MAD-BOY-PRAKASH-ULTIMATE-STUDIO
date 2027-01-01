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
        expect(ledger.setReviewStatus(record.evidenceId, EvidenceReviewStatus::Accepted,
                                      "BOSS-2 reviewed."));
        expect(!ledger.setReviewStatus("unknown-evidence-id", EvidenceReviewStatus::Accepted,
                                       "Must not create an orphan review event."));

        juce::String integrityReport;
        expect(ledger.verifySourceIntegrity(record.evidenceId, integrityReport));
        expect(integrityReport.contains("verified"));

        const auto rows = ledger.loadRecords();
        expectEquals(rows.size(), 2);
        expectEquals(rows[0].getProperty("sha256", {}).toString(), record.sha256);
        expectEquals(static_cast<int>(rows[1].getProperty("reviewStatus", -1)),
                     static_cast<int>(EvidenceReviewStatus::Accepted));
        EvidenceReviewStatus latestStatus = EvidenceReviewStatus::Unreviewed;
        juce::String latestNote;
        expect(ledger.latestReviewStatus(record.evidenceId, latestStatus, latestNote));
        expect(latestStatus == EvidenceReviewStatus::Accepted);
        expectEquals(latestNote, juce::String("BOSS-2 reviewed."));
        expect(!ledger.latestReviewStatus({}, latestStatus, latestNote));
        expect(ledger.setReviewStatus(record.evidenceId, EvidenceReviewStatus::NeedsFollowUp,
                                      "Check the source edition."));
        expect(ledger.latestReviewStatus(record.evidenceId, latestStatus, latestNote));
        expect(latestStatus == EvidenceReviewStatus::NeedsFollowUp);
        expectEquals(latestNote, juce::String("Check the source edition."));
        expectEquals(ledger.loadRecords().size(), 3);
        expect(!ledger.setReviewStatus(record.evidenceId,
                                       EvidenceReviewStatus::Accepted, {}));
        expect(source.replaceWithText("Modified after evidence capture."));
        expect(!ledger.verifySourceIntegrity(record.evidenceId, integrityReport));
        expect(integrityReport.contains("changed"));
        root.deleteRecursively();
    }
};

static ResearchEvidenceLedgerTests researchEvidenceLedgerTests;
