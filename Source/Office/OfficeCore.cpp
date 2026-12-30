#include "OfficeCore.h"
namespace mbp::office {
bool OfficeCore::send(MemberId s,MemberId r,MessageKind k,const juce::String& subject,const juce::String& payload,const juce::String& correlation){if(!officeDirectory.canSend(s,r,k))return false;return send(OfficeMessage::create(s,r,k,subject,payload,correlation));}
bool OfficeCore::send(const OfficeMessage& m){return officeDirectory.canSend(m.sender,m.recipient,m.kind)&&messageBus.post(m);}
bool OfficeCore::tryReceive(MemberId r,OfficeMessage& m){return officeDirectory.contains(r)&&messageBus.tryReceive(r,m);}
bool OfficeCore::tryReceiveWithAcknowledgement(MemberId r,OfficeMessage& m){return officeDirectory.contains(r)&&messageBus.tryReceiveWithAcknowledgement(r,m);}
bool OfficeCore::acknowledgeMessage(const juce::String& id){return messageBus.acknowledge(id);}
bool OfficeCore::retryMessageDelivery(const juce::String& id){return messageBus.retryDelivery(id);}
bool OfficeCore::replayDeadLetterMessage(const juce::String& id, MemberId requester){return requester == MemberId::Boss2IntelligentCore && messageBus.replayDeadLetter(id);}
bool OfficeCore::hasOutstandingTaskCommand(const juce::String& id,MemberId recipient)const{return messageBus.hasOutstandingTaskCommand(id,recipient);}
std::size_t OfficeCore::processDeliveryTimeouts(juce::int64 now){return messageBus.processDeliveryTimeouts(now);}
std::vector<OfficeDeadLetter> OfficeCore::deadLetterMessages()const{return messageBus.deadLetters();}
std::vector<DeliveryAuditRecord> OfficeCore::deliveryAuditHistory()const{return messageBus.deliveryAuditHistory();}
juce::var OfficeCore::createTransportSnapshot()const{return messageBus.createPersistenceSnapshot();}
bool OfficeCore::restoreTransportSnapshot(const juce::var& v){return messageBus.restorePersistenceSnapshot(v);}
std::size_t OfficeCore::pendingMessageCount()const{return messageBus.pendingCount();}
std::uint64_t OfficeCore::transportRevision()const{return messageBus.stateRevision();}
void OfficeCore::clearMessages(){messageBus.clear();}
}
