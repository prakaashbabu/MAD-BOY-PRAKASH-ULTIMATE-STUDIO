#include <JuceHeader.h>
#include "../Source/Office/Future/MusicVidyaCreativeLibrary.h"

class MusicVidyaCreativeLibraryTests final : public juce::UnitTest
{
public:
    MusicVidyaCreativeLibraryTests() : UnitTest("Music Vidya Presets, Lists and Creative Knowledge", "Office-R&D") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-MV-Creative-" + juce::Uuid().toString().removeCharacters("{}-"));
        juce::String error;
        MusicVidyaCreativeLibrary library(root);
        beginTest("Create and rename independent presets and nested lists");
        expect(library.initialise(error));
        CreativePreset preset;
        expect(library.createPreset("Odia Folk", preset, error));
        CreativePreset second;
        expect(library.createPreset("Hindustani", second, error));
        expect(!library.createPreset("odia folk", second, error));
        expect(library.renamePreset(preset.id, "Odia Regional", error));
        CreativeKnowledgeList ragaList;
        expect(library.createList(preset.id, "Melody and Raga", ragaList, error));
        CreativeKnowledgeList rhythmList;
        expect(library.createList(preset.id, "Rhythm", rhythmList, error));
        expect(!library.createList(preset.id, "rhythm", rhythmList, error));
        expect(library.renameList(rhythmList.id, "Tala and Laya", error));

        beginTest("Knowledge entries require source references and bounded confidence");
        CreativeKnowledgeEntry input;
        input.listId = ragaList.id; input.title = "Candidate melodic phrase";
        input.content = "A provisional phrase contour extracted from the uploaded reference.";
        input.sourceMaterialId = "material-001"; input.sourceReference = "PDF page 12";
        input.confidence = 0.72;
        CreativeKnowledgeEntry entry;
        expect(library.addEntry(input, entry, error));
        expect(entry.state == CreativeKnowledgeState::Candidate);
        auto invalid = input; invalid.confidence = 1.2;
        CreativeKnowledgeEntry rejected;
        expect(!library.addEntry(invalid, rejected, error));

        beginTest("Only explicitly approved knowledge is exposed to composition");
        expect(library.approvedContext(preset.id).isEmpty());
        expect(library.setEntryState(entry.id, CreativeKnowledgeState::Approved, error));
        const auto context = library.approvedContext(preset.id);
        expect(context.contains("72.0%"));
        expect(context.contains("PDF page 12"));
        expect(library.creativeBrief(preset.id).contains("original motif"));
        expect(library.setEntryState(entry.id, CreativeKnowledgeState::Rejected, error));
        expect(library.approvedContext(preset.id).isEmpty());

        beginTest("Preset and list state persists across restart");
        expect(library.setEntryState(entry.id, CreativeKnowledgeState::Approved, error));
        MusicVidyaCreativeLibrary restored(root);
        expect(restored.initialise(error));
        expectEquals(static_cast<int>(restored.presets().size()), 2);
        expectEquals(static_cast<int>(restored.lists().size()), 2);
        expectEquals(static_cast<int>(restored.entries().size()), 1);
        expect(restored.approvedContext(preset.id).contains("material-001"));

        beginTest("Deleting a list removes only its knowledge entries; deleting a preset removes its lists");
        expect(restored.deleteList(ragaList.id, error));
        expectEquals(static_cast<int>(restored.entries().size()), 0);
        expectEquals(static_cast<int>(restored.lists().size()), 1);
        expect(restored.deletePreset(preset.id, error));
        expectEquals(static_cast<int>(restored.presets().size()), 1);
        expect(restored.lists().empty());
        root.deleteRecursively();
    }
};

static MusicVidyaCreativeLibraryTests musicVidyaCreativeLibraryTests;
