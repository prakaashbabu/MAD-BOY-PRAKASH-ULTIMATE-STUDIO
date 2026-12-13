#include "OfficeMessageBus.h"
#include <algorithm>
#include <set>
#include <utility>
namespace mbp::office
{
namespace {
juce::var messageToVar(const OfficeMessage& m) {
 auto* o = new juce::DynamicObject();
 o->setProperty("messageId",m.messageId); o->setProperty("correlationId",m.correlationId);
 o->setProperty("sender",static_cast<int>(m.sender)); o->setProperty("recipient",static_cast<int>(m.recipient));
 o->setProperty("kind",static_cast<int>(m.kind)); o->setProperty("subject",m.subject); o->setProperty("payload",m.payload);
 o->setProperty("createdAt",m.createdAtMilliseconds); o->setProperty("deliveryAttempt",static_cast<int>(m.deliveryAttempt));
 return juce::var(o);
}
bool readMessage(const juce::var& v, OfficeMessage& m) {
 if (!v.isObject()) return false;
 const int sender=static_cast<int>(v.getProperty("sender",-1)), recipient=static_cast<int>(v.getProperty("recipient",-1));
 const int kind=static_cast<int>(v.getProperty("kind",-1)), attempt=static_cast<int>(v.getProperty("deliveryAttempt",-1));
 m.messageId=v.getProperty("messageId",{}).toString(); m.correlationId=v.getProperty("correlationId",{}).toString();
 m.subject=v.getProperty("subject",{}).toString(); m.payload=v.getProperty("payload",{}).toString();
 m.createdAtMilliseconds=static_cast<juce::int64>(v.getProperty("createdAt",0));
 if (sender<0||sender>3||recipient<0||recipient>3||kind<0||kind>4||attempt<0
  ||static_cast<unsigned int>(attempt)>OfficeMessageBus::maxDeliveryAttempts
  ||m.messageId.isEmpty()||m.messageId.length()>128||m.correlationId.length()>128
  ||m.subject.isEmpty()||m.subject.length()>512||m.payload.isEmpty()
  ||m.payload.length()>OfficeMessageBus::maxMessagePayloadCharacters||m.createdAtMilliseconds<=0) return false;
 m.sender=static_cast<MemberId>(sender); m.recipient=static_cast<MemberId>(recipient); m.kind=static_cast<MessageKind>(kind);
 m.deliveryAttempt=static_cast<unsigned int>(attempt); m.deliveryDeadlineMilliseconds=0; return true;
}
juce::var deadLetterToVar(const OfficeMessage& m,const OfficeDeadLetter& d) {
 auto* o=new juce::DynamicObject(); o->setProperty("message",messageToVar(m));
 o->setProperty("reason",d.reason); o->setProperty("failedAt",d.failedAtMilliseconds);
 return juce::var(o);
}
}
OfficeMessage OfficeMessage::create(MemberId sender, MemberId recipient, MessageKind kind,juce::String subject,juce::String payload,juce::String correlationId) {
 OfficeMessage m; m.messageId=juce::Uuid().toString(); m.correlationId=std::move(correlationId);
 m.sender=sender;m.recipient=recipient;m.kind=kind;m.subject=std::move(subject);m.payload=std::move(payload);
 m.createdAtMilliseconds=juce::Time::getCurrentTime().toMilliseconds();return m;
}
int OfficeMessageBus::memberIndex(MemberId m) noexcept {
 switch(m){case MemberId::Boss1Composer:return 0;case MemberId::Boss2IntelligentCore:return 1;case MemberId::Boss3Research:return 2;case MemberId::ChamberAssistant:return 3;}return -1;
}
int OfficeMessageBus::priorityFor(MessageKind k) noexcept {
 switch(k){case MessageKind::Command:return 4;case MessageKind::Report:return 3;case MessageKind::Request:return 2;case MessageKind::Coordination:return 1;case MessageKind::StatusUpdate:return 0;}return -1;
}
void OfficeMessageBus::recordAudit(const OfficeMessage& m,DeliveryAuditEvent e,juce::int64 t,const juce::String& d) {
 if(auditHistory.size()>=maxDeliveryAuditRecords)auditHistory.pop_front();
 auditHistory.push_back({m.messageId,m.correlationId,d,e,m.deliveryAttempt,t});
}
std::deque<OfficeMessage>::iterator OfficeMessageBus::findNextFor(MemberId recipient) {
 auto selected=queue.end();int selectedPriority=-1;
 for(auto it=queue.begin();it!=queue.end();++it)if(it->recipient==recipient){const auto p=priorityFor(it->kind);if(p>selectedPriority){selected=it;selectedPriority=p;}}
 return selected;
}
bool OfficeMessageBus::post(const OfficeMessage& m) {
 const auto si=memberIndex(m.sender);
 if(si<0||memberIndex(m.recipient)<0||priorityFor(m.kind)<0||m.messageId.isEmpty()||m.messageId.length()>128
  ||m.correlationId.length()>128||m.subject.isEmpty()||m.subject.length()>512||m.payload.isEmpty()
  ||m.payload.length()>maxMessagePayloadCharacters||m.createdAtMilliseconds<=0)return false;
 const auto size=static_cast<std::size_t>(m.payload.length());const std::lock_guard<std::mutex> lock(mutex);
 if(queue.size()+inFlight.size()>=maxPendingMessages||pendingBySender[static_cast<std::size_t>(si)]>=maxPendingMessagesPerSender||size>maxPendingPayloadCharacters-pendingPayloadCharacters)return false;
 const auto duplicate=[&m](const OfficeMessage& x){return x.messageId==m.messageId;};
 if(std::any_of(queue.begin(),queue.end(),duplicate)||std::any_of(inFlight.begin(),inFlight.end(),[&m](const InFlightDelivery& x){return x.message.messageId==m.messageId;})
  ||std::any_of(deadLetterQueue.begin(),deadLetterQueue.end(),[&m](const DeadLetterEntry& x){return x.message.messageId==m.messageId;}))return false;
 queue.push_back(m);pendingPayloadCharacters+=size;++pendingBySender[static_cast<std::size_t>(si)];++revision;
 recordAudit(m,DeliveryAuditEvent::Posted,juce::Time::getCurrentTime().toMilliseconds(),"Message accepted into queue.");return true;
}
bool OfficeMessageBus::tryReceive(MemberId r,OfficeMessage& m) {
 if(memberIndex(r)<0)return false;const std::lock_guard<std::mutex> lock(mutex);auto it=findNextFor(r);if(it==queue.end())return false;
 pendingPayloadCharacters-=static_cast<std::size_t>(it->payload.length());const auto si=memberIndex(it->sender);if(si>=0)--pendingBySender[static_cast<std::size_t>(si)];
 m=std::move(*it);queue.erase(it);++revision;recordAudit(m,DeliveryAuditEvent::Delivered,juce::Time::getCurrentTime().toMilliseconds(),"Legacy consume-on-receive delivery.");return true;
}
bool OfficeMessageBus::tryReceiveWithAcknowledgement(MemberId r,OfficeMessage& m) {
 if(memberIndex(r)<0)return false;const std::lock_guard<std::mutex> lock(mutex);auto it=findNextFor(r);if(it==queue.end()||inFlight.size()>=maxPendingMessages)return false;
 auto d=std::move(*it);queue.erase(it);++d.deliveryAttempt;const auto now=juce::Time::getCurrentTime().toMilliseconds();d.deliveryDeadlineMilliseconds=now+deliveryAcknowledgementTimeoutMilliseconds;
 m=d;inFlight.push_back({std::move(d)});++revision;recordAudit(m,DeliveryAuditEvent::Delivered,now,"Delivery awaiting acknowledgement.");return true;
}
bool OfficeMessageBus::acknowledge(const juce::String& id) {
 if(id.isEmpty())return false;const std::lock_guard<std::mutex> lock(mutex);auto it=std::find_if(inFlight.begin(),inFlight.end(),[&id](const InFlightDelivery& x){return x.message.messageId==id;});if(it==inFlight.end())return false;
 auto m=it->message;pendingPayloadCharacters-=static_cast<std::size_t>(m.payload.length());const auto si=memberIndex(m.sender);if(si>=0)--pendingBySender[static_cast<std::size_t>(si)];
 inFlight.erase(it);++revision;recordAudit(m,DeliveryAuditEvent::Acknowledged,juce::Time::getCurrentTime().toMilliseconds(),"Receiver acknowledged delivery.");return true;
}
bool OfficeMessageBus::retryDelivery(const juce::String& id) {
 if(id.isEmpty())return false;const std::lock_guard<std::mutex> lock(mutex);auto it=std::find_if(inFlight.begin(),inFlight.end(),[&id](const InFlightDelivery& x){return x.message.messageId==id;});
 if(it==inFlight.end()||it->message.deliveryAttempt>=maxDeliveryAttempts)return false;auto m=std::move(it->message);inFlight.erase(it);m.deliveryDeadlineMilliseconds=0;queue.push_back(m);++revision;
 recordAudit(m,DeliveryAuditEvent::RetryScheduled,juce::Time::getCurrentTime().toMilliseconds(),"Explicit retry requested.");return true;
}
bool OfficeMessageBus::replayDeadLetter(const juce::String& id) {
 if(id.isEmpty())return false;const std::lock_guard<std::mutex> lock(mutex);auto it=std::find_if(deadLetterQueue.begin(),deadLetterQueue.end(),[&id](const DeadLetterEntry& x){return x.message.messageId==id;});if(it==deadLetterQueue.end())return false;
 const auto si=memberIndex(it->message.sender);const auto size=static_cast<std::size_t>(it->message.payload.length());
 if(si<0||queue.size()+inFlight.size()>=maxPendingMessages||pendingBySender[static_cast<std::size_t>(si)]>=maxPendingMessagesPerSender||size>maxPendingPayloadCharacters-pendingPayloadCharacters)return false;
 auto m=std::move(it->message);deadLetterQueue.erase(it);m.deliveryAttempt=0;m.deliveryDeadlineMilliseconds=0;queue.push_back(m);pendingPayloadCharacters+=size;++pendingBySender[static_cast<std::size_t>(si)];++revision;
 recordAudit(m,DeliveryAuditEvent::ManuallyReplayed,juce::Time::getCurrentTime().toMilliseconds(),"Operator manually replayed dead-letter message; attempt counter reset.");return true;
}
bool OfficeMessageBus::hasOutstandingTaskCommand(const juce::String& taskId, MemberId recipient) const {
 if (taskId.trim().isEmpty() || memberIndex(recipient) < 0) return false;
 const std::lock_guard<std::mutex> lock(mutex);
 const auto matches = [&taskId, recipient](const OfficeMessage& message) {
  return message.kind == MessageKind::Command
      && message.recipient == recipient
      && message.correlationId == taskId;
 };
 return std::any_of(queue.begin(), queue.end(), matches)
     || std::any_of(inFlight.begin(), inFlight.end(),
         [&matches](const InFlightDelivery& delivery) { return matches(delivery.message); });
}
std::size_t OfficeMessageBus::processDeliveryTimeouts(juce::int64 now) {
 if(now<=0)return 0;const std::lock_guard<std::mutex> lock(mutex);std::size_t processed=0;auto it=inFlight.begin();
 while(it!=inFlight.end()){
  if(it->message.deliveryDeadlineMilliseconds<=0||it->message.deliveryDeadlineMilliseconds>now){++it;continue;}
  if(it->message.deliveryAttempt<maxDeliveryAttempts){auto m=std::move(it->message);it=inFlight.erase(it);m.deliveryDeadlineMilliseconds=0;queue.push_back(m);++revision;recordAudit(m,DeliveryAuditEvent::RetryScheduled,now,"Acknowledgement timeout; automatic retry queued.");++processed;continue;}
  if(deadLetterQueue.size()>=maxDeadLetters){++it;continue;}auto m=std::move(it->message);OfficeDeadLetter d;
  d.messageId=m.messageId;d.correlationId=m.correlationId;d.subject=m.subject;d.sender=m.sender;d.recipient=m.recipient;d.deliveryAttempts=m.deliveryAttempt;d.failedAtMilliseconds=now;d.reason="Acknowledgement timeout: delivery attempt limit reached.";
  deadLetterQueue.push_back({m,d});recordAudit(m,DeliveryAuditEvent::DeadLettered,now,d.reason);pendingPayloadCharacters-=static_cast<std::size_t>(m.payload.length());
  const auto si=memberIndex(m.sender);if(si>=0)--pendingBySender[static_cast<std::size_t>(si)];it=inFlight.erase(it);++revision;++processed;
 }return processed;
}
std::size_t OfficeMessageBus::inFlightCount()const{const std::lock_guard<std::mutex> lock(mutex);return inFlight.size();}
std::size_t OfficeMessageBus::pendingCount()const{const std::lock_guard<std::mutex> lock(mutex);return queue.size()+inFlight.size();}
std::uint64_t OfficeMessageBus::stateRevision()const{const std::lock_guard<std::mutex> lock(mutex);return revision;}
std::vector<OfficeDeadLetter> OfficeMessageBus::deadLetters()const{const std::lock_guard<std::mutex> lock(mutex);std::vector<OfficeDeadLetter> out;out.reserve(deadLetterQueue.size());for(const auto& x:deadLetterQueue)out.push_back(x.summary);return out;}
std::vector<DeliveryAuditRecord> OfficeMessageBus::deliveryAuditHistory()const{const std::lock_guard<std::mutex> lock(mutex);return {auditHistory.begin(),auditHistory.end()};}
juce::var OfficeMessageBus::createPersistenceSnapshot()const {
 const std::lock_guard<std::mutex> lock(mutex);auto* root=new juce::DynamicObject();root->setProperty("schemaVersion",1);
 juce::Array<juce::var> queued,active,dead,audit;
 for(const auto& m:queue)queued.add(messageToVar(m));
 for(const auto& x:inFlight)active.add(messageToVar(x.message));
 for(const auto& x:deadLetterQueue)dead.add(deadLetterToVar(x.message,x.summary));
 for(const auto& x:auditHistory){auto* a=new juce::DynamicObject();a->setProperty("messageId",x.messageId);a->setProperty("correlationId",x.correlationId);a->setProperty("detail",x.detail);a->setProperty("event",static_cast<int>(x.event));a->setProperty("attempt",static_cast<int>(x.deliveryAttempt));a->setProperty("timestamp",x.timestampMilliseconds);audit.add(juce::var(a));}
 root->setProperty("queue",queued);root->setProperty("inFlight",active);root->setProperty("deadLetters",dead);root->setProperty("audit",audit);return juce::var(root);
}
bool OfficeMessageBus::restorePersistenceSnapshot(const juce::var& v) {
 if(!v.isObject()||static_cast<int>(v.getProperty("schemaVersion",0))!=1)return false;
 const auto q=v.getProperty("queue",{}),f=v.getProperty("inFlight",{}),d=v.getProperty("deadLetters",{}),a=v.getProperty("audit",{});
 if(!q.isArray()||!f.isArray()||!d.isArray()||!a.isArray()||q.getArray()->size()+f.getArray()->size()>static_cast<int>(maxPendingMessages)
  ||d.getArray()->size()>static_cast<int>(maxDeadLetters)||a.getArray()->size()>static_cast<int>(maxDeliveryAuditRecords))return false;
 std::deque<OfficeMessage> newQueue;std::vector<InFlightDelivery> newFlight;std::vector<DeadLetterEntry> newDead;std::deque<DeliveryAuditRecord> newAudit;
 std::array<std::size_t,4> senders{};std::size_t payloadTotal=0;std::set<juce::String> ids;
 auto addPending=[&](OfficeMessage m,bool active){const auto si=memberIndex(m.sender);const auto size=static_cast<std::size_t>(m.payload.length());
  if(si<0||++senders[static_cast<std::size_t>(si)]>maxPendingMessagesPerSender||size>maxPendingPayloadCharacters-payloadTotal||!ids.insert(m.messageId).second)return false;
  payloadTotal+=size;if(active){m.deliveryDeadlineMilliseconds=juce::Time::getCurrentTime().toMilliseconds()+deliveryAcknowledgementTimeoutMilliseconds;newFlight.push_back({std::move(m)});}else newQueue.push_back(std::move(m));return true;};
 for(const auto& item:*q.getArray()){OfficeMessage m;if(!readMessage(item,m)||!addPending(std::move(m),false))return false;}
 for(const auto& item:*f.getArray()){OfficeMessage m;if(!readMessage(item,m)||m.deliveryAttempt==0||!addPending(std::move(m),false))return false;}
 for(const auto& item:*d.getArray()){
  if(!item.isObject())return false;OfficeMessage m;if(!readMessage(item.getProperty("message",{}),m)||!ids.insert(m.messageId).second)return false;
  OfficeDeadLetter s;s.messageId=m.messageId;s.correlationId=m.correlationId;s.subject=m.subject;s.sender=m.sender;s.recipient=m.recipient;s.deliveryAttempts=m.deliveryAttempt;
  s.reason=item.getProperty("reason",{}).toString();s.failedAtMilliseconds=static_cast<juce::int64>(item.getProperty("failedAt",0));
  if(s.reason.isEmpty()||s.failedAtMilliseconds<=0||s.deliveryAttempts<maxDeliveryAttempts)return false;newDead.push_back({std::move(m),std::move(s)});
 }
 for(const auto& item:*a.getArray()){
  if(!item.isObject())return false;const int event=static_cast<int>(item.getProperty("event",-1)),attempt=static_cast<int>(item.getProperty("attempt",-1));
  DeliveryAuditRecord record;record.messageId=item.getProperty("messageId",{}).toString();record.correlationId=item.getProperty("correlationId",{}).toString();record.detail=item.getProperty("detail",{}).toString();
  record.timestampMilliseconds=static_cast<juce::int64>(item.getProperty("timestamp",0));
  if(record.messageId.isEmpty()||record.messageId.length()>128||event<0||event>5||attempt<0||attempt>static_cast<int>(maxDeliveryAttempts)||record.timestampMilliseconds<=0)return false;
  record.event=static_cast<DeliveryAuditEvent>(event);record.deliveryAttempt=static_cast<unsigned int>(attempt);newAudit.push_back(std::move(record));
 }
 const std::lock_guard<std::mutex> lock(mutex);queue=std::move(newQueue);inFlight=std::move(newFlight);deadLetterQueue=std::move(newDead);auditHistory=std::move(newAudit);
 pendingBySender=senders;pendingPayloadCharacters=payloadTotal;++revision;return true;
}
void OfficeMessageBus::clear(){const std::lock_guard<std::mutex> lock(mutex);queue.clear();inFlight.clear();deadLetterQueue.clear();auditHistory.clear();pendingPayloadCharacters=0;pendingBySender.fill(0);++revision;}
}
