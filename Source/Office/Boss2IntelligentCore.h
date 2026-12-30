#pragma once

#include "OfficeCore.h"
#include "Future/Boss2MusicRuleEngine.h"
#include "Future/ResearchEvidenceLedger.h"
#include "Future/OfficePersistenceStore.h"
#include <vector>
#include <functional>

namespace mbp::office
{
class MusicVidyaKnowledgeBase;
enum class TaskStatus { Dispatched, Blocked, AwaitingReview, Approved, NeedsRevision, Failed, Cancelled };
enum class TaskPriority { Low = 0, Normal = 1, High = 2, Critical = 3 };
enum class DecisionEventType { TaskDelegated, TaskBlocked, TaskDispatched, ReportReceived, RevisionRequested,
    TaskApproved, PriorityChanged, TaskFailed, TaskRetried, TaskReassigned, TaskCancelled, StatusRequested, StatusUpdated, EvidenceReviewed, EvidenceRecoveryDisposition, EvidenceRecoveryPrepared };
struct OfficeDecisionRecord
{
    std::uint64_t sequence = 0;
    juce::String timestamp;
    juce::String taskId;
    MemberId actor = MemberId::Boss2IntelligentCore;
    DecisionEventType event = DecisionEventType::TaskDelegated;
    juce::String note;
};
struct OfficeTask
{
    juce::String taskId;
    MemberId assignee = MemberId::Boss1Composer;
    juce::String title;
    juce::String instructions;
    juce::String prerequisiteTaskId;
    TaskStatus status = TaskStatus::Dispatched;
    TaskPriority priority = TaskPriority::Normal;
    juce::String latestReport;
    juce::String latestStatusUpdate;
    juce::int64 lastAcceptedMessageTimestampMilliseconds = 0;
    juce::String lastAcceptedMessageId;
    juce::String reviewNote;
    juce::String failureReason;
    int reportSchemaVersion = 0;
    juce::String reportComponent;
    bool reportSucceeded = false;
    bool reportRequiresReview = false;
};
class Boss2IntelligentCore
{
public:
    explicit Boss2IntelligentCore(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr) noexcept;
    using ReviewerIdentityProvider = std::function<juce::String()>;
    // Must be wired by the trusted host sign-in/session layer; unset means deny approvals.
    void setReviewerIdentityProvider(ReviewerIdentityProvider provider) { reviewerIdentityProvider = std::move(provider); }
    void setResearchEvidenceLedger(ResearchEvidenceLedger* ledger) noexcept { evidenceLedger = ledger; }
    bool reviewTaskWithEvidence(const juce::String& taskId, const juce::String& evidenceId,
                                bool approve, const juce::String& reviewNote);
    bool reviewEvidenceSourceIndependence(const juce::StringArray& evidenceIds,
                                          const juce::StringArray& sourceGroupIds,
                                          const juce::String& reviewNote);
    bool reviewTaskWithEvidenceReport(const juce::String& taskId, const juce::String& originalClaimsJson,
                                      const juce::String& claimId, const juce::String& reviewNote);
    // Read-only startup audit: identifies evidence review transactions not fully correlated
    // with a durable BOSS-2 EvidenceReviewed decision and Approved task state.
    juce::var inspectEvidenceApprovalRecovery() const;
    // Records an authenticated BOSS-2 disposition; it does not rewrite evidence or task status.
    bool recordEvidenceRecoveryDisposition(const juce::String& taskId,
        const juce::String& transactionId, const juce::String& disposition,
        const juce::String& rationale);
    // Read-only preflight for a separately authorized recovery action.
    juce::var inspectEvidenceRecoveryPreflight(const juce::String& taskId,
        const juce::String& transactionId, bool allowPreparedIntent = false) const;
    // Read-only Phase 2 gate: verifies a durable prepared intent is still safe to apply.
    juce::var inspectPreparedEvidenceRecoveryApplication(const juce::String& taskId,
        const juce::String& transactionId) const;
    // Read-only deterministic plan; does not apply any ledger or task transition.
    juce::var buildEvidenceRecoveryApplicationPlan(const juce::String& taskId,
        const juce::String& transactionId) const;
    // Phase 1: durably records an application intent after a clean preflight; does not mutate evidence/task state.
    bool prepareEvidenceRecoveryApplication(const juce::String& taskId,
        const juce::String& transactionId, const juce::String& confirmationNote);
    juce::String delegateTask(MemberId assignee, const juce::String& title, const juce::String& instructions,
                              TaskPriority priority = TaskPriority::Normal, const juce::String& prerequisiteTaskId = {});
    int collectReports();
    juce::String delegateComposerFromApprovedResearch(const juce::String&, const juce::String&, const juce::String&, TaskPriority priority = TaskPriority::Normal);
    juce::String requestKnowledgeApproval(const juce::String&, const juce::String&, const juce::String&, const juce::String&);
    bool requestTaskStatus(const juce::String& taskId);
    bool reviewTask(const juce::String& taskId, bool approve, const juce::String& reviewNote = {});
    bool setTaskPriority(const juce::String& taskId, TaskPriority priority);
    bool markTaskFailed(const juce::String& taskId, const juce::String& reason);
    bool retryTask(const juce::String& taskId);
    bool reassignTask(const juce::String& taskId, MemberId newAssignee, const juce::String& reason);
    bool cancelTask(const juce::String& taskId, const juce::String& reason);
    const OfficeTask* nextTaskForAttention() const noexcept;
    int dispatchReadyTasks();
    int resumeOutstandingTasks();
    MusicPresetProfile buildMusicPresetFor(const juce::String& brief) const;
    MusicEvaluation evaluateMusicMelody(const std::vector<MusicNoteEvent>& notes,
                                        const MusicPresetProfile& preset) const;
    juce::var exportMusicRuleCatalog() const { return musicRules.exportRuleCatalog(); }
    juce::String musicKnowledgeContext(const juce::String& brief) const;
    const std::vector<OfficeTask>& tasks() const noexcept { return officeTasks; }
    const OfficeTask* findTask(const juce::String& taskId) const noexcept;
    std::size_t taskCount() const noexcept { return officeTasks.size(); }
    std::size_t taskCountForMember(MemberId member) const noexcept;
    std::size_t taskCountByStatus(TaskStatus status) const noexcept;
    const std::vector<OfficeDecisionRecord>& decisionLog() const noexcept { return decisions; }
    const OfficeDecisionRecord* findDecision(std::uint64_t sequence) const noexcept;
    bool restoreFromSnapshot(const juce::var& snapshot);
    void setDecisionObserver(std::function<void(const OfficeDecisionRecord&)> observer);
    // Attaches the local append-only journal. Existing records are replayed only
    // when the in-memory decision log is empty; corrupt journals fail closed.
    bool attachDecisionPersistence(OfficePersistenceStore& store);
    bool isDecisionPersistenceHealthy() const noexcept { return persistenceHealthy; }
    std::size_t decisionCount() const noexcept { return decisions.size(); }
private:
    bool dispatchTask(OfficeTask& task);
    bool approveReviewedResearchTask(const juce::String& taskId, const juce::String& reviewNote,
                                     const juce::String& reviewerId);
    juce::String authenticatedReviewerId() const;
    static bool isValidPriority(TaskPriority priority) noexcept;
    void recordDecision(const juce::String& taskId, DecisionEventType event, const juce::String& note);
    OfficeCore& office;
    const MusicVidyaKnowledgeBase* knowledgeBase = nullptr;
    ResearchEvidenceLedger* evidenceLedger = nullptr;
    OfficePersistenceStore* persistenceStore = nullptr;
    bool persistenceHealthy = true;
    Boss2MusicRuleEngine musicRules;
    std::vector<OfficeTask> officeTasks;
    std::vector<OfficeDecisionRecord> decisions;
    std::uint64_t nextDecisionSequence = 1;
    std::function<void(const OfficeDecisionRecord&)> decisionObserver;
    ReviewerIdentityProvider reviewerIdentityProvider;
};
}
