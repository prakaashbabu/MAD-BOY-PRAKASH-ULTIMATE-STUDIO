#include "OfficeWorker.h"

namespace mbp::office
{
OfficeWorker::OfficeWorker(OfficeCore& office, MemberId identity) noexcept
    : officeCore(office), workerId(identity) {}

juce::String OfficeWorker::reportSubject(const OfficeMessage& command) const
{
    return "Completed: " + command.subject;
}

int OfficeWorker::processPendingCommands(int maximumCommands)
{
    if (maximumCommands <= 0)
        return 0;

    int processed = 0;
    OfficeMessage command;
    while (processed < maximumCommands
           && officeCore.tryReceive(workerId, command))
    {
        if (command.sender != MemberId::Boss2IntelligentCore
            || (command.kind != MessageKind::Command
                && command.kind != MessageKind::Request))
            continue;

        const auto result = handleCommand(command);
        if (result.isNotEmpty())
            officeCore.send(workerId, MemberId::Boss2IntelligentCore,
                            MessageKind::Report, reportSubject(command),
                            result, command.correlationId);
        ++processed;
    }
    return processed;
}
}
