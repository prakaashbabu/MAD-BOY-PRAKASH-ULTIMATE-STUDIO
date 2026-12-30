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

        beginTest("Multi-segment streaming layout reassembles byte-for-byte across overlapping windows");
        {
            const auto multiSource = root.getChildFile("multi-segment.wav");
            constexpr juce::int64 sourceBytes = 15LL * 1024LL * 1024LL + 123;
            constexpr int bufferBytes = 256 * 1024;
            juce::HeapBlock<char> buffer(bufferBytes);
            auto output = multiSource.createOutputStream();
            expect(output != nullptr && output->openedOk());
            if (output != nullptr && output->openedOk())
            {
                juce::int64 written = 0;
                int chunkIndex = 0;
                while (written < sourceBytes)
                {
                    const int count = static_cast<int>(juce::jmin<juce::int64>(bufferBytes, sourceBytes - written));
                    for (int i = 0; i < count; ++i)
                        buffer[i] = static_cast<char>((i * 31 + chunkIndex * 17) & 0xff);
                    expect(output->write(buffer.getData(), static_cast<size_t>(count)));
                    written += count;
                    ++chunkIndex;
                }
                output->flush();
                expect(output->getStatus().wasOk());
                output.reset();
            }

            Boss3InputManager multiManager(root.getChildFile("Staging-Multi"));
            Boss3InputDescriptor multiStaged;
            error.clear();
            expect(multiManager.stage(multiSource, multiStaged, error), error);
            expectEquals(multiStaged.segments.size(), 3);
            if (multiStaged.segments.size() == 3)
            {
                expectEquals(multiStaged.segments.getReference(0).sourceOffset, static_cast<juce::int64>(0));
                expectEquals(multiStaged.segments.getReference(1).sourceOffset, 7LL * 1024LL * 1024LL);
                expectEquals(multiStaged.segments.getReference(2).sourceOffset, 14LL * 1024LL * 1024LL);
                expectEquals(multiStaged.segments.getReference(0).byteCount, 8LL * 1024LL * 1024LL);
                expectEquals(multiStaged.segments.getReference(1).byteCount, 8LL * 1024LL * 1024LL);
                expectEquals(multiStaged.segments.getReference(2).byteCount, 1LL * 1024LL * 1024LL + 123);
            }

            juce::File reconstructed;
            error.clear();
            expect(multiManager.reassembleStagedInput(multiStaged.inputId, reconstructed, error), error);
            expect(reconstructed.existsAsFile());
            if (reconstructed.existsAsFile())
            {
                expectEquals(reconstructed.getSize(), sourceBytes);
                expectEquals(juce::SHA256(reconstructed).toHexString(), juce::SHA256(multiSource).toHexString());
            }

            const auto recovery = juce::JSON::parse(multiManager.inspectStagingRecovery());
            auto* recoveryObject = recovery.getDynamicObject();
            expect(recoveryObject != nullptr);
            if (recoveryObject != nullptr)
            {
                expectEquals(static_cast<int>(recoveryObject->getProperty("completeCount")), 1);
                expectEquals(static_cast<int>(recoveryObject->getProperty("invalidCount")), 0);
            }

            const auto stagedFolder = multiStaged.manifestFile.getParentDirectory();
            const auto unexpected = stagedFolder.getChildFile("unexpected.bin");
            expect(unexpected.replaceWithText("unexpected"));
            const auto damagedRecovery = juce::JSON::parse(multiManager.inspectStagingRecovery());
            auto* damagedObject = damagedRecovery.getDynamicObject();
            expect(damagedObject != nullptr);
            if (damagedObject != nullptr)
                expectEquals(static_cast<int>(damagedObject->getProperty("invalidCount")), 1);
            expect(unexpected.existsAsFile());
        }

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
