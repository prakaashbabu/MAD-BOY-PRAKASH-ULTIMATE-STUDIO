#pragma once

#include "OfficeCore.h"
#include <vector>
#include <functional>

namespace mbp::office
{
enum class TaskStatus
{
    Dispatched,
    Blocked,
    AwaitingReview,
    Approved,
    NeedsRevision,
    Failed,
    Cancelled
};

enum class TaskPriority
{
    Low = 0,
    Normal = 1,
    High = 2,
    Critical = 3
};

enum class DecisionEventType
{
    TaskDelegated,
    TaskBlocked,
    TaskDispatched,
    ReportReceived,
    RevisionRequested,
    TaskApproved,
    PriorityChanged,
    TaskFailed,
    TaskRetried,
    TaskReassigned,
    TaskCancelled,
    StatusRequested,
    StatusUpdated
};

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
    juce::String reviewNote;
    juce::String failureReason;
};

class Boss2IntelligentCore
{
public:
    explicit Boss2IntelligentCore(OfficeCore& office) noexcept;

    juce::String delegateTask(MemberId assignee,
                              const juce::String& title,
                              const juce::String& instructions,
                              TaskPriority priority = TaskPriority::Normal,
                              const juce::String& prerequisiteTaskId = {});
    int collectReports();
    bool requestTaskStatus(const juce::String& taskId);
    bool reviewTask(const juce::String& taskId,
                    bool approve,
                    const juce::String& reviewNote = {});

    bool setTaskPriority(const juce::String& taskId, TaskPriority priority);
    bool markTaskFailed(const juce::String& taskId, const juce::String& reason);
    bool retryTask(const juce::String& taskId);
    bool reassignTask(const juce::String& taskId, MemberId newAssignee,
                      const juce::String& reason);
    bool cancelTask(const juce::String& taskId, const juce::String& reason);
    const OfficeTask* nextTaskForAttention() const noexcept;
    int dispatchReadyTasks();

    const std::vector<OfficeTask>& tasks() const noexcept { return officeTasks; }
    const OfficeTask* findTask(const juce::String& taskId) const noexcept;
    std::size_t taskCount() const noexcept { return officeTasks.size(); }
    std::size_t taskCountForMember(MemberId member) const noexcept;
    std::size_t taskCountByStatus(TaskStatus status) const noexcept;

    const std::vector<OfficeDecisionRecord>& decisionLog() const noexcept { return decisions; }
    const OfficeDecisionRecord* findDecision(std::uint64_t sequence) const noexcept;
    bool restoreFromSnapshot(const juce::var& snapshot);
    void setDecisionObserver(std::function<void(const OfficeDecisionRecord&)> observer);
    std::size_t decisionCount() const noexcept { return decisions.size(); }

private:
    bool dispatchTask(OfficeTask& task);
    static bool isValidPriority(TaskPriority priority) noexcept;
    void recordDecision(const juce::String& taskId,
                        DecisionEventType event,
                        const juce::String& note);

    OfficeCore& office;
    std::vector<OfficeTask> officeTasks;
    std::vector<OfficeDecisionRecord> decisions;
    std::uint64_t nextDecisionSequence = 1;
    std::function<void(const OfficeDecisionRecord&)> decisionObserver;
};
}
