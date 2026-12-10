#include <JuceHeader.h>
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantFileTests final : public juce::UnitTest
{
public:
    ChamberAssistantFileTests() : UnitTest("Chamber Assistant Safe File Operations", "Office-Assistant") {}

    void runTest() override
    {
        using namespace mbp::office;
        beginTest("Assistant creates, reads and protects Office workspace files");

        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory);
        const auto root = temp.getChildFile("MBP_ChamberAssistantFileTests_"
                                             + juce::Uuid().toString());
        std::cerr << "[CHAMBER TEST] Using unique temporary root: "
                  << root.getFullPathName() << std::endl;

        {
            OfficeCore office;
            ChamberAssistantService assistant(office, root);
            const bool rootReady = root.isDirectory();
            expect(rootReady, "Chamber Assistant must create its permitted root");
            if (!rootReady)
            {
                root.deleteRecursively();
                return;
            }

            auto execute = [this, &office, &assistant](const juce::String& payload)
            {
                std::cerr << "[CHAMBER TEST] Sending: " << payload << std::endl;
                const bool queued = office.send(MemberId::Boss2IntelligentCore, MemberId::ChamberAssistant,
                                                MessageKind::Command, "Assistant file operation", payload);
                expect(queued, "Assistant command must be queued");
                if (!queued)
                    return juce::String("TEST ERROR: command was not queued");

                const auto processed = assistant.processPendingCommands();
                expectEquals(processed, 1);
                if (processed != 1)
                    return juce::String("TEST ERROR: command was not processed");

                OfficeMessage report;
                const bool received = office.tryReceive(MemberId::Boss2IntelligentCore, report);
                expect(received, "Assistant report must be received");
                if (!received)
                    return juce::String("TEST ERROR: assistant report was not received");
                return report.payload;
            };

            expect(execute("MKDIR:boss1").contains("Created folder"));
            expect(execute("CREATE:boss1/plan.txt|Odia folk composition plan").contains("Created:"));
            auto plan = root.getChildFile("boss1/plan.txt");
            expect(plan.existsAsFile());
            expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

            expect(execute("READ:boss1/plan.txt").contains("Odia folk composition plan"));
            expect(execute("CREATE:boss1/plan.txt|replace this").contains("refusing to overwrite"));
            expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

            expect(execute("CREATE:../outside.txt|unsafe").contains("Rejected"));
            expect(execute("CREATE:boss1/program.exe|unsafe").contains("Rejected"));
            expect(!root.getParentDirectory().getChildFile("outside.txt").existsAsFile());
        }

        // The worker and OfficeCore are now out of scope before workspace cleanup.
        root.deleteRecursively();
    }
};

static ChamberAssistantFileTests chamberAssistantFileTests;
