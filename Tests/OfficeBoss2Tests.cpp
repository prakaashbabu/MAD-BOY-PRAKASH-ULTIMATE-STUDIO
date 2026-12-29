#include <JuceHeader.h>
#include "../Source/Office/Boss2IntelligentCore.h"

namespace
{
void configureTestReviewer(mbp::office::Boss2IntelligentCore& boss)
{
    boss.setReviewerIdentityProvider([] { return juce::String("unit-test-reviewer"); });
}

juce::String makeBoss3TestReport(const juce::String& reportText)
{
    auto* envelope = new juce::DynamicObject();
    envelope->setProperty("schemaVersion", 1);
    envelope->setProperty("component", "BOSS-3/PRO VIDYA");
    envelope->setProperty("success", true);
    envelope->setProperty("reviewRequired", true);
    envelope->setProperty("reportText", reportText);
    return juce::JSON::toString(juce::var(envelope), true);
}
}

class Boss2IntelligentCoreTests final : public juce::UnitTest
{
public:
    Boss2IntelligentCoreTests() : UnitTest("BOSS-2 Intelligent Core", "Office-BOSS2") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("BOSS-2 delegates work to approved Office members");
        OfficeCore office;
        Boss2IntelligentCore boss2(office);
        configureTestReviewer(boss2);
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

        beginTest("BOSS-2 rejects invalid assignments");
        expect(boss2.delegateTask(MemberId::Boss2IntelligentCore, "Self task", "Invalid").isEmpty());
        expect(boss2.delegateTask(MemberId::Boss3Research, {}, "Missing title").isEmpty());
        expect(boss2.delegateTask(MemberId::ChamberAssistant, "Missing instructions", {}).isEmpty());
        expectEquals(static_cast<int>(boss2.taskCount()), 1);

        beginTest("Reports are matched to the task and await BOSS-2 review");
        expect(office.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                           MessageKind::Report, "Motif ready",
                           "Draft motif attached.", taskId));
        expectEquals(boss2.collectReports(), 1);
        expectEquals(static_cast<int>(boss2.findTask(taskId)->status),
                     static_cast<int>(TaskStatus::AwaitingReview));
        expectEquals(boss2.findTask(taskId)->latestReport,
                     juce::String("Draft motif attached."));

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

        beginTest("BOSS-2 prioritises urgent work and skips approved tasks");
        OfficeCore priorityOffice;
        Boss2IntelligentCore priorityBoss(priorityOffice);
        configureTestReviewer(priorityBoss);
        const auto lowId = priorityBoss.delegateTask(MemberId::Boss1Composer,
            "Low priority", "Do this later.", TaskPriority::Low);
        const auto urgentId = priorityBoss.delegateTask(MemberId::Boss3Research,
            "Critical research", "Investigate this immediately.", TaskPriority::Critical);
        const auto normalId = priorityBoss.delegateTask(MemberId::ChamberAssistant,
            "Normal office task", "Organise project notes.", TaskPriority::Normal);
        expectEquals(priorityBoss.nextTaskForAttention()->taskId, urgentId);
        // Priority changes do not outrank an unapproved Critical task. Complete
        // BOSS-2 review first, then verify that the High task becomes next.
        expect(priorityOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "Critical research complete", makeBoss3TestReport("Research report ready."), urgentId));
        expectEquals(priorityBoss.collectReports(), 1);
        expect(priorityBoss.reviewTask(urgentId, true, "Critical research approved."));
        expect(priorityBoss.setTaskPriority(lowId, TaskPriority::High));
        expectEquals(priorityBoss.nextTaskForAttention()->taskId, lowId);
        expect(!priorityBoss.setTaskPriority("missing", TaskPriority::Critical));
        expect(priorityBoss.nextTaskForAttention() != nullptr);
        expect(priorityBoss.findTask(normalId) != nullptr);

        beginTest("Dependent tasks stay blocked until prerequisite approval");
        OfficeCore dependencyOffice;
        Boss2IntelligentCore dependencyBoss(dependencyOffice);
        configureTestReviewer(dependencyBoss);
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
            MessageKind::Report, "Research complete", makeBoss3TestReport("Confirmed range: C2-C6."), researchId));
        expectEquals(dependencyBoss.collectReports(), 1);
        expect(dependencyBoss.reviewTask(researchId, true, "Research approved."));
        expectEquals(static_cast<int>(dependencyBoss.findTask(composeId)->status),
                     static_cast<int>(TaskStatus::Dispatched));
        expect(dependencyOffice.tryReceive(MemberId::Boss1Composer, dependencyCommand));
        expectEquals(dependencyCommand.correlationId, composeId);
        expectEquals(dependencyCommand.subject, juce::String("Compose with confirmed range"));

        beginTest("BOSS-2 rejects unknown prerequisites");
        expect(dependencyBoss.delegateTask(MemberId::Boss1Composer,
            "Invalid dependent task", "Cannot start.", TaskPriority::Normal,
            "not-a-real-task").isEmpty());


        beginTest("Task lifecycle: failure, retry, reassignment and cancellation");
        OfficeCore lifecycleOffice;
        Boss2IntelligentCore lifecycleBoss(lifecycleOffice);
        configureTestReviewer(lifecycleBoss);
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

        const auto revisionId = lifecycleBoss.delegateTask(MemberId::Boss1Composer,
            "Retry after revision", "Prepare a revised arrangement.");
        expect(revisionId.isNotEmpty());
        expect(lifecycleOffice.tryReceive(MemberId::Boss1Composer, command));
        expect(lifecycleOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
            MessageKind::Report, "First attempt", "Old report must not survive retry.", revisionId));
        expectEquals(lifecycleBoss.collectReports(), 1);
        expect(lifecycleBoss.reviewTask(revisionId, false, "Correct the ending."));
        expect(lifecycleBoss.findTask(revisionId)->latestReport.contains("Old report"));
        // Consume the revision command before observing the explicit retry command.
        expect(lifecycleOffice.tryReceive(MemberId::Boss1Composer, command));
        expectEquals(command.subject, juce::String("Revision: Retry after revision"));
        expect(lifecycleBoss.retryTask(revisionId));
        const auto* retriedRevision = lifecycleBoss.findTask(revisionId);
        expect(retriedRevision != nullptr);
        if (retriedRevision != nullptr)
        {
            expect(retriedRevision->latestReport.isEmpty());
            expect(retriedRevision->reportSchemaVersion == 0);
            expect(retriedRevision->reportComponent.isEmpty());
            expect(!retriedRevision->reportSucceeded);
            expect(!retriedRevision->reportRequiresReview);
        }
        expect(lifecycleOffice.tryReceive(MemberId::Boss1Composer, command));
        expectEquals(command.subject, juce::String("Retry: Retry after revision"));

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

        beginTest("Cancelling a prerequisite cancels every blocked descendant");
        OfficeCore cancellationOffice;
        Boss2IntelligentCore cancellationBoss(cancellationOffice);
        configureTestReviewer(cancellationBoss);
        const auto rootTask = cancellationBoss.delegateTask(MemberId::Boss3Research,
            "Root research", "Establish the initial research result.");
        const auto childTask = cancellationBoss.delegateTask(MemberId::Boss1Composer,
            "Dependent composition", "Wait for root research.", TaskPriority::Normal, rootTask);
        const auto grandchildTask = cancellationBoss.delegateTask(MemberId::ChamberAssistant,
            "Dependent archive", "Wait for composition.", TaskPriority::Normal, childTask);
        expect(rootTask.isNotEmpty());
        expect(childTask.isNotEmpty());
        expect(grandchildTask.isNotEmpty());
        expect(cancellationBoss.cancelTask(rootTask, "Research request withdrawn."));
        expect(cancellationBoss.findTask(childTask)->status == TaskStatus::Cancelled);
        expect(cancellationBoss.findTask(grandchildTask)->status == TaskStatus::Cancelled);
        expectEquals(cancellationBoss.dispatchReadyTasks(), 0);
        expect(cancellationBoss.decisionLog().back().event == DecisionEventType::TaskCancelled);
        expect(!cancellationBoss.cancelTask(rootTask, "Duplicate cancellation."));

        beginTest("BOSS-2 requests progress and separates status updates from final reports");
        OfficeCore statusOffice;
        Boss2IntelligentCore statusBoss(statusOffice);
        configureTestReviewer(statusBoss);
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
            MessageKind::Report, "Research finished", makeBoss3TestReport("Architecture report attached."),
            statusTask));
        expectEquals(statusBoss.collectReports(), 1);
        expectEquals(static_cast<int>(statusBoss.findTask(statusTask)->status),
                     static_cast<int>(TaskStatus::AwaitingReview));
        expect(!statusBoss.requestTaskStatus(statusTask));
        expect(statusBoss.reviewTask(statusTask, true, "Research accepted."));
        expect(statusBoss.taskCountByStatus(TaskStatus::Approved) == 1);

        beginTest("BOSS-2 validates member assignments and priority values");
        OfficeCore validationOffice;
        Boss2IntelligentCore validationBoss(validationOffice);
        configureTestReviewer(validationBoss);
        const auto invalidPriority = static_cast<TaskPriority>(99);
        expect(validationBoss.delegateTask(MemberId::Boss1Composer, "Bad priority",
            "Must be rejected.", invalidPriority).isEmpty());
        expect(!validationBoss.setTaskPriority("missing", invalidPriority));
        expect(!validationBoss.reassignTask("missing", MemberId::Boss1Composer,
                                            "No task exists."));

        beginTest("Decision log records a sequenced audit trail");
        OfficeCore auditOffice;
        Boss2IntelligentCore auditBoss(auditOffice);
        configureTestReviewer(auditBoss);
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

        beginTest("Snapshot restore rejects cyclic task prerequisites");
        juce::Array<juce::var> cyclicTasks;
        for (int i = 0; i < 2; ++i)
        {
            auto* task = new juce::DynamicObject();
            task->setProperty("taskId", i == 0 ? "cycle-a" : "cycle-b");
            task->setProperty("assignee", static_cast<int>(MemberId::Boss1Composer));
            task->setProperty("status", static_cast<int>(TaskStatus::Blocked));
            task->setProperty("priority", static_cast<int>(TaskPriority::Normal));
            task->setProperty("title", "Cyclic task");
            task->setProperty("instructions", "Must not be restored.");
            task->setProperty("prerequisiteTaskId", i == 0 ? "cycle-b" : "cycle-a");
            cyclicTasks.add(juce::var(task));
        }
        auto* cyclicSnapshotObject = new juce::DynamicObject();
        cyclicSnapshotObject->setProperty("schemaVersion", 1);
        cyclicSnapshotObject->setProperty("tasks", juce::var(cyclicTasks));
        cyclicSnapshotObject->setProperty("decisions", juce::var(juce::Array<juce::var>()));
        OfficeCore cyclicOffice;
        Boss2IntelligentCore cyclicBoss(cyclicOffice);
        configureTestReviewer(cyclicBoss);
        expect(!cyclicBoss.restoreFromSnapshot(juce::var(cyclicSnapshotObject)));
        expectEquals(static_cast<int>(cyclicBoss.taskCount()), 0);

        beginTest("Snapshot restore rejects decision records for unknown tasks");
        juce::Array<juce::var> validTasks;
        auto* validTask = new juce::DynamicObject();
        validTask->setProperty("taskId", "known-task");
        validTask->setProperty("assignee", static_cast<int>(MemberId::Boss1Composer));
        validTask->setProperty("status", static_cast<int>(TaskStatus::Dispatched));
        validTask->setProperty("priority", static_cast<int>(TaskPriority::Normal));
        validTask->setProperty("title", "Known task");
        validTask->setProperty("instructions", "A valid task.");
        validTasks.add(juce::var(validTask));
        juce::Array<juce::var> orphanedDecisions;
        auto* orphanedDecision = new juce::DynamicObject();
        orphanedDecision->setProperty("sequence", 1);
        orphanedDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        orphanedDecision->setProperty("event", static_cast<int>(DecisionEventType::TaskDelegated));
        orphanedDecision->setProperty("timestamp", "2026-12-28T00:00:00Z");
        orphanedDecision->setProperty("taskId", "missing-task");
        orphanedDecision->setProperty("note", "Orphaned audit event.");
        orphanedDecisions.add(juce::var(orphanedDecision));
        auto* orphanedSnapshotObject = new juce::DynamicObject();
        orphanedSnapshotObject->setProperty("schemaVersion", 1);
        orphanedSnapshotObject->setProperty("tasks", juce::var(validTasks));
        orphanedSnapshotObject->setProperty("decisions", juce::var(orphanedDecisions));
        OfficeCore orphanedOffice;
        Boss2IntelligentCore orphanedBoss(orphanedOffice);
        configureTestReviewer(orphanedBoss);
        expect(!orphanedBoss.restoreFromSnapshot(juce::var(orphanedSnapshotObject)));
        expectEquals(static_cast<int>(orphanedBoss.taskCount()), 0);
    }
};

static Boss2IntelligentCoreTests boss2IntelligentCoreTests;
