#pragma once
#include "OfficeDirectory.h"
#include "OfficeMessageBus.h"
namespace mbp::office {
class OfficeCore {
public:
 const OfficeDirectory& directory()const noexcept{return officeDirectory;}
 bool send(MemberId,MemberId,MessageKind,const juce::String&,const juce::String&,const juce::String& = {});
 bool send(const OfficeMessage&);
 bool tryReceive(MemberId,OfficeMessage&);
 bool tryReceiveWithAcknowledgement(MemberId,OfficeMessage&);
 bool acknowledgeMessage(const juce::String&);
 bool retryMessageDelivery(const juce::String&);
 bool replayDeadLetterMessage(const juce::String&, MemberId requester);
 bool hasOutstandingTaskCommand(const juce::String&, MemberId) const;
 std::size_t processDeliveryTimeouts(juce::int64 nowMilliseconds=juce::Time::getCurrentTime().toMilliseconds());
 std::vector<OfficeDeadLetter> deadLetterMessages()const;
 std::vector<DeliveryAuditRecord> deliveryAuditHistory()const;
 juce::var createTransportSnapshot()const;
 bool restoreTransportSnapshot(const juce::var&);
 std::size_t pendingMessageCount()const;
 std::uint64_t transportRevision()const;
 void clearMessages();
private: OfficeDirectory officeDirectory; OfficeMessageBus messageBus;
};
}
