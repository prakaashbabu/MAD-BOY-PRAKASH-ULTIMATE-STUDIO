#include <JuceHeader.h>
#include <atomic>
#include <thread>
#include <vector>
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

        beginTest("Captured source integrity detects same-size tampering");
        juce::String integrityReport;
        expect(ledger.verifySourceIntegrity(record.evidenceId, integrityReport));
        expect(source.replaceWithText("Dulduli rhythm and tala!"));
        expectEquals(source.getSize(), record.byteSize);
        expect(!ledger.verifySourceIntegrity(record.evidenceId, integrityReport));
        expect(integrityReport.contains("SHA-256"));
        expect(source.replaceWithText("Dulduli rhythm and tala."));
        expect(ledger.verifySourceIntegrity(record.evidenceId, integrityReport));

        beginTest("Malformed or truncated JSONL fails closed");
        auto corruptLedgerFile = root.getChildFile("corrupt-evidence.jsonl");
        expect(corruptLedgerFile.replaceWithText("{\"recordType\":\"research-evidence\"}\\n{\"recordType\":"));
        ResearchEvidenceLedger corruptLedger(corruptLedgerFile);
        const auto corruptDiagnostics = corruptLedger.inspectIntegrity();
        expect(!corruptDiagnostics.readable);
        expectEquals(corruptDiagnostics.malformedLineNumber, 2);
        expect(corruptLedger.hasCorruptRecords());
        expect(corruptLedger.loadRecords().isEmpty());
        expect(!corruptLedger.recordSource(source, "text", "UTF-8 extraction",
            "Should not be appended.", "Corrupt ledger must remain unchanged."));
        expect(!corruptLedger.verifySourceIntegrity(record.evidenceId, integrityReport));

        beginTest("SHA-256 matches the standard known-answer vector");
        auto knownAnswer = root.getChildFile("sha256-known-answer.txt");
        expect(knownAnswer.replaceWithText("abc"));
        ResearchEvidenceRecord knownRecord;
        expect(ledger.recordSource(knownAnswer, "text", "UTF-8 extraction",
                                   "abc", "Known-answer fixture.", &knownRecord));
        expectEquals(knownRecord.sha256,
                     juce::String("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

        beginTest("Evidence larger than the former 64 MiB cap is hashed as a stream");
        auto largeSource = root.getChildFile("large-evidence.bin");
        {
            juce::FileOutputStream largeOutput(largeSource);
            expect(largeOutput.openedOk());
            constexpr juce::int64 largeSize = 65LL * 1024 * 1024;
            expect(largeOutput.setPosition(largeSize - 1));
            expect(largeOutput.writeByte(0x5a));
            largeOutput.flush();
            expect(largeOutput.getStatus().wasOk());
        }
        ResearchEvidenceRecord largeRecord;
        expect(ledger.recordSource(largeSource, "binary", "streaming SHA-256",
                                   "Large source metadata only.",
                                   "No extracted content supplied.", &largeRecord));
        expectEquals(largeRecord.byteSize, 65LL * 1024 * 1024);
        expectEquals(largeRecord.sha256.length(), 64);

        beginTest("BOSS-2 review is appended without mutating source evidence");
        expect(ledger.setReviewStatus(record.evidenceId, EvidenceReviewStatus::Accepted,
                                      "BOSS-2 reviewed."));
        const auto rows = ledger.loadRecords();
        expectEquals(rows.size(), 4);
        expectEquals(rows[0].getProperty("sha256", {}).toString(), record.sha256);
        expectEquals(static_cast<int>(rows[3].getProperty("reviewStatus", -1)),
                     static_cast<int>(EvidenceReviewStatus::Accepted));
        expect(!ledger.setReviewStatus(record.evidenceId,
                                       EvidenceReviewStatus::Accepted, {}));

        beginTest("Concurrent Office workers append complete, non-interleaved JSONL records");
        constexpr int concurrentWriters = 12;
        std::vector<juce::File> concurrentSources;
        concurrentSources.reserve(concurrentWriters);
        for (int i = 0; i < concurrentWriters; ++i)
        {
            auto file = root.getChildFile("concurrent-" + juce::String(i) + ".txt");
            expect(file.replaceWithText("Concurrent evidence record " + juce::String(i)));
            concurrentSources.push_back(file);
        }
        std::atomic<int> successfulWrites { 0 };
        std::vector<std::thread> writers;
        writers.reserve(concurrentWriters);
        for (int i = 0; i < concurrentWriters; ++i)
        {
            writers.emplace_back([&, i]
            {
                if (ledger.recordSource(concurrentSources[static_cast<size_t>(i)],
                        "text", "concurrent UTF-8 extraction",
                        "Concurrent evidence record " + juce::String(i),
                        "Thread-safety regression fixture."))
                    ++successfulWrites;
            });
        }
        for (auto& writer : writers)
            if (writer.joinable())
                writer.join();

        expectEquals(successfulWrites.load(), concurrentWriters);
        const auto concurrentRows = ledger.loadRecords();
        expectEquals(concurrentRows.size(), 4 + concurrentWriters,
                     "Every successful writer must contribute one complete JSON object.");
        const auto integrity = ledger.inspectIntegrity();
        expect(integrity.readable, "Concurrent appends must not interleave or corrupt JSONL.");
        expectEquals(integrity.validRecordCount, 4 + concurrentWriters);
        root.deleteRecursively();
    }
};

static ResearchEvidenceLedgerTests researchEvidenceLedgerTests;
