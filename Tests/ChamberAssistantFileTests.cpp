#include <JuceHeader.h>
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantFileTests final : public juce::UnitTest
{
public:
    ChamberAssistantFileTests() : UnitTest("Chamber Assistant Safe File Operations", "Office-Assistant") {}

    void runTest() override
    {
        using namespace mbp::office;
        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("MBP_ChamberAssistantFileTests");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        OfficeCore office;
        ChamberAssistantService assistant(office, root);
        beginTest("First launch creates isolated Office seat folders and shared storage");
        expect(assistant.workspaceStructureReady());
        expect(root.getChildFile("BOSS-1-Composer").isDirectory());
        expect(root.getChildFile("BOSS-2-Intelligent-Core").isDirectory());
        expect(root.getChildFile("BOSS-3-R-and-D").isDirectory());
        expect(root.getChildFile("Shared").isDirectory());

        auto execute = [this, &office, &assistant](const juce::String& payload)
        {
            expect(office.send(MemberId::Boss2IntelligentCore, MemberId::ChamberAssistant,
                               MessageKind::Command, "Assistant file operation", payload));
            expectEquals(assistant.processPendingCommands(), 1);
            OfficeMessage report;
            expect(office.tryReceive(MemberId::Boss2IntelligentCore, report));
            return report.payload;
        };

        beginTest("Assistant creates a project folder and a new text file");
        expect(execute("MKDIR:boss1").contains("Created folder"));
        expect(execute("CREATE:boss1/plan.txt|Odia folk composition plan").contains("Created:"));
        auto plan = root.getChildFile("boss1/plan.txt");
        expect(plan.existsAsFile());
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant reads the created file and refuses overwrite");
        expect(execute("READ:boss1/plan.txt").contains("Odia folk composition plan"));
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
