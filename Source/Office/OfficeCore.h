#pragma once
#include "OfficeDirectory.h"
#include "OfficeMessageBus.h"
namespace mbp::office
{
class OfficeCore
{
public:
    const OfficeDirectory& directory() const noexcept { return officeDirectory; }
    bool send(MemberId sender, MemberId recipient, MessageKind kind, const juce::String& subject,
              const juce::String& payload, const juce::String& correlationId = {});
    bool send(const OfficeMessage& message);
    bool tryReceive(MemberId recipient, OfficeMessage& message);
    bool tryReceiveWithAcknowledgement(MemberId recipient, OfficeMessage& message);
    bool acknowledgeMessage(const juce::String& messageId);
    bool retryMessageDelivery(const juce::String& messageId);
    bool replayDeadLetterMessage(const juce::String& messageId);
    std::size_t processDeliveryTimeouts(juce::int64 nowMilliseconds = juce::Time::getCurrentTime().toMilliseconds());
    std::vector<OfficeDeadLetter> deadLetterMessages() const;
    std::vector<DeliveryAuditRecord> deliveryAuditHistory() const;
    std::size_t pendingMessageCount() const;
    void clearMessages();
private:
    OfficeDirectory officeDirectory;
    OfficeMessageBus messageBus;
};
}
