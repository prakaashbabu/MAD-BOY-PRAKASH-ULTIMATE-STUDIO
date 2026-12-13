#pragma once
#include "OfficeMember.h"
#include <array>
#include <cstddef>
#include <deque>
#include <mutex>
#include <vector>
namespace mbp::office
{
struct OfficeMessage
{
    juce::String messageId, correlationId;
    MemberId sender = MemberId::Boss2IntelligentCore;
    MemberId recipient = MemberId::Boss1Composer;
    MessageKind kind = MessageKind::Report;
    juce::String subject, payload;
    juce::int64 createdAtMilliseconds = 0;
    juce::int64 deliveryDeadlineMilliseconds = 0;
    unsigned int deliveryAttempt = 0;
    static OfficeMessage create(MemberId sender, MemberId recipient, MessageKind kind,
        juce::String subject, juce::String payload, juce::String correlationId = {});
};
struct OfficeDeadLetter
{
    juce::String messageId, correlationId, subject, reason;
    MemberId sender = MemberId::Boss2IntelligentCore;
    MemberId recipient = MemberId::Boss1Composer;
    unsigned int deliveryAttempts = 0;
    juce::int64 failedAtMilliseconds = 0;
};
enum class DeliveryAuditEvent { Posted, Delivered, Acknowledged, RetryScheduled, DeadLettered, ManuallyReplayed };
struct DeliveryAuditRecord
{
    juce::String messageId, correlationId, detail;
    DeliveryAuditEvent event = DeliveryAuditEvent::Posted;
    unsigned int deliveryAttempt = 0;
    juce::int64 timestampMilliseconds = 0;
};
class OfficeMessageBus
{
public:
    static constexpr std::size_t maxPendingMessages = 1024;
    static constexpr std::size_t maxPendingPayloadCharacters = 4u * 1024u * 1024u;
    static constexpr int maxMessagePayloadCharacters = 256 * 1024;
    static constexpr std::size_t maxPendingMessagesPerSender = 256;
    static constexpr unsigned int maxDeliveryAttempts = 3;
    static constexpr juce::int64 deliveryAcknowledgementTimeoutMilliseconds = 5000;
    static constexpr std::size_t maxDeadLetters = 128;
    static constexpr std::size_t maxDeliveryAuditRecords = 512;
    bool post(const OfficeMessage& message);
    bool tryReceive(MemberId recipient, OfficeMessage& message);
    bool tryReceiveWithAcknowledgement(MemberId recipient, OfficeMessage& message);
    bool acknowledge(const juce::String& messageId);
    bool retryDelivery(const juce::String& messageId);
    bool replayDeadLetter(const juce::String& messageId);\n    bool hasOutstandingTaskCommand(const juce::String& taskId, MemberId recipient) const;
    std::size_t processDeliveryTimeouts(juce::int64 nowMilliseconds);
    std::size_t inFlightCount() const;
    std::size_t pendingCount() const;
    std::uint64_t stateRevision() const;
    std::vector<OfficeDeadLetter> deadLetters() const;
    std::vector<DeliveryAuditRecord> deliveryAuditHistory() const;
    juce::var createPersistenceSnapshot() const;
    bool restorePersistenceSnapshot(const juce::var& snapshot);
    void clear();
private:
    struct InFlightDelivery { OfficeMessage message; };
    struct DeadLetterEntry { OfficeMessage message; OfficeDeadLetter summary; };
    static int memberIndex(MemberId member) noexcept;
    static int priorityFor(MessageKind kind) noexcept;
    std::deque<OfficeMessage>::iterator findNextFor(MemberId recipient);
    void recordAudit(const OfficeMessage& message, DeliveryAuditEvent event,
                     juce::int64 timestamp, const juce::String& detail);
    mutable std::mutex mutex;
    std::deque<OfficeMessage> queue;
    std::vector<InFlightDelivery> inFlight;
    std::vector<DeadLetterEntry> deadLetterQueue;
    std::deque<DeliveryAuditRecord> auditHistory;
    std::uint64_t revision = 0;
    std::size_t pendingPayloadCharacters = 0;
    std::array<std::size_t, 4> pendingBySender {};
};
}
