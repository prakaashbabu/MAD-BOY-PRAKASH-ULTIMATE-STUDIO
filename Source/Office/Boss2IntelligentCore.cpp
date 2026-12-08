#include "Boss2IntelligentCore.h"
#include <algorithm>
#include <utility>

namespace mbp::office
{
Boss2IntelligentCore::Boss2IntelligentCore(OfficeCore& officeCore) noexcept
    : office(officeCore)
{
}

juce::String Boss2IntelligentCore::delegateTask(MemberId assignee,
                                                 const juce::String& title,
                                                 const juce::String& instructions,
                                                 TaskPriority priority,
                                                 const juce::String& prerequisiteTaskId)
{
    if (assignee == MemberId::Boss2IntelligentCore
        || title.trim().isEmpty()
        || instructions.trim().isEmpty())
        return {};

    const OfficeTask* prerequisite = nullptr;
    if (prerequisiteTaskId.isNotEmpty())
    {
        prerequisite = findTask(prerequisiteTaskId);
        if (prerequisite == nullptr)
            return {};
    }

    OfficeTask task;
    task.taskId = juce::Uuid().toString();
    task.assignee = assignee;
    task.title = title;
    task.instructions = instructions;
    task.priority = priority;
    task.prerequisiteTaskId = prerequisiteTaskId;

    if (prerequisite != nullptr && prerequisite->status != TaskStatus::Approved)
        task.status = TaskStatus::Blocked;
    else if (!dispatchTask(task))
        return {};

    const auto taskId = task.taskId;
    officeTasks.push_back(std::move(task));
    return taskId;
}

bool Boss2IntelligentCore::dispatchTask(OfficeTask& task)
{
    if (!office.send(MemberId::Boss2IntelligentCore, task.assignee,
                     MessageKind::Command, task.title, task.instructions, task.taskId))
        return false;

    task.status = TaskStatus::Dispatched;
    return true;
}

int Boss2IntelligentCore::collectReports()
{
    int matchedReports = 0;
    OfficeMessage message;
    while (office.tryReceive(MemberId::Boss2IntelligentCore, message))
    {
        auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
            [&message](const OfficeTask& task) { return task.taskId == message.correlationId; });
        if (it == officeTasks.end() || message.sender != it->assignee)
            continue;

        if (message.kind != MessageKind::Report
            && message.kind != MessageKind::StatusUpdate)
            continue;

        it->latestReport = message.payload;
        it->status = TaskStatus::AwaitingReview;
        ++matchedReports;
    }
    return matchedReports;
}

bool Boss2IntelligentCore::reviewTask(const juce::String& taskId,
                                      bool approve,
                                      const juce::String& reviewNote)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });

    if (it == officeTasks.end() || it->status != TaskStatus::AwaitingReview)
        return false;

    if (approve)
    {
        it->status = TaskStatus::Approved;
        it->reviewNote = reviewNote;
        dispatchReadyTasks();
        return true;
    }

    if (reviewNote.trim().isEmpty())
        return false;

    if (!office.send(MemberId::Boss2IntelligentCore, it->assignee,
                     MessageKind::Command, "Revision: " + it->title,
                     reviewNote, it->taskId))
        return false;

    it->reviewNote = reviewNote;
    it->status = TaskStatus::NeedsRevision;
    return true;
}

bool Boss2IntelligentCore::setTaskPriority(const juce::String& taskId,
                                           TaskPriority priority)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });

    if (it == officeTasks.end() || it->status == TaskStatus::Approved)
        return false;

    it->priority = priority;
    return true;
}

const OfficeTask* Boss2IntelligentCore::nextTaskForAttention() const noexcept
{
    const OfficeTask* selected = nullptr;
    for (const auto& task : officeTasks)
    {
        if (task.status == TaskStatus::Approved || task.status == TaskStatus::Blocked)
            continue;

        if (selected == nullptr
            || static_cast<int>(task.priority) > static_cast<int>(selected->priority))
            selected = &task;
    }
    return selected;
}

int Boss2IntelligentCore::dispatchReadyTasks()
{
    int dispatched = 0;
    for (auto& task : officeTasks)
    {
        if (task.status != TaskStatus::Blocked || task.prerequisiteTaskId.isEmpty())
            continue;

        const auto* prerequisite = findTask(task.prerequisiteTaskId);
        if (prerequisite != nullptr && prerequisite->status == TaskStatus::Approved
            && dispatchTask(task))
            ++dispatched;
    }
    return dispatched;
}

const OfficeTask* Boss2IntelligentCore::findTask(const juce::String& taskId) const noexcept
{
    for (const auto& task : officeTasks)
        if (task.taskId == taskId)
            return &task;
    return nullptr;
}
}
