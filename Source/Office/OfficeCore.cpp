#include "OfficeCore.h"
namespace mbp::office
{
bool OfficeCore::send(MemberId sender, MemberId recipient, MessageKind kind,
    const juce::String& subject, const juce::String& payload, const juce::String& correlationId)
{
    if (!officeDirectory.canSend(sender, recipient, kind)) return false;
    auto message = OfficeMessage::create(sender, recipient, kind, subject, payload, correlationId);
    return send(message);
}
bool OfficeCore::send(const OfficeMessage& message)
{
    if (!officeDirectory.canSend(message.sender, message.recipient, message.kind)) return false;
    return messageBus.post(message);
}
bool OfficeCore::tryReceive(MemberId recipient, OfficeMessage& message)
{
    if (!officeDirectory.contains(recipient)) return false;
    return messageBus.tryReceive(recipient, message);
}
bool OfficeCore::tryReceiveWithAcknowledgement(MemberId recipient, OfficeMessage& message)
{
    if (!officeDirectory.contains(recipient)) return false;
    return messageBus.tryReceiveWithAcknowledgement(recipient, message);
}
bool OfficeCore::acknowledgeMessage(const juce::String& messageId) { return messageBus.acknowledge(messageId); }
bool OfficeCore::retryMessageDelivery(const juce::String& messageId) { return messageBus.retryDelivery(messageId); }
bool OfficeCore::replayDeadLetterMessage(const juce::String& messageId) { return messageBus.replayDeadLetter(messageId); }
std::size_t OfficeCore::processDeliveryTimeouts(juce::int64 nowMilliseconds)
{
    return messageBus.processDeliveryTimeouts(nowMilliseconds);
}
std::vector<OfficeDeadLetter> OfficeCore::deadLetterMessages() const { return messageBus.deadLetters(); }
std::vector<DeliveryAuditRecord> OfficeCore::deliveryAuditHistory() const { return messageBus.deliveryAuditHistory(); }
std::size_t OfficeCore::pendingMessageCount() const { return messageBus.pendingCount(); }
void OfficeCore::clearMessages() { messageBus.clear(); }
}
