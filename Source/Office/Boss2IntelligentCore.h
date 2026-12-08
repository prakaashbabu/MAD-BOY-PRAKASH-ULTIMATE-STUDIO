#pragma once

#include "OfficeCore.h"
#include <vector>

namespace mbp::office
{
enum class TaskStatus
{
    Dispatched,
    AwaitingReview,
    Approved,
    NeedsRevision
};

struct OfficeTask
{
    juce::String taskId;
    MemberId assignee = MemberId::Boss1Composer;
    juce::String title;
    juce::String instructions;
    TaskStatus status = TaskStatus::Dispatched;
    juce::String latestReport;
    juce::String reviewNote;
};

class Boss2IntelligentCore
{
public:
    explicit Boss2IntelligentCore(OfficeCore& office) noexcept;

    juce::String delegateTask(MemberId assignee,
                              const juce::String& title,
                              const juce::String& instructions);
    int collectReports();
    bool reviewTask(const juce::String& taskId,
                    bool approve,
                    const juce::String& reviewNote = {});

    const std::vector<OfficeTask>& tasks() const noexcept { return officeTasks; }
    const OfficeTask* findTask(const juce::String& taskId) const noexcept;
    std::size_t taskCount() const noexcept { return officeTasks.size(); }

private:
    OfficeCore& office;
    std::vector<OfficeTask> officeTasks;
};
}
