#pragma once

#include "OfficeCore.h"
#include <vector>

namespace mbp::office
{
enum class TaskStatus
{
    Dispatched,
    Blocked,
    AwaitingReview,
    Approved,
    NeedsRevision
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
    PriorityChanged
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
    juce::String reviewNote;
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
    bool reviewTask(const juce::String& taskId,
                    bool approve,
                    const juce::String& reviewNote = {});

    bool setTaskPriority(const juce::String& taskId, TaskPriority priority);
    const OfficeTask* nextTaskForAttention() const noexcept;
    int dispatchReadyTasks();

    const std::vector<OfficeTask>& tasks() const noexcept { return officeTasks; }
    const OfficeTask* findTask(const juce::String& taskId) const noexcept;
    std::size_t taskCount() const noexcept { return officeTasks.size(); }

    const std::vector<OfficeDecisionRecord>& decisionLog() const noexcept { return decisions; }
    const OfficeDecisionRecord* findDecision(std::uint64_t sequence) const noexcept;
    std::size_t decisionCount() const noexcept { return decisions.size(); }

private:
    bool dispatchTask(OfficeTask& task);
    void recordDecision(const juce::String& taskId,
                        DecisionEventType event,
                        const juce::String& note);

    OfficeCore& office;
    std::vector<OfficeTask> officeTasks;
    std::vector<OfficeDecisionRecord> decisions;
    std::uint64_t nextDecisionSequence = 1;
};
}
