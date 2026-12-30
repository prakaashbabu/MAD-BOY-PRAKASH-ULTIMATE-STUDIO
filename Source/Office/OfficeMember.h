#pragma once

#include <JuceHeader.h>
#include <array>

namespace mbp::office
{
enum class MemberId
{
    Boss1Composer,
    Boss2IntelligentCore,
    Boss3Research,
    ChamberAssistant
};

enum class MessageKind
{
    Command,
    Report,
    StatusUpdate,
    Request,
    Coordination
};

struct MemberDescriptor
{
    MemberId id;
    const char* stableId;
    const char* displayName;
    const char* responsibility;
    bool isOfficeHead;
};

inline const std::array<MemberDescriptor, 4>& getMemberDescriptors() noexcept
{
    static const std::array<MemberDescriptor, 4> members {{
        { MemberId::Boss1Composer, "boss1.composer", "BOSS-1 – Composer",
          "Musical composition and creative arrangement tasks.", false },
        { MemberId::Boss2IntelligentCore, "boss2.intelligent-core", "BOSS-2 – Intelligent Core",
          "Office head: plans, delegates, coordinates and reviews work.", true },
        { MemberId::Boss3Research, "boss3.research", "BOSS-3 – R&D Engine",
          "Research, experiments, technical evaluation and findings.", false },
        { MemberId::ChamberAssistant, "chamber.assistant", "Chamber Assistant",
          "BOSS-2's assistant: local file handling and office support.", false }
    }};
    return members;
}
}
