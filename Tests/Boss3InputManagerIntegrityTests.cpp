#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3InputManager.h"

class Boss3InputManagerIntegrityTests final : public juce::UnitTest
{
public:
    Boss3InputManagerIntegrityTests()
        : UnitTest("PRO VIDYA Input Segment Integrity", "Office-BOSS3") {}

    void runTest() override
    {
        using namespace mbp::office;
        beginTest("Staged segments load when their recorded SHA-256 matches");
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("mbp-input-integrity-" + juce::Uuid().toString().removeCharacters("{}-"));
        expect(root.createDirectory().wasOk());

        const auto source = root.getChildFile("source.txt");
        expect(source.replaceWithText("PRO VIDYA segment integrity check"));
        Boss3InputManager manager(root.getChildFile("Staging"));
        Boss3InputDescriptor staged;
        juce::String error;
        expect(manager.stage(source, staged, error), error);
        if (staged.segments.isEmpty())
        {
            root.deleteRecursively();
            return;
        }

        Boss3InputDescriptor loaded;
        expect(manager.loadStagedDescriptor(staged.inputId, loaded, error), error);
        expectEquals(loaded.segments.size(), 1);

        beginTest("Modified staged segment is rejected before processing or reassembly");
        const auto segment = staged.segments.getReference(0).file;
        expect(segment.replaceWithText("tampered segment contents"));
        Boss3InputDescriptor rejected;
        error.clear();
        expect(!manager.loadStagedDescriptor(staged.inputId, rejected, error));
        expect(error.contains("SHA-256"));

        juce::File reassembled;
        error.clear();
        expect(!manager.reassembleStagedInput(staged.inputId, reassembled, error));
        root.deleteRecursively();
    }
};

static Boss3InputManagerIntegrityTests boss3InputManagerIntegrityTests;
