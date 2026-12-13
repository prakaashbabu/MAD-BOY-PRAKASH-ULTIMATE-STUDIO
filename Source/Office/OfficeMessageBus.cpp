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

bool OfficeMessageBus::post(const OfficeMessage& message)
{
    if (message.messageId.isEmpty() || message.messageId.length() > 128
        || message.correlationId.length() > 128
        || message.subject.isEmpty() || message.subject.length() > 512
        || message.payload.isEmpty()
        || message.payload.length() > maxMessagePayloadCharacters
        || message.createdAtMilliseconds <= 0)
        return false;

    const auto payloadCharacters = static_cast<std::size_t>(message.payload.length());
    const std::lock_guard<std::mutex> lock(mutex);
    if (queue.size() >= maxPendingMessages
        || payloadCharacters > maxPendingPayloadCharacters - pendingPayloadCharacters)
        return false;

    if (std::any_of(queue.begin(), queue.end(), [&message](const OfficeMessage& queued) {
            return queued.messageId == message.messageId;
        })) return false;

    queue.push_back(message);
    pendingPayloadCharacters += payloadCharacters;
    return true;
}

bool OfficeMessageBus::tryReceive(MemberId recipient, OfficeMessage& message)
{
    const std::lock_guard<std::mutex> lock(mutex);
    for (auto it = queue.begin(); it != queue.end(); ++it)
    {
        if (it->recipient == recipient)
        {
            pendingPayloadCharacters -= static_cast<std::size_t>(it->payload.length());
            message = std::move(*it);
            queue.erase(it);
            return true;
        }
    }
    return false;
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
}
}
