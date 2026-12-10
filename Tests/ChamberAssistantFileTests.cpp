#include <JuceHeader.h>
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantFileTests final : public juce::UnitTest
{
public:
    ChamberAssistantFileTests() : UnitTest("Chamber Assistant Safe File Operations", "Office-Assistant") {}

    void runTest() override
    {
        using namespace mbp::office;
        // Use a fresh, non-existent directory for every run. Deleting a fixed
        // path before the test starts can traverse stale/reparse-point content
        // on Windows CI and crash before any assertions execute.
        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory);
        auto root = temp.getNonexistentChildFile("MBP_ChamberAssistantFileTests", "", true);
        std::cerr << "[CHAMBER TEST] Preparing unique temporary root: "
                  << root.getFullPathName() << std::endl;
        expect(root.createDirectory().wasOk());
        std::cerr << "[CHAMBER TEST] Temporary root ready" << std::endl;

        OfficeCore office;
        std::cerr << "[CHAMBER TEST] Constructing OfficeCore and assistant" << std::endl;
        ChamberAssistantService assistant(office, root);
        std::cerr << "[CHAMBER TEST] Assistant constructed" << std::endl;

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
