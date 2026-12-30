#include "Boss2IntelligentCore.h"
#include <cstdio>
#include <cmath>
#include "Future/MusicVidyaKnowledgeBase.h"
#include "Future/Boss3EvidenceConfidenceValidator.h"
#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include <utility>

namespace mbp::office
{
namespace
{
juce::var propertyOr(const juce::DynamicObject& object, const char* key, const juce::var& fallback)
{
    const juce::Identifier identifier(key);
    return object.hasProperty(identifier) ? object.getProperty(identifier) : fallback;
}
juce::var propertyOr(const juce::var& value, const char* key, const juce::var& fallback)
{
    const auto* object = value.getDynamicObject();
    return object != nullptr ? propertyOr(*object, key, fallback) : fallback;
}
juce::String fieldValue(const juce::String& text, const juce::String& key)
{
    const auto start = text.indexOf(key);
    if (start < 0) return {};
    const auto remainder = text.substring(start + key.length());
    const auto end = remainder.indexOfChar(';');
    return end < 0 ? remainder : remainder.substring(0, end);
}
}
Boss2IntelligentCore::Boss2IntelligentCore(OfficeCore& officeCore, const MusicVidyaKnowledgeBase* knowledge) noexcept
    : office(officeCore), knowledgeBase(knowledge) {}

bool Boss2IntelligentCore::reviewTaskWithEvidence(const juce::String& taskId,
    const juce::String& evidenceId, bool approve, const juce::String& reviewNote)
{
    const auto reviewerId = approve ? authenticatedReviewerId() : juce::String();
    if (approve && reviewerId.isEmpty()) return false;
    const auto* task = findTask(taskId);
    if (evidenceLedger == nullptr || !evidenceLedger->isReady()
        || task == nullptr || task->assignee != MemberId::Boss3Research
        || task->status != TaskStatus::AwaitingReview
        || task->reportSchemaVersion != 1 || task->reportComponent != "BOSS-3/PRO VIDYA"
        || !task->reportSucceeded || !task->reportRequiresReview
        || taskId.trim().isEmpty() || evidenceId.trim().isEmpty()
        || reviewNote.trim().isEmpty())
        return false;

    juce::String integrityReport;
    if (!evidenceLedger->verifySourceIntegrity(evidenceId, integrityReport))
    {
        recordDecision(taskId, DecisionEventType::EvidenceReviewed,
                       "Evidence integrity check failed for " + evidenceId + ": " + integrityReport);
        return false;
    }

    const auto requestedStatus = approve ? EvidenceReviewStatus::Accepted
                                         : EvidenceReviewStatus::Rejected;
    const auto reviewTransactionId = juce::Uuid().toString();
    juce::StringArray oneEvidenceId; oneEvidenceId.add(evidenceId);
    if (!evidenceLedger->setReviewStatusesForTask(oneEvidenceId, requestedStatus, reviewNote,
            taskId, reviewerId, reviewTransactionId))
        return false;

    EvidenceReviewStatus latestStatus = EvidenceReviewStatus::Unreviewed;
    juce::String latestNote;
    if (!evidenceLedger->latestReviewStatus(evidenceId, latestStatus, latestNote)
        || (approve && latestStatus != EvidenceReviewStatus::Accepted)
        || (!approve && latestStatus != EvidenceReviewStatus::Rejected))
        return false;

    recordDecision(taskId, DecisionEventType::EvidenceReviewed,
                   "Evidence " + evidenceId + " integrity verified; review status "
                   + juce::String(static_cast<int>(latestStatus)) + "; transaction "
                   + reviewTransactionId + ". " + latestNote);
    if (!approve) return reviewTask(taskId, false, reviewNote);
    const auto approvalCompleted = approveReviewedResearchTask(taskId,
        reviewNote + " [Evidence " + evidenceId + " verified and reviewed.]", reviewerId);
    if (approvalCompleted)
        return true;

    // The evidence decision is append-only. If final task approval fails after
    // the evidence was accepted (for example, reviewer authentication changes
    // during the callback), append a compensating follow-up event so the latest
    // ledger state cannot misleadingly remain Accepted while the task is pending.
    const auto compensationTransactionId = juce::Uuid().toString();
    const auto compensationNote = "Task approval did not complete after evidence acceptance; follow-up review is required.";
    if (evidenceLedger->setReviewStatusesForTask(oneEvidenceId, EvidenceReviewStatus::NeedsFollowUp,
            compensationNote, taskId, reviewerId, compensationTransactionId))
        recordDecision(taskId, DecisionEventType::EvidenceReviewed,
            "Evidence " + evidenceId + " moved to NeedsFollowUp because authenticated task approval did not complete; transaction "
            + compensationTransactionId + ".");
    return false;
}


juce::String Boss2IntelligentCore::authenticatedReviewerId() const
{
    if (!reviewerIdentityProvider) return {};
    const auto identity = reviewerIdentityProvider().trim();
    if (identity.isEmpty() || identity.length() > 128
        || identity.contains("|") || identity.containsChar('\n') || identity.containsChar('\r'))
        return {};
    return identity;
}

bool Boss2IntelligentCore::approveReviewedResearchTask(const juce::String& taskId,
    const juce::String& reviewNote, const juce::String& reviewerId)
{
    // Never retain an iterator into officeTasks while calling the external
    // reviewer identity provider: the provider may re-enter BOSS-2 and grow
    // or otherwise mutate the task vector.
    const auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || it->assignee != MemberId::Boss3Research
        || it->status != TaskStatus::AwaitingReview || reviewNote.trim().isEmpty()
        || reviewerId.trim().isEmpty() || it->reportSchemaVersion != 1
        || it->reportComponent != "BOSS-3/PRO VIDYA"
        || !it->reportSucceeded || !it->reportRequiresReview)
        return false;

    const auto authenticatedId = authenticatedReviewerId();
    if (authenticatedId.isEmpty() || reviewerId != authenticatedId)
        return false;

    // Reacquire and revalidate after the callback before mutating the task.
    auto current = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (current == officeTasks.end() || current->assignee != MemberId::Boss3Research
        || current->status != TaskStatus::AwaitingReview
        || current->reportSchemaVersion != 1
        || current->reportComponent != "BOSS-3/PRO VIDYA"
        || !current->reportSucceeded || !current->reportRequiresReview)
        return false;

    current->status = TaskStatus::Approved;
    current->reviewNote = reviewNote.trim();
    recordDecision(taskId, DecisionEventType::TaskApproved,
        "Authenticated reviewer " + authenticatedId + ": " + reviewNote.trim());
    dispatchReadyTasks();
    return true;
}

bool Boss2IntelligentCore::reviewEvidenceSourceIndependence(const juce::StringArray& ids,
    const juce::StringArray& groups, const juce::String& note)
{
    const auto reviewerId = authenticatedReviewerId();
    if (reviewerId.isEmpty() || evidenceLedger == nullptr || ids.size() < 2
        || ids.size() != groups.size() || note.trim().isEmpty()) return false;
    juce::StringArray uniqueGroups;
    for (int i = 0; i < ids.size(); ++i)
    {
        juce::String integrity;
        if (ids[i].trim().isEmpty() || !evidenceLedger->verifySourceIntegrity(ids[i], integrity)
            || groups[i].trim().isEmpty() || uniqueGroups.contains(groups[i].trim())) return false;
        uniqueGroups.add(groups[i].trim());
    }
    return evidenceLedger->setSourceProvenanceReview(ids, groups, reviewerId, note);
}

bool Boss2IntelligentCore::reviewTaskWithEvidenceReport(const juce::String& taskId,
    const juce::String& originalClaimsJson, const juce::String& claimId,
    const juce::String& reviewNote)
{
    const auto reviewerId = authenticatedReviewerId();
    if (reviewerId.isEmpty()) return false;
    const auto* task = findTask(taskId);
    if (evidenceLedger == nullptr || !evidenceLedger->isReady()
        || task == nullptr || task->assignee != MemberId::Boss3Research
        || task->status != TaskStatus::AwaitingReview
        || task->reportSchemaVersion != 1 || task->reportComponent != "BOSS-3/PRO VIDYA"
        || !task->reportSucceeded || !task->reportRequiresReview
        || taskId.trim().isEmpty() || claimId.trim().isEmpty() || reviewNote.trim().isEmpty())
        return false;

    // BOSS-2 accepts original claim inputs, never a caller-precomputed report.
    const auto parsed = juce::JSON::parse(originalClaimsJson);
    auto* root = parsed.getDynamicObject();
    if (root == nullptr || (int) propertyOr(*root, "schemaVersion", 0) != 1)
        return false;
    const auto claimsValue = root->getProperty("claims");
    const auto* claims = claimsValue.getArray();
    if (claims == nullptr || claims->isEmpty() || claims->size() > 500)
        return false;

    // Keep an owning copy of the selected claim. Do not retain a pointer into
    // JUCE Array storage beyond the iteration that discovers the matching item.
    juce::var selectedClaim;
    bool selectedClaimFound = false;
    for (const auto& item : *claims) {
        const auto* candidate = item.getDynamicObject();
        if (candidate != nullptr && candidate->getProperty("claimId").toString() == claimId) {
            if (selectedClaimFound) return false;
            selectedClaim = item;
            selectedClaimFound = true;
        }
    }
    if (!selectedClaimFound) return false;
    auto* object = selectedClaim.getDynamicObject();
    if (object == nullptr) return false;
    EvidenceClaimInput claim;
    claim.claimId = object->getProperty("claimId").toString();
    claim.taskType = object->getProperty("taskType").toString();
    claim.claimText = object->getProperty("claim").toString();
    const auto evidenceValue = object->getProperty("evidence");
    const auto* items = evidenceValue.getArray();
    if (items == nullptr || items->size() < 2 || items->size() > 100) return false;

    const auto ledgerRows = evidenceLedger->loadRecords();
    juce::StringArray seenIds, independentHashes;
    for (const auto& item : *items) {
        auto* ev = item.getDynamicObject();
        if (ev == nullptr) return false;
        EvidenceValidationItem e;
        e.evidenceId = ev->getProperty("evidenceId").toString().trim();
        e.sourceType = ev->getProperty("sourceType").toString().trim();
        e.method = ev->getProperty("method").toString().trim();
        e.candidateLabel = ev->getProperty("candidateLabel").toString();
        e.confidence = (double) ev->getProperty("confidence");
        // Never trust the caller's sourceIntegrityVerified field.
        juce::String integrity;
        e.sourceIntegrityVerified = !e.evidenceId.isEmpty()
            && evidenceLedger->verifySourceIntegrity(e.evidenceId, integrity);
        // Caller-supplied independence flags are ignored. Only a BOSS-2 provenance review counts.
        e.independentlyCorroborated = !evidenceLedger->reviewedSourceGroup(e.evidenceId).isEmpty();
        if (!e.sourceIntegrityVerified || seenIds.contains(e.evidenceId)) return false;
        seenIds.add(e.evidenceId);
        claim.evidence.add(e);
    }

    const auto result = Boss3EvidenceConfidenceValidator::evaluate(claim);
    if (result.tier != EvidenceConfidenceTier::AcceptanceEligible
        || result.conflictDetected || result.confidence < 0.85
        || result.validEvidenceCount < 2 || result.independentSourceCount < 2)
        return false;

    // Corroboration must have distinct human-reviewed source-origin groups as well as distinct hashes.
    juce::StringArray independentGroups;
    for (const auto& id : result.independentEvidenceIds) {
        const auto group = evidenceLedger->reviewedSourceGroup(id);
        if (group.isEmpty() || independentGroups.contains(group)) return false;
        independentGroups.add(group);
        juce::String hash;
        for (const auto& row : ledgerRows)
            if (propertyOr(row, "recordType", {}).toString() == "research-evidence"
                && propertyOr(row, "evidenceId", {}).toString() == id)
                hash = propertyOr(row, "sha256", {}).toString().toLowerCase();
        if (hash.length() != 64 || independentHashes.contains(hash)) return false;
        independentHashes.add(hash);
    }
    juce::StringArray acceptedEvidenceIds;
    for (const auto& id : result.evidenceIds)
        acceptedEvidenceIds.add(id);
    const auto reviewTransactionId = juce::Uuid().toString();
    if (!evidenceLedger->setReviewStatusesForTask(acceptedEvidenceIds,
            EvidenceReviewStatus::Accepted, reviewNote, taskId, reviewerId, reviewTransactionId))
        return false;
    for (const auto& id : result.evidenceIds) {
        EvidenceReviewStatus status = EvidenceReviewStatus::Unreviewed;
        juce::String note;
        if (!evidenceLedger->latestReviewStatus(id, status, note)
            || status != EvidenceReviewStatus::Accepted)
            return false;
    }

    recordDecision(taskId, DecisionEventType::EvidenceReviewed,
        "Original claim recomputed inside BOSS-2; " + juce::String(result.validEvidenceCount)
        + " integrity-verified evidence items; " + juce::String(result.independentSourceCount)
        + " distinct-hash corroborators; recomputed score " + juce::String(result.confidence, 3)
        + "; review transaction " + reviewTransactionId + ". " + reviewNote.trim());
    return approveReviewedResearchTask(taskId,
        reviewNote.trim() + " [Original claim recomputed and source hashes re-verified by BOSS-2.]",
        reviewerId);
}


juce::var Boss2IntelligentCore::inspectEvidenceApprovalRecovery() const
{
    auto* report = new juce::DynamicObject();
    report->setProperty("schemaVersion", 1);
    report->setProperty("readOnly", true);
    report->setProperty("automaticRepair", false);
    juce::Array<juce::var> entries;
    if (evidenceLedger == nullptr || evidenceLedger->hasCorruptRecords()) {
        report->setProperty("ledgerReadable", false);
        report->setProperty("requiresManualRecovery", true);
        report->setProperty("entries", entries);
        return juce::var(report);
    }
    report->setProperty("ledgerReadable", true);
    bool unresolved = false;
    for (const auto& transaction : evidenceLedger->loadRecords()) {
        if (propertyOr(transaction, "recordType", {}).toString() != "evidence-review-batch"
            || propertyOr(transaction, "taskId", {}).toString().isEmpty()) continue;
        const auto taskId = propertyOr(transaction, "taskId", {}).toString();
        const auto transactionId = propertyOr(transaction, "transactionId", {}).toString();
        const auto reviewerId = propertyOr(transaction, "reviewerId", {}).toString();
        bool decisionFound = false;
        for (const auto& decision : decisions)
            if (decision.taskId == taskId && decision.event == DecisionEventType::EvidenceReviewed
                && !transactionId.isEmpty() && decision.note.contains(transactionId)) decisionFound = true;
        const auto* task = findTask(taskId);
        const bool approved = task != nullptr && task->status == TaskStatus::Approved;
        juce::String disposition;
        for (const auto& decision : decisions)
            if (decision.taskId == taskId && decision.event == DecisionEventType::EvidenceRecoveryDisposition
                && decision.note.startsWith("recovery-transaction=" + transactionId + ";"))
                disposition = fieldValue(decision.note, "disposition=");
        const bool complete = decisionFound && approved && reviewerId.isNotEmpty();
        auto* item = new juce::DynamicObject();
        item->setProperty("taskId", taskId);
        item->setProperty("transactionId", transactionId);
        item->setProperty("reviewerId", reviewerId);
        item->setProperty("officeEvidenceDecisionFound", decisionFound);
        item->setProperty("taskExists", task != nullptr);
        item->setProperty("taskApproved", approved);
        item->setProperty("state", complete ? "correlated-approved"
            : (task == nullptr ? "orphaned-evidence-review" : "requires-boss2-reconciliation"));
        item->setProperty("recoveryDisposition", disposition);
        item->setProperty("dispositionRecorded", disposition.isNotEmpty());
        juce::String preparedDisposition;
        bool applicationPrepared = false;
        for (const auto& decision : decisions)
            if (decision.taskId == taskId && decision.event == DecisionEventType::EvidenceRecoveryPrepared
                && decision.note.startsWith("recovery-transaction=" + transactionId + ";")) {
                applicationPrepared = true;
                preparedDisposition = fieldValue(decision.note, "disposition=");
            }
        item->setProperty("applicationPrepared", applicationPrepared);
        item->setProperty("preparedDisposition", preparedDisposition);
        item->setProperty("applicationCompleted", false);
        entries.add(juce::var(item));
        if (!complete) unresolved = true;
    }
    report->setProperty("entries", entries);
    report->setProperty("requiresManualRecovery", unresolved);
    return juce::var(report);
}

juce::var Boss2IntelligentCore::inspectEvidenceRecoveryPreflight(const juce::String& taskId,
    const juce::String& transactionId, bool allowPreparedIntent) const
{
    auto* result = new juce::DynamicObject();
    result->setProperty("schemaVersion", 1);
    result->setProperty("readOnly", true);
    result->setProperty("actionPerformed", false);
    juce::StringArray blockers;
    const auto reviewerId = authenticatedReviewerId();
    const auto cleanTask = taskId.trim();
    const auto cleanTransaction = transactionId.trim();
    if (reviewerId.isEmpty()) blockers.add("authenticated-reviewer-unavailable");
    if (evidenceLedger == nullptr || evidenceLedger->hasCorruptRecords()) blockers.add("evidence-ledger-unavailable-or-corrupt");
    const auto* task = cleanTask.isEmpty() ? nullptr : findTask(cleanTask);
    if (task == nullptr) blockers.add("task-not-found");
    else if (task->assignee != MemberId::Boss3Research) blockers.add("task-is-not-boss3-research");

    juce::var transaction;
    bool transactionFound = false;
    if (evidenceLedger != nullptr && !evidenceLedger->hasCorruptRecords() && cleanTask.isNotEmpty()) {
        for (const auto& row : evidenceLedger->findReviewTransactionsForTask(cleanTask))
            if (propertyOr(row, "transactionId", {}).toString() == cleanTransaction) {
                if (transactionFound) { blockers.add("duplicate-transaction-id"); break; }
                transaction = row;
                transactionFound = true;
            }
    }
    if (!transactionFound) blockers.add("evidence-transaction-not-found");

    juce::String disposition;
    bool dispositionFound = false;
    if (transactionFound) {
        const auto prefix = "recovery-transaction=" + cleanTransaction + ";";
        for (const auto& decision : decisions)
            if (decision.taskId == cleanTask && decision.event == DecisionEventType::EvidenceRecoveryDisposition
                && decision.note.startsWith(prefix)) {
                if (dispositionFound) { blockers.add("duplicate-recovery-disposition"); break; }
                dispositionFound = true;
                disposition = fieldValue(decision.note, "disposition=");
                const auto recordedReviewer = fieldValue(decision.note, "reviewer=");
                if (recordedReviewer != reviewerId) blockers.add("reviewer-identity-mismatch");
                if (fieldValue(decision.note, "rationale=").trim().isEmpty()) blockers.add("recovery-rationale-missing");
            }
    }
    if (!dispositionFound) blockers.add("recovery-disposition-not-recorded");
    for (const auto& decision : decisions)
        if (decision.taskId == cleanTask && decision.event == DecisionEventType::EvidenceRecoveryPrepared
            && decision.note.startsWith("recovery-transaction=" + cleanTransaction + ";"))
            if (!allowPreparedIntent) blockers.add("recovery-application-already-prepared");
    if (disposition == "manual-investigation") blockers.add("manual-investigation-disposition-does-not-authorize-status-change");
    if (task != nullptr && task->status != TaskStatus::AwaitingReview && task->status != TaskStatus::Approved
        && task->status != TaskStatus::NeedsRevision) blockers.add("task-state-not-recoverable");

    juce::StringArray evidenceIds;
    if (transactionFound) {
        const auto idsValue = propertyOr(transaction, "evidenceIds", {});
        const auto* ids = idsValue.getArray();
        if (ids == nullptr || ids->isEmpty() || ids->size() > 100) blockers.add("evidence-id-list-invalid");
        else for (const auto& value : *ids) {
            const auto id = value.toString();
            juce::String integrity;
            if (id.trim().isEmpty() || evidenceIds.contains(id)) { blockers.add("evidence-id-list-duplicate-or-empty"); break; }
            evidenceIds.add(id);
            if (!evidenceLedger->verifySourceIntegrity(id, integrity)) blockers.add("source-integrity-check-failed:" + id);
            EvidenceReviewStatus latest = EvidenceReviewStatus::Unreviewed;
            juce::String latestNote;
            if (!evidenceLedger->latestReviewStatus(id, latest, latestNote)
                || static_cast<int>(latest) != (int) propertyOr(transaction, "reviewStatus", -1))
                blockers.add("evidence-review-state-no-longer-matches-transaction:" + id);
        }
    }
    result->setProperty("taskId", cleanTask);
    result->setProperty("transactionId", cleanTransaction);
    result->setProperty("disposition", disposition);
    result->setProperty("reviewerId", reviewerId);
    juce::Array<juce::var> evidenceIdValues, blockerValues;
    for (const auto& id : evidenceIds) evidenceIdValues.add(id);
    for (const auto& blocker : blockers) blockerValues.add(blocker);
    result->setProperty("evidenceIds", evidenceIdValues);
    result->setProperty("blockers", blockerValues);
    result->setProperty("preflightPassed", blockers.isEmpty());
    result->setProperty("requiresSeparateExplicitApplication", blockers.isEmpty());
    return juce::var(result);
}

juce::var Boss2IntelligentCore::inspectPreparedEvidenceRecoveryApplication(const juce::String& taskId,
    const juce::String& transactionId) const
{
    auto* result = new juce::DynamicObject();
    result->setProperty("schemaVersion", 1);
    result->setProperty("readOnly", true);
    result->setProperty("actionPerformed", false);
    result->setProperty("automaticApplication", false);
    const auto cleanTask = taskId.trim();
    const auto cleanTransaction = transactionId.trim();
    const auto reviewerId = authenticatedReviewerId();
    juce::StringArray blockers;
    if (cleanTask.isEmpty() || cleanTransaction.isEmpty()) blockers.add("task-or-transaction-id-missing");
    const auto base = inspectEvidenceRecoveryPreflight(cleanTask, cleanTransaction, true);
    const auto baseBlockers = propertyOr(base, "blockers", {});
    if (baseBlockers.isArray())
        for (const auto& blocker : *baseBlockers.getArray()) blockers.add(blocker.toString());
    const auto disposition = propertyOr(base, "disposition", {}).toString();
    bool preparedFound = false;
    juce::String preparedDisposition, preparedReviewer;
    const auto prefix = "recovery-transaction=" + cleanTransaction + ";";
    for (const auto& decision : decisions)
        if (decision.taskId == cleanTask && decision.event == DecisionEventType::EvidenceRecoveryPrepared
            && decision.note.startsWith(prefix)) {
            if (preparedFound) { blockers.add("duplicate-prepared-intent"); continue; }
            preparedFound = true;
            preparedDisposition = fieldValue(decision.note, "disposition=");
            preparedReviewer = fieldValue(decision.note, "reviewer=");
            if (fieldValue(decision.note, "confirmation=").trim().isEmpty())
                blockers.add("prepared-confirmation-missing");
        }
    if (!preparedFound) blockers.add("durable-prepared-intent-not-found");
    if (preparedDisposition != disposition || (disposition != "confirm-accepted" && disposition != "mark-rejected"))
        blockers.add("prepared-disposition-mismatch-or-unsupported");
    if (reviewerId.isEmpty() || preparedReviewer != reviewerId
        || propertyOr(base, "reviewerId", {}).toString() != reviewerId)
        blockers.add("prepared-reviewer-identity-mismatch");
    juce::Array<juce::var> blockerValues;
    for (const auto& blocker : blockers) blockerValues.add(blocker);
    result->setProperty("taskId", cleanTask);
    result->setProperty("transactionId", cleanTransaction);
    result->setProperty("disposition", disposition);
    result->setProperty("reviewerId", reviewerId);
    result->setProperty("prepared", preparedFound);
    result->setProperty("blockers", blockerValues);
    result->setProperty("readyForExplicitApply", blockers.isEmpty());
    return juce::var(result);
}

juce::var Boss2IntelligentCore::buildEvidenceRecoveryApplicationPlan(const juce::String& taskId,
    const juce::String& transactionId) const
{
    auto* plan = new juce::DynamicObject();
    plan->setProperty("schemaVersion", 1);
    plan->setProperty("readOnly", true);
    plan->setProperty("actionPerformed", false);
    plan->setProperty("canApply", false);
    const auto readiness = inspectPreparedEvidenceRecoveryApplication(taskId, transactionId);
    juce::StringArray blockers;
    const auto readinessBlockers = propertyOr(readiness, "blockers", {});
    if (readinessBlockers.isArray())
        for (const auto& blocker : *readinessBlockers.getArray()) blockers.add(blocker.toString());
    const auto* task = findTask(taskId.trim());
    const auto disposition = propertyOr(readiness, "disposition", {}).toString();
    juce::String transition;
    int targetReviewStatus = -1;
    if (task == nullptr) blockers.add("task-not-found-for-plan");
    else if (task->status != TaskStatus::AwaitingReview) blockers.add("task-must-remain-awaiting-review-for-application-plan");
    if (disposition == "confirm-accepted") {
        targetReviewStatus = static_cast<int>(EvidenceReviewStatus::Accepted);
        transition = "approve-boss3-research-task";
    } else if (disposition == "mark-rejected") {
        targetReviewStatus = static_cast<int>(EvidenceReviewStatus::Rejected);
        transition = "request-boss3-revision";
    } else blockers.add("unsupported-recovery-disposition");
    const auto ids = propertyOr(readiness, "evidenceIds", {});
    plan->setProperty("taskId", taskId.trim());
    plan->setProperty("transactionId", transactionId.trim());
    plan->setProperty("disposition", disposition);
    plan->setProperty("evidenceIds", ids);
    plan->setProperty("targetEvidenceReviewStatus", targetReviewStatus);
    plan->setProperty("targetTaskTransition", transition);
    plan->setProperty("blockers", [&]() { juce::Array<juce::var> values; for (const auto& blocker : blockers) values.add(blocker); return juce::var(values); }());
    plan->setProperty("planReady", blockers.isEmpty());
    plan->setProperty("requiresSeparateApplyAuthorization", true);
    return juce::var(plan);
}

bool Boss2IntelligentCore::prepareEvidenceRecoveryApplication(const juce::String& taskId,
    const juce::String& transactionId, const juce::String& confirmationNote)
{
    const auto cleanTask = taskId.trim();
    const auto cleanTransaction = transactionId.trim();
    const auto cleanConfirmation = confirmationNote.trim();
    if (cleanTask.isEmpty() || cleanTransaction.isEmpty() || cleanConfirmation.isEmpty()
        || cleanConfirmation.length() > 4000 || !decisionObserver) return false;
    const auto preflight = inspectEvidenceRecoveryPreflight(cleanTask, cleanTransaction);
    if (!(bool) propertyOr(preflight, "preflightPassed", false)
        || (bool) propertyOr(preflight, "actionPerformed", true)) return false;
    const auto disposition = propertyOr(preflight, "disposition", {}).toString();
    const auto reviewerId = authenticatedReviewerId();
    if (reviewerId.isEmpty() || (disposition != "confirm-accepted" && disposition != "mark-rejected"))
        return false;
    const auto prefix = "recovery-transaction=" + cleanTransaction + ";";
    for (const auto& decision : decisions)
        if (decision.taskId == cleanTask && decision.event == DecisionEventType::EvidenceRecoveryPrepared
            && decision.note.startsWith(prefix)) return false;
    // This durable intent is the first phase only. The separate apply phase must
    // re-run preflight and be idempotent after a crash; no status changes happen here.
    const juce::String recoveryNote = prefix + "disposition=" + disposition
        + "; reviewer=" + reviewerId + "; confirmation=" + cleanConfirmation;
    recordDecision(cleanTask, DecisionEventType::EvidenceRecoveryPrepared, recoveryNote);
    return true;
}

bool Boss2IntelligentCore::recordEvidenceRecoveryDisposition(const juce::String& taskId,
    const juce::String& transactionId, const juce::String& disposition,
    const juce::String& rationale)
{
    const auto reviewerId = authenticatedReviewerId();
    const auto cleanTask = taskId.trim();
    const auto cleanTransaction = transactionId.trim();
    const auto cleanDisposition = disposition.trim().toLowerCase();
    const auto cleanRationale = rationale.trim();
    if (reviewerId.isEmpty() || evidenceLedger == nullptr || evidenceLedger->hasCorruptRecords()
        || cleanTask.isEmpty() || cleanTransaction.isEmpty() || cleanRationale.isEmpty()
        || cleanRationale.length() > 4000
        || (cleanDisposition != "confirm-accepted" && cleanDisposition != "mark-rejected"
            && cleanDisposition != "manual-investigation")) return false;

    const auto transactions = evidenceLedger->findReviewTransactionsForTask(cleanTask);
    const juce::var* selected = nullptr;
    for (const auto& row : transactions)
        if (propertyOr(row, "transactionId", {}).toString() == cleanTransaction) {
            if (selected != nullptr) return false;
            selected = &row;
        }
    if (selected == nullptr
        || propertyOr(*selected, "reviewerId", {}).toString() != reviewerId
        || propertyOr(*selected, "taskId", {}).toString() != cleanTask) return false;

    // Idempotency: a transaction may receive only one durable disposition.
    const auto prefix = "recovery-transaction=" + cleanTransaction + ";";
    for (const auto& decision : decisions)
        if (decision.event == DecisionEventType::EvidenceRecoveryDisposition
            && decision.note.startsWith(prefix)) return false;

    recordDecision(cleanTask, DecisionEventType::EvidenceRecoveryDisposition,
        prefix + "disposition=" + cleanDisposition + "; reviewer=" + reviewerId
        + "; rationale=" + cleanRationale);
    return true;
}

void Boss2IntelligentCore::recordDecision(const juce::String& taskId, DecisionEventType event, const juce::String& note)
{
    OfficeDecisionRecord record;
    record.sequence = nextDecisionSequence++;
    record.timestamp = juce::Time::getCurrentTime().toISO8601(true);
    record.taskId = taskId; record.event = event; record.note = note;
    decisions.push_back(std::move(record));

    // The runtime observer writes a task-transition record (including the
    // decision) atomically with the resulting task payload. Do not also append
    // a standalone decision here: that would duplicate the same sequence in
    // the journal and make deterministic recovery reject the decision stream.
    // Keep the direct persistence path only for standalone BOSS-2 instances
    // that have no runtime observer installed.
    const auto observer = decisionObserver;
    if (persistenceStore != nullptr && persistenceHealthy && !observer)
    {
        const auto& durable = decisions.back();
        auto* event = new juce::DynamicObject();
        event->setProperty("recordType", "boss2-decision");
        event->setProperty("sequence", static_cast<juce::int64>(durable.sequence));
        event->setProperty("timestamp", durable.timestamp);
        event->setProperty("taskId", durable.taskId);
        event->setProperty("actor", static_cast<int>(durable.actor));
        event->setProperty("event", static_cast<int>(durable.event));
        event->setProperty("note", durable.note);
        persistenceHealthy = persistenceStore->appendEvent(juce::var(event));
    }

    // Never expose a reference into the decisions vector to user code. An
    // observer may synchronously record another decision, causing vector
    // reallocation and invalidating decisions.back() while the callback runs.
    // Copy both the callback and record before invoking external code.
    if (observer)
    {
        const auto notification = decisions.back();
        observer(notification);
    }
}

MusicPresetProfile Boss2IntelligentCore::buildMusicPresetFor(const juce::String& brief) const
{
    MusicPresetRequest request;
    request.targetBpm = 100.0;
    if (brief.containsIgnoreCase("bpm")) {
        const auto bpmPrefix = brief.upToFirstOccurrenceOf("bpm", false, true).trim();
        const auto bpmSuffix = brief.fromFirstOccurrenceOf("bpm", false, true).trimStart();
        // Accept both common forms: "110 BPM" and "BPM 110".
        int requestedBpm = bpmSuffix.getIntValue();
        if (requestedBpm <= 0)
            requestedBpm = bpmPrefix.getTrailingIntValue();
        if (requestedBpm >= 20 && requestedBpm <= 300)
            request.targetBpm = static_cast<double>(requestedBpm);
    }
    if (brief.containsIgnoreCase("sambalpuri") || brief.containsIgnoreCase("kosli"))
        request.style = MusicStyleId::Sambalpuri;
    else if (brief.containsIgnoreCase("odia") || brief.containsIgnoreCase("odissi"))
        request.style = MusicStyleId::Odia;
    else if (brief.containsIgnoreCase("hindustani") || brief.containsIgnoreCase("raga"))
        request.style = MusicStyleId::Hindustani;
    else if (brief.containsIgnoreCase("bhajan")) request.style = MusicStyleId::Bhajan;
    else if (brief.containsIgnoreCase("ghazal")) request.style = MusicStyleId::Ghazal;

    const auto scaleMarker = brief.indexOfIgnoreCase("scale:");
    juce::String requestedScale;
    if (scaleMarker >= 0)
    {
        requestedScale = brief.substring(scaleMarker + 6).trimStart();
        const auto lineEnd = requestedScale.indexOfAnyOf("\r\n;,");
        if (lineEnd >= 0) requestedScale = requestedScale.substring(0, lineEnd);
        requestedScale = requestedScale.trim();
        const auto normalized = requestedScale.toLowerCase();
        if (normalized == "major" || normalized == "ionian")
            request.scalePitchClasses = { 0, 2, 4, 5, 7, 9, 11 };
        else if (normalized == "minor" || normalized == "natural minor" || normalized == "aeolian")
            request.scalePitchClasses = { 0, 2, 3, 5, 7, 8, 10 };
        else if (normalized == "major pentatonic")
            request.scalePitchClasses = { 0, 2, 4, 7, 9 };
        else if (normalized == "minor pentatonic")
            request.scalePitchClasses = { 0, 3, 5, 7, 10 };
        else if (normalized == "blues")
            request.scalePitchClasses = { 0, 3, 5, 6, 7, 10 };
        // Raga names and regional scales are intentionally not reduced to a
        // generic equal-tempered scale. They remain unconstrained until a
        // validated, tradition-specific grammar is supplied.
    }

    auto preset = musicRules.buildPreset(request);
    if (requestedScale.isNotEmpty() && request.scalePitchClasses.isEmpty())
        preset.generationPolicy << " Requested scale '" << requestedScale
            << "' was not mapped to a generic pitch-class set; no scale constraint was fabricated.";
    return preset;
}

MusicEvaluation Boss2IntelligentCore::evaluateMusicMelody(const std::vector<MusicNoteEvent>& notes,
                                                            const MusicPresetProfile& preset) const
{
    return musicRules.evaluateMelody(notes, preset);
}

juce::String Boss2IntelligentCore::musicKnowledgeContext(const juce::String& brief) const
{
    return knowledgeBase != nullptr && knowledgeBase->isReady()
        ? knowledgeBase->contextFor(brief) : "Music Vidya knowledge base unavailable.";
}

juce::String Boss2IntelligentCore::delegateTask(MemberId assignee, const juce::String& title,
    const juce::String& instructions, TaskPriority priority, const juce::String& prerequisiteTaskId)
{
    if (!office.directory().contains(assignee) || assignee == MemberId::Boss2IntelligentCore
        || !isValidPriority(priority) || title.trim().isEmpty() || instructions.trim().isEmpty())
        return {};
    const OfficeTask* prerequisite = nullptr;
    if (prerequisiteTaskId.isNotEmpty()) {
        prerequisite = findTask(prerequisiteTaskId);
        if (prerequisite == nullptr || prerequisite->status == TaskStatus::Failed
            || prerequisite->status == TaskStatus::Cancelled) return {};
    }
    juce::String routedInstructions = instructions;
    if (assignee == MemberId::Boss1Composer) {
        const bool localComposerCommand = instructions.startsWithIgnoreCase("MIDI|")
            || instructions.startsWithIgnoreCase("LYRICS|");
        if (!localComposerCommand)
        {
            const auto preset = buildMusicPresetFor(instructions);
            routedInstructions << "\n\nBOSS-2 MUSIC RULES (apply and report exceptions):\n"
                               << juce::JSON::toString(preset.toVar(), true) << "\n"
                               << juce::JSON::toString(musicRules.exportRuleCatalog(), true)
                               << "\nMUSIC VIDYA SHARED CONTEXT:\n" << musicKnowledgeContext(instructions);
        }
    } else if (assignee == MemberId::Boss3Research) {
        // Commands implemented by BOSS-3 must pass through unchanged. Prefix
        // recognition also prevents BOSS-2's free-form research context from
        // corrupting the machine-readable command payload.
        const bool localCommand = instructions.startsWithIgnoreCase("BOSS3_STATUS")
            || instructions.startsWithIgnoreCase("STAGE_INPUT|")
            || instructions.startsWithIgnoreCase("EXTRACT_STAGED_DOCUMENT|")
            || instructions.startsWithIgnoreCase("OCR_STAGED_IMAGE|")
            || instructions.startsWithIgnoreCase("TRANSCRIBE_STAGED_AUDIO|")
            || instructions.startsWithIgnoreCase("REVIEW_STAGED_TEXT|")
            || instructions.startsWithIgnoreCase("VERIFY_STAGED_INPUT|")
            || instructions.startsWithIgnoreCase("REASSEMBLE_STAGED_INPUT|")
            || instructions.startsWithIgnoreCase("RESUME_STAGED_VERIFY|")
            || instructions.startsWithIgnoreCase("PROCESS_STATUS|")
            || instructions.startsWithIgnoreCase("ANALYSE_AUDIO|")
            || instructions.startsWithIgnoreCase("ADVANCED_AUDIO_ANALYSIS|")
            || instructions.startsWithIgnoreCase("REGIONAL_MUSIC_ANALYSIS|")
            || instructions.startsWithIgnoreCase("REGIONAL_TEXT_REVIEW|")
            || instructions.startsWithIgnoreCase("INDIAN_CLASSICAL_ANALYSIS|")
            || instructions.startsWithIgnoreCase("AUDIO_TO_MIDI|")
            || instructions.startsWithIgnoreCase("EVIDENCE_VALIDATE|")
            || instructions.startsWithIgnoreCase("KNOWLEDGE_ADD|")
            || instructions.startsWithIgnoreCase("KNOWLEDGE_APPROVE|")
            || instructions.startsWithIgnoreCase("KNOWLEDGE_SEARCH|")
            || instructions.startsWithIgnoreCase("KNOWLEDGE_EXPORT|")
            || instructions.startsWithIgnoreCase("KNOWLEDGE_IMPORT|")
            || instructions.startsWithIgnoreCase("KNOWLEDGE_STATUS")
            || instructions.startsWithIgnoreCase("MODEL_MANAGER_STATUS")
            || instructions.startsWithIgnoreCase("MODEL_PACKAGE_INSPECT|")
            || instructions.startsWithIgnoreCase("DOCUMENT_MUSIC_THEORY_REVIEW|")
            || instructions.startsWithIgnoreCase("PDF|")
            || instructions.startsWithIgnoreCase("TEXT|")
            || instructions.startsWithIgnoreCase("OCR|")
            || instructions.startsWithIgnoreCase("TRANSCRIBE|")
            || instructions.startsWithIgnoreCase("MIDI|")
            || instructions.startsWithIgnoreCase("DOCUMENT|");
        if (!localCommand)
            routedInstructions << "\n\nMUSIC VIDYA RESEARCH CONTEXT:\n" << musicKnowledgeContext(instructions);
    }
    OfficeTask task;
    task.taskId = juce::Uuid().toString(); task.assignee = assignee; task.title = title;
    task.instructions = routedInstructions; task.priority = priority; task.prerequisiteTaskId = prerequisiteTaskId;
    if (prerequisite != nullptr && prerequisite->status != TaskStatus::Approved) task.status = TaskStatus::Blocked;
    else if (!dispatchTask(task)) return {};
    const auto taskId = task.taskId;
    officeTasks.push_back(std::move(task));
    recordDecision(taskId, DecisionEventType::TaskDelegated, "Delegated to Office member: " + title);
    const auto* createdTask = findTask(taskId);
    if (createdTask != nullptr && createdTask->status == TaskStatus::Blocked)
        recordDecision(taskId, DecisionEventType::TaskBlocked, "Waiting for prerequisite approval: " + prerequisiteTaskId);
    else if (createdTask != nullptr)
        recordDecision(taskId, DecisionEventType::TaskDispatched, "Command sent to assigned Office member.");
    return taskId;
}

bool Boss2IntelligentCore::dispatchTask(OfficeTask& task)
{
    if (!office.send(MemberId::Boss2IntelligentCore, task.assignee, MessageKind::Command,
                     task.title, task.instructions, task.taskId)) return false;
    task.status = TaskStatus::Dispatched; return true;
}

int Boss2IntelligentCore::collectReports()
{
    int matchedReports = 0; OfficeMessage message;
    while (office.tryReceive(MemberId::Boss2IntelligentCore, message)) {
        auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
            [&message](const OfficeTask& task) { return task.taskId == message.correlationId; });
        // Correlation IDs identify the task, not the assignment. Always bind inbound work
        // to the current assignee so messages queued by a previous worker are stale.
        if (it == officeTasks.end() || message.sender != it->assignee
            || it->status == TaskStatus::Failed || it->status == TaskStatus::Cancelled
            || it->status == TaskStatus::Approved || it->status == TaskStatus::Blocked
            || it->status == TaskStatus::AwaitingReview) continue;
        if (message.recipient != MemberId::Boss2IntelligentCore
            || !office.directory().canSend(message.sender, message.recipient, message.kind)
            || message.messageId.isEmpty() || message.messageId.length() > 128
            || message.correlationId.isEmpty() || message.correlationId.length() > 128
            || message.subject.trim().isEmpty()
            || (message.kind == MessageKind::StatusUpdate && message.payload.trim().isEmpty())
            || message.createdAtMilliseconds <= 0
            || message.createdAtMilliseconds < it->lastAcceptedMessageTimestampMilliseconds
            || message.messageId == it->lastAcceptedMessageId) continue;
        if (message.kind == MessageKind::StatusUpdate) {
            it->latestStatusUpdate = message.payload;
            it->lastAcceptedMessageTimestampMilliseconds = message.createdAtMilliseconds;
        it->lastAcceptedMessageId = message.messageId;
            it->lastAcceptedMessageId = message.messageId;
            recordDecision(it->taskId, DecisionEventType::StatusUpdated, message.subject + " | " + message.payload);
            ++matchedReports; continue;
        }
        if (message.kind != MessageKind::Report) continue;
        // An empty report is not reviewable evidence. Keep the task dispatched
        // so BOSS-2 can request a proper report instead of approving a blank result.
        if (message.payload.trim().isEmpty()) {
            recordDecision(it->taskId, DecisionEventType::StatusUpdated,
                           "Empty report rejected; task remains open pending substantive evidence.");
            ++matchedReports;
            continue;
        }
        it->latestReport = message.payload;
        it->lastAcceptedMessageTimestampMilliseconds = message.createdAtMilliseconds;
        it->reportSchemaVersion = 0; it->reportComponent.clear();
        it->reportSucceeded = false; it->reportRequiresReview = true;
        const auto parsedReport = juce::JSON::parse(message.payload);
        if (auto* envelope = parsedReport.getDynamicObject()) {
            const auto component = envelope->getProperty("component").toString();
            const int schema = (int) propertyOr(*envelope, "schemaVersion", 0);
            if (component == "BOSS-3/PRO VIDYA" && schema == 1) {
                it->reportSchemaVersion = schema; it->reportComponent = component;
                it->reportSucceeded = (bool) propertyOr(*envelope, "success", false);
                it->reportRequiresReview = (bool) propertyOr(*envelope, "reviewRequired", true);
            }
        }
        it->status = TaskStatus::AwaitingReview;
        recordDecision(it->taskId, DecisionEventType::ReportReceived,
                        "Report received: " + message.subject
                        + " (full report retained in the task report field).");
        ++matchedReports;
    }
    return matchedReports;
}


juce::String Boss2IntelligentCore::delegateComposerFromApprovedResearch(
 const juce::String& researchTaskId,const juce::String& title,
 const juce::String& instructions,TaskPriority priority) {
 const auto* research=findTask(researchTaskId);
 if(research==nullptr||research->assignee!=MemberId::Boss3Research
    ||research->status!=TaskStatus::Approved||research->latestReport.trim().isEmpty()
    ||research->reportSchemaVersion!=1||!research->reportSucceeded||!research->reportRequiresReview
    ||title.trim().isEmpty()||instructions.trim().isEmpty()) return {};
 juce::String routed=instructions;
 routed << "\n\nBOSS-2 APPROVED PRO VIDYA RESEARCH CONTEXT (" << researchTaskId << "):\n"
        << research->latestReport
        << "\nUse only supported findings; preserve uncertainty and report conflicts.";
 const auto id=delegateTask(MemberId::Boss1Composer,title,routed,priority,researchTaskId);
 if(id.isNotEmpty()) recordDecision(id,DecisionEventType::TaskDelegated,
    "BOSS-2 routed approved BOSS-3 findings to BOSS-1 with prerequisite "+researchTaskId+".");
 return id;
}
juce::String Boss2IntelligentCore::requestKnowledgeApproval(
 const juce::String& researchTaskId,const juce::String& factId,
 const juce::String& reviewer,const juce::String& note) {
 const auto authenticatedReviewer = authenticatedReviewerId();
 const auto* research=findTask(researchTaskId);
 if(research==nullptr||research->assignee!=MemberId::Boss3Research
    ||research->status!=TaskStatus::Approved||research->reportSchemaVersion!=1
    ||!research->reportSucceeded||!research->reportRequiresReview||factId.trim().isEmpty()
    ||authenticatedReviewer.isEmpty()||reviewer.trim()!=authenticatedReviewer||note.trim().isEmpty()) return {};
 const auto safeReviewer=authenticatedReviewer.replace("|","/").replace("\n"," ").replace("\r"," ");
 const auto safeNote=note.trim().replace("|","/").replace("\n"," ").replace("\r"," ");
 const auto command="KNOWLEDGE_APPROVE|"+factId.trim()+"|"+safeReviewer+"|"+safeNote+"|"+researchTaskId.trim();
 return delegateTask(MemberId::Boss3Research,"BOSS-2 knowledge approval: "+factId.trim(),
                     command,TaskPriority::High,researchTaskId);
}

bool Boss2IntelligentCore::requestTaskStatus(const juce::String& taskId)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || (it->status != TaskStatus::Dispatched && it->status != TaskStatus::NeedsRevision)) return false;
    if (!office.send(MemberId::Boss2IntelligentCore, it->assignee, MessageKind::Request,
                     "Status request: " + it->title, "Send a concise progress update for this task.", it->taskId)) return false;
    recordDecision(taskId, DecisionEventType::StatusRequested, "BOSS-2 requested a progress update from the assigned member.");
    return true;
}

bool Boss2IntelligentCore::reviewTask(const juce::String& taskId, bool approve, const juce::String& reviewNote)
{
    // Validate and snapshot task fields before calling the externally supplied
    // reviewer provider. That callback may re-enter BOSS-2 and mutate officeTasks,
    // invalidating iterators into the vector.
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || it->status != TaskStatus::AwaitingReview
        || reviewNote.trim().isEmpty()) return false;

    const auto assignee = it->assignee;
    const auto reportSchemaVersion = it->reportSchemaVersion;
    const auto reportComponent = it->reportComponent;
    const auto reportSucceeded = it->reportSucceeded;
    const auto reportRequiresReview = it->reportRequiresReview;

    // Every BOSS-2 decision must carry a human-readable rationale.
    // BOSS-3 research with an attached evidence ledger must use the
    // evidence-backed review path, never generic approval.
    const auto reviewerId = approve ? authenticatedReviewerId() : juce::String();
    if (approve && reviewerId.isEmpty()) return false;
    if (approve && evidenceLedger != nullptr && assignee == MemberId::Boss3Research)
        return false;
    if (approve && assignee == MemberId::Boss3Research
        && (reportSchemaVersion != 1 || reportComponent != "BOSS-3/PRO VIDYA"
            || !reportSucceeded || !reportRequiresReview))
        return false;

    // Reacquire the task after the callback; never use the pre-callback iterator.
    it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || it->status != TaskStatus::AwaitingReview
        || it->assignee != assignee) return false;

    if (approve) {
        it->status = TaskStatus::Approved; it->reviewNote = reviewNote;
        recordDecision(taskId, DecisionEventType::TaskApproved,
            "Authenticated reviewer " + reviewerId + ": " + reviewNote.trim());
        dispatchReadyTasks(); return true;
    }
    if (!office.send(MemberId::Boss2IntelligentCore, assignee, MessageKind::Command,
                     "Revision: " + it->title, reviewNote, taskId)) return false;
    it->reviewNote = reviewNote; it->status = TaskStatus::NeedsRevision;
    recordDecision(taskId, DecisionEventType::RevisionRequested, reviewNote); return true;
}

bool Boss2IntelligentCore::setTaskPriority(const juce::String& taskId, TaskPriority priority)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || it->status == TaskStatus::Approved || !isValidPriority(priority)) return false;
    if (it->priority == priority) return true;
    it->priority = priority; recordDecision(taskId, DecisionEventType::PriorityChanged,
        "Task priority changed to " + juce::String(static_cast<int>(priority))); return true;
}

const OfficeTask* Boss2IntelligentCore::nextTaskForAttention() const noexcept
{
    const OfficeTask* selected = nullptr;
    for (const auto& task : officeTasks) {
        if (task.status == TaskStatus::Approved || task.status == TaskStatus::Blocked
            || task.status == TaskStatus::Failed || task.status == TaskStatus::Cancelled) continue;
        if (selected == nullptr || static_cast<int>(task.priority) > static_cast<int>(selected->priority)) selected = &task;
    }
    return selected;
}

bool Boss2IntelligentCore::markTaskFailed(const juce::String& taskId, const juce::String& reason)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || reason.trim().isEmpty()
        || (it->status != TaskStatus::Dispatched && it->status != TaskStatus::NeedsRevision)) return false;
    it->failureReason = reason; it->status = TaskStatus::Failed;
    recordDecision(taskId, DecisionEventType::TaskFailed, reason); return true;
}

bool Boss2IntelligentCore::retryTask(const juce::String& taskId)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || (it->status != TaskStatus::Failed && it->status != TaskStatus::NeedsRevision)) return false;
    const auto retryInstructions = it->status == TaskStatus::NeedsRevision ? it->reviewNote : it->instructions;
    if (!office.send(MemberId::Boss2IntelligentCore, it->assignee, MessageKind::Command,
                     "Retry: " + it->title, retryInstructions, it->taskId)) return false;
    it->status = TaskStatus::Dispatched;
    it->failureReason.clear();
    // A retry starts a new execution attempt; stale output must not look current.
    it->latestReport.clear();
    it->latestStatusUpdate.clear();
    it->reportSchemaVersion = 0;
    it->reportComponent.clear();
    it->reportSucceeded = false;
    it->reportRequiresReview = false;
    recordDecision(taskId, DecisionEventType::TaskRetried,
                   "Task retried and command resent to its current assignee; prior report metadata cleared.");
    return true;
}

bool Boss2IntelligentCore::reassignTask(const juce::String& taskId, MemberId newAssignee, const juce::String& reason)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || !office.directory().contains(newAssignee)
        || newAssignee == MemberId::Boss2IntelligentCore || reason.trim().isEmpty()
        || it->assignee == newAssignee || it->status == TaskStatus::Approved
        || it->status == TaskStatus::Cancelled || it->status == TaskStatus::AwaitingReview) return false;
    const auto previousAssignee = it->assignee;
    const bool shouldDispatch = it->status == TaskStatus::Dispatched || it->status == TaskStatus::NeedsRevision;
    if (shouldDispatch && !office.send(MemberId::Boss2IntelligentCore, newAssignee, MessageKind::Command,
        "Reassigned: " + it->title, it->status == TaskStatus::NeedsRevision ? it->reviewNote : it->instructions, it->taskId)) return false;
    it->assignee = newAssignee; if (shouldDispatch) it->status = TaskStatus::Dispatched;
    recordDecision(taskId, DecisionEventType::TaskReassigned, reason + " Previous assignee: "
        + juce::String(static_cast<int>(previousAssignee)) + "; new assignee: " + juce::String(static_cast<int>(newAssignee)) + ".");
    return true;
}

bool Boss2IntelligentCore::cancelTask(const juce::String& taskId, const juce::String& reason)
{
    auto root = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (root == officeTasks.end() || reason.trim().isEmpty()
        || root->status == TaskStatus::Approved || root->status == TaskStatus::Cancelled)
        return false;

    // A prerequisite is part of the task's execution contract. Once it is
    // cancelled, every blocked descendant becomes permanently un-runnable;
    // leaving those descendants Blocked would make the task graph misleading
    // and could strand work indefinitely.
    juce::StringArray cancelledIds;
    cancelledIds.add(root->taskId);
    root->status = TaskStatus::Cancelled;

    bool foundDescendant = true;
    while (foundDescendant)
    {
        foundDescendant = false;
        for (auto& task : officeTasks)
        {
            if (task.status != TaskStatus::Blocked
                || task.prerequisiteTaskId.isEmpty()
                || cancelledIds.contains(task.taskId)
                || !cancelledIds.contains(task.prerequisiteTaskId))
                continue;

            task.status = TaskStatus::Cancelled;
            cancelledIds.add(task.taskId);
            foundDescendant = true;
        }
    }

    // Record each transition only after the graph has been updated. The
    // observer therefore journals the final status for every affected task.
    recordDecision(taskId, DecisionEventType::TaskCancelled, reason.trim());
    for (int i = 1; i < cancelledIds.size(); ++i)
        recordDecision(cancelledIds[i], DecisionEventType::TaskCancelled,
            "Cancelled because prerequisite chain " + taskId + " was withdrawn.");

    return true;
}

int Boss2IntelligentCore::dispatchReadyTasks()
{
    int dispatched = 0;
    for (auto& task : officeTasks) {
        if (task.status != TaskStatus::Blocked || task.prerequisiteTaskId.isEmpty()) continue;
        const auto* prerequisite = findTask(task.prerequisiteTaskId);
        if (prerequisite != nullptr && prerequisite->status == TaskStatus::Approved && dispatchTask(task)) {
            recordDecision(task.taskId, DecisionEventType::TaskDispatched, "Prerequisite approved; command sent to assigned Office member.");
            ++dispatched;
        }
    }
    return dispatched;
}

int Boss2IntelligentCore::resumeOutstandingTasks()
{
    int resumed = 0;
    for (auto& task : officeTasks)
    {
        if (task.status != TaskStatus::Dispatched && task.status != TaskStatus::NeedsRevision)
            continue;

        if (office.hasOutstandingTaskCommand(task.taskId, task.assignee))
        {
            ++resumed;
            continue; // The durable transport snapshot already contains this task command.
        }

        const auto payload = task.status == TaskStatus::NeedsRevision && task.reviewNote.isNotEmpty()
            ? task.reviewNote : task.instructions;
        if (!office.send(MemberId::Boss2IntelligentCore, task.assignee, MessageKind::Command,
                         "Resume: " + task.title, payload, task.taskId))
            continue;

        task.status = TaskStatus::Dispatched;
        recordDecision(task.taskId, DecisionEventType::TaskRetried,
                       "Outstanding task re-dispatched after restoring the Office snapshot.");
        ++resumed;
    }
    return resumed;
}

bool Boss2IntelligentCore::isValidPriority(TaskPriority priority) noexcept
{
    const auto value = static_cast<int>(priority);
    return value >= static_cast<int>(TaskPriority::Low) && value <= static_cast<int>(TaskPriority::Critical);
}
std::size_t Boss2IntelligentCore::taskCountForMember(MemberId member) const noexcept
{
    return static_cast<std::size_t>(std::count_if(officeTasks.begin(), officeTasks.end(), [member](const OfficeTask& task) { return task.assignee == member; }));
}
std::size_t Boss2IntelligentCore::taskCountByStatus(TaskStatus status) const noexcept
{
    return static_cast<std::size_t>(std::count_if(officeTasks.begin(), officeTasks.end(), [status](const OfficeTask& task) { return task.status == status; }));
}
const OfficeTask* Boss2IntelligentCore::findTask(const juce::String& taskId) const noexcept
{
    const auto it = std::find_if(officeTasks.begin(), officeTasks.end(), [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    return it == officeTasks.end() ? nullptr : &(*it);
}
const OfficeDecisionRecord* Boss2IntelligentCore::findDecision(std::uint64_t sequence) const noexcept
{
    const auto it = std::find_if(decisions.begin(), decisions.end(), [sequence](const OfficeDecisionRecord& d) { return d.sequence == sequence; });
    return it == decisions.end() ? nullptr : &(*it);
}
void Boss2IntelligentCore::setDecisionObserver(std::function<void(const OfficeDecisionRecord&)> observer)
{
    decisionObserver = std::move(observer);
}
bool Boss2IntelligentCore::attachDecisionPersistence(OfficePersistenceStore& store)
{
    if (persistenceStore != nullptr || !decisions.empty() || !store.isReady()
        || store.hasCorruptEvents()) return false;

    const auto events = store.loadEvents();
    std::vector<OfficeDecisionRecord> restored;
    std::unordered_set<juce::String> ids;
    ids.reserve(officeTasks.size());
    for (const auto& task : officeTasks) ids.insert(task.taskId);
    std::uint64_t previousSequence = 0;
    for (const auto& item : events)
    {
        const auto type = propertyOr(item, "recordType", {}).toString();
        juce::var decisionValue;
        if (type == "office-task-transition")
            decisionValue = propertyOr(item, "decision", {});
        else if (type == "office-decision" || type == "boss2-decision")
            decisionValue = item;
        else
            continue;
        if (!decisionValue.isObject()) return false;
        if (type == "office-task-transition")
        {
            const auto taskValue = propertyOr(item, "task", {});
            const auto decisionTaskId = propertyOr(decisionValue, "taskId", {}).toString();
            const auto payloadTaskId = propertyOr(taskValue, "taskId", {}).toString();
            if (!taskValue.isObject() || decisionTaskId.isEmpty()
                || decisionTaskId != payloadTaskId) return false;
        }
        OfficeDecisionRecord record;
        record.sequence = static_cast<std::uint64_t>(static_cast<juce::int64>(
            propertyOr(decisionValue, "sequence", 0)));
        const int actor = static_cast<int>(propertyOr(decisionValue, "actor",
            static_cast<int>(MemberId::Boss2IntelligentCore)));
        const int event = static_cast<int>(propertyOr(decisionValue, "event", -1));
        record.timestamp = propertyOr(decisionValue, "timestamp", {}).toString();
        record.taskId = propertyOr(decisionValue, "taskId", {}).toString();
        record.note = propertyOr(decisionValue, "note", {}).toString();
        if (record.sequence != previousSequence + 1
            || actor != static_cast<int>(MemberId::Boss2IntelligentCore)
            || event < 0 || event > static_cast<int>(DecisionEventType::EvidenceRecoveryPrepared)
            || record.timestamp.isEmpty() || record.timestamp.length() > 64
            || record.taskId.length() > 128 || record.note.length() > 8192
            || (record.taskId.isNotEmpty() && ids.find(record.taskId) == ids.end()))
            return false;
        record.actor = static_cast<MemberId>(actor);
        record.event = static_cast<DecisionEventType>(event);
        previousSequence = record.sequence;
        restored.push_back(std::move(record));
    }

    decisions = std::move(restored);
    nextDecisionSequence = decisions.empty() ? 1 : decisions.back().sequence + 1;
    persistenceStore = &store;
    persistenceHealthy = true;
    return true;
}

bool Boss2IntelligentCore::restoreFromSnapshot(const juce::var& snapshot)
{
    const auto rejectRecovery = [](int line, const juce::String& reason) {
        const auto message = "BOSS-2 snapshot validation rejected at Boss2IntelligentCore.cpp:"
            + juce::String(line) + " (" + reason + ")";
        juce::Logger::writeToLog(message);
        std::fprintf(stderr, "%s\\n", message.toRawUTF8());
        return false;
    };
    if (!snapshot.isObject() || static_cast<int>(propertyOr(snapshot, "schemaVersion", 0)) != 1) return rejectRecovery(__LINE__, "invalid snapshot header");
    const auto taskArray = propertyOr(snapshot, "tasks", {});
    const auto decisionArray = propertyOr(snapshot, "decisions", {});
    if (!taskArray.isArray() || !decisionArray.isArray()
        || taskArray.getArray()->size() > 10000
        || decisionArray.getArray()->size() > 100000) return rejectRecovery(__LINE__, "invalid task or decision arrays");
    std::vector<OfficeTask> restoredTasks;
    std::vector<OfficeDecisionRecord> restoredDecisions;
    std::unordered_set<juce::String> ids;
    for (const auto& item : *taskArray.getArray()) {
        OfficeTask task;
        task.taskId = propertyOr(item, "taskId", {}).toString();
        const int assignee = static_cast<int>(propertyOr(item, "assignee", -1));
        const int status = static_cast<int>(propertyOr(item, "status", -1));
        const int priority = static_cast<int>(propertyOr(item, "priority", -1));
        if (task.taskId.isEmpty() || task.taskId.length() > 128 || !ids.insert(task.taskId).second
            || assignee < 0 || assignee > static_cast<int>(MemberId::ChamberAssistant)
            || assignee == static_cast<int>(MemberId::Boss2IntelligentCore)
            || status < 0 || status > static_cast<int>(TaskStatus::Cancelled)
            || priority < 0 || priority > static_cast<int>(TaskPriority::Critical)) return rejectRecovery(__LINE__, "invalid task identity, assignee, status or priority");
        task.assignee = static_cast<MemberId>(assignee);
        task.title = propertyOr(item, "title", {}).toString();
        task.instructions = propertyOr(item, "instructions", {}).toString();
        task.prerequisiteTaskId = propertyOr(item, "prerequisiteTaskId", {}).toString();
        if (task.prerequisiteTaskId.length() > 128) return rejectRecovery(__LINE__, "prerequisite ID too long");
        task.status = static_cast<TaskStatus>(status); task.priority = static_cast<TaskPriority>(priority);
        task.latestReport = propertyOr(item, "latestReport", {}).toString();
        task.latestStatusUpdate = propertyOr(item, "latestStatusUpdate", {}).toString();
        task.lastAcceptedMessageTimestampMilliseconds = static_cast<juce::int64>(propertyOr(item, "lastAcceptedMessageTimestampMilliseconds", 0));
        if (task.lastAcceptedMessageTimestampMilliseconds < 0) return rejectRecovery(__LINE__, "negative message timestamp");
        task.lastAcceptedMessageId = propertyOr(item, "lastAcceptedMessageId", {}).toString();
        if (task.lastAcceptedMessageId.length() > 128) return rejectRecovery(__LINE__, "message ID too long");
        task.reviewNote = propertyOr(item, "reviewNote", {}).toString();
        task.failureReason = propertyOr(item, "failureReason", {}).toString();
        task.reportSchemaVersion = static_cast<int>(propertyOr(item, "reportSchemaVersion", 0));
        task.reportComponent = propertyOr(item, "reportComponent", {}).toString();
        task.reportSucceeded = static_cast<bool>(propertyOr(item, "reportSucceeded", false));
        task.reportRequiresReview = static_cast<bool>(propertyOr(item, "reportRequiresReview", false));
        if (task.reportSchemaVersion != 0 && (task.reportSchemaVersion != 1
            || task.reportComponent != "BOSS-3/PRO VIDYA" || task.latestReport.isEmpty())) return rejectRecovery(__LINE__, "invalid report schema metadata");
        if (task.title.isEmpty() || task.instructions.isEmpty()) return rejectRecovery(__LINE__, "task title or instructions missing");
        restoredTasks.push_back(std::move(task));
    }
    std::uint64_t previousSequence = 0;
    for (const auto& item : *decisionArray.getArray()) {
        OfficeDecisionRecord record;
        record.sequence = static_cast<std::uint64_t>(static_cast<juce::int64>(propertyOr(item, "sequence", 0)));
        const int actor = static_cast<int>(item.getProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore)));
        const int event = static_cast<int>(propertyOr(item, "event", -1));
        if (record.sequence == 0 || record.sequence <= previousSequence)
            return rejectRecovery(__LINE__, "non-monotonic decision sequence");
        if (actor != static_cast<int>(MemberId::Boss2IntelligentCore)) {
            juce::Logger::writeToLog("BOSS-2 recovery actor mismatch: " + juce::String(actor)
                + " expected " + juce::String(static_cast<int>(MemberId::Boss2IntelligentCore)));
            return rejectRecovery(__LINE__, "decision actor is not BOSS-2");
        }
        if (event < 0 || event > static_cast<int>(DecisionEventType::EvidenceRecoveryPrepared)) {
            juce::Logger::writeToLog("BOSS-2 recovery event out of range: " + juce::String(event)
                + " max " + juce::String(static_cast<int>(DecisionEventType::EvidenceRecoveryPrepared)));
            return rejectRecovery(__LINE__, "decision event out of range");
        }
        record.timestamp = propertyOr(item, "timestamp", {}).toString();
        record.taskId = propertyOr(item, "taskId", {}).toString();
        record.actor = static_cast<MemberId>(actor); record.event = static_cast<DecisionEventType>(event);
        record.note = propertyOr(item, "note", {}).toString();
        if (record.timestamp.isEmpty() || record.timestamp.length() > 64
            || record.taskId.length() > 128 || record.note.length() > 8192) return rejectRecovery(__LINE__, "invalid decision metadata");
        previousSequence = record.sequence;
        restoredDecisions.push_back(std::move(record));
    }
    // Validate the restored prerequisite graph and report metadata before accepting any task state.
    std::unordered_map<juce::String, std::size_t> taskIndex;
    taskIndex.reserve(restoredTasks.size());
    for (std::size_t i = 0; i < restoredTasks.size(); ++i)
        taskIndex.emplace(restoredTasks[i].taskId, i);

    for (const auto& task : restoredTasks)
    {
        if (task.prerequisiteTaskId.isEmpty()) continue;
        const auto prerequisiteIt = taskIndex.find(task.prerequisiteTaskId);
        if (prerequisiteIt == taskIndex.end() || task.prerequisiteTaskId == task.taskId)
            return rejectRecovery(__LINE__, "missing or self-referential prerequisite");
        const auto& prerequisite = restoredTasks[prerequisiteIt->second];
        // A dependent task may only have progressed beyond Blocked after its
        // prerequisite was approved. A still-Blocked task is valid even if the
        // prerequisite is already approved (dispatch may previously have failed).
        if (task.status != TaskStatus::Blocked && prerequisite.status != TaskStatus::Approved)
            return rejectRecovery(__LINE__, "dependent task advanced before prerequisite approval");
    }

    // Each task has at most one prerequisite. Walk each unresolved chain and
    // reject cycles while memoizing chains already proven acyclic.
    std::unordered_set<juce::String> acyclicTasks;
    acyclicTasks.reserve(restoredTasks.size());
    for (const auto& task : restoredTasks)
    {
        std::unordered_set<juce::String> currentPath;
        const OfficeTask* cursor = &task;
        while (cursor != nullptr && cursor->prerequisiteTaskId.isNotEmpty()
               && acyclicTasks.find(cursor->taskId) == acyclicTasks.end())
        {
            if (!currentPath.insert(cursor->taskId).second) return rejectRecovery(__LINE__, "prerequisite cycle detected");
            const auto next = taskIndex.find(cursor->prerequisiteTaskId);
            if (next == taskIndex.end()) return rejectRecovery(__LINE__, "missing prerequisite reference");
            cursor = &restoredTasks[next->second];
        }
        for (const auto& id : currentPath) acyclicTasks.insert(id);
    }

    // Reassignment decisions are the durable source for the current assignee.
    // The decision note is written by reassignTask with stable numeric member IDs.
    for (const auto& task : restoredTasks)
    {
        const OfficeDecisionRecord* latestReassignment = nullptr;
        for (const auto& decision : restoredDecisions)
            if (decision.taskId == task.taskId && decision.event == DecisionEventType::TaskReassigned)
                latestReassignment = &decision;
        if (latestReassignment == nullptr) continue;
        const auto expectedAssignee = "new assignee: " + juce::String(static_cast<int>(task.assignee)) + ".";
        if (!latestReassignment->note.contains(expectedAssignee)) return rejectRecovery(__LINE__, "reassignment note conflicts with current assignee");
        const auto previousMarker = "Previous assignee: ";
        const auto previousText = latestReassignment->note.fromFirstOccurrenceOf(previousMarker, false, false)
                                                        .upToFirstOccurrenceOf(";", false, false).trim();
        int previousAssignee = -1;
        if (!previousText.isEmpty()) previousAssignee = previousText.getIntValue();
        if (previousAssignee < 0 || previousAssignee > static_cast<int>(MemberId::ChamberAssistant)
            || previousAssignee == static_cast<int>(MemberId::Boss2IntelligentCore)
            || previousAssignee == static_cast<int>(task.assignee)) return rejectRecovery(__LINE__, "invalid previous assignee in reassignment history");
    }

    // Report metadata is derived from the stored report envelope; do not trust
    // independently editable snapshot flags.
    for (const auto& task : restoredTasks)
    {
        if (task.reportSchemaVersion == 0)
        {
            if (task.reportComponent.isNotEmpty() || task.reportSucceeded) return rejectRecovery(__LINE__, "report metadata exists without report schema");
            continue;
        }
        const auto parsedReport = juce::JSON::parse(task.latestReport);
        const auto* envelope = parsedReport.getDynamicObject();
        if (envelope == nullptr
            || propertyOr(*envelope, "component", {}).toString() != task.reportComponent
            || static_cast<int>(propertyOr(*envelope, "schemaVersion", 0)) != task.reportSchemaVersion
            || static_cast<bool>(propertyOr(*envelope, "success", false)) != task.reportSucceeded
            || static_cast<bool>(propertyOr(*envelope, "reviewRequired", true)) != task.reportRequiresReview)
            return rejectRecovery(__LINE__, "report envelope conflicts with stored metadata");
    }

    for (const auto& decision : restoredDecisions)
        if (decision.taskId.isNotEmpty() && ids.find(decision.taskId) == ids.end())
            return rejectRecovery(__LINE__, "decision references unknown task");

    // Validate task lifecycle state against the last durable lifecycle decision.
    // Non-lifecycle records (for example evidence and priority events) do not
    // change task status and are deliberately ignored by this consistency check.
    for (const auto& task : restoredTasks)
    {
        const OfficeDecisionRecord* latestLifecycle = nullptr;
        for (const auto& decision : restoredDecisions)
        {
            if (decision.taskId != task.taskId) continue;
            switch (decision.event)
            {
                case DecisionEventType::TaskBlocked:
                case DecisionEventType::TaskDispatched:
                case DecisionEventType::ReportReceived:
                case DecisionEventType::RevisionRequested:
                case DecisionEventType::TaskApproved:
                case DecisionEventType::TaskFailed:
                case DecisionEventType::TaskRetried:
                case DecisionEventType::TaskCancelled:
                    latestLifecycle = &decision;
                    break;
                default:
                    break;
            }
        }
        // Every persisted task must have a durable lifecycle decision. A task with
        // no lifecycle record cannot be distinguished from a partially written or
        // manually fabricated snapshot, so fail closed instead of accepting it.
        if (latestLifecycle == nullptr) return rejectRecovery(__LINE__, "task has no durable lifecycle decision: " + task.taskId);
        TaskStatus expectedStatus = task.status;
        switch (latestLifecycle->event)
        {
            case DecisionEventType::TaskBlocked: expectedStatus = TaskStatus::Blocked; break;
            case DecisionEventType::TaskDispatched:
            case DecisionEventType::TaskRetried: expectedStatus = TaskStatus::Dispatched; break;
            case DecisionEventType::ReportReceived: expectedStatus = TaskStatus::AwaitingReview; break;
            case DecisionEventType::RevisionRequested: expectedStatus = TaskStatus::NeedsRevision; break;
            case DecisionEventType::TaskApproved: expectedStatus = TaskStatus::Approved; break;
            case DecisionEventType::TaskFailed: expectedStatus = TaskStatus::Failed; break;
            case DecisionEventType::TaskCancelled: expectedStatus = TaskStatus::Cancelled; break;
            default: break;
        }
        if (task.status != expectedStatus) return rejectRecovery(__LINE__, "task status conflicts with latest lifecycle decision: " + task.taskId
            + " status=" + juce::String(static_cast<int>(task.status))
            + " expected=" + juce::String(static_cast<int>(expectedStatus)));
    }
    officeTasks = std::move(restoredTasks); decisions = std::move(restoredDecisions);
    nextDecisionSequence = decisions.empty() ? 1 : decisions.back().sequence + 1;
    return true;
}
}
