#include <JuceHeader.h>
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantFileTests final : public juce::UnitTest
{
public:
    ChamberAssistantFileTests() : UnitTest("Chamber Assistant Safe File Operations", "Office-Assistant") {}

    void runTest() override
    {
        std::cout << "[CHAMBER TEST] runTest entered" << std::endl;
        using namespace mbp::office;
        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("MBP_ChamberAssistantFileTests");
        root.deleteRecursively();
        std::cout << "[CHAMBER TEST] temp cleanup complete" << std::endl;
        expect(root.createDirectory().wasOk());
        std::cout << "[CHAMBER TEST] temp directory created" << std::endl;

        OfficeCore office;
        std::cout << "[CHAMBER TEST] OfficeCore constructed" << std::endl;
        ChamberAssistantService assistant(office, root);
        std::cout << "[CHAMBER TEST] assistant constructed" << std::endl;

        auto execute = [this, &office, &assistant](const juce::String& payload)
        {
            expect(office.send(MemberId::Boss2IntelligentCore, MemberId::ChamberAssistant,
                               MessageKind::Command, "Assistant file operation", payload));
            expectEquals(assistant.processPendingCommands(), 1);
            OfficeMessage report;
            expect(office.tryReceive(MemberId::Boss2IntelligentCore, report));
            return report.payload;
        };

        std::cout << "[CHAMBER TEST] before beginTest 1" << std::endl;
        beginTest("Assistant creates a project folder and a new text file");
        std::cout << "[CHAMBER TEST] before MKDIR" << std::endl;
        expect(execute("MKDIR:boss1").contains("Created folder"));
        std::cout << "[CHAMBER TEST] after MKDIR" << std::endl;
        expect(execute("CREATE:boss1/plan.txt|Odia folk composition plan").contains("Created:"));
        std::cout << "[CHAMBER TEST] after CREATE" << std::endl;
        auto plan = root.getChildFile("boss1/plan.txt");
        expect(plan.existsAsFile());
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant reads the created file and refuses overwrite");
        std::cout << "[CHAMBER TEST] before READ" << std::endl;
        expect(execute("READ:boss1/plan.txt").contains("Odia folk composition plan"));
        std::cout << "[CHAMBER TEST] after READ" << std::endl;
        expect(execute("CREATE:boss1/plan.txt|replace this").contains("refusing to overwrite"));
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant rejects traversal and unsupported file types");
        expect(execute("CREATE:../outside.txt|unsafe").contains("Rejected"));
        expect(execute("CREATE:boss1/program.exe|unsafe").contains("Rejected"));
        expect(!root.getParentDirectory().getChildFile("outside.txt").existsAsFile());

        root.deleteRecursively();
    }
};

static ChamberAssistantFileTests chamberAssistantFileTests;
