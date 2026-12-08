#pragma once

#include "OfficeMember.h"

namespace mbp::office
{
class OfficeDirectory
{
public:
    const MemberDescriptor* find(MemberId id) const noexcept;
    const MemberDescriptor* findByStableId(const juce::String& stableId) const noexcept;
    bool contains(MemberId id) const noexcept;
    bool canSend(MemberId sender, MemberId recipient, MessageKind kind) const noexcept;
    const std::array<MemberDescriptor, 4>& members() const noexcept
    {
        return getMemberDescriptors();
    }
};
}
