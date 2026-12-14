#include <JuceHeader.h>
#include <iostream>
#include <memory>
#include "../Source/Office/Boss2IntelligentCore.h"

static juce::var boss2TestProperty(const juce::var& value, const juce::Identifier& key,
                                   const juce::var& fallback = {})
{
    if (const auto* object = value.getDynamicObject())
        return object->hasProperty(key) ? object->getProperty(key) : fallback;
    return fallback;
}

class Boss2IntelligentCoreTests final : public juce::UnitTest
{
public:
    Boss2IntelligentCoreTests() : UnitTest("BOSS-2 Intelligent Core", "Office") {}

    void runEvidenceApprovalTests()
    {
        runEvidenceLedgerCorruptionTests();
        runEvidenceApprovalAndRecoveryTests();
    }

    void runEvidenceLedgerCorruptionTests()
    {
        using namespace mbp::office;
        auto evidenceRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getChildFile("MBP_Boss2EvidenceLedgerCorruptionTest");
        evidenceRoot.deleteRecursively();
        expect(evidenceRoot.createDirectory().wasOk());
        auto sourceFile = evidenceRoot.getChildFile("source.txt");
        expect(sourceFile.replaceWithText("Source used only to verify fail-closed writes."));
        auto corruptLedgerFile = evidenceRoot.getChildFile("corrupt-ledger.jsonl");
        std::cerr << "[BOSS2 CHECKPOINT] entering: Evidence Ledger fails closed on malformed or truncated JSONL" << std::endl;
        beginTest("Evidence Ledger fails closed on malformed or truncated JSONL");
        std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before writing truncated JSONL" << std::endl;
        expect(corruptLedgerFile.replaceWithText("{\"recordType\":\"research-evidence\",\"evidenceId\":"));
        std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: after writing truncated JSONL" << std::endl;
        ResearchEvidenceLedger corruptLedger(corruptLedgerFile);
        std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before isReady" << std::endl;
        expect(corruptLedger.isReady());
        std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before hasCorruptRecords" << std::endl;
        expect(corruptLedger.hasCorruptRecords());
        std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before loadRecords" << std::endl;
        expect(corruptLedger.loadRecords().isEmpty());
        std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: checks complete" << std::endl;

            // A valid prefix followed by a damaged tail must not leak partial records.
            auto mixedLedgerFile = evidenceRoot.getChildFile("mixed-corrupt-ledger.jsonl");
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: before writing valid-prefix plus damaged tail" << std::endl;
            expect(mixedLedgerFile.replaceWithText("{\"recordType\":\"research-evidence\",\"evidenceId\":\"valid-prefix\"}\n{broken"));
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: after writing damaged tail" << std::endl;
            ResearchEvidenceLedger mixedLedger(mixedLedgerFile);
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: before hasCorruptRecords" << std::endl;
            expect(mixedLedger.hasCorruptRecords());
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: before loadRecords" << std::endl;
            expect(mixedLedger.loadRecords().isEmpty());
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: before inspectIntegrity" << std::endl;
            const auto mixedDiagnostics = mixedLedger.inspectIntegrity();
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: after inspectIntegrity" << std::endl;
            expect(!mixedDiagnostics.readable);
            expectEquals(mixedDiagnostics.validRecordCount, 1);
            expectEquals(mixedDiagnostics.malformedLineNumber, 2);
            expect(mixedDiagnostics.malformedLinePreview.startsWith("{broken"));
            std::cerr << "[BOSS2 CHECKPOINT] mixed-ledger: before source file read" << std::endl;
            expect(mixedLedgerFile.loadFileAsString().contains("{broken"));
            std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before recordSource rejection" << std::endl;
            expect(!corruptLedger.recordSource(sourceFile, "text", "UTF-8",
                "Must not append behind a damaged tail.", "Recovery required."));
            std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: after recordSource rejection" << std::endl;
            juce::StringArray corruptIds;
            corruptIds.add("any-evidence-id");
            std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before setReviewStatuses rejection" << std::endl;
            expect(!corruptLedger.setReviewStatuses(corruptIds,
                EvidenceReviewStatus::Accepted, "Must fail closed."));
            std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before verifySourceIntegrity rejection" << std::endl;
            juce::String corruptIntegrity;
            expect(!corruptLedger.verifySourceIntegrity("any-evidence-id", corruptIntegrity));
            std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before latestReviewStatus rejection" << std::endl;
            EvidenceReviewStatus corruptStatus = EvidenceReviewStatus::Unreviewed;
            juce::String corruptNote;
            expect(!corruptLedger.latestReviewStatus("any-evidence-id", corruptStatus, corruptNote));
            std::cerr << "[BOSS2 CHECKPOINT] corrupt-ledger: before final file assertions" << std::endl;
            expect(corruptLedgerFile.loadFileAsString().startsWith("{\"recordType\":"));
            expect(!corruptLedgerFile.loadFileAsString().contains("Must not append"));
            std::cerr << "[BOSS2 CHECKPOINT] malformed/truncated JSONL test complete" << std::endl;
        std::cerr << "[BOSS2 CHECKPOINT] corruption test: before temp-directory cleanup" << std::endl;
        evidenceRoot.deleteRecursively();
        std::cerr << "[BOSS2 CHECKPOINT] corruption test: after temp-directory cleanup" << std::endl;
    }

    void runEvidenceApprovalAndRecoveryTests()
    {
        using namespace mbp::office;
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: entered function" << std::endl;
        auto evidenceRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getChildFile("MBP_Boss2EvidenceApprovalRecoveryTest");
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: before prior-directory cleanup" << std::endl;
        evidenceRoot.deleteRecursively();
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after prior-directory cleanup" << std::endl;
        expect(evidenceRoot.createDirectory().wasOk());
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after directory creation" << std::endl;
        auto evidenceSource = evidenceRoot.getChildFile("research.txt");
        expect(evidenceSource.replaceWithText("Source-backed research finding."));
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after first source write" << std::endl;
        ResearchEvidenceLedger approvalLedger(evidenceRoot.getChildFile("ledger.jsonl"));
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after ledger construction" << std::endl;
        ResearchEvidenceRecord approvalEvidence;
        expect(approvalLedger.recordSource(evidenceSource, "text", "UTF-8",
            "Source-backed research finding.", "Requires domain expert validation.", &approvalEvidence));
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after first recordSource" << std::endl;
        auto sourceTwo = evidenceRoot.getChildFile("research-second.txt");
        expect(sourceTwo.replaceWithText("A separately authored second research source."));
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after second source write" << std::endl;
        ResearchEvidenceRecord secondEvidence;
        expect(approvalLedger.recordSource(sourceTwo, "text", "independent manual review",
            "Second source content.", "Independence requires human review.", &secondEvidence));
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after second recordSource" << std::endl;
        // Keep the Office runtime objects off this already large test stack frame.
        // The recovery scenario has many local JUCE values; constructing OfficeCore
        // inline here exhausted/corrupted the Windows test thread stack in CI.
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: before heap OfficeCore construction" << std::endl;
        auto evidenceOfficeStorage = std::make_unique<OfficeCore>();
        auto& evidenceOffice = *evidenceOfficeStorage;
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after heap OfficeCore construction" << std::endl;
        auto evidenceBossStorage = std::make_unique<Boss2IntelligentCore>(evidenceOffice);
        auto& evidenceBoss = *evidenceBossStorage;
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after heap BOSS-2 construction" << std::endl;
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: before reviewer provider setup" << std::endl;
        evidenceBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after reviewer provider setup" << std::endl;
        evidenceBoss.setResearchEvidenceLedger(&approvalLedger);
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after evidence ledger attachment" << std::endl;
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: before first delegateTask" << std::endl;
        const auto evidenceTask = evidenceBoss.delegateTask(MemberId::Boss3Research,
            "Review sourced research", "Return a report tied to source evidence.");
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after first delegateTask" << std::endl;
        expect(evidenceTask.isNotEmpty());
        OfficeMessage evidenceCommand;
        expect(evidenceOffice.tryReceive(MemberId::Boss3Research, evidenceCommand));
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after first command receive" << std::endl;
        expect(evidenceOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Research report", "Finding with source reference.", evidenceTask));
        expectEquals(evidenceBoss.collectReports(), 1);
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after first report collection" << std::endl;
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: before generic approval rejection" << std::endl;
        const auto genericApprovalAccepted = evidenceBoss.reviewTask(evidenceTask, true, "Generic approval must be blocked.");
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after generic approval rejection" << std::endl;
        expect(!genericApprovalAccepted);
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: before task status lookup" << std::endl;
        const auto* pendingEvidenceTask = evidenceBoss.findTask(evidenceTask);
        std::cerr << "[BOSS2 CHECKPOINT] recovery test: after task status lookup" << std::endl;
        expect(pendingEvidenceTask != nullptr && pendingEvidenceTask->status == TaskStatus::AwaitingReview);
            auto reportRootValue = juce::var(new juce::DynamicObject());
            auto* reportRoot = reportRootValue.getDynamicObject();
            reportRoot->setProperty("schemaVersion", 1);
            auto* claimObject = new juce::DynamicObject();
            claimObject->setProperty("claimId", "claim-accepted");
            claimObject->setProperty("taskType", "music-research");
            claimObject->setProperty("claim", "Two source records support the reviewed finding.");
            juce::Array<juce::var> evidenceItems;
            for (const auto& source : { approvalEvidence, secondEvidence })
            {
                auto* item = new juce::DynamicObject();
                item->setProperty("evidenceId", source.evidenceId);
                item->setProperty("sourceType", "text");
                item->setProperty("method", "source-review");
                item->setProperty("confidence", 0.91);
                item->setProperty("sourceIntegrityVerified", false);
                item->setProperty("independentlyCorroborated", true);
                evidenceItems.add(juce::var(item));
            }
            claimObject->setProperty("evidence", evidenceItems);
            juce::Array<juce::var> claims;
            claims.add(juce::var(claimObject));
            reportRoot->setProperty("claims", claims);
            juce::StringArray provenanceIds, provenanceGroups;
            provenanceIds.add(approvalEvidence.evidenceId); provenanceIds.add(secondEvidence.evidenceId);
            provenanceGroups.add("publisher:regional-archive-A"); provenanceGroups.add("publisher:university-library-B");
            expect(evidenceBoss.reviewEvidenceSourceIndependence(provenanceIds, provenanceGroups,
                "Reviewed the original publications and confirmed separate originating publishers."));
            const auto validationJson = juce::JSON::toString(reportRootValue);
            const auto reportTask = evidenceBoss.delegateTask(MemberId::Boss3Research,
                "Validator-backed review", "Return a schema-v1 PRO VIDYA report.");
            OfficeMessage reportCommand;
            expect(evidenceOffice.tryReceive(MemberId::Boss3Research, reportCommand));
            auto envelopeValue = juce::var(new juce::DynamicObject());
            auto* envelope = envelopeValue.getDynamicObject();
            envelope->setProperty("schemaVersion", 1);
            envelope->setProperty("component", "BOSS-3/PRO VIDYA");
            envelope->setProperty("success", true);
            envelope->setProperty("reviewRequired", true);
            expect(evidenceOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Validator-backed report", juce::JSON::toString(envelopeValue), reportTask));
            expectEquals(evidenceBoss.collectReports(), 1);
            expect(evidenceBoss.reviewTaskWithEvidenceReport(reportTask, validationJson,
                "claim-accepted", "Reviewed two distinct source files and accepted the supported claim."));
            expect(evidenceBoss.findTask(reportTask)->status == TaskStatus::Approved);
            EvidenceReviewStatus acceptedFirst = EvidenceReviewStatus::Unreviewed;
            EvidenceReviewStatus acceptedSecond = EvidenceReviewStatus::Unreviewed;
            juce::String acceptedNote;
            expect(approvalLedger.latestReviewStatus(approvalEvidence.evidenceId, acceptedFirst, acceptedNote));
            expect(approvalLedger.latestReviewStatus(secondEvidence.evidenceId, acceptedSecond, acceptedNote));
            expect(acceptedFirst == EvidenceReviewStatus::Accepted);
            expect(acceptedSecond == EvidenceReviewStatus::Accepted);
            const auto recoveryReport = evidenceBoss.inspectEvidenceApprovalRecovery();
            expect((bool) boss2TestProperty(recoveryReport, "ledgerReadable", false));
            expect(!(bool) boss2TestProperty(recoveryReport, "requiresManualRecovery", true));
            const auto recoveryEntries = boss2TestProperty(recoveryReport, "entries");
            expect(recoveryEntries.isArray());
            bool foundCorrelatedApproved = false;
            if (recoveryEntries.isArray())
                for (const auto& entry : *recoveryEntries.getArray())
                    if (boss2TestProperty(entry, "taskId").toString() == reportTask
                        && boss2TestProperty(entry, "state").toString() == "correlated-approved") foundCorrelatedApproved = true;
            expect(foundCorrelatedApproved);
            const auto correlatedReviews = approvalLedger.findReviewTransactionsForTask(reportTask);
            expectEquals(correlatedReviews.size(), 1);
            if (!correlatedReviews.isEmpty()) {
                expect(boss2TestProperty(correlatedReviews[0], "transactionId").toString().isNotEmpty());
                expectEquals(boss2TestProperty(correlatedReviews[0], "reviewerId").toString(), juce::String("trusted-test-reviewer"));
                expectEquals(boss2TestProperty(correlatedReviews[0], "taskId").toString(), reportTask);
            }
    
            // An evidence-only transaction is surfaced for BOSS-2 reconciliation, never auto-repaired.
            const auto orphanTask = evidenceBoss.delegateTask(MemberId::Boss3Research,
                "Recovery inspection orphan", "Research task used to exercise recovery diagnostics.");
            juce::StringArray orphanEvidenceIds; orphanEvidenceIds.add(approvalEvidence.evidenceId);
            expect(approvalLedger.setReviewStatusesForTask(orphanEvidenceIds, EvidenceReviewStatus::Accepted,
                "Simulated interruption after evidence append.", orphanTask, "trusted-test-reviewer", "orphan-transaction-17"));
            const auto orphanReport = evidenceBoss.inspectEvidenceApprovalRecovery();
            expect((bool) boss2TestProperty(orphanReport, "requiresManualRecovery", false));
            bool foundOrphan = false;
            const auto orphanEntries = boss2TestProperty(orphanReport, "entries");
            if (orphanEntries.isArray())
                for (const auto& entry : *orphanEntries.getArray())
                    if (boss2TestProperty(entry, "transactionId").toString() == "orphan-transaction-17"
                        && boss2TestProperty(entry, "state").toString() == "requires-boss2-reconciliation") foundOrphan = true;
            expect(foundOrphan);
            expect((bool) boss2TestProperty(orphanReport, "readOnly", false));
            expect(!(bool) boss2TestProperty(orphanReport, "automaticRepair", true));
            expect(!evidenceBoss.recordEvidenceRecoveryDisposition(orphanTask, "orphan-transaction-17",
                "confirm-accepted", "No trusted reviewer is installed in this test fixture."));
            evidenceBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
            expect(evidenceBoss.recordEvidenceRecoveryDisposition(orphanTask, "orphan-transaction-17",
                "manual-investigation", "Inspect original office journal before deciding whether to retry."));
            expect(!evidenceBoss.recordEvidenceRecoveryDisposition(orphanTask, "orphan-transaction-17",
                "mark-rejected", "A second conflicting disposition must be blocked."));
            const auto dispositionReport = evidenceBoss.inspectEvidenceApprovalRecovery();
            bool foundDisposition = false;
            const auto dispositionEntries = boss2TestProperty(dispositionReport, "entries");
            if (dispositionEntries.isArray())
                for (const auto& entry : *dispositionEntries.getArray())
                    if (boss2TestProperty(entry, "transactionId").toString() == "orphan-transaction-17"
                        && boss2TestProperty(entry, "recoveryDisposition").toString() == "disposition=manual-investigation")
                        foundDisposition = true;
            expect(foundDisposition);
            expect(evidenceBoss.findTask(orphanTask)->status == TaskStatus::Dispatched);
            const auto preflight = evidenceBoss.inspectEvidenceRecoveryPreflight(orphanTask, "orphan-transaction-17");
            expect((bool) boss2TestProperty(preflight, "readOnly", false));
            expect(!(bool) boss2TestProperty(preflight, "actionPerformed", true));
            expect(!(bool) boss2TestProperty(preflight, "preflightPassed", true));
            const auto preflightBlockers = boss2TestProperty(preflight, "blockers");
            bool blockedManualDisposition = false;
            if (preflightBlockers.isArray())
                for (const auto& blocker : *preflightBlockers.getArray())
                    if (blocker.toString() == "manual-investigation-disposition-does-not-authorize-status-change")
                        blockedManualDisposition = true;
            expect(blockedManualDisposition);
            expect(!evidenceBoss.prepareEvidenceRecoveryApplication(orphanTask, "orphan-transaction-17",
                "Must not prepare while manual investigation is required."));
            expect(evidenceBoss.findTask(orphanTask)->status == TaskStatus::Dispatched);
            const auto stillReadOnly = evidenceBoss.inspectEvidenceApprovalRecovery();
            bool orphanRemainsUnprepared = false;
            const auto stillEntries = boss2TestProperty(stillReadOnly, "entries");
            if (stillEntries.isArray())
                for (const auto& entry : *stillEntries.getArray())
                    if (boss2TestProperty(entry, "transactionId").toString() == "orphan-transaction-17"
                        && !(bool) boss2TestProperty(entry, "applicationPrepared", true)) orphanRemainsUnprepared = true;
            expect(orphanRemainsUnprepared);
    
            // A distinct transaction exercises the prepared-intent Phase 2 inspection.
            const auto preparedTask = evidenceBoss.delegateTask(MemberId::Boss3Research,
                "Prepared recovery inspection", "Research task for prepared recovery preflight.");
            OfficeMessage preparedCommand;
            expect(evidenceOffice.tryReceive(MemberId::Boss3Research, preparedCommand));
            auto* preparedEnvelope = new juce::DynamicObject();
            preparedEnvelope->setProperty("schemaVersion", 1);
            preparedEnvelope->setProperty("component", "BOSS-3/PRO VIDYA");
            preparedEnvelope->setProperty("success", true);
            preparedEnvelope->setProperty("reviewRequired", true);
            expect(evidenceOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Prepared recovery report", juce::JSON::toString(juce::var(preparedEnvelope)), preparedTask));
            expectEquals(evidenceBoss.collectReports(), 1);
            expect(approvalLedger.setReviewStatusesForTask(orphanEvidenceIds, EvidenceReviewStatus::Accepted,
                "Simulated accepted evidence before interrupted Office transition.", preparedTask,
                "trusted-test-reviewer", "prepared-transaction-18"));
            expect(evidenceBoss.recordEvidenceRecoveryDisposition(preparedTask, "prepared-transaction-18",
                "confirm-accepted", "Confirm the source-verified evidence acceptance after reviewing the journals."));
            expect(evidenceBoss.prepareEvidenceRecoveryApplication(preparedTask, "prepared-transaction-18",
                "Explicitly authorize the recorded recovery intent for later controlled application."));
            const auto preparedInspection = evidenceBoss.inspectPreparedEvidenceRecoveryApplication(
                preparedTask, "prepared-transaction-18");
            expect((bool) boss2TestProperty(preparedInspection, "readOnly", false));
            expect(!(bool) boss2TestProperty(preparedInspection, "actionPerformed", true));
            expect(!(bool) boss2TestProperty(preparedInspection, "automaticApplication", true));
            expect((bool) boss2TestProperty(preparedInspection, "prepared", false));
            expect((bool) boss2TestProperty(preparedInspection, "readyForExplicitApply", false));
            expect(evidenceBoss.findTask(preparedTask)->status == TaskStatus::AwaitingReview);
            EvidenceReviewStatus preparedEvidenceStatus = EvidenceReviewStatus::Unreviewed;
            expect(approvalLedger.latestReviewStatus(approvalEvidence.evidenceId, preparedEvidenceStatus, acceptedNote));
            expect(preparedEvidenceStatus == EvidenceReviewStatus::Accepted);
            const auto recoveryPlan = evidenceBoss.buildEvidenceRecoveryApplicationPlan(
                preparedTask, "prepared-transaction-18");
            expect((bool) boss2TestProperty(recoveryPlan, "readOnly", false));
            expect(!(bool) boss2TestProperty(recoveryPlan, "actionPerformed", true));
            expect(!(bool) boss2TestProperty(recoveryPlan, "canApply", true));
            expect((bool) boss2TestProperty(recoveryPlan, "planReady", false));
            expectEquals((int) boss2TestProperty(recoveryPlan, "targetEvidenceReviewStatus", -1),
                (int) EvidenceReviewStatus::Accepted);
            expect(boss2TestProperty(recoveryPlan, "targetTaskTransition").toString() == "approve-boss3-research-task");
            expect(evidenceBoss.findTask(preparedTask)->status == TaskStatus::AwaitingReview);
            expect(approvalLedger.latestReviewStatus(approvalEvidence.evidenceId, preparedEvidenceStatus, acceptedNote));
            expect(preparedEvidenceStatus == EvidenceReviewStatus::Accepted);
    
            // Invalid IDs reject the entire batch before any review event is appended.
            const auto ledgerRowsBeforeInvalidBatch = approvalLedger.loadRecords().size();
            juce::StringArray invalidBatchIds;
            invalidBatchIds.add(approvalEvidence.evidenceId);
            invalidBatchIds.add("missing-evidence-id");
            expect(!approvalLedger.setReviewStatuses(invalidBatchIds,
                EvidenceReviewStatus::Rejected, "This batch must be rejected."));
            expectEquals(approvalLedger.loadRecords().size(), ledgerRowsBeforeInvalidBatch);
    
            const auto duplicateTask = evidenceBoss.delegateTask(MemberId::Boss3Research,
                "Duplicate-source rejection", "Return another research report.");
            OfficeMessage duplicateCommand;
            expect(evidenceOffice.tryReceive(MemberId::Boss3Research, duplicateCommand));
            expect(evidenceOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Duplicate-source report", juce::JSON::toString(envelopeValue), duplicateTask));
            expectEquals(evidenceBoss.collectReports(), 1);
            auto* duplicateClaim = new juce::DynamicObject();
            duplicateClaim->setProperty("claimId", "duplicate-claim");
            duplicateClaim->setProperty("tier", "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW");
            duplicateClaim->setProperty("confidence", 0.95);
            duplicateClaim->setProperty("validEvidenceCount", 2);
            duplicateClaim->setProperty("independentSourceCount", 2);
            duplicateClaim->setProperty("conflictDetected", false);
            juce::Array<juce::var> repeatedIds;
            repeatedIds.add(approvalEvidence.evidenceId);
            repeatedIds.add(approvalEvidence.evidenceId);
            duplicateClaim->setProperty("evidenceIds", repeatedIds);
            duplicateClaim->setProperty("independentEvidenceIds", repeatedIds);
            juce::Array<juce::var> duplicateClaims;
            duplicateClaims.add(juce::var(duplicateClaim));
            reportRoot->setProperty("claims", duplicateClaims);
            expect(!evidenceBoss.reviewTaskWithEvidenceReport(duplicateTask,
                juce::JSON::toString(reportRootValue), "duplicate-claim",
                "Duplicate source IDs must not count as independent evidence."));
            expect(evidenceBoss.findTask(duplicateTask)->status == TaskStatus::AwaitingReview);
    
            std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 rejects validator count fields that disagree with evidence ID lists" << std::endl;
            beginTest("BOSS-2 rejects validator count fields that disagree with evidence ID lists");
            auto* mismatchedClaim = new juce::DynamicObject();
            mismatchedClaim->setProperty("claimId", "mismatched-counts");
            mismatchedClaim->setProperty("tier", "ACCEPTANCE_ELIGIBLE_FOR_BOSS2_REVIEW");
            mismatchedClaim->setProperty("confidence", 0.95);
            mismatchedClaim->setProperty("validEvidenceCount", 99);
            mismatchedClaim->setProperty("independentSourceCount", 99);
            mismatchedClaim->setProperty("conflictDetected", false);
            juce::Array<juce::var> mismatchEvidenceIds, mismatchIndependentIds;
            mismatchEvidenceIds.add(approvalEvidence.evidenceId);
            mismatchEvidenceIds.add(secondEvidence.evidenceId);
            mismatchIndependentIds.add(approvalEvidence.evidenceId);
            mismatchIndependentIds.add(secondEvidence.evidenceId);
            mismatchedClaim->setProperty("evidenceIds", mismatchEvidenceIds);
            mismatchedClaim->setProperty("independentEvidenceIds", mismatchIndependentIds);
            juce::Array<juce::var> mismatchedClaims;
            mismatchedClaims.add(juce::var(mismatchedClaim));
            reportRoot->setProperty("claims", mismatchedClaims);
            const auto mismatchTask = evidenceBoss.delegateTask(MemberId::Boss3Research,
                "Mismatched report count rejection", "Return a report with internally inconsistent counts.");
            OfficeMessage mismatchCommand;
            expect(evidenceOffice.tryReceive(MemberId::Boss3Research, mismatchCommand));
            expect(evidenceOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Mismatched report", juce::JSON::toString(envelopeValue), mismatchTask));
            expectEquals(evidenceBoss.collectReports(), 1);
            expect(!evidenceBoss.reviewTaskWithEvidenceReport(mismatchTask,
                juce::JSON::toString(reportRootValue), "mismatched-counts",
                "Inconsistent validator counts must be rejected."));
            expect(evidenceBoss.findTask(mismatchTask)->status == TaskStatus::AwaitingReview);
    
            expect(evidenceBoss.reviewTaskWithEvidence(evidenceTask, approvalEvidence.evidenceId,
                true, "Source verified and finding accepted."));
            expect(evidenceBoss.findTask(evidenceTask)->status == TaskStatus::Approved);
            expect(evidenceBoss.decisionLog().back().event == DecisionEventType::TaskApproved);
    
            const auto composerEvidenceTask = evidenceBoss.delegateTask(MemberId::Boss1Composer,
                "Composer report", "Return a composition report.");
            OfficeMessage composerEvidenceCommand;
            expect(evidenceOffice.tryReceive(MemberId::Boss1Composer, composerEvidenceCommand));
            expect(evidenceOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Composer report", "Composition draft ready.", composerEvidenceTask));
            expectEquals(evidenceBoss.collectReports(), 1);
            expect(!evidenceBoss.reviewTaskWithEvidence(composerEvidenceTask, approvalEvidence.evidenceId,
                true, "A BOSS-1 task must not be approved through the BOSS-3 evidence gate."));
            expect(evidenceBoss.findTask(composerEvidenceTask)->status == TaskStatus::AwaitingReview);
            evidenceRoot.deleteRecursively();
    }
    void runTest() override
    {
        using namespace mbp::office;

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 parses BPM in prefix and suffix forms and clamps to style range" << std::endl;
        beginTest("BOSS-2 parses BPM in prefix and suffix forms and clamps to style range");
        std::cerr << "[BOSS2 CHECKPOINT] BPM: construct OfficeCore" << std::endl;
        OfficeCore bpmOffice;
        std::cerr << "[BOSS2 CHECKPOINT] BPM: construct BOSS-2" << std::endl;
        Boss2IntelligentCore bpmBoss(bpmOffice);
        std::cerr << "[BOSS2 CHECKPOINT] BPM: set reviewer" << std::endl;
        bpmBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        std::cerr << "[BOSS2 CHECKPOINT] BPM: build suffix 110" << std::endl;
        const auto bpmAfter = bpmBoss.buildMusicPresetFor("Sambalpuri folk song, 110 BPM");
        std::cerr << "[BOSS2 CHECKPOINT] BPM: build prefix 115" << std::endl;
        const auto bpmBefore = bpmBoss.buildMusicPresetFor("Sambalpuri folk song, BPM 115");
        std::cerr << "[BOSS2 CHECKPOINT] BPM: build clamp 190" << std::endl;
        const auto bpmTooFast = bpmBoss.buildMusicPresetFor("Sambalpuri folk song, 190 BPM");
        std::cerr << "[BOSS2 CHECKPOINT] BPM: build invalid 0" << std::endl;
        const auto bpmInvalid = bpmBoss.buildMusicPresetFor("Sambalpuri folk song, BPM 0");
        std::cerr << "[BOSS2 CHECKPOINT] BPM: verify results" << std::endl;
        expectWithinAbsoluteError(bpmAfter.defaultBpm, 110.0, 0.001);
        expectWithinAbsoluteError(bpmBefore.defaultBpm, 115.0, 0.001);
        expectWithinAbsoluteError(bpmTooFast.defaultBpm, 125.0, 0.001);
        expectWithinAbsoluteError(bpmInvalid.defaultBpm, 100.0, 0.001);

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 delegates work to approved Office members" << std::endl;
        beginTest("BOSS-2 delegates work to approved Office members");
        OfficeCore office;
        Boss2IntelligentCore boss2(office);
        boss2.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto taskId = boss2.delegateTask(MemberId::Boss1Composer,
                                               "Compose motif",
                                               "Create an eight-bar melodic motif.");
        expect(taskId.isNotEmpty());
        expectEquals(static_cast<int>(boss2.taskCount()), 1);
        expect(boss2.findTask(taskId) != nullptr);
        expectEquals(static_cast<int>(boss2.findTask(taskId)->status),
                     static_cast<int>(TaskStatus::Dispatched));

        OfficeMessage command;
        expect(office.tryReceive(MemberId::Boss1Composer, command));
        expectEquals(command.correlationId, taskId);
        expectEquals(command.subject, juce::String("Compose motif"));
        expect(command.sender == MemberId::Boss2IntelligentCore);

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 rejects invalid assignments" << std::endl;
        beginTest("BOSS-2 rejects invalid assignments");
        expect(boss2.delegateTask(MemberId::Boss2IntelligentCore, "Self task", "Invalid").isEmpty());
        expect(boss2.delegateTask(MemberId::Boss3Research, {}, "Missing title").isEmpty());
        expect(boss2.delegateTask(MemberId::ChamberAssistant, "Missing instructions", {}).isEmpty());
        expectEquals(static_cast<int>(boss2.taskCount()), 1);

        std::cerr << "[BOSS2 CHECKPOINT] entering: Reports are matched to the task and await BOSS-2 review" << std::endl;
        beginTest("Reports are matched to the task and await BOSS-2 review");
        expect(office.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                           MessageKind::Report, "Motif ready",
                           "Draft motif attached.", taskId));
        expectEquals(boss2.collectReports(), 1);
        expectEquals(static_cast<int>(boss2.findTask(taskId)->status),
                     static_cast<int>(TaskStatus::AwaitingReview));
        expectEquals(boss2.findTask(taskId)->latestReport,
                     juce::String("Draft motif attached."));

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 refuses empty reports as review evidence" << std::endl;
        beginTest("BOSS-2 refuses empty reports as review evidence");
        OfficeCore emptyReportOffice;
        Boss2IntelligentCore emptyReportBoss(emptyReportOffice);
        emptyReportBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto emptyReportTask = emptyReportBoss.delegateTask(MemberId::Boss3Research,
            "Evidence required", "Return findings with evidence.");
        expect(emptyReportTask.isNotEmpty());
        OfficeMessage emptyReportCommand;
        expect(emptyReportOffice.tryReceive(MemberId::Boss3Research, emptyReportCommand));
        expect(emptyReportOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Blank report", "   \n  ", emptyReportTask));
        expectEquals(emptyReportBoss.collectReports(), 1);
        expectEquals(static_cast<int>(emptyReportBoss.findTask(emptyReportTask)->status),
                     static_cast<int>(TaskStatus::Dispatched));
        expect(emptyReportBoss.findTask(emptyReportTask)->latestReport.isEmpty());
        expect(!emptyReportBoss.reviewTask(emptyReportTask, true, "Cannot approve missing evidence."));
        expect(emptyReportBoss.decisionLog().back().note.contains("Empty report rejected"));

        runEvidenceApprovalTests();

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 can return work for revision and later approve it" << std::endl;
        beginTest("BOSS-2 can return work for revision and later approve it");
        expect(!boss2.reviewTask(taskId, false, {}));
        expect(boss2.reviewTask(taskId, false, "Revise the ending cadence."));
        expectEquals(static_cast<int>(boss2.findTask(taskId)->status),
                     static_cast<int>(TaskStatus::NeedsRevision));
        expect(office.tryReceive(MemberId::Boss1Composer, command));
        expect(command.kind == MessageKind::Command);
        expectEquals(command.correlationId, taskId);
        expectEquals(command.payload, juce::String("Revise the ending cadence."));
        expect(office.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                           MessageKind::Report, "Revision ready",
                           "Updated motif submitted.", taskId));
        expectEquals(boss2.collectReports(), 1);
        expect(boss2.reviewTask(taskId, true, "Approved by BOSS-2."));
        expectEquals(static_cast<int>(boss2.findTask(taskId)->status),
                     static_cast<int>(TaskStatus::Approved));
        expect(!boss2.reviewTask("unknown-task", true));
        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 approval fails closed without authenticated reviewer identity" << std::endl;
        beginTest("BOSS-2 approval fails closed without authenticated reviewer identity");
        OfficeCore unauthOffice;
        Boss2IntelligentCore unauthBoss(unauthOffice);
        const auto unauthTask = unauthBoss.delegateTask(MemberId::Boss1Composer,
            "Unauthenticated approval", "Return a draft.");
        OfficeMessage unauthCommand;
        expect(unauthOffice.tryReceive(MemberId::Boss1Composer, unauthCommand));
        expect(unauthOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Draft", "Draft complete.", unauthTask));
        expectEquals(unauthBoss.collectReports(), 1);
        expect(!unauthBoss.reviewTask(unauthTask, true, "Must not approve without identity."));
        expect(unauthBoss.findTask(unauthTask)->status == TaskStatus::AwaitingReview);
        unauthBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        expect(unauthBoss.reviewTask(unauthTask, true, "Authenticated approval test."));
        expect(unauthBoss.decisionLog().back().note.startsWith("Authenticated reviewer trusted-test-reviewer:"));

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 approval requires an explicit rationale" << std::endl;
        beginTest("BOSS-2 approval requires an explicit rationale");
        const auto rationaleTask = boss2.delegateTask(MemberId::Boss1Composer,
            "Rationale required", "Submit a short composition draft.");
        expect(office.tryReceive(MemberId::Boss1Composer, command));
        expect(office.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Draft ready", "Draft submitted.", rationaleTask));
        expectEquals(boss2.collectReports(), 1);
        expect(!boss2.reviewTask(rationaleTask, true, {}));
        expectEquals(static_cast<int>(boss2.findTask(rationaleTask)->status),
                     static_cast<int>(TaskStatus::AwaitingReview));
        expect(boss2.reviewTask(rationaleTask, true, "BOSS-2 reviewed the draft and approved its cadence."));


        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 prioritises urgent work and skips approved tasks" << std::endl;
        beginTest("BOSS-2 prioritises urgent work and skips approved tasks");
        OfficeCore priorityOffice;
        Boss2IntelligentCore priorityBoss(priorityOffice);
        priorityBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto lowId = priorityBoss.delegateTask(MemberId::Boss1Composer,
            "Low priority", "Do this later.", TaskPriority::Low);
        const auto urgentId = priorityBoss.delegateTask(MemberId::Boss3Research,
            "Critical research", "Investigate this immediately.", TaskPriority::Critical);
        const auto normalId = priorityBoss.delegateTask(MemberId::ChamberAssistant,
            "Normal office task", "Organise project notes.", TaskPriority::Normal);
        expectEquals(priorityBoss.nextTaskForAttention()->taskId, urgentId);
        // Approve the critical task before checking that completed work is skipped.
        expect(priorityOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Critical research complete", "{\"schemaVersion\":1,\"component\":\"BOSS-3/PRO VIDYA\",\"success\":true,\"reviewRequired\":true,\"reportText\":\"Urgent findings submitted.\"}", urgentId));
        expectEquals(priorityBoss.collectReports(), 1);
        expect(priorityBoss.reviewTask(urgentId, true, "Critical task completed and approved."));
        expect(priorityBoss.setTaskPriority(lowId, TaskPriority::High));
        expectEquals(priorityBoss.nextTaskForAttention()->taskId, lowId);
        expect(!priorityBoss.setTaskPriority("missing", TaskPriority::Critical));
        expect(priorityBoss.nextTaskForAttention() != nullptr);
        expect(priorityBoss.findTask(normalId) != nullptr);

        std::cerr << "[BOSS2 CHECKPOINT] entering: Dependent tasks stay blocked until prerequisite approval" << std::endl;
        beginTest("Dependent tasks stay blocked until prerequisite approval");
        OfficeCore dependencyOffice;
        Boss2IntelligentCore dependencyBoss(dependencyOffice);
        dependencyBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto researchId = dependencyBoss.delegateTask(MemberId::Boss3Research,
            "Research instrument", "Confirm the instrument range.");
        const auto composeId = dependencyBoss.delegateTask(MemberId::Boss1Composer,
            "Compose with confirmed range", "Write the motif using the research result.",
            TaskPriority::High, researchId);
        expect(researchId.isNotEmpty());
        expect(composeId.isNotEmpty());
        expectEquals(static_cast<int>(dependencyBoss.findTask(composeId)->status),
                     static_cast<int>(TaskStatus::Blocked));
        expectEquals(dependencyBoss.findTask(composeId)->prerequisiteTaskId, researchId);
        expect(!dependencyBoss.nextTaskForAttention()->taskId.isEmpty()
               && dependencyBoss.nextTaskForAttention()->taskId == researchId);

        OfficeMessage dependencyCommand;
        expect(dependencyOffice.tryReceive(MemberId::Boss3Research, dependencyCommand));
        expect(!dependencyOffice.tryReceive(MemberId::Boss1Composer, dependencyCommand));
        expect(dependencyOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Research complete", "{\"schemaVersion\":1,\"component\":\"BOSS-3/PRO VIDYA\",\"success\":true,\"reviewRequired\":true,\"reportText\":\"Confirmed range: C2-C6.\"}", researchId));
        expectEquals(dependencyBoss.collectReports(), 1);
        expect(dependencyBoss.reviewTask(researchId, true, "Research approved."));
        expectEquals(static_cast<int>(dependencyBoss.findTask(composeId)->status),
                     static_cast<int>(TaskStatus::Dispatched));
        expect(dependencyOffice.tryReceive(MemberId::Boss1Composer, dependencyCommand));
        expectEquals(dependencyCommand.correlationId, composeId);
        expectEquals(dependencyCommand.subject, juce::String("Compose with confirmed range"));

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 rejects unknown prerequisites" << std::endl;
        beginTest("BOSS-2 rejects unknown prerequisites");
        expect(dependencyBoss.delegateTask(MemberId::Boss1Composer,
            "Invalid dependent task", "Cannot start.", TaskPriority::Normal,
            "not-a-real-task").isEmpty());


        std::cerr << "[BOSS2 CHECKPOINT] entering: Task lifecycle: failure, retry, reassignment and cancellation" << std::endl;
        beginTest("Task lifecycle: failure, retry, reassignment and cancellation");
        OfficeCore lifecycleOffice;
        Boss2IntelligentCore lifecycleBoss(lifecycleOffice);
        lifecycleBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto failedId = lifecycleBoss.delegateTask(MemberId::Boss1Composer,
            "Lifecycle retry", "Complete the composition.");
        expect(failedId.isNotEmpty());
        // Consume the original dispatch before testing the retry dispatch.
        // The message bus is FIFO per recipient, so otherwise the first receive
        // observes the original command rather than the retry command.
        OfficeMessage initialLifecycleCommand;
        expect(lifecycleOffice.tryReceive(MemberId::Boss1Composer, initialLifecycleCommand));
        expectEquals(initialLifecycleCommand.correlationId, failedId);
        expect(!lifecycleBoss.markTaskFailed(failedId, {}));
        expect(lifecycleBoss.markTaskFailed(failedId, "Composer process failed."));
        expectEquals(static_cast<int>(lifecycleBoss.findTask(failedId)->status),
                     static_cast<int>(TaskStatus::Failed));
        expectEquals(lifecycleBoss.findTask(failedId)->failureReason,
                     juce::String("Composer process failed."));
        expect(lifecycleBoss.nextTaskForAttention() == nullptr);
        expect(!lifecycleBoss.retryTask("unknown-task"));
        expect(lifecycleBoss.retryTask(failedId));
        expectEquals(static_cast<int>(lifecycleBoss.findTask(failedId)->status),
                     static_cast<int>(TaskStatus::Dispatched));
        expect(lifecycleBoss.findTask(failedId)->failureReason.isEmpty());
        expect(lifecycleOffice.tryReceive(MemberId::Boss1Composer, command));
        expectEquals(command.subject, juce::String("Retry: Lifecycle retry"));

        const auto reassignedId = lifecycleBoss.delegateTask(MemberId::Boss1Composer,
            "Reassign me", "Prepare the first draft.");
        expect(reassignedId.isNotEmpty());
        expect(lifecycleBoss.reassignTask(reassignedId, MemberId::Boss3Research,
                                          "Composer workload balancing."));
        expect(lifecycleBoss.findTask(reassignedId)->assignee == MemberId::Boss3Research);
        expect(lifecycleOffice.tryReceive(MemberId::Boss1Composer, command));
        expect(lifecycleOffice.tryReceive(MemberId::Boss3Research, command));
        expectEquals(command.subject, juce::String("Reassigned: Reassign me"));
        expect(!lifecycleBoss.reassignTask(reassignedId, MemberId::Boss2IntelligentCore,
                                           "Invalid self assignment."));
        expect(!lifecycleBoss.reassignTask(reassignedId, MemberId::ChamberAssistant, {}));

        const auto cancelledId = lifecycleBoss.delegateTask(MemberId::ChamberAssistant,
            "Cancel me", "This task is no longer required.");
        expect(cancelledId.isNotEmpty());
        expect(lifecycleBoss.cancelTask(cancelledId, "Superseded by a newer plan."));
        expectEquals(static_cast<int>(lifecycleBoss.findTask(cancelledId)->status),
                     static_cast<int>(TaskStatus::Cancelled));
        expect(!lifecycleBoss.cancelTask(cancelledId, "Cancel twice."));
        expect(!lifecycleBoss.retryTask(cancelledId));
        expect(!lifecycleBoss.markTaskFailed(cancelledId, "Already cancelled."));
        expect(lifecycleBoss.decisionLog().back().event == DecisionEventType::TaskCancelled);

        const auto blockedId = lifecycleBoss.delegateTask(MemberId::Boss1Composer,
            "Blocked reassignment", "Wait for research.", TaskPriority::Normal,
            reassignedId);
        expect(blockedId.isNotEmpty());
        expectEquals(static_cast<int>(lifecycleBoss.findTask(blockedId)->status),
                     static_cast<int>(TaskStatus::Blocked));
        expect(lifecycleBoss.reassignTask(blockedId, MemberId::ChamberAssistant,
                                          "Assistant will handle after prerequisite."));
        expect(lifecycleBoss.findTask(blockedId)->assignee == MemberId::ChamberAssistant);


        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 requests progress and separates status updates from final reports" << std::endl;
        beginTest("BOSS-2 requests progress and separates status updates from final reports");
        OfficeCore statusOffice;
        Boss2IntelligentCore statusBoss(statusOffice);
        statusBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto statusTask = statusBoss.delegateTask(MemberId::Boss3Research,
            "Progress monitored task", "Research the plugin architecture.");
        expect(statusTask.isNotEmpty());
        expect(statusOffice.tryReceive(MemberId::Boss3Research, command));
        expect(command.kind == MessageKind::Command);
        expect(statusBoss.requestTaskStatus(statusTask));
        expect(statusOffice.tryReceive(MemberId::Boss3Research, command));
        expect(command.kind == MessageKind::Request);
        expectEquals(command.correlationId, statusTask);
        expect(statusOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::StatusUpdate, "Research progress", "About 40 percent complete.",
            statusTask));
        expectEquals(statusBoss.collectReports(), 1);
        expectEquals(static_cast<int>(statusBoss.findTask(statusTask)->status),
                     static_cast<int>(TaskStatus::Dispatched));
        expectEquals(statusBoss.findTask(statusTask)->latestStatusUpdate,
                     juce::String("About 40 percent complete."));
        expect(statusBoss.taskCountForMember(MemberId::Boss3Research) == 1);
        expect(statusBoss.taskCountByStatus(TaskStatus::Dispatched) == 1);
        expect(statusOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Research finished", "{\"schemaVersion\":1,\"component\":\"BOSS-3/PRO VIDYA\",\"success\":true,\"reviewRequired\":true,\"reportText\":\"Architecture report attached.\"}",
            statusTask));
        expectEquals(statusBoss.collectReports(), 1);
        expectEquals(static_cast<int>(statusBoss.findTask(statusTask)->status),
                     static_cast<int>(TaskStatus::AwaitingReview));
        expect(!statusBoss.requestTaskStatus(statusTask));
        expect(statusBoss.reviewTask(statusTask, true, "Research accepted."));
        expect(statusBoss.taskCountByStatus(TaskStatus::Approved) == 1);


        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 structured report and Composer routing gate" << std::endl;
        beginTest("BOSS-2 structured report and Composer routing gate");
        OfficeCore routeOffice; Boss2IntelligentCore routeBoss(routeOffice);
        routeBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto routeResearchId=routeBoss.delegateTask(MemberId::Boss3Research,"Research groove","Review groove evidence.");
        OfficeMessage workerCommand; expect(routeOffice.tryReceive(MemberId::Boss3Research,workerCommand));
        auto* routeEnvelope=new juce::DynamicObject();
        routeEnvelope->setProperty("schemaVersion",1);
        routeEnvelope->setProperty("component","BOSS-3/PRO VIDYA");
        routeEnvelope->setProperty("success",true);
        routeEnvelope->setProperty("reviewRequired",true);
        routeEnvelope->setProperty("reportText","Reviewed groove findings.");
        expect(routeOffice.send(MemberId::Boss3Research,MemberId::Boss2IntelligentCore,
            MessageKind::Report,"PRO VIDYA report",juce::JSON::toString(juce::var(routeEnvelope),true),routeResearchId));
        expectEquals(routeBoss.collectReports(),1);
        expectEquals(routeBoss.findTask(routeResearchId)->reportSchemaVersion,1);
        expect(routeBoss.findTask(routeResearchId)->reportRequiresReview);
        expect(routeBoss.reviewTask(routeResearchId,true,"BOSS-2 reviewed."));
        const auto composerId=routeBoss.delegateComposerFromApprovedResearch(
            routeResearchId,"Compose groove","Create a short draft.");
        expect(composerId.isNotEmpty());
        expectEquals(routeBoss.findTask(composerId)->prerequisiteTaskId,routeResearchId);
        expect(routeOffice.tryReceive(MemberId::Boss1Composer,workerCommand));
        expect(workerCommand.payload.contains("BOSS-2 APPROVED PRO VIDYA RESEARCH CONTEXT"));
        const auto knowledgeApprovalTask=routeBoss.requestKnowledgeApproval(
            routeResearchId,"fact-id-1","trusted-test-reviewer","Source and evidence reviewed.");
        expect(knowledgeApprovalTask.isNotEmpty());
        expect(routeOffice.tryReceive(MemberId::Boss3Research,workerCommand));
        expect(workerCommand.payload.startsWith("KNOWLEDGE_APPROVE|fact-id-1|trusted-test-reviewer|"));
                beginTest("BOSS-2 forwards BOSS-3 service commands unchanged");
        OfficeCore commandOffice;
        Boss2IntelligentCore commandBoss(commandOffice);
        const juce::StringArray serviceCommands {
            "STAGE_INPUT|C:/Music/lecture.wav",
            "VERIFY_STAGED_INPUT|0123456789abcdef0123456789abcdef",
            "REASSEMBLE_STAGED_INPUT|0123456789abcdef0123456789abcdef",
            "RESUME_STAGED_VERIFY|0123456789abcdef0123456789abcdef",
            "PROCESS_STATUS|verify-0123456789abcdef0123456789abcdef",
            "BOSS3_STATUS",
            "ADVANCED_AUDIO_ANALYSIS|C:/Music/song.wav",
            "MODEL_MANAGER_STATUS",
            "DOCUMENT_MUSIC_THEORY_REVIEW|C:/Books/theory.txt"
        };
        for (const auto& payload : serviceCommands)
        {
            const auto taskId = commandBoss.delegateTask(MemberId::Boss3Research,
                "BOSS-3 service command", payload);
            expect(taskId.isNotEmpty(), "BOSS-2 should accept a valid BOSS-3 service command.");
            OfficeMessage forwarded;
            expect(commandOffice.tryReceive(MemberId::Boss3Research, forwarded));
            expectEquals(forwarded.payload, payload,
                "BOSS-2 must not append free-form context to a machine-readable BOSS-3 command.");
        }

        const juce::StringArray composerCommands {
            "MIDI|D|major|105|4/4|C:/Music/draft.mid",
            "LYRICS|D|major|105|4/4|Sambalpuri folk|Sambalpuri|ମୋର ଗାଁ|C:/Music/lyrics.mid"
        };
        for (const auto& payload : composerCommands)
        {
            const auto taskId = commandBoss.delegateTask(MemberId::Boss1Composer,
                "BOSS-1 MIDI render command", payload);
            expect(taskId.isNotEmpty());
            OfficeMessage forwarded;
            expect(commandOffice.tryReceive(MemberId::Boss1Composer, forwarded));
            expectEquals(forwarded.payload, payload,
                "BOSS-2 must not append planning context to a machine-readable BOSS-1 MIDI command.");
        }

        std::cerr << "[BOSS2 CHECKPOINT] entering: Composer routing rejects unapproved BOSS-3 findings" << std::endl;
        beginTest("Composer routing rejects unapproved BOSS-3 findings");
        OfficeCore pendingOffice; Boss2IntelligentCore pendingBoss(pendingOffice);
        pendingBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto pendingId=pendingBoss.delegateTask(MemberId::Boss3Research,"Pending","Wait.");
        expect(pendingOffice.tryReceive(MemberId::Boss3Research,workerCommand));
        expect(pendingBoss.delegateComposerFromApprovedResearch(pendingId,"Too early","No.").isEmpty());

        std::cerr << "[BOSS2 CHECKPOINT] entering: BOSS-2 validates member assignments and priority values" << std::endl;
        beginTest("BOSS-2 validates member assignments and priority values");
        OfficeCore validationOffice;
        Boss2IntelligentCore validationBoss(validationOffice);
        validationBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto invalidPriority = static_cast<TaskPriority>(99);
        expect(validationBoss.delegateTask(MemberId::Boss1Composer, "Bad priority",
            "Must be rejected.", invalidPriority).isEmpty());
        expect(!validationBoss.setTaskPriority("missing", invalidPriority));
        expect(!validationBoss.reassignTask("missing", MemberId::Boss1Composer,
                                            "No task exists."));

        beginTest("Snapshot restore rejects non-monotonic audit histories atomically");
        OfficeCore restoreOffice;
        Boss2IntelligentCore restoreBoss(restoreOffice);
        const auto preservedTask = restoreBoss.delegateTask(MemberId::Boss1Composer,
            "Preserved task", "Must survive invalid snapshot restore.");
        expect(preservedTask.isNotEmpty());
        auto* badSnapshot = new juce::DynamicObject();
        badSnapshot->setProperty("schemaVersion", 1);
        badSnapshot->setProperty("tasks", juce::Array<juce::var>());
        juce::Array<juce::var> badDecisions;
        for (int sequence : { 2, 1 })
        {
            auto* decision = new juce::DynamicObject();
            decision->setProperty("sequence", sequence);
            decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            decision->setProperty("taskId", "");
            decision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            decision->setProperty("event", static_cast<int>(DecisionEventType::TaskDelegated));
            decision->setProperty("note", "snapshot event");
            badDecisions.add(juce::var(decision));
        }
        badSnapshot->setProperty("decisions", badDecisions);
        expect(!restoreBoss.restoreFromSnapshot(juce::var(badSnapshot)));
        expect(restoreBoss.findTask(preservedTask) != nullptr);
        expectEquals(static_cast<int>(restoreBoss.decisionCount()), 2);

        std::cerr << "[BOSS2 CHECKPOINT] entering: Decision log records a sequenced audit trail" << std::endl;
        beginTest("Decision log records a sequenced audit trail");
        OfficeCore auditOffice;
        Boss2IntelligentCore auditBoss(auditOffice);
        auditBoss.setReviewerIdentityProvider([] { return juce::String("trusted-test-reviewer"); });
        const auto auditTask = auditBoss.delegateTask(MemberId::Boss1Composer,
            "Audit task", "Perform an auditable task.");
        expect(auditTask.isNotEmpty());
        expect(auditBoss.decisionCount() >= 2);
        expect(auditBoss.findDecision(1) != nullptr);
        expectEquals(auditBoss.findDecision(1)->taskId, auditTask);
        expect(auditBoss.findDecision(1)->event == DecisionEventType::TaskDelegated);
        expect(auditBoss.findDecision(2)->event == DecisionEventType::TaskDispatched);
        expect(auditBoss.findDecision(1)->timestamp.isNotEmpty());
        expect(auditOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Audit report", "Work complete.", auditTask));
        expectEquals(auditBoss.collectReports(), 1);
        expect(auditBoss.reviewTask(auditTask, false, "Please improve the result."));
        expect(auditBoss.setTaskPriority(auditTask, TaskPriority::High));
        expect(auditBoss.decisionCount() >= 5);
        expect(auditBoss.findDecision(auditBoss.decisionCount()) != nullptr);
        expect(auditBoss.findDecision(999999) == nullptr);
        expectEquals(auditBoss.findDecision(auditBoss.decisionCount())->note,
                     juce::String("Task priority changed to 2"));
    }
};

static Boss2IntelligentCoreTests boss2IntelligentCoreTests;
