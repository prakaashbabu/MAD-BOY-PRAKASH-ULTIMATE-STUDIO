#pragma once
#include "../OfficeCore.h"
#include <cstdint>
namespace mbp::office {
class OfficeWorker {
public:
 OfficeWorker(OfficeCore& office, MemberId identity) noexcept;
 virtual ~OfficeWorker() = default;
 int processPendingCommands(int maximumCommands = 16);
 MemberId identity() const noexcept { return workerId; }
 std::uint64_t completedCommandCount() const noexcept { return completedCommands; }
 const juce::String& lastCompletedSubject() const noexcept { return lastSubject; }
protected:
 virtual juce::String handleCommand(const OfficeMessage& command) = 0;
 virtual juce::String reportSubject(const OfficeMessage& command) const;
 virtual juce::String statusSummary() const;
 OfficeCore& officeCore;
private:
 MemberId workerId;
 std::uint64_t completedCommands = 0;
 juce::String lastSubject;
};
}
