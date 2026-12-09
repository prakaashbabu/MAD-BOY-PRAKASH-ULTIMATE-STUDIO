#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeRuntime.h"

class OfficePhase2IntegrationTests final : public juce::UnitTest
{
public:
    OfficePhase2IntegrationTests()
        : UnitTest("Office Phase 2 service integration", "Office")
    {
    }

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("MBP_OfficePhase2Integration");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        const auto assistantRoot = root.getChildFile("assistant");
        expect(assistantRoot.createDirectory().wasOk());
        const auto persistence = root.getChildFile("office-events.jsonl");
        OfficeRuntime runtime(assistantRoot, persistence);

        beginTest("Runtime exposes the BOSS-2 dashboard");
        expect(runtime.workflowReport().contains("BOSS-2 WORKFLOW DASHBOARD"));
        expect(runtime.workflowReport().contains("Total tasks: 0"));

        beginTest("BOSS-3 evidence register saves and reloads");
        EvidenceEntry entry;
        entry.claim = "The project has an offline MIDI exporter.";
        entry.source = "Local integration test";
        entry.method = "Read implementation and run test";
        entry.notes = "Test fixture; not external validation.";
        entry.confidence = EvidenceConfidence::Medium;
        expect(runtime.evidenceRegister().add(entry));
        const auto evidenceFile = root.getChildFile("evidence.json");
        expect(runtime.evidenceRegister().save(evidenceFile));
        Boss3EvidenceRegister loaded;
        expect(loaded.load(evidenceFile));
        expectEquals(static_cast<int>(loaded.entries().size()), 1);
        expectEquals(loaded.entries().front().claim, entry.claim);

        beginTest("Chamber project service confines and creates text files");
        juce::String error;
        expect(runtime.chamberFiles().create("notes/phase2.txt", "Office services connected.", &error));
        expect(runtime.chamberFiles().read("notes/phase2.txt").contains("Office services connected."));
        expect(!runtime.chamberFiles().create("../escape.txt", "blocked", &error));
        expect(!runtime.chamberFiles().create("notes/phase2.txt", "must not overwrite", &error));

        beginTest("BOSS-1 exports a readable multi-track Standard MIDI file");
        CompositionBrief brief;
        brief.objective = "Integration test";
        brief.style = "folk";
        brief.tempo = "108 BPM";
        const auto midiFile = root.getChildFile("phase2-test.mid");
        Boss1MidiComposer::Options options;
        options.bars = 2;
        expect(runtime.exportCompositionMidi(brief, midiFile, options, &error));
        expect(midiFile.existsAsFile());
        juce::FileInputStream input(midiFile);
        expect(input.openedOk());
        juce::MidiFile parsed;
        expect(parsed.readFrom(input));
        expectEquals(parsed.getNumTracks(), 5);

        root.deleteRecursively();
    }
};

static OfficePhase2IntegrationTests officePhase2IntegrationTests;
