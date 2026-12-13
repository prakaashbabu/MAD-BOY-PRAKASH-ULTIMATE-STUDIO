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
        std::cerr << "[CHAMBER TEST] create isolated root: " << root.getFullPathName() << std::endl;

        // Keep the filesystem operation separate from JUCE's test assertions.
        // This makes a native filesystem failure distinguishable from an assertion failure.
        const auto createRootResult = root.createDirectory();
        std::cerr << "[CHAMBER TEST] createDirectory returned: "
                  << createRootResult.wasOk() << std::endl;

        if (!createRootResult.wasOk())
        {
            std::cerr << "[CHAMBER TEST] abort: isolated root creation failed: "
                      << createRootResult.getErrorMessage() << std::endl;
            expect(false, "Could not create isolated Chamber Assistant test directory");
            return;
        }
        // Do not query filesystem metadata here: the Windows runner faults in this
        // JUCE File metadata path immediately after successful directory creation.
        std::cerr << "[CHAMBER TEST] isolated root ready" << std::endl;

        std::cerr << "[CHAMBER TEST] construct OfficeCore" << std::endl;
        OfficeCore office;
        std::cerr << "[CHAMBER TEST] construct ChamberAssistantService" << std::endl;
        ChamberAssistantService assistant(office, root);
        std::cerr << "[CHAMBER TEST] service constructed without filesystem initialization" << std::endl;
        std::cerr << "[CHAMBER TEST] checkpoint A: before beginTest" << std::endl;
        beginTest("Workspace initialization is explicit and creates office areas");
        std::cerr << "[CHAMBER TEST] checkpoint B: after beginTest" << std::endl;
        const auto initiallyReady = assistant.workspaceReady();
        std::cerr << "[CHAMBER TEST] checkpoint C: workspaceReady returned " << initiallyReady << std::endl;
        expect(!initiallyReady, "Constructor must not initialize the filesystem");
        std::cerr << "[CHAMBER TEST] checkpoint D: before initializeWorkspace" << std::endl;
        const auto initialized = assistant.initializeWorkspace(root);
        std::cerr << "[CHAMBER TEST] checkpoint E: initializeWorkspace returned " << initialized << std::endl;
        expect(initialized, "Explicit workspace initialization must succeed");
        const auto readyAfterInit = assistant.workspaceReady();
        std::cerr << "[CHAMBER TEST] checkpoint F: workspaceReady after init " << readyAfterInit << std::endl;
        expect(readyAfterInit, "Workspace should be ready after initialization");
        const auto permittedRootPath = assistant.permittedRoot().getFullPathName();
        std::cerr << "[CHAMBER TEST] checkpoint G: permittedRoot returned" << std::endl;
        expectEquals(permittedRootPath, root.getFullPathName());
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
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant creates collision-safe auto-named files");
        const auto firstAuto = execute("BOSS-2|CREATE_AUTO:notes|research-plan|md|first research note");
        const auto secondAuto = execute("BOSS-2|CREATE_AUTO:notes|research-plan|md|second research note");
        expect(firstAuto.contains("Created: BOSS-2/notes/research-plan_"));
        expect(secondAuto.contains("Created: BOSS-2/notes/research-plan_"));
        expect(firstAuto != secondAuto, "Repeated requests must never overwrite an existing auto-named file");
        const auto autoFolder = root.getChildFile("BOSS-2/notes");
        juce::Array<juce::File> autoFiles;
        autoFolder.findChildFiles(autoFiles, juce::File::findFiles, false);
        expectEquals(autoFiles.size(), 2);
        expect(execute("CREATE_AUTO:../outside|bad|txt|unsafe").contains("Rejected"));
        expect(execute("CREATE_AUTO:notes|bad|exe|unsafe").contains("Rejected"));

        beginTest("Assistant creates a validated batch of uniquely named files");
        const auto batchResult = execute("BOSS-3|BATCH_CREATE:batch|[{\"name\":\"session\",\"extension\":\"md\",\"content\":\"first note\"},{\"name\":\"session\",\"extension\":\"txt\",\"content\":\"second note\"}]");
        expect(batchResult.contains("Batch created 2 files"));
        juce::Array<juce::File> batchFiles;
        root.getChildFile("BOSS-3/batch").findChildFiles(batchFiles, juce::File::findFiles, false);
        expectEquals(batchFiles.size(), 2);
        expect(batchFiles.getReference(0).loadFileAsString() != batchFiles.getReference(1).loadFileAsString());
        expect(execute("BOSS-3|BATCH_CREATE:batch|[{\"name\":\"bad\",\"extension\":\"exe\",\"content\":\"unsafe\"}]").contains("Rejected"));
        const auto invalidBatch = execute("BOSS-3|BATCH_CREATE:atomic-check|[{\"name\":\"valid-first\",\"extension\":\"md\",\"content\":\"must not be written\"},{\"name\":\"invalid-second\",\"extension\":\"exe\",\"content\":\"blocked\"}]");
        expect(invalidBatch.contains("Rejected"));
        expect(!root.getChildFile("BOSS-3/atomic-check").exists());

        beginTest("Assistant reads the created file and refuses overwrite");
        std::cerr << "[CHAMBER TEST] begin read/overwrite case" << std::endl;
        expect(execute("READ:boss1/plan.txt").contains("Odia folk composition plan"));
        expect(execute("CREATE:boss1/plan.txt|replace this").contains("refusing to overwrite"));
        expectEquals(plan.loadFileAsString(), juce::String("Odia folk composition plan"));

        beginTest("Assistant routes files into isolated BOSS areas");
        std::cerr << "[CHAMBER TEST] begin scoped workspace case" << std::endl;
        expect(execute("BOSS-1|CREATE:History/session.txt|composer history").contains("Created:"));
        expectEquals(root.getChildFile("BOSS-1/History/session.txt").loadFileAsString(), juce::String("composer history"));
        expect(execute("BOSS-2|CREATE:notes/research.txt|research notes").contains("Created:"));
        expectEquals(root.getChildFile("BOSS-2/notes/research.txt").loadFileAsString(), juce::String("research notes"));
        expect(execute("BOSS-1|LIST").contains("History"));
        expect(execute("BOSS-3|LIST").contains("History"));
        expect(execute("BOSS-1|HISTORY").contains("CREATE:History/session.txt"));
        expect(root.getChildFile("BOSS-1/History/assistant-history.log").loadFileAsString().contains("CREATE:History/session.txt"));
        expect(root.getChildFile("BOSS-1/notes/research.txt").loadFileAsString().isEmpty());
        expect(execute("BOSS-1|CREATE:../../escape.txt|unsafe").contains("Rejected"));

        beginTest("Assistant rejects traversal and unsupported file types");
        std::cerr << "[CHAMBER TEST] begin path rejection case" << std::endl;
        expect(execute("CREATE:../outside.txt|unsafe").contains("Rejected"));
        expect(execute("CREATE:boss1/program.exe|unsafe").contains("Rejected"));
        expect(root.getParentDirectory().getChildFile("outside.txt").loadFileAsString().isEmpty());

        std::cerr << "[CHAMBER TEST] cleanup isolated root" << std::endl;
        expect(root.deleteRecursively());
        std::cerr << "[CHAMBER TEST] suite body complete" << std::endl;
    }
};

static ChamberAssistantFileTests chamberAssistantFileTests;
