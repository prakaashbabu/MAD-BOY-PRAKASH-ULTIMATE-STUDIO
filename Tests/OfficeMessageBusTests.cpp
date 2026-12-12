#include <JuceHeader.h>
#include "../Source/Office/OfficeMessageBus.h"

class OfficeMessageBusTests final : public juce::UnitTest
{
public:
    OfficeMessageBusTests() : UnitTest("Office Message Bus - Resource Bounds", "Office") {}

    void runTest() override
    {
        using namespace mbp::office;

        beginTest("Rejects oversized message fields");
        OfficeMessageBus sizeBounded;
        const auto oversized = juce::String::repeatedString("x",
            static_cast<int>(OfficeMessageBus::maximumPayloadBytes + 1));
        auto invalid = OfficeMessage::create(MemberId::Boss2IntelligentCore,
            MemberId::Boss1Composer, MessageKind::Command, "Work order", oversized, "task-1");
        expect(!sizeBounded.post(invalid));
        expectEquals(static_cast<int>(sizeBounded.pendingCount()), 0);

        beginTest("Applies a hard queue capacity and recovers after receive");
        OfficeMessageBus bounded;
        for (std::size_t i = 0; i < OfficeMessageBus::maximumPendingMessages; ++i)
        {
            const auto message = OfficeMessage::create(MemberId::Boss2IntelligentCore,
                MemberId::Boss1Composer, MessageKind::Command,
                "Work order", "Do the assigned work.", "task-" + juce::String(static_cast<juce::int64>(i)));
            expect(bounded.post(message));
        }
        expectEquals(static_cast<juce::int64>(bounded.pendingCount()),
                     static_cast<juce::int64>(OfficeMessageBus::maximumPendingMessages));

        const auto overflow = OfficeMessage::create(MemberId::Boss2IntelligentCore,
            MemberId::Boss1Composer, MessageKind::Command, "Overflow", "Must be rejected.", "overflow");
        expect(!bounded.post(overflow));

        OfficeMessage received;
        expect(bounded.tryReceive(MemberId::Boss1Composer, received));
        expect(bounded.post(overflow));
        expectEquals(static_cast<juce::int64>(bounded.pendingCount()),
                     static_cast<juce::int64>(OfficeMessageBus::maximumPendingMessages));
        bounded.clear();
        expectEquals(static_cast<juce::int64>(bounded.pendingCount()), static_cast<juce::int64>(0));
    }
};

static OfficeMessageBusTests officeMessageBusTests;
