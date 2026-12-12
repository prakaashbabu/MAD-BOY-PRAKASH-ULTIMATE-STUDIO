#include <JuceHeader.h>
#include <iostream>
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantFileTests final : public juce::UnitTest
{
public:
    ChamberAssistantFileTests() : UnitTest("Chamber Assistant Safe File Operations", "Office-Assistant") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto testId = juce::Uuid().toString().removeCharacters("{}-");
        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("MBP_ChamberAssistantFileTests_" + testId);
        std::cerr << "[CHAMBER TEST] temp parent exists: "
                  << root.getParentDirectory().isDirectory() << std::endl;
        std::cerr << "[CHAMBER TEST] create isolated root: " << root.getFullPathName() << std::endl;

        // Keep the filesystem operation separate from JUCE's test assertions.
        // This makes a native filesystem failure distinguishable from an assertion failure.
        const auto createRootResult = root.createDirectory();
        std::cerr << "[CHAMBER TEST] createDirectory returned: "
                  << createRootResult.wasOk() << std::endl;

        if (!createRootResult.wasOk() || !root.isDirectory())
        {
            std::cerr << "[CHAMBER TEST] abort: isolated root creation failed: "
                      << createRootResult.getErrorMessage() << std::endl;
            expect(false, "Could not create isolated Chamber Assistant test directory");
            return;
        }
        expect(root.isDirectory());
        std::cerr << "[CHAMBER TEST] isolated root ready" << std::endl;

        std::cerr << "[CHAMBER TEST] construct OfficeCore" << std::endl;
        OfficeCore office;
        std::cerr << "[CHAMBER TEST] construct ChamberAssistantService" << std::endl;
        ChamberAssistantService assistant(office, root);
        expect(assistant.permittedRoot().isDirectory());
        expect(root.getChildFile("BOSS-1/History").isDirectory());
        expect(root.getChildFile("BOSS-2/History").isDirectory());
        expect(root.getChildFile("BOSS-3/History").isDirectory());
        expect(root.getChildFile("Shared/History").isDirectory());
        std::cerr << "[CHAMBER TEST] service ready" << std::endl;

        auto execute = [this, &office, &assistant](const juce::String& payload)
        {
            std::cerr << "[CHAMBER TEST] send: " << payload << std::endl;
            expect(office.send(MemberId::Boss2IntelligentCore, MemberId::ChamberAssistant,
                               MessageKind::Command, "Assistant file operation", payload));
            std::cerr << "[CHAMBER TEST] process command" << std::endl;
            expectEquals(assistant.processPendingCommands(), 1);
            std::cerr << "[CHAMBER TEST] receive report" << std::endl;
            OfficeMessage report;
            expect(office.tryReceive(MemberId::Boss2IntelligentCore, report));
            std::cerr << "[CHAMBER TEST] report received" << std::endl;
            return report.payload;
        };

        beginTest("Assistant creates a project folder and a new text file");
        std::cerr << "[CHAMBER TEST] begin folder creation case" << std::endl;
        expect(execute("MKDIR:boss1").contains("Created folder"));
        std::cerr << "[CHAMBER TEST] begin file creation case" << std::endl;
        expect(execute("CREATE:boss1/plan.txt|Odia folk composition plan").contains("Created:"));
        auto plan = root.getChildFile("boss1/plan.txt");
        expect(plan.existsAsFile());
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant reads the created file and refuses overwrite");
        std::cerr << "[CHAMBER TEST] begin read/overwrite case" << std::endl;
        expect(execute("READ:boss1/plan.txt").contains("Odia folk composition plan"));
        expect(execute("CREATE:boss1/plan.txt|replace this").contains("refusing to overwrite"));
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant routes files into isolated BOSS areas");
        std::cerr << "[CHAMBER TEST] begin scoped workspace case" << std::endl;
        expect(execute("BOSS-1|CREATE:History/session.txt|composer history").contains("Created:"));
        expect(root.getChildFile("BOSS-1/History/session.txt").existsAsFile());
        expect(execute("BOSS-2|CREATE:notes/research.txt|research notes").contains("Created:"));
        expect(root.getChildFile("BOSS-2/notes/research.txt").existsAsFile());
        expect(execute("BOSS-1|LIST").contains("History"));
        expect(execute("BOSS-3|LIST").contains("History"));
        expect(execute("BOSS-1|HISTORY").contains("CREATE:History/session.txt"));
        expect(root.getChildFile("BOSS-1/History/assistant-history.log").existsAsFile());
        expect(!root.getChildFile("BOSS-1/notes/research.txt").existsAsFile());
        expect(execute("BOSS-1|CREATE:../../escape.txt|unsafe").contains("Rejected"));

        beginTest("Assistant rejects traversal and unsupported file types");
        std::cerr << "[CHAMBER TEST] begin path rejection case" << std::endl;
        expect(execute("CREATE:../outside.txt|unsafe").contains("Rejected"));
        expect(execute("CREATE:boss1/program.exe|unsafe").contains("Rejected"));
        expect(!root.getParentDirectory().getChildFile("outside.txt").existsAsFile());

        std::cerr << "[CHAMBER TEST] cleanup isolated root" << std::endl;
        expect(root.deleteRecursively());
        std::cerr << "[CHAMBER TEST] suite body complete" << std::endl;
    }
};

static ChamberAssistantFileTests chamberAssistantFileTests;
