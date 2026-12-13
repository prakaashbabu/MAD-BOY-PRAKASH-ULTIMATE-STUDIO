#pragma once

#include "OfficeMember.h"
#include <array>
#include <cstddef>
#include <deque>
#include <mutex>

namespace mbp::office
{
struct OfficeMessage
{
    juce::String messageId;
    juce::String correlationId;
    MemberId sender = MemberId::Boss2IntelligentCore;
    MemberId recipient = MemberId::Boss1Composer;
    MessageKind kind = MessageKind::Report;
    juce::String subject;
    juce::String payload;
    juce::int64 createdAtMilliseconds = 0;

    static OfficeMessage create(MemberId sender,
                                MemberId recipient,
                                MessageKind kind,
                                juce::String subject,
                                juce::String payload,
                                juce::String correlationId = {});
};

class OfficeMessageBus
{
public:
    static constexpr std::size_t maxPendingMessages = 1024;
    static constexpr std::size_t maxPendingPayloadCharacters = 4u * 1024u * 1024u;
    static constexpr int maxMessagePayloadCharacters = 256 * 1024;
    static constexpr std::size_t maxPendingMessagesPerSender = 256;

    bool post(const OfficeMessage& message);
    bool tryReceive(MemberId recipient, OfficeMessage& message);
    std::size_t pendingCount() const;
    void clear();

private:
    static int memberIndex(MemberId member) noexcept;
    static int priorityFor(MessageKind kind) noexcept;

    mutable std::mutex mutex;
    std::deque<OfficeMessage> queue;
    std::size_t pendingPayloadCharacters = 0;
    std::array<std::size_t, 4> pendingBySender {};
};
}
