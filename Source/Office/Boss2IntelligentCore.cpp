#include "Boss2IntelligentCore.h"
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace mbp::office
{
Boss2IntelligentCore::Boss2IntelligentCore(OfficeCore& officeCore) noexcept
    : office(officeCore)
{
}

void Boss2IntelligentCore::recordDecision(const juce::String& taskId,
                                          DecisionEventType event,
                                          const juce::String& note)
{
    OfficeDecisionRecord record;
    record.sequence = nextDecisionSequence++;
    record.timestamp = juce::Time::getCurrentTime().toISO8601(true);
    record.taskId = taskId;
    record.event = event;
    record.note = note;
    decisions.push_back(std::move(record));
    if (decisionObserver)
        decisionObserver(decisions.back());
}

juce::String Boss2IntelligentCore::delegateTask(MemberId assignee,
                                                 const juce::String& title,
                                                 const juce::String& instructions,
                                                 TaskPriority priority,
                                                 const juce::String& prerequisiteTaskId)
{
    if (!office.directory().contains(assignee)
        || assignee == MemberId::Boss2IntelligentCore
        || !isValidPriority(priority)
        || title.trim().isEmpty()
        || instructions.trim().isEmpty())
        return {};

    const OfficeTask* prerequisite = nullptr;
    if (prerequisiteTaskId.isNotEmpty())
    {
        prerequisite = findTask(prerequisiteTaskId);
        if (prerequisite == nullptr
            || prerequisite->status == TaskStatus::Failed
            || prerequisite->status == TaskStatus::Cancelled)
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
    recordDecision(taskId, DecisionEventType::TaskDelegated,
                   "Delegated to Office member: " + title);
    const auto* createdTask = findTask(taskId);
    if (createdTask != nullptr && createdTask->status == TaskStatus::Blocked)
        recordDecision(taskId, DecisionEventType::TaskBlocked,
                       "Waiting for prerequisite approval: " + prerequisiteTaskId);
    else if (createdTask != nullptr)
        recordDecision(taskId, DecisionEventType::TaskDispatched,
                       "Command sent to assigned Office member.");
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
        if (it == officeTasks.end() || message.sender != it->assignee
            || it->status == TaskStatus::Failed || it->status == TaskStatus::Cancelled
            || it->status == TaskStatus::Approved || it->status == TaskStatus::Blocked)
            continue;

        if (message.kind == MessageKind::StatusUpdate)
        {
            it->latestStatusUpdate = message.payload;
            recordDecision(it->taskId, DecisionEventType::StatusUpdated,
                           message.subject + " | " + message.payload);
            ++matchedReports;
            continue;
        }
        if (message.kind != MessageKind::Report)
            continue;

        it->latestReport = message.payload;
        it->status = TaskStatus::AwaitingReview;
        recordDecision(it->taskId, DecisionEventType::ReportReceived,
                       "Report received: " + message.subject + " | " + message.payload);
        ++matchedReports;
    }
    return matchedReports;
}

bool Boss2IntelligentCore::requestTaskStatus(const juce::String& taskId)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end()
        || (it->status != TaskStatus::Dispatched && it->status != TaskStatus::NeedsRevision))
        return false;
    if (!office.send(MemberId::Boss2IntelligentCore, it->assignee,
                     MessageKind::Request, "Status request: " + it->title,
                     "Send a concise progress update for this task.", it->taskId))
        return false;
    recordDecision(taskId, DecisionEventType::StatusRequested,
                   "BOSS-2 requested a progress update from the assigned member.");
    return true;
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
        recordDecision(taskId, DecisionEventType::TaskApproved,
                       reviewNote.isNotEmpty() ? reviewNote : "Approved by BOSS-2.");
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
    recordDecision(taskId, DecisionEventType::RevisionRequested, reviewNote);
    return true;
}

bool Boss2IntelligentCore::setTaskPriority(const juce::String& taskId, TaskPriority priority)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || it->status == TaskStatus::Approved || !isValidPriority(priority))
        return false;
    if (it->priority == priority)
        return true;
    it->priority = priority;
    recordDecision(taskId, DecisionEventType::PriorityChanged,
                   "Task priority changed to " + juce::String(static_cast<int>(priority)));
    return true;
}

const OfficeTask* Boss2IntelligentCore::nextTaskForAttention() const noexcept
{
    const OfficeTask* selected = nullptr;
    for (const auto& task : officeTasks)
    {
        if (task.status == TaskStatus::Approved || task.status == TaskStatus::Blocked
            || task.status == TaskStatus::Failed || task.status == TaskStatus::Cancelled)
            continue;
        if (selected == nullptr
            || static_cast<int>(task.priority) > static_cast<int>(selected->priority))
            selected = &task;
    }
    return selected;
}

bool Boss2IntelligentCore::markTaskFailed(const juce::String& taskId, const juce::String& reason)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || reason.trim().isEmpty()
        || (it->status != TaskStatus::Dispatched && it->status != TaskStatus::NeedsRevision))
        return false;
    it->failureReason = reason;
    it->status = TaskStatus::Failed;
    recordDecision(taskId, DecisionEventType::TaskFailed, reason);
    return true;
}

bool Boss2IntelligentCore::retryTask(const juce::String& taskId)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end()
        || (it->status != TaskStatus::Failed && it->status != TaskStatus::NeedsRevision))
        return false;
    const auto retryInstructions = it->status == TaskStatus::NeedsRevision ? it->reviewNote : it->instructions;
    if (!office.send(MemberId::Boss2IntelligentCore, it->assignee,
                     MessageKind::Command, "Retry: " + it->title, retryInstructions, it->taskId))
        return false;
    it->status = TaskStatus::Dispatched;
    it->failureReason.clear();
    recordDecision(taskId, DecisionEventType::TaskRetried,
                   "Task retried and command resent to its current assignee.");
    return true;
}

bool Boss2IntelligentCore::reassignTask(const juce::String& taskId,
                                         MemberId newAssignee,
                                         const juce::String& reason)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || !office.directory().contains(newAssignee)
        || newAssignee == MemberId::Boss2IntelligentCore || reason.trim().isEmpty()
        || it->assignee == newAssignee || it->status == TaskStatus::Approved
        || it->status == TaskStatus::Cancelled || it->status == TaskStatus::AwaitingReview)
        return false;
    const auto previousAssignee = it->assignee;
    const bool shouldDispatch = it->status == TaskStatus::Dispatched
                             || it->status == TaskStatus::NeedsRevision;
    if (shouldDispatch
        && !office.send(MemberId::Boss2IntelligentCore, newAssignee, MessageKind::Command,
                        "Reassigned: " + it->title,
                        it->status == TaskStatus::NeedsRevision ? it->reviewNote : it->instructions,
                        it->taskId))
        return false;
    it->assignee = newAssignee;
    if (shouldDispatch)
        it->status = TaskStatus::Dispatched;
    recordDecision(taskId, DecisionEventType::TaskReassigned,
                   reason + " Previous assignee: "
                   + juce::String(static_cast<int>(previousAssignee))
                   + "; new assignee: " + juce::String(static_cast<int>(newAssignee)) + ".");
    return true;
}

bool Boss2IntelligentCore::cancelTask(const juce::String& taskId, const juce::String& reason)
{
    auto it = std::find_if(officeTasks.begin(), officeTasks.end(),
        [&taskId](const OfficeTask& task) { return task.taskId == taskId; });
    if (it == officeTasks.end() || reason.trim().isEmpty()
        || it->status == TaskStatus::Approved || it->status == TaskStatus::Cancelled)
        return false;
    it->status = TaskStatus::Cancelled;
    recordDecision(taskId, DecisionEventType::TaskCancelled, reason);
    return true;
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
        {
            recordDecision(task.taskId, DecisionEventType::TaskDispatched,
                           "Prerequisite approved; command sent to assigned Office member.");
            ++dispatched;
        }
    }
    return dispatched;
}

bool Boss2IntelligentCore::isValidPriority(TaskPriority priority) noexcept
{
    const auto value = static_cast<int>(priority);
    return value >= static_cast<int>(TaskPriority::Low)
        && value <= static_cast<int>(TaskPriority::Critical);
}

std::size_t Boss2IntelligentCore::taskCountForMember(MemberId member) const noexcept
{
    return static_cast<std::size_t>(std::count_if(officeTasks.begin(), officeTasks.end(),
        [member](const OfficeTask& task) { return task.assignee == member; }));
}

std::size_t Boss2IntelligentCore::taskCountByStatus(TaskStatus status) const noexcept
{
    return static_cast<std::size_t>(std::count_if(officeTasks.begin(), officeTasks.end(),
        [status](const OfficeTask& task) { return task.status == status; }));
}

void Boss2IntelligentCore::setDecisionObserver(
    std::function<void(const OfficeDecisionRecord&)> observer)
{
    decisionObserver = std::move(observer);
}

bool Boss2IntelligentCore::restoreFromSnapshot(const juce::var& snapshot)
{
    auto* root = snapshot.getDynamicObject();
    if (root == nullptr || static_cast<int>(root->getProperty("schemaVersion")) != 1)
        return false;

    const auto taskValues = root->getProperty("tasks");
    const auto decisionValues = root->getProperty("decisions");
    if (!taskValues.isArray() || !decisionValues.isArray())
        return false;

    std::vector<OfficeTask> restoredTasks;
    std::vector<OfficeDecisionRecord> restoredDecisions;
    std::unordered_set<std::string> taskIds;
    const auto& taskArray = *taskValues.getArray();

    for (const auto& value : taskArray)
    {
        auto* item = value.getDynamicObject();
        if (item == nullptr)
            return false;
        const int assignee = static_cast<int>(item->getProperty("assignee"));
        const int status = static_cast<int>(item->getProperty("status"));
        const int priority = static_cast<int>(item->getProperty("priority"));
        OfficeTask task;
        task.taskId = item->getProperty("taskId").toString();
        task.assignee = static_cast<MemberId>(assignee);
        task.title = item->getProperty("title").toString();
        task.instructions = item->getProperty("instructions").toString();
        task.prerequisiteTaskId = item->getProperty("prerequisiteTaskId").toString();
        task.status = static_cast<TaskStatus>(status);
        task.priority = static_cast<TaskPriority>(priority);
        task.latestReport = item->getProperty("latestReport").toString();
        task.latestStatusUpdate = item->getProperty("latestStatusUpdate").toString();
        task.reviewNote = item->getProperty("reviewNote").toString();
        task.failureReason = item->getProperty("failureReason").toString();

        const auto taskIdUtf8 = task.taskId.toStdString();
        if (task.taskId.isEmpty() || !taskIds.insert(taskIdUtf8).second
            || !office.directory().contains(task.assignee)
            || task.assignee == MemberId::Boss2IntelligentCore
            || task.title.trim().isEmpty() || task.instructions.trim().isEmpty()
            || status < static_cast<int>(TaskStatus::Dispatched)
            || status > static_cast<int>(TaskStatus::Cancelled)
            || !isValidPriority(task.priority))
            return false;
        restoredTasks.push_back(std::move(task));
    }

    for (const auto& task : restoredTasks)
    {
        if (task.prerequisiteTaskId.isNotEmpty()
            && (task.prerequisiteTaskId == task.taskId
                || taskIds.find(task.prerequisiteTaskId.toStdString()) == taskIds.end()))
            return false;
    }

    std::uint64_t largestSequence = 0;
    std::unordered_set<std::uint64_t> decisionSequences;
    for (const auto& value : *decisionValues.getArray())
    {
        auto* item = value.getDynamicObject();
        if (item == nullptr)
            return false;
        const auto sequence = static_cast<std::uint64_t>(
            static_cast<juce::int64>(item->getProperty("sequence")));
        const int actor = static_cast<int>(item->getProperty("actor"));
        const int event = static_cast<int>(item->getProperty("event"));
        if (sequence == 0 || !decisionSequences.insert(sequence).second
            || actor < 0 || actor > 3
            || event < static_cast<int>(DecisionEventType::TaskDelegated)
            || event > static_cast<int>(DecisionEventType::StatusUpdated))
            return false;
        OfficeDecisionRecord record;
        record.sequence = sequence;
        record.timestamp = item->getProperty("timestamp").toString();
        record.taskId = item->getProperty("taskId").toString();
        record.actor = static_cast<MemberId>(actor);
        record.event = static_cast<DecisionEventType>(event);
        record.note = item->getProperty("note").toString();
        largestSequence = juce::jmax(largestSequence, sequence);
        restoredDecisions.push_back(std::move(record));
    }

    std::sort(restoredDecisions.begin(), restoredDecisions.end(),
        [](const OfficeDecisionRecord& a, const OfficeDecisionRecord& b)
        { return a.sequence < b.sequence; });

    officeTasks = std::move(restoredTasks);
    decisions = std::move(restoredDecisions);
    nextDecisionSequence = largestSequence + 1;
    return true;
}

const OfficeDecisionRecord* Boss2IntelligentCore::findDecision(std::uint64_t sequence) const noexcept
{
    for (const auto& decision : decisions)
        if (decision.sequence == sequence)
            return &decision;
    return nullptr;
}

const OfficeTask* Boss2IntelligentCore::findTask(const juce::String& taskId) const noexcept
{
    for (const auto& task : officeTasks)
        if (task.taskId == taskId)
            return &task;
    return nullptr;
}
}
