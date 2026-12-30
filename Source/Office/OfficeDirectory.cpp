#include "OfficeDirectory.h"

namespace mbp::office
{
const MemberDescriptor* OfficeDirectory::find(MemberId id) const noexcept
{
    for (const auto& member : getMemberDescriptors())
        if (member.id == id)
            return &member;
    return nullptr;
}

const MemberDescriptor* OfficeDirectory::findByStableId(const juce::String& stableId) const noexcept
{
    for (const auto& member : getMemberDescriptors())
        if (stableId == member.stableId)
            return &member;
    return nullptr;
}

bool OfficeDirectory::contains(MemberId id) const noexcept
{
    return find(id) != nullptr;
}

bool OfficeDirectory::canSend(MemberId sender, MemberId recipient, MessageKind kind) const noexcept
{
    if (!contains(sender) || !contains(recipient) || sender == recipient)
        return false;

    // BOSS-2 is the single authority for issuing Office-wide commands and coordination.
    if (sender == MemberId::Boss2IntelligentCore)
        return kind == MessageKind::Command
            || kind == MessageKind::Coordination
            || kind == MessageKind::Request;

    // Other Office members report, update status or request direction through BOSS-2.
    if (recipient != MemberId::Boss2IntelligentCore)
        return false;

    return kind == MessageKind::Report
        || kind == MessageKind::StatusUpdate
        || kind == MessageKind::Request;
}
}
