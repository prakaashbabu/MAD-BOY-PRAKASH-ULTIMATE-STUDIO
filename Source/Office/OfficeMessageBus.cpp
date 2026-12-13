#include "OfficeMessageBus.h"
#include <algorithm>
#include <utility>

namespace mbp::office
{
OfficeMessage OfficeMessage::create(MemberId sender,
                                    MemberId recipient,
                                    MessageKind kind,
                                    juce::String subject,
                                    juce::String payload,
                                    juce::String correlationId)
{
    OfficeMessage message;
    message.messageId = juce::Uuid().toString();
    message.correlationId = std::move(correlationId);
    message.sender = sender;
    message.recipient = recipient;
    message.kind = kind;
    message.subject = std::move(subject);
    message.payload = std::move(payload);
    message.createdAtMilliseconds = juce::Time::getCurrentTime().toMilliseconds();
    return message;
}

int OfficeMessageBus::memberIndex(MemberId member) noexcept
{
    switch (member)
    {
        case MemberId::Boss1Composer: return 0;
        case MemberId::Boss2IntelligentCore: return 1;
        case MemberId::Boss3Research: return 2;
        case MemberId::ChamberAssistant: return 3;
    }
    return -1;
}

int OfficeMessageBus::priorityFor(MessageKind kind) noexcept
{
    switch (kind)
    {
        case MessageKind::Command: return 4;
        case MessageKind::Report: return 3;
        case MessageKind::Request: return 2;
        case MessageKind::Coordination: return 1;
        case MessageKind::StatusUpdate: return 0;
    }
    return -1;
}

bool OfficeMessageBus::post(const OfficeMessage& message)
{
    const auto senderIndex = memberIndex(message.sender);
    if (senderIndex < 0 || memberIndex(message.recipient) < 0
        || priorityFor(message.kind) < 0
        || message.messageId.isEmpty() || message.messageId.length() > 128
        || message.correlationId.length() > 128
        || message.subject.isEmpty() || message.subject.length() > 512
        || message.payload.isEmpty()
        || message.payload.length() > maxMessagePayloadCharacters
        || message.createdAtMilliseconds <= 0)
        return false;

    const auto payloadCharacters = static_cast<std::size_t>(message.payload.length());
    const std::lock_guard<std::mutex> lock(mutex);
    if (queue.size() >= maxPendingMessages
        || pendingBySender[static_cast<std::size_t>(senderIndex)] >= maxPendingMessagesPerSender
        || payloadCharacters > maxPendingPayloadCharacters - pendingPayloadCharacters)
        return false;

    if (std::any_of(queue.begin(), queue.end(), [&message](const OfficeMessage& queued) {
            return queued.messageId == message.messageId;
        })) return false;

    queue.push_back(message);
    pendingPayloadCharacters += payloadCharacters;
    ++pendingBySender[static_cast<std::size_t>(senderIndex)];
    return true;
}

bool OfficeMessageBus::tryReceive(MemberId recipient, OfficeMessage& message)
{
    if (memberIndex(recipient) < 0)
        return false;

    const std::lock_guard<std::mutex> lock(mutex);
    auto selected = queue.end();
    auto selectedPriority = -1;
    for (auto it = queue.begin(); it != queue.end(); ++it)
    {
        if (it->recipient != recipient)
            continue;

        const auto candidatePriority = priorityFor(it->kind);
        if (candidatePriority > selectedPriority)
        {
            selected = it;
            selectedPriority = candidatePriority;
        }
    }

    if (selected == queue.end())
        return false;

    pendingPayloadCharacters -= static_cast<std::size_t>(selected->payload.length());
    const auto senderIndex = memberIndex(selected->sender);
    if (senderIndex >= 0)
        --pendingBySender[static_cast<std::size_t>(senderIndex)];
    message = std::move(*selected);
    queue.erase(selected);
    return true;
}

std::size_t OfficeMessageBus::pendingCount() const
{
    const std::lock_guard<std::mutex> lock(mutex);
    return queue.size();
}

void OfficeMessageBus::clear()
{
    const std::lock_guard<std::mutex> lock(mutex);
    queue.clear();
    pendingPayloadCharacters = 0;
    pendingBySender.fill(0);
}
}
