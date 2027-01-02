#pragma once

#include "OfficeMember.h"
#include <deque>
#include <mutex>

namespace mbp::office
{
struct OfficeMessage
{
    juce::String messageId;
    juce::String correlationId;
    MemberId sender = MemberId::Boss2IntelligentCore;
    MemberId recipient = MemberId::Boss1Composer;
    MessageKind kind = MessageKind::Report;
    juce::String subject;
    juce::String payload;
    juce::int64 createdAtMilliseconds = 0;

    static OfficeMessage create(MemberId sender,
                                MemberId recipient,
                                MessageKind kind,
                                juce::String subject,
                                juce::String payload,
                                juce::String correlationId = {});
};

class OfficeMessageBus
{
public:
    bool post(const OfficeMessage& message);
    bool tryReceive(MemberId recipient, OfficeMessage& message);
    std::size_t pendingCount() const;
    void clear();

private:
    mutable std::mutex mutex;
    std::deque<OfficeMessage> queue;
};
}
