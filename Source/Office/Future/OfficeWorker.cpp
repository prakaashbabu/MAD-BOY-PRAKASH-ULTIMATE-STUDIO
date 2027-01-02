#include "OfficeWorker.h"
namespace mbp::office {
OfficeWorker::OfficeWorker(OfficeCore& office, MemberId identity) noexcept
 : officeCore(office), workerId(identity) {}
juce::String OfficeWorker::reportSubject(const OfficeMessage& command) const {
 return "Completed: " + command.subject;
}
juce::String OfficeWorker::statusSummary() const {
 juce::String memberName = "Office worker";
 for (const auto& member : getMemberDescriptors())
  if (member.id == workerId) { memberName = member.displayName; break; }
 return memberName + " is operational. Completed commands: "
  + juce::String(static_cast<juce::int64>(completedCommands))
  + ". Last completed task: "
  + (lastSubject.isNotEmpty() ? lastSubject : juce::String("none yet")) + ".";
}
int OfficeWorker::processPendingCommands(int maximumCommands) {
 if (maximumCommands <= 0) return 0;
 int processed = 0;
 OfficeMessage message;
 while (processed < maximumCommands && officeCore.tryReceive(workerId, message)) {
  // Only BOSS-2 may issue executable instructions to worker seats.
  if (message.sender != MemberId::Boss2IntelligentCore) continue;
  if (message.kind == MessageKind::Request) {
   officeCore.send(workerId, MemberId::Boss2IntelligentCore,
    MessageKind::StatusUpdate, "Worker status", statusSummary(), message.correlationId);
   ++processed;
   continue;
  }
  if (message.kind != MessageKind::Command) continue;
  const auto result = handleCommand(message);
  if (result.isNotEmpty()) {
   const auto subject = reportSubject(message);
   if (officeCore.send(workerId, MemberId::Boss2IntelligentCore,
       MessageKind::Report, subject, result, message.correlationId)) {
    ++completedCommands;
    lastSubject = message.subject;
   }
  }
  ++processed;
 }
 return processed;
}
}
