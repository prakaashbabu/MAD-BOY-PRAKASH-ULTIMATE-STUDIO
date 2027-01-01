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

        beginTest("Chamber command protocol creates, reads, lists and scopes real workspace files");
        auto runCommand = [&transport, &assistant, this](const juce::String& payload)
        {
            expect(transport.send(MemberId::Boss2IntelligentCore, MemberId::ChamberAssistant,
                MessageKind::Command, "Chamber integration test", payload, "chamber-e2e"));
            expectEquals(assistant.processPendingCommands(), 1);
            OfficeMessage report;
            expect(transport.tryReceive(MemberId::Boss2IntelligentCore, report));
            expect(report.kind == MessageKind::Report);
            return report.payload;
        };

        const auto created = runCommand("CREATE:BOSS-1/notes/plan.md|First draft");
        expect(created.startsWith("Created:"));
        expectEquals(root.getChildFile("BOSS-1/notes/plan.md").loadFileAsString(),
                     juce::String("First draft"));
        expectEquals(runCommand("READ:BOSS-1/notes/plan.md"), juce::String("First draft"));
        expect(runCommand("LIST:BOSS-1/notes").contains("plan.md"));
        expect(runCommand("CREATE:BOSS-1/notes/plan.md|overwrite attempt").startsWith("Rejected:"));
        expectEquals(root.getChildFile("BOSS-1/notes/plan.md").loadFileAsString(),
                     juce::String("First draft"));
        expect(runCommand("CREATE:BOSS-1/notes/payload.exe|not text").startsWith("Rejected:"));
        expect(runCommand("CREATE:../outside.md|blocked").startsWith("Rejected:"));

        beginTest("Scoped BOSS operations stay inside their own area and keep an audit history");
        expect(runCommand("BOSS-3|CREATE:research/field-notes.md|Odia and Sambalpuri source notes")
            .startsWith("Created:"));
        expectEquals(root.getChildFile("BOSS-3/research/field-notes.md").loadFileAsString(),
                     juce::String("Odia and Sambalpuri source notes"));
        expect(runCommand("BOSS-3|HISTORY").contains("CREATE:research/field-notes.md"));

        beginTest("Auto-name and batch-create commands write multiple bounded text files");
        const auto autoCreated = runCommand("BOSS-2|CREATE_AUTO:History|meeting notes|md|Agenda");
        expect(autoCreated.startsWith("Created:"));
        expect(root.getChildFile(autoCreated.fromFirstOccurrenceOf("Created: ", false, false)).existsAsFile());
        const auto batchCreated = runCommand(
            "BATCH_CREATE:Shared/imported|[{\"name\":\"one\",\"extension\":\"txt\",\"content\":\"alpha\"},"
            "{\"name\":\"two\",\"extension\":\"md\",\"content\":\"beta\"}]");
        expect(batchCreated.startsWith("Batch created 2 files:"));
        expectEquals(root.getChildFile("Shared/imported").findChildFiles(
            juce::File::findFiles, false, "*.txt").size(), 1);
        expectEquals(root.getChildFile("Shared/imported").findChildFiles(
            juce::File::findFiles, false, "*.md").size(), 1);

        beginTest("Chamber file transfer limit matches the shared 400 MiB project intake ceiling");
        expectEquals(ChamberAssistantService::maximumTransferBytes,
                     (juce::int64)(400LL * 1024LL * 1024LL));

        beginTest("Traversal, symbolic-link escapes and invalid root paths are rejected");
        expect(!assistant.importFile(source, "../outside.txt"));
        expect(!assistant.exportFile("../outside.txt", base.getChildFile("escape.txt")));
        expect(!assistant.setPermittedRoot(juce::File()));
        expect(assistant.initializeWorkspace(root));

        const auto regularFileRoot = base.getChildFile("not-a-workspace");
        expect(regularFileRoot.replaceWithText("not a directory"));
        expect(!assistant.initializeWorkspace(regularFileRoot));
        expect(assistant.initializeWorkspace(root));

        const auto externalFolder = base.getChildFile("external-folder");
        expect(externalFolder.createDirectory().wasOk());

        beginTest("Pre-existing managed-area symlinks are rejected before creating history folders");
        const auto symlinkManagedRoot = base.getChildFile("symlink-managed-root");
        const auto symlinkManagedTarget = base.getChildFile("symlink-managed-target");
        expect(symlinkManagedRoot.createDirectory().wasOk());
        expect(symlinkManagedTarget.createDirectory().wasOk());
        const auto managedAreaLink = symlinkManagedRoot.getChildFile("BOSS-1");
        if (symlinkManagedTarget.createSymbolicLink(managedAreaLink, false))
        {
            expect(managedAreaLink.isSymbolicLink());
            expect(!assistant.initializeWorkspace(symlinkManagedRoot));
            expect(!symlinkManagedTarget.getChildFile("History").exists());
        }
        expect(assistant.initializeWorkspace(root));

        beginTest("Scoped audit history refuses a symlink that points outside the workspace");
        const auto historyFile = root.getChildFile("BOSS-3/History/assistant-history.log");
        historyFile.deleteFile();
        const auto externalHistory = externalFolder.getChildFile("external-history.log");
        if (externalHistory.createSymbolicLink(historyFile, false))
        {
            expect(historyFile.isSymbolicLink());
            const auto response = runCommand("BOSS-3|LIST");
            expect(response.startsWith("Rejected:"));
            expect(!externalHistory.existsAsFile());
            historyFile.deleteFile();
        }
        expect(assistant.initializeWorkspace(root));

        // Where the runner permits symlink creation, verify that a path which
        // looks in-root but resolves outside the selected root is rejected.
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

            // A symlink selected as the workspace root must be rejected
            // before any managed directory is created in its external target.
            expect(!externalFolder.getChildFile("BOSS-1").exists());
            expect(!assistant.initializeWorkspace(linkedFolder));
            expect(!externalFolder.getChildFile("BOSS-1").exists());
        }

        base.deleteRecursively();
    }
};

static ChamberAssistantServiceTests chamberAssistantServiceTests;
