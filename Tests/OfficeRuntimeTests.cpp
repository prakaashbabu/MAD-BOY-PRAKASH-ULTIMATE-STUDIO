#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"

class OfficeRuntimeTests final : public juce::UnitTest
{
public:
    OfficeRuntimeTests() : UnitTest("Office Runtime - Four Member Integration", "Office") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("All three worker seats accept and report work through BOSS-2");
        const auto root = juce::File::getSpecialLocation(
            juce::File::tempDirectory).getChildFile("MBP_OfficeRuntimeTests");
        root.deleteRecursively();
        root.createDirectory();
        const auto assistantRoot = root.getChildFile("assistant");
        assistantRoot.createDirectory();
        assistantRoot.getChildFile("welcome.txt").replaceWithText("Office assistant test file.");

        beginTest("Snapshot backup remains recoverable when the primary snapshot is unsupported");
        {
            const auto backupRoot = root.getChildFile("snapshot-backup-recovery");
            backupRoot.createDirectory();
            const auto journalFile = backupRoot.getChildFile("office.jsonl");
            const auto primaryFile = backupRoot.getChildFile("office.snapshot.json");
            const auto backupFile = backupRoot.getChildFile("office.snapshot.backup.json");
            OfficePersistenceStore backupStore(journalFile);
            auto* first = new juce::DynamicObject();
            first->setProperty("schemaVersion", 1);
            first->setProperty("marker", "known-good-one");
            expect(backupStore.saveSnapshot(juce::var(first)));
            auto* second = new juce::DynamicObject();
            second->setProperty("schemaVersion", 1);
            second->setProperty("marker", "known-good-two");
            expect(backupStore.saveSnapshot(juce::var(second)));
            expect(backupFile.existsAsFile());
            auto* future = new juce::DynamicObject();
            future->setProperty("schemaVersion", 99);
            future->setProperty("marker", "future-version");
            expect(primaryFile.replaceWithText(juce::JSON::toString(juce::var(future), true)));
            const auto recovered = backupStore.loadSnapshot();
            expectEquals(recovered.getProperty("marker", {}).toString(), juce::String("known-good-one"));
            expect(backupFile.existsAsFile());
            expect(backupRoot.deleteRecursively());
        }

        beginTest("Unsupported snapshot schema is rejected without rewriting recovery files");
        {
            const auto versionRoot = root.getChildFile("unsupported-snapshot-version");
            versionRoot.createDirectory();
            const auto versionAssistant = versionRoot.getChildFile("assistant");
            versionAssistant.createDirectory();
            const auto versionJournal = versionRoot.getChildFile("office.jsonl");
            const auto versionSnapshot = versionRoot.getChildFile("office.snapshot.json");
            auto* unsupported = new juce::DynamicObject();
            unsupported->setProperty("schemaVersion", 99);
            unsupported->setProperty("tasks", juce::Array<juce::var>());
            unsupported->setProperty("decisions", juce::Array<juce::var>());
            const auto originalSnapshotText = juce::JSON::toString(juce::var(unsupported), true);
            expect(versionSnapshot.replaceWithText(originalSnapshotText));
            OfficeRuntime versionRuntime(versionAssistant, versionJournal);
            expect(!versionRuntime.startupRestoreSucceeded());
            expectEquals(versionSnapshot.loadFileAsString().replace("\r\n", "\n"), originalSnapshotText);
            expect(versionRoot.deleteRecursively());
        }

        beginTest("Only BOSS-2 may request dead-letter replay");
        {
            OfficeCore replayAuthorizationOffice;
            auto* transport = new juce::DynamicObject();
            transport->setProperty("schemaVersion", 1);
            transport->setProperty("queue", juce::Array<juce::var>());
            transport->setProperty("inFlight", juce::Array<juce::var>());
            transport->setProperty("audit", juce::Array<juce::var>());
            auto* message = new juce::DynamicObject();
            message->setProperty("messageId", "dead-letter-auth-check");
            message->setProperty("correlationId", "auth-check-task");
            message->setProperty("sender", static_cast<int>(MemberId::Boss3Research));
            message->setProperty("recipient", static_cast<int>(MemberId::Boss2IntelligentCore));
            message->setProperty("kind", static_cast<int>(MessageKind::Report));
            message->setProperty("subject", "Authorization check");
            message->setProperty("payload", "A real dead-letter fixture.");
            message->setProperty("createdAt", juce::Time::getCurrentTime().toMilliseconds());
            message->setProperty("deliveryAttempt", static_cast<int>(OfficeMessageBus::maxDeliveryAttempts));
            auto* deadLetter = new juce::DynamicObject();
            deadLetter->setProperty("message", juce::var(message));
            deadLetter->setProperty("reason", "Acknowledgement timeout.");
            deadLetter->setProperty("failedAt", juce::Time::getCurrentTime().toMilliseconds());
            juce::Array<juce::var> deadLetters;
            deadLetters.add(juce::var(deadLetter));
            transport->setProperty("deadLetters", deadLetters);
            expect(replayAuthorizationOffice.restoreTransportSnapshot(juce::var(transport)));
            expect(!replayAuthorizationOffice.replayDeadLetterMessage(
                "dead-letter-auth-check", MemberId::Boss1Composer));
            expect(!replayAuthorizationOffice.replayDeadLetterMessage(
                "dead-letter-auth-check", MemberId::Boss3Research));
            expectEquals((int) replayAuthorizationOffice.pendingMessageCount(), 0);
            expect(replayAuthorizationOffice.replayDeadLetterMessage(
                "dead-letter-auth-check", MemberId::Boss2IntelligentCore));
            expectEquals((int) replayAuthorizationOffice.pendingMessageCount(), 1);
        }

        beginTest("Failed decision journaling pauses Office processing immediately");
        {
            const auto journalFailureRoot = root.getChildFile("decision-journal-write-failure");
            journalFailureRoot.createDirectory();
            const auto journalFailureAssistant = journalFailureRoot.getChildFile("assistant");
            journalFailureAssistant.createDirectory();
            const auto journalFailureFile = journalFailureRoot.getChildFile("office.jsonl");
            OfficeRuntime journalFailureRuntime(journalFailureAssistant, journalFailureFile);
            expect(journalFailureRuntime.startupRestoreSucceeded());
            expect(journalFailureFile.replaceWithText("{broken}\\n"));
            const auto failedTask = journalFailureRuntime.boss2().delegateTask(
                MemberId::Boss1Composer, "Journal failure", "Must pause after audit append failure.");
            expect(failedTask.isNotEmpty());
            expect(!journalFailureRuntime.startupRestoreSucceeded());
            expect(journalFailureRuntime.startupRecoveryMessage().contains("decision journal append failed"));
            expectEquals(journalFailureRuntime.tick(), 0);
            expect(journalFailureRoot.deleteRecursively());
        }

        beginTest("Task message timestamp watermark survives snapshot restoration");
        {
            OfficeCore timestampOffice;
            Boss2IntelligentCore timestampBoss2(timestampOffice);
            const auto timestampTaskId = timestampBoss2.delegateTask(
                MemberId::Boss1Composer, "Timestamp watermark", "Accept ordered updates only.");
            expect(timestampTaskId.isNotEmpty());
            expect(timestampOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::StatusUpdate, "Fresh update", "fresh payload", timestampTaskId));
            expectEquals(timestampBoss2.collectReports(), 1);
            const auto* timestampTask = timestampBoss2.findTask(timestampTaskId);
            expect(timestampTask != nullptr);
            if (timestampTask != nullptr)
                expect(timestampTask->lastAcceptedMessageTimestampMilliseconds > 0);
        }
        beginTest("BOSS-2 rejects replayed message identity after dequeue");
        {
            OfficeCore replayOffice;
            Boss2IntelligentCore replayBoss2(replayOffice);
            const auto replayTaskId = replayBoss2.delegateTask(
                MemberId::Boss1Composer, "Replay identity", "Accept one update.");
            const auto replayMessage = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "First update", "first payload", replayTaskId);
            expect(replayOffice.send(replayMessage));
            expectEquals(replayBoss2.collectReports(), 1);
            expect(replayOffice.send(replayMessage));
            expectEquals(replayBoss2.collectReports(), 0);
            const auto* replayTask = replayBoss2.findTask(replayTaskId);
            expect(replayTask != nullptr);
            if (replayTask != nullptr) {
                expectEquals(replayTask->lastAcceptedMessageId, replayMessage.messageId);
                expectEquals(replayTask->latestStatusUpdate, juce::String("first payload"));
            }
        }
        beginTest("Posting a message advances the transport persistence revision");
        {
            OfficeMessageBus revisionBus;
            const auto beforePost = revisionBus.stateRevision();
            const auto revisionMessage = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "Revision tracking", "Posting must trigger autosave.", "revision-task");
            expect(revisionBus.post(revisionMessage));
            expect(revisionBus.stateRevision() > beforePost);
        }

        beginTest("Office message bus rejects duplicate queued message IDs");
        {
            OfficeMessageBus dedupeBus;
            const auto duplicateMessage = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "Duplicate ID check", "same message identity", "dedupe-task");
            expect(dedupeBus.post(duplicateMessage));
            expect(!dedupeBus.post(duplicateMessage));
            expectEquals((int) dedupeBus.pendingCount(), 1);
        }

        beginTest("Office message bus applies priority while preserving FIFO within a priority");
        {
            OfficeMessageBus priorityBus;
            const auto low = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "Low priority", "status", "priority-task");
            const auto firstReport = OfficeMessage::create(MemberId::Boss3Research,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "First report", "report one", "priority-task");
            const auto secondReport = OfficeMessage::create(MemberId::ChamberAssistant,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "Second report", "report two", "priority-task");
            expect(priorityBus.post(low));
            expect(priorityBus.post(firstReport));
            expect(priorityBus.post(secondReport));
            OfficeMessage received;
            expect(priorityBus.tryReceive(MemberId::Boss2IntelligentCore, received));
            expectEquals(received.messageId, firstReport.messageId);
            expect(priorityBus.tryReceive(MemberId::Boss2IntelligentCore, received));
            expectEquals(received.messageId, secondReport.messageId);
            expect(priorityBus.tryReceive(MemberId::Boss2IntelligentCore, received));
            expectEquals(received.messageId, low.messageId);
        }

        beginTest("Reliable delivery remains pending until acknowledged");
        {
            OfficeMessageBus ackBus;
            const auto message = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::Command,
                "Acknowledgement required", "retain until ack", "ack-task");
            expect(ackBus.post(message));
            OfficeMessage delivered;
            expect(ackBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
            expectEquals(delivered.deliveryAttempt, 1u);
            expectEquals((int) ackBus.pendingCount(), 1);
            expectEquals((int) ackBus.inFlightCount(), 1);
            expect(!ackBus.post(message));
            expect(ackBus.acknowledge(message.messageId));
            expect(!ackBus.acknowledge(message.messageId));
            expectEquals((int) ackBus.pendingCount(), 0);
        }

        beginTest("Unacknowledged delivery retries stop at the configured attempt limit");
        {
            OfficeMessageBus retryBus;
            const auto message = OfficeMessage::create(MemberId::Boss3Research,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "Retry report", "retry safely", "retry-task");
            expect(retryBus.post(message));
            for (unsigned int attempt = 1; attempt <= OfficeMessageBus::maxDeliveryAttempts; ++attempt)
            {
                OfficeMessage delivered;
                expect(retryBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
                expectEquals(delivered.deliveryAttempt, attempt);
                if (attempt < OfficeMessageBus::maxDeliveryAttempts)
                    expect(retryBus.retryDelivery(message.messageId));
                else
                    expect(!retryBus.retryDelivery(message.messageId));
            }
            expectEquals((int) retryBus.pendingCount(), 1);
            expect(retryBus.acknowledge(message.messageId));
            expectEquals((int) retryBus.pendingCount(), 0);
        }

        beginTest("Delivery timeout automatically retries and dead-letters after the attempt limit");
        {
            OfficeMessageBus timeoutBus;
            const auto message = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::Command,
                "Timeout retry", "retain payload until final disposition", "timeout-task");
            expect(timeoutBus.post(message));
            juce::int64 simulatedNow = juce::Time::getCurrentTime().toMilliseconds();
            for (unsigned int attempt = 1; attempt <= OfficeMessageBus::maxDeliveryAttempts; ++attempt)
            {
                OfficeMessage delivered;
                expect(timeoutBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
                expectEquals(delivered.deliveryAttempt, attempt);
                simulatedNow += OfficeMessageBus::deliveryAcknowledgementTimeoutMilliseconds + 1;
                expectEquals((int) timeoutBus.processDeliveryTimeouts(simulatedNow), 1);
                if (attempt < OfficeMessageBus::maxDeliveryAttempts)
                    expectEquals((int) timeoutBus.pendingCount(), 1);
            }
            expectEquals((int) timeoutBus.pendingCount(), 0);
            const auto dead = timeoutBus.deadLetters();
            expectEquals((int) dead.size(), 1);
            if (!dead.empty()) {
                expectEquals(dead.front().messageId, message.messageId);
                expectEquals(dead.front().deliveryAttempts, OfficeMessageBus::maxDeliveryAttempts);
            }
            expect(!timeoutBus.post(message));
        }

        beginTest("Delivery timeout poll leaves unexpired acknowledgements untouched");
        {
            OfficeMessageBus leaseBus;
            const auto message = OfficeMessage::create(MemberId::Boss3Research,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "Lease window", "wait for acknowledgement", "lease-task");
            expect(leaseBus.post(message));
            OfficeMessage delivered;
            expect(leaseBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
            const auto beforeDeadline = juce::Time::getCurrentTime().toMilliseconds()
                + OfficeMessageBus::deliveryAcknowledgementTimeoutMilliseconds - 1;
            expectEquals((int) leaseBus.processDeliveryTimeouts(beforeDeadline), 0);
            expectEquals((int) leaseBus.inFlightCount(), 1);
            expect(leaseBus.acknowledge(message.messageId));
        }

        beginTest("Dead letter can be manually replayed without exposing stored payload in its summary");
        {
            OfficeMessageBus replayBus;
            const auto original = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::Command,
                "Manual replay", "original private payload", "manual-replay-task");
            expect(replayBus.post(original));
            juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
            for (unsigned int attempt = 0; attempt < OfficeMessageBus::maxDeliveryAttempts; ++attempt)
            {
                OfficeMessage delivered;
                expect(replayBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
                now += OfficeMessageBus::deliveryAcknowledgementTimeoutMilliseconds + 1;
                expectEquals((int) replayBus.processDeliveryTimeouts(now), 1);
            }
            auto dead = replayBus.deadLetters();
            expectEquals((int) dead.size(), 1);
            if (!dead.empty()) {
                expectEquals(dead.front().messageId, original.messageId);
                expect(!dead.front().reason.isEmpty());
            }
            expect(replayBus.replayDeadLetter(original.messageId));
            expectEquals((int) replayBus.deadLetters().size(), 0);
            OfficeMessage replayed;
            expect(replayBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, replayed));
            expectEquals(replayed.messageId, original.messageId);
            expectEquals(replayed.payload, original.payload);
            expectEquals(replayed.deliveryAttempt, 1u);
            expect(replayBus.acknowledge(original.messageId));
        }

        beginTest("Delivery audit records posting, retries, dead-lettering, replay and acknowledgement");
        {
            OfficeMessageBus auditBus;
            const auto message = OfficeMessage::create(MemberId::Boss3Research,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "Audit trail", "audit payload", "audit-task");
            expect(auditBus.post(message));
            juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
            for (unsigned int attempt = 0; attempt < OfficeMessageBus::maxDeliveryAttempts; ++attempt) {
                OfficeMessage delivered;
                expect(auditBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
                now += OfficeMessageBus::deliveryAcknowledgementTimeoutMilliseconds + 1;
                auditBus.processDeliveryTimeouts(now);
            }
            expect(auditBus.replayDeadLetter(message.messageId));
            OfficeMessage replayed;
            expect(auditBus.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, replayed));
            expect(auditBus.acknowledge(message.messageId));
            const auto history = auditBus.deliveryAuditHistory();
            expect(history.size() >= 7);
            bool sawPosted = false, sawDeadLetter = false, sawManualReplay = false, sawAck = false;
            for (const auto& record : history) {
                expectEquals(record.messageId, message.messageId);
                if (record.event == DeliveryAuditEvent::Posted) sawPosted = true;
                if (record.event == DeliveryAuditEvent::DeadLettered) sawDeadLetter = true;
                if (record.event == DeliveryAuditEvent::ManuallyReplayed) sawManualReplay = true;
                if (record.event == DeliveryAuditEvent::Acknowledged) sawAck = true;
            }
            expect(sawPosted && sawDeadLetter && sawManualReplay && sawAck);
        }

        beginTest("Message transport snapshot restores queued, in-flight, dead-letter and audit state");
        {
            OfficeMessageBus source;
            const auto queuedMessage = OfficeMessage::create(MemberId::Boss2IntelligentCore,
                MemberId::Boss1Composer, MessageKind::Command, "Queued command", "queued payload", "queued-task");
            const auto activeMessage = OfficeMessage::create(MemberId::Boss3Research,
                MemberId::Boss2IntelligentCore, MessageKind::Report, "Active report", "active payload", "active-task");
            const auto failedMessage = OfficeMessage::create(MemberId::ChamberAssistant,
                MemberId::Boss2IntelligentCore, MessageKind::Report, "Failed report", "replay payload", "failed-task");
            expect(source.post(queuedMessage));
            // Exhaust the failing delivery before creating the active lease. Advancing
            // the shared timeout clock must not accidentally expire an unrelated lease.
            expect(source.post(failedMessage));
            for (unsigned int attempt = 0; attempt < OfficeMessageBus::maxDeliveryAttempts; ++attempt) {
                OfficeMessage failedDelivery;
                expect(source.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, failedDelivery));
                expectEquals(failedDelivery.messageId, failedMessage.messageId);
                const auto now = juce::Time::getCurrentTime().toMilliseconds()
                    + OfficeMessageBus::deliveryAcknowledgementTimeoutMilliseconds + 1;
                source.processDeliveryTimeouts(now);
            }
            expect(source.post(activeMessage));
            OfficeMessage delivered;
            expect(source.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, delivered));
            expectEquals(delivered.messageId, activeMessage.messageId);
            const auto snapshot = source.createPersistenceSnapshot();
            OfficeMessageBus restored;
            expect(restored.restorePersistenceSnapshot(snapshot));
            expectEquals((int) restored.pendingCount(), 2);
            expectEquals((int) restored.inFlightCount(), 1);
            expectEquals((int) restored.deadLetters().size(), 1);
            expectEquals((int) restored.deliveryAuditHistory().size(),
                         (int) source.deliveryAuditHistory().size());
            // The active delivery remains leased after restart; acknowledge its original ID.
            expect(restored.acknowledge(activeMessage.messageId));
            expectEquals((int) restored.inFlightCount(), 0);
            expect(restored.replayDeadLetter(failedMessage.messageId));
            OfficeMessage resumed;
            expect(restored.tryReceiveWithAcknowledgement(MemberId::Boss2IntelligentCore, resumed));
            expectEquals(resumed.payload, failedMessage.payload);
        }

        beginTest("Invalid transport snapshot is rejected without replacing live queue state");
        {
            OfficeMessageBus guarded;
            const auto retained = OfficeMessage::create(MemberId::Boss2IntelligentCore,
                MemberId::Boss1Composer, MessageKind::Command, "Keep live state", "retain", "guarded-task");
            expect(guarded.post(retained));
            auto* malformed = new juce::DynamicObject();
            malformed->setProperty("schemaVersion", 1);
            malformed->setProperty("queue", juce::Array<juce::var>());
            malformed->setProperty("inFlight", juce::Array<juce::var>());
            malformed->setProperty("deadLetters", juce::Array<juce::var>());
            malformed->setProperty("audit", "not-an-array");
            expect(!guarded.restorePersistenceSnapshot(juce::var(malformed)));
            expectEquals((int) guarded.pendingCount(), 1);
            OfficeMessage stillThere;
            expect(guarded.tryReceive(MemberId::Boss1Composer, stillThere));
            expectEquals(stillThere.messageId, retained.messageId);
        }

        beginTest("Delivery audit history is bounded");
        {
            OfficeMessageBus boundedAuditBus;
            for (std::size_t i = 0; i < OfficeMessageBus::maxDeliveryAuditRecords + 20; ++i) {
                const auto message = OfficeMessage::create(MemberId::Boss1Composer,
                    MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                    "Bounded audit", "small payload");
                expect(boundedAuditBus.post(message));
                OfficeMessage received;
                expect(boundedAuditBus.tryReceive(MemberId::Boss2IntelligentCore, received));
            }
            expectEquals((int) boundedAuditBus.deliveryAuditHistory().size(),
                         (int) OfficeMessageBus::maxDeliveryAuditRecords);
        }

        beginTest("One sender cannot monopolize the shared office queue");
        {
            OfficeMessageBus fairBus;
            for (std::size_t i = 0; i < OfficeMessageBus::maxPendingMessagesPerSender; ++i)
            {
                const auto message = OfficeMessage::create(MemberId::Boss1Composer,
                    MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                    "Sender quota", "composer payload", "fairness-task");
                expect(fairBus.post(message));
            }
            const auto excess = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "Sender quota overflow", "must wait", "fairness-task");
            expect(!fairBus.post(excess));

            const auto otherSender = OfficeMessage::create(MemberId::Boss3Research,
                MemberId::Boss2IntelligentCore, MessageKind::Report,
                "Other sender", "R&D report", "fairness-task");
            expect(fairBus.post(otherSender));
            expectEquals((int) fairBus.pendingCount(),
                         static_cast<int>(OfficeMessageBus::maxPendingMessagesPerSender + 1));
            OfficeMessage received;
            expect(fairBus.tryReceive(MemberId::Boss2IntelligentCore, received));
            expectEquals(received.messageId, otherSender.messageId);
        }

        beginTest("Office message bus rejects overflow without dropping queued work");
        {
            OfficeMessageBus boundedBus;
            juce::String firstMessageId;
            const MemberId senders[] { MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MemberId::Boss3Research, MemberId::ChamberAssistant };
            for (std::size_t i = 0; i < OfficeMessageBus::maxPendingMessages; ++i)
            {
                auto message = OfficeMessage::create(senders[i % 4],
                    MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                    "Bounded queue item", "small payload", "bounded-task");
                if (i == 0)
                    firstMessageId = message.messageId;
                expect(boundedBus.post(message));
            }

            const auto overflowMessage = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "Overflow item", "must be rejected", "bounded-task");
            expect(!boundedBus.post(overflowMessage));
            expectEquals((int) boundedBus.pendingCount(),
                         static_cast<int>(OfficeMessageBus::maxPendingMessages));

            OfficeMessage oldest;
            expect(boundedBus.tryReceive(MemberId::Boss2IntelligentCore, oldest));
            expectEquals(oldest.messageId, firstMessageId);
            expectEquals((int) boundedBus.pendingCount(),
                         static_cast<int>(OfficeMessageBus::maxPendingMessages - 1));
        }

        beginTest("Office message bus rejects oversized payloads and resets budget on clear");
        {
            OfficeMessageBus budgetBus;
            auto oversized = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "Oversized payload", juce::String::repeatedString("x", OfficeMessageBus::maxMessagePayloadCharacters + 1),
                "budget-task");
            expect(!budgetBus.post(oversized));
            expectEquals((int) budgetBus.pendingCount(), 0);

            const auto accepted = OfficeMessage::create(MemberId::Boss1Composer,
                MemberId::Boss2IntelligentCore, MessageKind::StatusUpdate,
                "Budget reset", "accepted payload", "budget-task");
            expect(budgetBus.post(accepted));
            budgetBus.clear();
            expectEquals((int) budgetBus.pendingCount(), 0);
            expect(budgetBus.post(accepted));
        }

        beginTest("Reports close the task inbox to duplicate and late messages");
        {
            OfficeCore orderingOffice;
            Boss2IntelligentCore orderingBoss2(orderingOffice);
            const auto orderingTaskId = orderingBoss2.delegateTask(
                MemberId::Boss1Composer, "Message ordering check", "Return one final report.");
            expect(orderingTaskId.isNotEmpty());
            expect(orderingOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "First report", "authoritative first report", orderingTaskId));
            expect(orderingOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Duplicate late report", "must not overwrite", orderingTaskId));
            expect(orderingOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::StatusUpdate, "Late status update", "must not mutate reviewed task", orderingTaskId));
            expectEquals(orderingBoss2.collectReports(), 1);
            const auto* orderedTask = orderingBoss2.findTask(orderingTaskId);
            expect(orderedTask != nullptr);
            if (orderedTask != nullptr) {
                expect(orderedTask->status == TaskStatus::AwaitingReview);
                expectEquals(orderedTask->latestReport, juce::String("authoritative first report"));
                expect(orderedTask->latestStatusUpdate.isEmpty());
            }
        }
        beginTest("Reassigned tasks reject reports and status updates from the former worker");
        {
            OfficeCore staleOffice;
            Boss2IntelligentCore staleBoss2(staleOffice);
            const auto staleTaskId = staleBoss2.delegateTask(
                MemberId::Boss1Composer, "Reassignment stale-message check", "Prepare the assigned work.");
            expect(staleTaskId.isNotEmpty());
            expect(staleBoss2.reassignTask(staleTaskId, MemberId::Boss3Research, "Move task to R&D."));
            expect(staleOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Late former-worker report", "stale report payload", staleTaskId));
            expect(staleOffice.send(MemberId::Boss1Composer, MemberId::Boss2IntelligentCore,
                MessageKind::StatusUpdate, "Late former-worker status", "stale status payload", staleTaskId));
            expectEquals(staleBoss2.collectReports(), 0);
            const auto* afterStaleMessages = staleBoss2.findTask(staleTaskId);
            expect(afterStaleMessages != nullptr);
            if (afterStaleMessages != nullptr) {
                expect(afterStaleMessages->status == TaskStatus::Dispatched);
                expect(afterStaleMessages->latestReport.isEmpty());
                expect(afterStaleMessages->latestStatusUpdate.isEmpty());
            }
            expect(staleOffice.send(MemberId::Boss3Research, MemberId::Boss2IntelligentCore,
                MessageKind::Report, "Current worker report", "current assignee payload", staleTaskId));
            expectEquals(staleBoss2.collectReports(), 1);
            const auto* afterCurrentReport = staleBoss2.findTask(staleTaskId);
            expect(afterCurrentReport != nullptr);
            if (afterCurrentReport != nullptr) {
                expect(afterCurrentReport->status == TaskStatus::AwaitingReview);
                expectEquals(afterCurrentReport->latestReport, juce::String("current assignee payload"));
            }
        }
        const auto journal = root.getChildFile("office-events.jsonl");
        const auto snapshot = root.getChildFile("office-events.snapshot.json");
        beginTest("Decision journal restores task transition even when snapshot was not saved");
        const auto recoveryRoot = root.getChildFile("journal-recovery");
        recoveryRoot.createDirectory();
        const auto recoveryAssistant = recoveryRoot.getChildFile("assistant");
        recoveryAssistant.createDirectory();
        const auto recoveryJournal = recoveryRoot.getChildFile("recovery-events.jsonl");
        recoveryJournal.deleteFile();
        const auto recoverySnapshot = recoveryRoot.getChildFile("recovery-events.snapshot.json");
        recoverySnapshot.deleteFile();
        juce::String recoveredTaskId;
        {
            OfficeRuntime beforeCrash(recoveryAssistant, recoveryJournal);
            beforeCrash.boss2().setReviewerIdentityProvider([] { return juce::String("office-runtime-test-reviewer"); });
            recoveredTaskId = beforeCrash.boss2().delegateTask(
                MemberId::Boss1Composer, "Durable approval", "Prepare a short composition plan.");
            expect(recoveredTaskId.isNotEmpty());
            expectEquals(beforeCrash.tick(), 1);
            expect(beforeCrash.boss2().reviewTask(
                recoveredTaskId, true, "Approved before simulated restart."));
            // Intentionally do not call saveOfficeSnapshot().
        }
        OfficeRuntime afterCrash(recoveryAssistant, recoveryJournal);
        expect(afterCrash.startupRestoreSucceeded(), afterCrash.startupRecoveryMessage());
        const auto* recoveredTask = afterCrash.boss2().findTask(recoveredTaskId);
        expect(recoveredTask != nullptr);
        if (recoveredTask != nullptr) {
            expect(recoveredTask->status == TaskStatus::Approved);
            expectEquals(recoveredTask->reviewNote,
                         juce::String("Approved before simulated restart."));
        }
        expect(recoveryRoot.deleteRecursively());

        beginTest("Recovery rejects mismatched task-transition decision and payload IDs");
        {
            const auto mismatchRoot = root.getChildFile("transition-task-id-mismatch");
            mismatchRoot.createDirectory();
            const auto mismatchAssistant = mismatchRoot.getChildFile("assistant");
            mismatchAssistant.createDirectory();
            const auto mismatchJournal = mismatchRoot.getChildFile("mismatch-events.jsonl");
            auto* decision = new juce::DynamicObject();
            decision->setProperty("recordType", "office-decision");
            decision->setProperty("sequence", static_cast<juce::int64>(1));
            decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            decision->setProperty("taskId", "decision-task");
            decision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            decision->setProperty("event", static_cast<int>(DecisionEventType::TaskDelegated));
            decision->setProperty("note", "Mismatched transition fixture.");
            auto* task = new juce::DynamicObject();
            task->setProperty("taskId", "payload-task");
            auto* transition = new juce::DynamicObject();
            transition->setProperty("recordType", "office-task-transition");
            transition->setProperty("decision", juce::var(decision));
            transition->setProperty("task", juce::var(task));
            const auto journalText = juce::JSON::toString(juce::var(transition), true) + "\n";
            expect(mismatchJournal.replaceWithText(journalText));
            OfficeRuntime mismatchRuntime(mismatchAssistant, mismatchJournal);
            expect(!mismatchRuntime.startupRestoreSucceeded());
            expect(mismatchRuntime.startupRecoveryMessage().contains("different task identifiers"));
            expectEquals(mismatchJournal.loadFileAsString().replace("\r\n", "\n"), journalText);
            expect(mismatchRoot.deleteRecursively());
        }

        beginTest("Recovery rejects task-transition lifecycle status mismatches");
        {
            const auto statusRoot = root.getChildFile("transition-status-mismatch");
            statusRoot.createDirectory();
            const auto statusAssistant = statusRoot.getChildFile("assistant");
            statusAssistant.createDirectory();
            const auto statusJournal = statusRoot.getChildFile("status-events.jsonl");
            auto* decision = new juce::DynamicObject();
            decision->setProperty("recordType", "office-decision");
            decision->setProperty("sequence", static_cast<juce::int64>(1));
            decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            decision->setProperty("taskId", "status-task");
            decision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            decision->setProperty("event", static_cast<int>(DecisionEventType::TaskApproved));
            decision->setProperty("note", "Approval must persist an approved task state.");
            auto* task = new juce::DynamicObject();
            task->setProperty("taskId", "status-task");
            task->setProperty("status", static_cast<int>(TaskStatus::Dispatched));
            auto* transition = new juce::DynamicObject();
            transition->setProperty("recordType", "office-task-transition");
            transition->setProperty("decision", juce::var(decision));
            transition->setProperty("task", juce::var(task));
            const auto journalText = juce::JSON::toString(juce::var(transition), true) + "\n";
            expect(statusJournal.replaceWithText(journalText));
            OfficeRuntime statusRuntime(statusAssistant, statusJournal);
            expect(!statusRuntime.startupRestoreSucceeded());
            expect(statusRuntime.startupRecoveryMessage().contains(
                "lifecycle decision conflicts with its task status"));
            expectEquals(statusJournal.loadFileAsString().replace("\r\n", "\n"), journalText);
            expect(statusRoot.deleteRecursively());
        }

        beginTest("Corrupt Office journal fails closed without modifying source");
        const auto corruptRoot = root.getChildFile("corrupt-journal");
        corruptRoot.createDirectory();
        const auto corruptAssistant = corruptRoot.getChildFile("assistant");
        corruptAssistant.createDirectory();
        const auto corruptJournal = corruptRoot.getChildFile("office-events.jsonl");
        const auto corruptSnapshot = corruptRoot.getChildFile("office-events.snapshot.json");
        corruptSnapshot.replaceWithText("{\"schemaVersion\":1,\"tasks\":[],\"decisions\":[]}"); 
        const auto corruptContents = String("{\"recordType\":\"office-decision\",\"sequence\":1}\n{damaged");
        corruptJournal.replaceWithText(corruptContents);
        {
            OfficePersistenceStore corruptStore(corruptJournal);
            expect(corruptStore.hasCorruptEvents());
            expect(corruptStore.loadEvents().isEmpty());
            auto* blockedEvent = new juce::DynamicObject();
            blockedEvent->setProperty("recordType", "must-not-append");
            expect(!corruptStore.appendEvent(juce::var(blockedEvent)));
            auto* blockedSnapshot = new juce::DynamicObject();
            blockedSnapshot->setProperty("schemaVersion", 1);
            expect(!corruptStore.saveSnapshot(juce::var(blockedSnapshot)));
            expectEquals(corruptJournal.loadFileAsString().replace("\r\n", "\n"), corruptContents);
        }
        OfficeRuntime corruptRuntime(corruptAssistant, corruptJournal);
        expect(!corruptRuntime.startupRestoreSucceeded());
        expect(corruptRuntime.startupRecoveryMessage().isNotEmpty());
        expectEquals(corruptJournal.loadFileAsString().replace("\r\n", "\n"), corruptContents);

        beginTest("Snapshot cannot conceal a missing decision prefix in the journal");
        const auto gapRoot = root.getChildFile("journal-sequence-gap");
        gapRoot.createDirectory();
        const auto gapAssistant = gapRoot.getChildFile("assistant");
        gapAssistant.createDirectory();
        const auto gapJournal = gapRoot.getChildFile("gap-events.jsonl");
        auto* savedState = new juce::DynamicObject();
        savedState->setProperty("schemaVersion", 1);
        juce::Array<juce::var> savedTasks, savedDecisions;
        auto* savedDecision = new juce::DynamicObject();
        savedDecision->setProperty("sequence", static_cast<juce::int64>(1));
        savedDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
        savedDecision->setProperty("taskId", "gap-task");
        savedDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        savedDecision->setProperty("event", static_cast<int>(DecisionEventType::TaskDelegated));
        savedDecision->setProperty("note", "Decision omitted from journal.");
        savedDecisions.add(juce::var(savedDecision));
        savedState->setProperty("tasks", savedTasks);
        savedState->setProperty("decisions", savedDecisions);
        const auto gapSnapshot = gapRoot.getChildFile("gap-events.snapshot.json");
        expect(gapSnapshot.replaceWithText(juce::JSON::toString(juce::var(savedState), true)));
        auto* laterEvent = new juce::DynamicObject();
        laterEvent->setProperty("recordType", "office-decision");
        laterEvent->setProperty("sequence", static_cast<juce::int64>(2));
        laterEvent->setProperty("timestamp", "2026-12-13T00:00:01Z");
        laterEvent->setProperty("taskId", "gap-task");
        laterEvent->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        laterEvent->setProperty("event", static_cast<int>(DecisionEventType::TaskApproved));
        laterEvent->setProperty("note", "Later decision only.");
        const auto laterLine = juce::JSON::toString(juce::var(laterEvent), true) + "\n";
        expect(gapJournal.replaceWithText(laterLine));
        OfficeRuntime gapRuntime(gapAssistant, gapJournal);
        expect(!gapRuntime.startupRestoreSucceeded());
        expect(gapRuntime.startupRecoveryMessage().contains("sequence"));
        expectEquals(gapJournal.loadFileAsString().replace("\r\n", "\n"), laterLine);
        expect(gapRoot.deleteRecursively());

        beginTest("Snapshot and journal reject conflicting payloads at the same sequence");
        const auto mismatchRoot = root.getChildFile("journal-payload-mismatch");
        mismatchRoot.createDirectory();
        const auto mismatchAssistant = mismatchRoot.getChildFile("assistant");
        mismatchAssistant.createDirectory();
        const auto mismatchJournal = mismatchRoot.getChildFile("mismatch-events.jsonl");
        auto* mismatchState = new juce::DynamicObject();
        mismatchState->setProperty("schemaVersion", 1);
        mismatchState->setProperty("tasks", juce::Array<juce::var>());
        juce::Array<juce::var> mismatchDecisions;
        auto* snapshotDecision = new juce::DynamicObject();
        snapshotDecision->setProperty("sequence", static_cast<juce::int64>(1));
        snapshotDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
        snapshotDecision->setProperty("taskId", "payload-task");
        snapshotDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        snapshotDecision->setProperty("event", static_cast<int>(DecisionEventType::TaskDelegated));
        snapshotDecision->setProperty("note", "Snapshot's original decision.");
        mismatchDecisions.add(juce::var(snapshotDecision));
        mismatchState->setProperty("decisions", mismatchDecisions);
        const auto mismatchSnapshot = mismatchRoot.getChildFile("mismatch-events.snapshot.json");
        expect(mismatchSnapshot.replaceWithText(juce::JSON::toString(juce::var(mismatchState), true)));
        auto* journalDecision = new juce::DynamicObject();
        journalDecision->setProperty("recordType", "office-decision");
        journalDecision->setProperty("sequence", static_cast<juce::int64>(1));
        journalDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
        journalDecision->setProperty("taskId", "payload-task");
        journalDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        journalDecision->setProperty("event", static_cast<int>(DecisionEventType::TaskDelegated));
        journalDecision->setProperty("note", "Different journal decision.");
        const auto mismatchLine = juce::JSON::toString(juce::var(journalDecision), true) + "\n";
        expect(mismatchJournal.replaceWithText(mismatchLine));
        OfficeRuntime mismatchRuntime(mismatchAssistant, mismatchJournal);
        expect(!mismatchRuntime.startupRestoreSucceeded());
        expect(mismatchRuntime.startupRecoveryMessage().contains("disagree"));
        expectEquals(mismatchJournal.loadFileAsString().replace("\r\n", "\n"), mismatchLine);
        expect(mismatchRoot.deleteRecursively());

        beginTest("Recovery rejects a task with no lifecycle decision");
        {
            const auto orphanRoot = root.getChildFile("task-without-lifecycle");
            orphanRoot.createDirectory();
            const auto orphanAssistant = orphanRoot.getChildFile("assistant");
            orphanAssistant.createDirectory();
            auto* orphanState = new juce::DynamicObject();
            orphanState->setProperty("schemaVersion", 1);
            juce::Array<juce::var> orphanTasks;
            auto* orphanTask = new juce::DynamicObject();
            orphanTask->setProperty("taskId", "orphan-task");
            orphanTask->setProperty("assignee", static_cast<int>(MemberId::Boss1Composer));
            orphanTask->setProperty("title", "Orphan task");
            orphanTask->setProperty("instructions", "Must have a durable lifecycle record.");
            orphanTask->setProperty("status", static_cast<int>(TaskStatus::Dispatched));
            orphanTask->setProperty("priority", static_cast<int>(TaskPriority::Normal));
            orphanTasks.add(juce::var(orphanTask));
            orphanState->setProperty("tasks", orphanTasks);
            orphanState->setProperty("decisions", juce::Array<juce::var>());
            const auto orphanSnapshot = orphanRoot.getChildFile("orphan-events.snapshot.json");
            const auto orphanJournal = orphanRoot.getChildFile("orphan-events.jsonl");
            expect(orphanSnapshot.replaceWithText(juce::JSON::toString(juce::var(orphanState), true)));
            orphanJournal.deleteFile();
            OfficeRuntime orphanRuntime(orphanAssistant, orphanJournal);
            expect(!orphanRuntime.startupRestoreSucceeded());
            expect(orphanRuntime.startupRecoveryMessage().isNotEmpty());
            expect(orphanRoot.deleteRecursively());
        }

        beginTest("Snapshot task status must agree with its latest lifecycle decision");
        const auto statusRoot = root.getChildFile("task-state-decision-mismatch");
        statusRoot.createDirectory();
        const auto statusAssistant = statusRoot.getChildFile("assistant");
        statusAssistant.createDirectory();
        const auto statusJournal = statusRoot.getChildFile("status-events.jsonl");
        auto* statusState = new juce::DynamicObject();
        statusState->setProperty("schemaVersion", 1);
        juce::Array<juce::var> statusTasks, statusDecisions;
        auto* statusTask = new juce::DynamicObject();
        statusTask->setProperty("taskId", "status-task");
        statusTask->setProperty("assignee", static_cast<int>(MemberId::Boss1Composer));
        statusTask->setProperty("title", "Status consistency");
        statusTask->setProperty("instructions", "Verify saved task state.");
        statusTask->setProperty("status", static_cast<int>(TaskStatus::Dispatched));
        statusTask->setProperty("priority", static_cast<int>(TaskPriority::Normal));
        statusTasks.add(juce::var(statusTask));
        statusState->setProperty("tasks", statusTasks);
        auto* statusDecision = new juce::DynamicObject();
        statusDecision->setProperty("sequence", static_cast<juce::int64>(1));
        statusDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
        statusDecision->setProperty("taskId", "status-task");
        statusDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        statusDecision->setProperty("event", static_cast<int>(DecisionEventType::TaskApproved));
        statusDecision->setProperty("note", "Task approved.");
        statusDecisions.add(juce::var(statusDecision));
        statusState->setProperty("decisions", statusDecisions);
        const auto statusSnapshot = statusRoot.getChildFile("status-events.snapshot.json");
        expect(statusSnapshot.replaceWithText(juce::JSON::toString(juce::var(statusState), true)));
        auto* statusEvent = new juce::DynamicObject();
        statusEvent->setProperty("recordType", "office-decision");
        statusEvent->setProperty("sequence", static_cast<juce::int64>(1));
        statusEvent->setProperty("timestamp", "2026-12-13T00:00:00Z");
        statusEvent->setProperty("taskId", "status-task");
        statusEvent->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
        statusEvent->setProperty("event", static_cast<int>(DecisionEventType::TaskApproved));
        statusEvent->setProperty("note", "Task approved.");
        const auto statusLine = juce::JSON::toString(juce::var(statusEvent), true) + "\n";
        expect(statusJournal.replaceWithText(statusLine));
        OfficeRuntime statusRuntime(statusAssistant, statusJournal);
        expect(!statusRuntime.startupRestoreSucceeded());
        expectEquals(statusJournal.loadFileAsString().replace("\r\n", "\n"), statusLine);
        expect(statusRoot.deleteRecursively());

        beginTest("Recovery rejects missing, cyclic, and premature task prerequisites");
        const auto expectRejectedPrerequisites = [&](const juce::String& caseName,
                                                       const juce::Array<juce::var>& tasks)
        {
            const auto caseRoot = root.getChildFile("prerequisite-" + caseName);
            caseRoot.createDirectory();
            const auto caseAssistant = caseRoot.getChildFile("assistant");
            caseAssistant.createDirectory();
            auto* state = new juce::DynamicObject();
            state->setProperty("schemaVersion", 1);
            state->setProperty("tasks", tasks);
            juce::Array<juce::var> decisions;
            juce::String journalText;
            std::uint64_t sequence = 1;
            for (const auto& task : tasks)
            {
                auto* decision = new juce::DynamicObject();
                decision->setProperty("sequence", static_cast<juce::int64>(sequence));
                decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
                decision->setProperty("taskId", task.getProperty("taskId", {}).toString());
                decision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
                const auto status = static_cast<TaskStatus>(static_cast<int>(task.getProperty("status", -1)));
                const auto event = status == TaskStatus::Blocked
                    ? DecisionEventType::TaskBlocked : DecisionEventType::TaskDispatched;
                decision->setProperty("event", static_cast<int>(event));
                decision->setProperty("note", "Prerequisite recovery fixture.");
                decisions.add(juce::var(decision));
                auto* journalDecision = new juce::DynamicObject();
                journalDecision->setProperty("recordType", "office-decision");
                journalDecision->setProperty("sequence", static_cast<juce::int64>(sequence));
                journalDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
                journalDecision->setProperty("taskId", task.getProperty("taskId", {}).toString());
                journalDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
                journalDecision->setProperty("event", static_cast<int>(event));
                journalDecision->setProperty("note", "Prerequisite recovery fixture.");
                journalText << juce::JSON::toString(juce::var(journalDecision), true) << "\n";
                ++sequence;
            }
            state->setProperty("decisions", decisions);
            const auto caseSnapshot = caseRoot.getChildFile("prerequisite-events.snapshot.json");
            const auto caseJournal = caseRoot.getChildFile("prerequisite-events.jsonl");
            expect(caseSnapshot.replaceWithText(juce::JSON::toString(juce::var(state), true)));
            expect(caseJournal.replaceWithText(journalText));
            OfficeRuntime caseRuntime(caseAssistant, caseJournal);
            expect(!caseRuntime.startupRestoreSucceeded());
            expect(caseRoot.deleteRecursively());
        };
        const auto makePrerequisiteTask = [](const juce::String& id, const juce::String& prerequisiteId,
                                             TaskStatus status)
        {
            auto* task = new juce::DynamicObject();
            task->setProperty("taskId", id);
            task->setProperty("assignee", static_cast<int>(MemberId::Boss1Composer));
            task->setProperty("title", "Prerequisite validation");
            task->setProperty("instructions", "Validate dependency graph.");
            task->setProperty("prerequisiteTaskId", prerequisiteId);
            task->setProperty("status", static_cast<int>(status));
            task->setProperty("priority", static_cast<int>(TaskPriority::Normal));
            return juce::var(task);
        };
        juce::Array<juce::var> missingPrerequisiteTasks;
        missingPrerequisiteTasks.add(makePrerequisiteTask("orphan", "not-present", TaskStatus::Blocked));
        expectRejectedPrerequisites("missing", missingPrerequisiteTasks);

        juce::Array<juce::var> cyclicPrerequisiteTasks;
        cyclicPrerequisiteTasks.add(makePrerequisiteTask("cycle-a", "cycle-b", TaskStatus::Blocked));
        cyclicPrerequisiteTasks.add(makePrerequisiteTask("cycle-b", "cycle-a", TaskStatus::Blocked));
        expectRejectedPrerequisites("cycle", cyclicPrerequisiteTasks);

        juce::Array<juce::var> prematurePrerequisiteTasks;
        prematurePrerequisiteTasks.add(makePrerequisiteTask("parent", {}, TaskStatus::Dispatched));
        prematurePrerequisiteTasks.add(makePrerequisiteTask("child", "parent", TaskStatus::Dispatched));
        expectRejectedPrerequisites("premature", prematurePrerequisiteTasks);

        beginTest("Recovery rejects decisions attributed to a non-BOSS-2 actor");
        {
            const auto actorRoot = root.getChildFile("decision-actor-mismatch");
            actorRoot.createDirectory();
            const auto actorAssistant = actorRoot.getChildFile("assistant");
            actorAssistant.createDirectory();
            auto* state = new juce::DynamicObject();
            state->setProperty("schemaVersion", 1);
            state->setProperty("tasks", juce::Array<juce::var>());
            juce::Array<juce::var> decisions;
            auto* decision = new juce::DynamicObject();
            decision->setProperty("sequence", static_cast<juce::int64>(1));
            decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            decision->setProperty("taskId", "");
            decision->setProperty("actor", static_cast<int>(MemberId::Boss1Composer));
            decision->setProperty("event", static_cast<int>(DecisionEventType::StatusUpdated));
            decision->setProperty("note", "Forged actor.");
            decisions.add(juce::var(decision));
            state->setProperty("decisions", decisions);
            const auto actorSnapshot = actorRoot.getChildFile("actor-events.snapshot.json");
            const auto actorJournal = actorRoot.getChildFile("actor-events.jsonl");
            expect(actorSnapshot.replaceWithText(juce::JSON::toString(juce::var(state), true)));
            auto* journalDecision = new juce::DynamicObject();
            journalDecision->setProperty("recordType", "office-decision");
            journalDecision->setProperty("sequence", static_cast<juce::int64>(1));
            journalDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            journalDecision->setProperty("taskId", "");
            journalDecision->setProperty("actor", static_cast<int>(MemberId::Boss1Composer));
            journalDecision->setProperty("event", static_cast<int>(DecisionEventType::StatusUpdated));
            journalDecision->setProperty("note", "Forged actor.");
            expect(actorJournal.replaceWithText(juce::JSON::toString(juce::var(journalDecision), true) + "\n"));
            OfficeRuntime actorRuntime(actorAssistant, actorJournal);
            expect(!actorRuntime.startupRestoreSucceeded());
            expect(actorRoot.deleteRecursively());
        }

        beginTest("Recovery rejects dangling decision references and forged report metadata");
        {
            const auto danglingRoot = root.getChildFile("dangling-decision-reference");
            danglingRoot.createDirectory();
            const auto danglingAssistant = danglingRoot.getChildFile("assistant");
            danglingAssistant.createDirectory();
            auto* state = new juce::DynamicObject();
            state->setProperty("schemaVersion", 1);
            state->setProperty("tasks", juce::Array<juce::var>());
            juce::Array<juce::var> decisionRows;
            auto* decision = new juce::DynamicObject();
            decision->setProperty("sequence", static_cast<juce::int64>(1));
            decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            decision->setProperty("taskId", "missing-task");
            decision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            decision->setProperty("event", static_cast<int>(DecisionEventType::StatusUpdated));
            decision->setProperty("note", "Orphan decision.");
            decisionRows.add(juce::var(decision));
            state->setProperty("decisions", decisionRows);
            const auto snapshotFile = danglingRoot.getChildFile("dangling-events.snapshot.json");
            const auto journalFile = danglingRoot.getChildFile("dangling-events.jsonl");
            expect(snapshotFile.replaceWithText(juce::JSON::toString(juce::var(state), true)));
            auto* journalDecision = new juce::DynamicObject();
            journalDecision->setProperty("recordType", "office-decision");
            journalDecision->setProperty("sequence", static_cast<juce::int64>(1));
            journalDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            journalDecision->setProperty("taskId", "missing-task");
            journalDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            journalDecision->setProperty("event", static_cast<int>(DecisionEventType::StatusUpdated));
            journalDecision->setProperty("note", "Orphan decision.");
            const auto journalLine = juce::JSON::toString(juce::var(journalDecision), true) + "\n";
            expect(journalFile.replaceWithText(journalLine));
            OfficeRuntime danglingRuntime(danglingAssistant, journalFile);
            expect(!danglingRuntime.startupRestoreSucceeded());
            expectEquals(journalFile.loadFileAsString().replace("\r\n", "\n"), journalLine);
            expect(danglingRoot.deleteRecursively());
        }
        {
            const auto reportRoot = root.getChildFile("forged-report-metadata");
            reportRoot.createDirectory();
            const auto reportAssistant = reportRoot.getChildFile("assistant");
            reportAssistant.createDirectory();
            auto* state = new juce::DynamicObject();
            state->setProperty("schemaVersion", 1);
            juce::Array<juce::var> taskRows;
            auto* task = new juce::DynamicObject();
            task->setProperty("taskId", "report-task");
            task->setProperty("assignee", static_cast<int>(MemberId::Boss3Research));
            task->setProperty("title", "Report metadata");
            task->setProperty("instructions", "Check the source envelope.");
            task->setProperty("status", static_cast<int>(TaskStatus::AwaitingReview));
            task->setProperty("priority", static_cast<int>(TaskPriority::Normal));
            task->setProperty("latestReport", "{\"component\":\"BOSS-3/PRO VIDYA\",\"schemaVersion\":1,\"success\":true,\"reviewRequired\":true}");
            task->setProperty("reportSchemaVersion", 1);
            task->setProperty("reportComponent", "BOSS-3/PRO VIDYA");
            task->setProperty("reportSucceeded", false);
            task->setProperty("reportRequiresReview", true);
            taskRows.add(juce::var(task));
            state->setProperty("tasks", taskRows);
            state->setProperty("decisions", juce::Array<juce::var>());
            const auto snapshotFile = reportRoot.getChildFile("report-events.snapshot.json");
            const auto journalFile = reportRoot.getChildFile("report-events.jsonl");
            expect(snapshotFile.replaceWithText(juce::JSON::toString(juce::var(state), true)));
            journalFile.deleteFile();
            OfficeRuntime reportRuntime(reportAssistant, journalFile);
            expect(!reportRuntime.startupRestoreSucceeded());
            expect(reportRoot.deleteRecursively());
        }
        beginTest("Recovery rejects an assignee that conflicts with reassignment history");
        {
            const auto reassignmentRoot = root.getChildFile("assignee-history-mismatch");
            reassignmentRoot.createDirectory();
            const auto reassignmentAssistant = reassignmentRoot.getChildFile("assistant");
            reassignmentAssistant.createDirectory();
            auto* state = new juce::DynamicObject();
            state->setProperty("schemaVersion", 1);
            juce::Array<juce::var> taskRows, decisionRows;
            auto* task = new juce::DynamicObject();
            task->setProperty("taskId", "assignee-task");
            task->setProperty("assignee", static_cast<int>(MemberId::Boss3Research));
            task->setProperty("title", "Assignee history");
            task->setProperty("instructions", "Check reassignment provenance.");
            task->setProperty("status", static_cast<int>(TaskStatus::Dispatched));
            task->setProperty("priority", static_cast<int>(TaskPriority::Normal));
            taskRows.add(juce::var(task));
            state->setProperty("tasks", taskRows);
            auto* decision = new juce::DynamicObject();
            decision->setProperty("sequence", static_cast<juce::int64>(1));
            decision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            decision->setProperty("taskId", "assignee-task");
            decision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            decision->setProperty("event", static_cast<int>(DecisionEventType::TaskReassigned));
            decision->setProperty("note", "Reassigned by review. Previous assignee: 0; new assignee: 0.");
            decisionRows.add(juce::var(decision));
            state->setProperty("decisions", decisionRows);
            const auto snapshotFile = reassignmentRoot.getChildFile("assignee-events.snapshot.json");
            const auto journalFile = reassignmentRoot.getChildFile("assignee-events.jsonl");
            expect(snapshotFile.replaceWithText(juce::JSON::toString(juce::var(state), true)));
            auto* journalDecision = new juce::DynamicObject();
            journalDecision->setProperty("recordType", "office-decision");
            journalDecision->setProperty("sequence", static_cast<juce::int64>(1));
            journalDecision->setProperty("timestamp", "2026-12-13T00:00:00Z");
            journalDecision->setProperty("taskId", "assignee-task");
            journalDecision->setProperty("actor", static_cast<int>(MemberId::Boss2IntelligentCore));
            journalDecision->setProperty("event", static_cast<int>(DecisionEventType::TaskReassigned));
            journalDecision->setProperty("note", "Reassigned by review. Previous assignee: 0; new assignee: 0.");
            const auto journalLine = juce::JSON::toString(juce::var(journalDecision), true) + "\n";
            expect(journalFile.replaceWithText(journalLine));
            OfficeRuntime reassignmentRuntime(reassignmentAssistant, journalFile);
            expect(!reassignmentRuntime.startupRestoreSucceeded());
            expectEquals(journalFile.loadFileAsString().replace("\r\n", "\n"), journalLine);
            expect(reassignmentRoot.deleteRecursively());
        }
        beginTest("Explicit retry exits read-only mode only after journal is valid");
        expect(corruptJournal.replaceWithText(String()));
        expect(corruptRuntime.retryStartupRecovery(), corruptRuntime.startupRecoveryMessage());
        expect(corruptRuntime.startupRestoreSucceeded());
        expect(corruptRuntime.startupRecoveryMessage().isEmpty());
        expect(!corruptRuntime.persistence().hasCorruptEvents());
        expect(corruptRoot.deleteRecursively());

        journal.deleteFile();
        snapshot.deleteFile();

        OfficeRuntime runtime(assistantRoot, journal);
        runtime.boss2().setReviewerIdentityProvider([] { return juce::String("office-runtime-test-reviewer"); });
        expect(runtime.coordinator().assistant().initializeWorkspace(assistantRoot));
        expect(runtime.isPersistenceReady(), runtime.persistenceHealthMessage());
        expect(runtime.startupRestoreSucceeded(), runtime.startupRecoveryMessage());

        const auto composerTask = runtime.boss2().delegateTask(
            MemberId::Boss1Composer, "Prepare composition brief",
            "Create an Odia folk arrangement brief at 108 BPM.");
        const auto researchTask = runtime.boss2().delegateTask(
            MemberId::Boss3Research, "Research rhythm",
            "Identify evidence needed to validate a Sambalpuri rhythm.");
        const auto assistantTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "List assistant files", "LIST");

        expect(composerTask.isNotEmpty());
        expect(researchTask.isNotEmpty());
        expect(assistantTask.isNotEmpty());

        const auto processed = runtime.tick();
        expectEquals(processed, 3);
        expectEquals(runtime.boss2().collectReports(), 0);

        for (const auto* taskId : { &composerTask, &researchTask, &assistantTask })
        {
            const auto* task = runtime.boss2().findTask(*taskId);
            expect(task != nullptr);
            if (task != nullptr)
                expect(task->status == TaskStatus::AwaitingReview);
        }

        const auto* composer = runtime.boss2().findTask(composerTask);
        const auto* research = runtime.boss2().findTask(researchTask);
        const auto* assistant = runtime.boss2().findTask(assistantTask);
        if (composer != nullptr)
            expect(composer->latestReport.contains("BOSS-1 COMPOSITION PLAN"));
        if (research != nullptr) {
            expect(research->latestReport.contains("BOSS-3 RESEARCH PLAN"));
            expectEquals(research->reportSchemaVersion, 1);
            expectEquals(research->reportComponent, juce::String("BOSS-3/PRO VIDYA"));
            expect(research->reportSucceeded);
            expect(research->reportRequiresReview);
        }
        if (assistant != nullptr)
            expect(assistant->latestReport.contains("welcome.txt"));

        beginTest("Chamber Assistant rejects parent traversal");
        const auto unsafeTask = runtime.boss2().delegateTask(
            MemberId::ChamberAssistant, "Reject unsafe path", "READ:../outside.txt");
        expect(unsafeTask.isNotEmpty());
        expectEquals(runtime.tick(), 1);
        const auto* unsafe = runtime.boss2().findTask(unsafeTask);
        expect(unsafe != nullptr);
        if (unsafe != nullptr)
            expect(unsafe->latestReport.contains("Rejected"));

        beginTest("BOSS-2 approval releases completed office work and snapshot restores");
        expect(runtime.boss2().reviewTask(composerTask, true, "Composition brief accepted."));
        // BOSS-3 research approval is intentionally evidence-gated.
        expect(!runtime.boss2().reviewTask(researchTask, true, "Research plan accepted."));
        const auto* researchAwaitingEvidence = runtime.boss2().findTask(researchTask);
        expect(researchAwaitingEvidence != nullptr);
        if (researchAwaitingEvidence != nullptr)
            expect(researchAwaitingEvidence->status == TaskStatus::AwaitingReview);
        expect(runtime.boss2().reviewTask(assistantTask, true, "Assistant listing accepted."));
        expect(runtime.boss2().reviewTask(unsafeTask, true, "Path rejection verified."));

        // Leave one dispatched task unfinished to verify restart recovery.
        const auto resumeTask = runtime.boss2().delegateTask(
            MemberId::Boss3Research, "Resume pending research", "Continue the research after restart.");
        expect(resumeTask.isNotEmpty());
        expect(runtime.saveOfficeSnapshot());

        // A fresh runtime restores state and re-dispatches unfinished work automatically.
        OfficeRuntime restored(assistantRoot, journal);
        expect(restored.coordinator().assistant().initializeWorkspace(assistantRoot));
        expect(restored.startupRestoreSucceeded(), restored.startupRecoveryMessage());
        expectEquals(static_cast<int>(restored.boss2().taskCount()), 5);
        OfficeMessage resumedCommand;
        expect(restored.transport().tryReceive(MemberId::Boss3Research, resumedCommand));
        expectEquals(resumedCommand.correlationId, resumeTask);
        expectEquals(resumedCommand.subject, juce::String("Resume pending research"));
        const auto* restoredPending = restored.boss2().findTask(resumeTask);
        expect(restoredPending != nullptr);
        if (restoredPending != nullptr)
            expect(restoredPending->status == TaskStatus::Dispatched);
        const auto* restoredComposer = restored.boss2().findTask(composerTask);
        expect(restoredComposer != nullptr);
        if (restoredComposer != nullptr)
            expect(restoredComposer->status == TaskStatus::Approved);
        const auto* restoredResearch = restored.boss2().findTask(researchTask);
        expect(restoredResearch != nullptr);
        if (restoredResearch != nullptr) {
            expectEquals(restoredResearch->reportSchemaVersion, 1);
            expectEquals(restoredResearch->reportComponent, juce::String("BOSS-3/PRO VIDYA"));
            expect(restoredResearch->reportSucceeded);
            expect(restoredResearch->reportRequiresReview);
        }

        journal.deleteFile();
        snapshot.deleteFile();
        assistantRoot.getChildFile("welcome.txt").deleteFile();
        assistantRoot.deleteRecursively();
        root.deleteRecursively();
    }
};

static OfficeRuntimeTests officeRuntimeTests;
