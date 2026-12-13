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
    unsigned int deliveryAttempt = 0;
    static OfficeMessage create(MemberId sender, MemberId recipient, MessageKind kind,
        juce::String subject, juce::String payload, juce::String correlationId = {});
};
class OfficeMessageBus
{
public:
    static constexpr std::size_t maxPendingMessages = 1024;
    static constexpr std::size_t maxPendingPayloadCharacters = 4u * 1024u * 1024u;
    static constexpr int maxMessagePayloadCharacters = 256 * 1024;
    static constexpr std::size_t maxPendingMessagesPerSender = 256;
    static constexpr unsigned int maxDeliveryAttempts = 3;
    bool post(const OfficeMessage& message);
    bool tryReceive(MemberId recipient, OfficeMessage& message);
    bool tryReceiveWithAcknowledgement(MemberId recipient, OfficeMessage& message);
    bool acknowledge(const juce::String& messageId);
    bool retryDelivery(const juce::String& messageId);
    std::size_t inFlightCount() const;
    std::size_t pendingCount() const;
    void clear();
private:
    struct InFlightDelivery { OfficeMessage message; };
    static int memberIndex(MemberId member) noexcept;
    static int priorityFor(MessageKind kind) noexcept;
    std::deque<OfficeMessage>::iterator findNextFor(MemberId recipient);
    mutable std::mutex mutex;
    std::deque<OfficeMessage> queue;
    std::vector<InFlightDelivery> inFlight;
    std::size_t pendingPayloadCharacters = 0;
    std::array<std::size_t, 4> pendingBySender {};
};
}
