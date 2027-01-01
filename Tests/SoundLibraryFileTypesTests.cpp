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
            expect(matchesLibraryCategory(extension, 1), extension);
            expect(!matchesLibraryCategory(extension, 2), extension);
            expect(!matchesLibraryCategory(extension, 3), extension);
        }

        beginTest("Audio extension matching is case-insensitive");
        expect(isAudioSampleExtension(".WAV"));
        expect(isAudioSampleExtension(".FlAc"));
        expect(isCataloguedLibraryExtension(".MP3"));

        beginTest("MIDI files are isolated by the MIDI filter");
        for (const auto* extension : { ".mid", ".midi" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
            expect(matchesLibraryCategory(extension, 2), extension);
            expect(!matchesLibraryCategory(extension, 1), extension);
            expect(!matchesLibraryCategory(extension, 3), extension);
        }

        beginTest("Preset formats are isolated by the preset filter");
        for (const auto* extension : { ".sf2", ".sfz", ".fst", ".fxp", ".fxb", ".nki", ".nksf" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
            expect(matchesLibraryCategory(extension, 3), extension);
            expect(!matchesLibraryCategory(extension, 1), extension);
            expect(!matchesLibraryCategory(extension, 2), extension);
        }

        beginTest("All category includes each catalogued format only");
        for (const auto* extension : { ".wav", ".mid", ".sf2" })
            expect(matchesLibraryCategory(extension, 0), extension);
        for (const auto* extension : { ".txt", ".exe", ".dll", ".zip", "" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(!isCataloguedLibraryExtension(extension), extension);
            expect(!matchesLibraryCategory(extension, 0), extension);
        }
        expect(!matchesLibraryCategory(".wav", 99));
    }
};

static SoundLibraryFileTypesTests soundLibraryFileTypesTests;
