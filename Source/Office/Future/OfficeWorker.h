#pragma once
#include "../OfficeCore.h"

namespace mbp::office
{
class OfficeWorker
{
public:
    OfficeWorker(OfficeCore& office, MemberId identity) noexcept;
    virtual ~OfficeWorker() = default;
    int processPendingCommands(int maximumCommands = 16);
    MemberId identity() const noexcept { return workerId; }

protected:
    virtual juce::String handleCommand(const OfficeMessage& command) = 0;
    virtual juce::String reportSubject(const OfficeMessage& command) const;
    OfficeCore& officeCore;

private:
    MemberId workerId;
};
}
