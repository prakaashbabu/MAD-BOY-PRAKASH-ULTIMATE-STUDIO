#include <JuceHeader.h>
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantFileTests final : public juce::UnitTest
{
public:
    ChamberAssistantFileTests() : UnitTest("Chamber Assistant Safe File Operations", "Office-Assistant") {}

    void runTest() override
    {
        using namespace mbp::office;
        // Construct a unique path without probing/deleting a pre-existing
        // directory. ChamberAssistantService owns creation of its root.
        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory);
        const auto root = temp.getChildFile("MBP_ChamberAssistantFileTests_"
                                             + juce::Uuid().toString());
        std::cerr << "[CHAMBER TEST] Using unique temporary root: "
                  << root.getFullPathName() << std::endl;

        OfficeCore office;
        std::cerr << "[CHAMBER TEST] Constructing OfficeCore and assistant" << std::endl;
        ChamberAssistantService assistant(office, root);
        std::cerr << "[CHAMBER TEST] Assistant constructed; root exists="
                  << (root.isDirectory() ? "yes" : "no") << std::endl;
        expect(root.isDirectory());

        auto execute = [this, &office, &assistant](const juce::String& payload)
        {
            std::cerr << "[CHAMBER TEST] Sending: " << payload << std::endl;
            expect(office.send(MemberId::Boss2IntelligentCore, MemberId::ChamberAssistant,
                               MessageKind::Command, "Assistant file operation", payload));
            std::cerr << "[CHAMBER TEST] Processing command" << std::endl;
            expectEquals(assistant.processPendingCommands(), 1);
            std::cerr << "[CHAMBER TEST] Command processed" << std::endl;
            OfficeMessage report;
            std::cerr << "[CHAMBER TEST] Receiving report" << std::endl;
            expect(office.tryReceive(MemberId::Boss2IntelligentCore, report));
            std::cerr << "[CHAMBER TEST] Report received" << std::endl;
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
