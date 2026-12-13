#include "OfficeMessageBus.h"
#include <algorithm>
#include <utility>
namespace mbp::office
{
OfficeMessage OfficeMessage::create(MemberId sender, MemberId recipient, MessageKind kind,
    juce::String subject, juce::String payload, juce::String correlationId)
{
    OfficeMessage message;
    message.messageId = juce::Uuid().toString(); message.correlationId = std::move(correlationId);
    message.sender = sender; message.recipient = recipient; message.kind = kind;
    message.subject = std::move(subject); message.payload = std::move(payload);
    message.createdAtMilliseconds = juce::Time::getCurrentTime().toMilliseconds();
    return message;
}
int OfficeMessageBus::memberIndex(MemberId member) noexcept
{
    switch (member) {
        case MemberId::Boss1Composer: return 0;
        case MemberId::Boss2IntelligentCore: return 1;
        case MemberId::Boss3Research: return 2;
        case MemberId::ChamberAssistant: return 3;
    }
    return -1;
}
int OfficeMessageBus::priorityFor(MessageKind kind) noexcept
{
    switch (kind) {
        case MessageKind::Command: return 4;
        case MessageKind::Report: return 3;
        case MessageKind::Request: return 2;
        case MessageKind::Coordination: return 1;
        case MessageKind::StatusUpdate: return 0;
    }
    return -1;
}
std::deque<OfficeMessage>::iterator OfficeMessageBus::findNextFor(MemberId recipient)
{
    auto selected = queue.end(); auto selectedPriority = -1;
    for (auto it = queue.begin(); it != queue.end(); ++it) {
        if (it->recipient != recipient) continue;
        const auto candidatePriority = priorityFor(it->kind);
        if (candidatePriority > selectedPriority) { selected = it; selectedPriority = candidatePriority; }
    }
    return selected;
}
bool OfficeMessageBus::post(const OfficeMessage& message)
{
    const auto senderIndex = memberIndex(message.sender);
    if (senderIndex < 0 || memberIndex(message.recipient) < 0 || priorityFor(message.kind) < 0
        || message.messageId.isEmpty() || message.messageId.length() > 128
        || message.correlationId.length() > 128 || message.subject.isEmpty()
        || message.subject.length() > 512 || message.payload.isEmpty()
        || message.payload.length() > maxMessagePayloadCharacters || message.createdAtMilliseconds <= 0)
        return false;
    const auto payloadCharacters = static_cast<std::size_t>(message.payload.length());
    const std::lock_guard<std::mutex> lock(mutex);
    if (queue.size() + inFlight.size() >= maxPendingMessages
        || pendingBySender[static_cast<std::size_t>(senderIndex)] >= maxPendingMessagesPerSender
        || payloadCharacters > maxPendingPayloadCharacters - pendingPayloadCharacters)
        return false;
    const auto queued = std::any_of(queue.begin(), queue.end(), [&message](const OfficeMessage& item) {
        return item.messageId == message.messageId;
    });
    const auto active = std::any_of(inFlight.begin(), inFlight.end(), [&message](const InFlightDelivery& item) {
        return item.message.messageId == message.messageId;
    });
    const auto dead = std::any_of(deadLetterQueue.begin(), deadLetterQueue.end(), [&message](const OfficeDeadLetter& item) {
        return item.messageId == message.messageId;
    });
    if (queued || active || dead) return false;
    queue.push_back(message); pendingPayloadCharacters += payloadCharacters;
    ++pendingBySender[static_cast<std::size_t>(senderIndex)];
    return true;
}
bool OfficeMessageBus::tryReceive(MemberId recipient, OfficeMessage& message)
{
    if (memberIndex(recipient) < 0) return false;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto selected = findNextFor(recipient);
    if (selected == queue.end()) return false;
    pendingPayloadCharacters -= static_cast<std::size_t>(selected->payload.length());
    const auto senderIndex = memberIndex(selected->sender);
    if (senderIndex >= 0) --pendingBySender[static_cast<std::size_t>(senderIndex)];
    message = std::move(*selected); queue.erase(selected); return true;
}
bool OfficeMessageBus::tryReceiveWithAcknowledgement(MemberId recipient, OfficeMessage& message)
{
    if (memberIndex(recipient) < 0) return false;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto selected = findNextFor(recipient);
    if (selected == queue.end() || inFlight.size() >= maxPendingMessages) return false;
    auto delivery = std::move(*selected); queue.erase(selected);
    ++delivery.deliveryAttempt;
    const auto now = juce::Time::getCurrentTime().toMilliseconds();
    delivery.deliveryDeadlineMilliseconds = now + deliveryAcknowledgementTimeoutMilliseconds;
    message = delivery; inFlight.push_back({ std::move(delivery) }); return true;
}
bool OfficeMessageBus::acknowledge(const juce::String& messageId)
{
    if (messageId.isEmpty()) return false;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto found = std::find_if(inFlight.begin(), inFlight.end(), [&messageId](const InFlightDelivery& item) {
        return item.message.messageId == messageId;
    });
    if (found == inFlight.end()) return false;
    pendingPayloadCharacters -= static_cast<std::size_t>(found->message.payload.length());
    const auto senderIndex = memberIndex(found->message.sender);
    if (senderIndex >= 0) --pendingBySender[static_cast<std::size_t>(senderIndex)];
    inFlight.erase(found); return true;
}
bool OfficeMessageBus::retryDelivery(const juce::String& messageId)
{
    if (messageId.isEmpty()) return false;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto found = std::find_if(inFlight.begin(), inFlight.end(), [&messageId](const InFlightDelivery& item) {
        return item.message.messageId == messageId;
    });
    if (found == inFlight.end() || found->message.deliveryAttempt >= maxDeliveryAttempts) return false;
    auto message = std::move(found->message); inFlight.erase(found);
    message.deliveryDeadlineMilliseconds = 0;
    queue.push_back(std::move(message)); return true;
}
std::size_t OfficeMessageBus::processDeliveryTimeouts(juce::int64 nowMilliseconds)
{
    if (nowMilliseconds <= 0) return 0;
    const std::lock_guard<std::mutex> lock(mutex);
    std::size_t processed = 0;
    auto it = inFlight.begin();
    while (it != inFlight.end()) {
        if (it->message.deliveryDeadlineMilliseconds <= 0
            || it->message.deliveryDeadlineMilliseconds > nowMilliseconds) { ++it; continue; }
        if (it->message.deliveryAttempt < maxDeliveryAttempts) {
            auto message = std::move(it->message);
            it = inFlight.erase(it);
            message.deliveryDeadlineMilliseconds = 0;
            queue.push_back(std::move(message));
            ++processed;
            continue;
        }
        if (deadLetterQueue.size() >= maxDeadLetters) { ++it; continue; }
        OfficeDeadLetter dead;
        dead.messageId = it->message.messageId;
        dead.correlationId = it->message.correlationId;
        dead.subject = it->message.subject;
        dead.sender = it->message.sender;
        dead.recipient = it->message.recipient;
        dead.deliveryAttempts = it->message.deliveryAttempt;
        dead.failedAtMilliseconds = nowMilliseconds;
        dead.reason = "Acknowledgement timeout: delivery attempt limit reached.";
        deadLetterQueue.push_back(std::move(dead));
        pendingPayloadCharacters -= static_cast<std::size_t>(it->message.payload.length());
        const auto senderIndex = memberIndex(it->message.sender);
        if (senderIndex >= 0) --pendingBySender[static_cast<std::size_t>(senderIndex)];
        it = inFlight.erase(it);
        ++processed;
    }
    return processed;
}
std::size_t OfficeMessageBus::inFlightCount() const
{
    const std::lock_guard<std::mutex> lock(mutex); return inFlight.size();
}
std::size_t OfficeMessageBus::pendingCount() const
{
    const std::lock_guard<std::mutex> lock(mutex); return queue.size() + inFlight.size();
}
std::vector<OfficeDeadLetter> OfficeMessageBus::deadLetters() const
{
    const std::lock_guard<std::mutex> lock(mutex); return deadLetterQueue;
}
void OfficeMessageBus::clear()
{
    const std::lock_guard<std::mutex> lock(mutex);
    queue.clear(); inFlight.clear(); deadLetterQueue.clear();
    pendingPayloadCharacters = 0; pendingBySender.fill(0);
}
}
