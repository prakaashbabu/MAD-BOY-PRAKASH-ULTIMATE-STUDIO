#include "OfficeMessageBus.h"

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
    if (message.messageId.isEmpty() || message.subject.isEmpty()
        || message.payload.isEmpty() || message.createdAtMilliseconds <= 0
        || message.subject.getNumBytesAsUTF8() > maximumSubjectBytes
        || message.payload.getNumBytesAsUTF8() > maximumPayloadBytes)
        return false;

    const std::lock_guard<std::mutex> lock(mutex);
    if (queue.size() >= maximumPendingMessages)
        return false;

    queue.push_back(message);
    return true;
}

bool OfficeMessageBus::tryReceive(MemberId recipient, OfficeMessage& message)
{
    const std::lock_guard<std::mutex> lock(mutex);
    for (auto it = queue.begin(); it != queue.end(); ++it)
    {
        if (it->recipient == recipient)
        {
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
}
}
