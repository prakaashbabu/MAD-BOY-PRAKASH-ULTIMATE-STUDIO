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

        beginTest("Extracted PDF pages become provisional source-linked knowledge");
        CreativePreset inbox;
        expect(library.createPreset("Research Inbox", inbox, error));
        const auto imported = library.importExtractedText("Research Inbox", "PDF Sources", "pdf-source-9",
            "pdf", "Title page\fRaga Bhairavi uses komal swaras and a defined melodic grammar.\f"
                   "Keharwa tala contains eight matras.", error);
        expectEquals(imported, 2);
        bool pageTwo = false, pageThree = false;
        for (const auto& candidate : library.entries())
        {
            pageTwo = pageTwo || candidate.sourceReference == "PDF page 2";
            pageThree = pageThree || candidate.sourceReference == "PDF page 3";
            if (candidate.sourceReference == "PDF page 2")
                expect(candidate.title.containsIgnoreCase("Raga / swara evidence candidate"));
            if (candidate.sourceMaterialId == "pdf-source-9")
            {
                expect(candidate.content.startsWith("UNVERIFIED EXTRACTED PASSAGE"));
                expect(candidate.state == CreativeKnowledgeState::Candidate);
                expect(candidate.confidence < 0.5);
            }
            if (candidate.sourceReference == "PDF page 3")
                expect(candidate.title.containsIgnoreCase("Tala / matra evidence candidate"));
        }
        expect(pageTwo && pageThree);

        beginTest("Duplicate preset and move lists preserve evidence references");
        CreativePreset copy;
        expect(library.duplicatePreset(preset.id, "Odia Folk Copy", copy, error));
        expect(library.moveList(rhythmList.id, second.id, error));
        bool moved = false;
        for (const auto& list : library.lists())
            if (list.id == rhythmList.id && list.presetId == second.id) moved = true;
        expect(moved);

        beginTest("Preset and list state persists across restart");
        expect(library.setEntryState(entry.id, CreativeKnowledgeState::Approved, error));
        MusicVidyaCreativeLibrary restored(root);
        expect(restored.initialise(error));
        expectEquals(static_cast<int>(restored.presets().size()), 4);
        expectEquals(static_cast<int>(restored.lists().size()), 5);
        expectEquals(static_cast<int>(restored.entries().size()), 4);
        expect(restored.approvedContext(preset.id).contains("material-001"));

        beginTest("Deleting a list removes only its knowledge entries; deleting a preset removes its lists");
        expect(restored.deleteList(ragaList.id, error));
        expectEquals(static_cast<int>(restored.entries().size()), 3);
        expectEquals(static_cast<int>(restored.lists().size()), 4);
        expect(restored.deletePreset(preset.id, error));
        expectEquals(static_cast<int>(restored.presets().size()), 3);
        expectEquals(static_cast<int>(restored.lists().size()), 4);
        root.deleteRecursively();
    }
};

static MusicVidyaCreativeLibraryTests musicVidyaCreativeLibraryTests;
