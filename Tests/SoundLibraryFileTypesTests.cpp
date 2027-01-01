#include <JuceHeader.h>
#include "../Source/Resources/SoundLibraryFileTypes.h"

class SoundLibraryFileTypesTests final : public juce::UnitTest
{
public:
    SoundLibraryFileTypesTests() : UnitTest("Sound Library file types", "Sound-Library") {}

    void runTest() override
    {
        using namespace mbp::resources;

        beginTest("Supported audio samples are previewable and loadable");
        for (const auto* extension : { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" })
        {
            expect(isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
        }

        beginTest("Audio extension matching is case-insensitive");
        expect(isAudioSampleExtension(".WAV"));
        expect(isAudioSampleExtension(".FlAc"));
        expect(isCataloguedLibraryExtension(".MP3"));

        beginTest("MIDI and instrument presets are catalogued but not treated as audio samples");
        for (const auto* extension : { ".mid", ".midi", ".sf2", ".sfz", ".fst", ".fxp", ".fxb", ".nki", ".nksf" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
        }

        beginTest("Unknown and executable extensions are rejected");
        for (const auto* extension : { ".txt", ".exe", ".dll", ".zip", "" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(!isCataloguedLibraryExtension(extension), extension);
        }
    }
};

static SoundLibraryFileTypesTests soundLibraryFileTypesTests;
