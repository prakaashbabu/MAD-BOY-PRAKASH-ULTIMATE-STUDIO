#include <JuceHeader.h>
#include "../Source/Office/OfficeCore.h"
#include "../Source/Office/Future/ChamberAssistantService.h"

class ChamberAssistantServiceTests final : public juce::UnitTest
{
public:
    ChamberAssistantServiceTests() : UnitTest("Chamber Assistant - storage and transfer", "Office-Chamber") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto base = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-Chamber-E2E-Test");
        base.deleteRecursively();
        expect(base.createDirectory().wasOk());

        const auto root = base.getChildFile("Chosen Storage Folder");
        OfficeCore transport;
        expect(root.createDirectory().wasOk());
        ChamberAssistantService assistant(transport, root);

        beginTest("Selected folder is initialized and separated into four managed areas");
        expect(!assistant.workspaceReady());
        expect(assistant.initializeWorkspace(root));
        expect(assistant.workspaceReady());
        for (const auto* name : { "BOSS-1", "BOSS-2", "BOSS-3", "Shared" })
        {
            expect(assistant.permittedRoot().getChildFile(name).isDirectory());
            expect(assistant.permittedRoot().getChildFile(name).getChildFile("History").isDirectory());
        }

        beginTest("Settings path survives service reconstruction");
        mbp::ConfigService settings;
        expect(assistant.saveRootToSettings(settings));
        ChamberAssistantService restored(transport, base.getChildFile("temporary"));
        expect(restored.loadRootFromSettings(settings));
        expectEquals(restored.permittedRoot().getFullPathName(),
                     assistant.permittedRoot().getFullPathName());

        beginTest("Import and export round-trip actual file bytes without overwriting");
        const auto source = base.getChildFile("source file.txt");
        expect(source.replaceWithText("BOSS-3 evidence payload\nUnicode: ଓଡ଼ିଆ"));
        expect(assistant.importFile(source, "Shared/source file.txt"));
        const auto imported = assistant.permittedRoot().getChildFile("Shared/source file.txt");
        expect(imported.existsAsFile());
        expectEquals(imported.loadFileAsString(), source.loadFileAsString());
        expect(!assistant.importFile(source, "Shared/source file.txt"));
        const auto exported = base.getChildFile("exported file.txt");
        expect(assistant.exportFile("Shared/source file.txt", exported));
        expectEquals(exported.loadFileAsString(), source.loadFileAsString());
        expect(!assistant.exportFile("Shared/source file.txt", exported));

        beginTest("Chamber file transfer limit matches the shared 400 MiB project intake ceiling");
        expectEquals(ChamberAssistantService::maximumTransferBytes,
                     (juce::int64)(400LL * 1024LL * 1024LL));

        beginTest("Traversal, symbolic-link escapes and invalid root paths are rejected");
        expect(!assistant.importFile(source, "../outside.txt"));
        expect(!assistant.exportFile("../outside.txt", base.getChildFile("escape.txt")));
        expect(!assistant.setPermittedRoot(juce::File()));

        // Where the runner permits symlink creation, verify that a path which
        // looks in-root but resolves outside the selected root is rejected.
        const auto externalFolder = base.getChildFile("external-folder");
        expect(externalFolder.createDirectory().wasOk());
        const auto linkedFolder = assistant.permittedRoot()
            .getChildFile("Shared").getChildFile("linked-outside");
        if (externalFolder.createSymbolicLink(linkedFolder, false))
        {
            expect(linkedFolder.isSymbolicLink());
            expect(!assistant.importFile(source, "Shared/linked-outside/escape.txt"));
            expect(!assistant.exportFile("Shared/source file.txt",
                                         linkedFolder.getChildFile("escaped-export.txt")));
            expect(!assistant.setPermittedRoot(linkedFolder));
            expect(!externalFolder.getChildFile("escape.txt").exists());
        }

        base.deleteRecursively();
    }
};

static ChamberAssistantServiceTests chamberAssistantServiceTests;
