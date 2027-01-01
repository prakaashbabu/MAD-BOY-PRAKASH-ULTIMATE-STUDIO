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

        beginTest("Sample instrument controls clamp to safe musical ranges");
        SoundLibraryInstrumentSettings settings { -8, 1.8f, -100, 9000 };
        settings = clampInstrumentSettings(settings);
        expectEquals(settings.rootNote, 0);
        expectWithinAbsoluteError(settings.gain, 1.0f, 0.0001f);
        expectEquals(settings.attackMs, 0);
        expectEquals(settings.releaseMs, 5000);
        settings = clampInstrumentSettings({ 60, -0.5f, 10, 250 });
        expectEquals(settings.rootNote, 60);
        expectWithinAbsoluteError(settings.gain, 0.0f, 0.0001f);
        expectEquals(settings.attackMs, 10);
        expectEquals(settings.releaseMs, 250);

        beginTest("Root-note pitch mapping is chromatic and octave-correct");
        expectWithinAbsoluteError(samplePitchRatio(60, 60), 1.0, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(72, 60), 2.0, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(48, 60), 0.5, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(61, 60), std::pow(2.0, 1.0 / 12.0), 0.000001);

        beginTest("Sample instrument attack envelope is monotonic and reaches unity");
        expectWithinAbsoluteError(linearAttackGain(4, 4), 0.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(3, 4), 1.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(2, 4), 2.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(1, 4), 1.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(1, 1), 1.0f, 0.0001f);

        beginTest("Sample instrument release envelope reaches exact silence");
        expectWithinAbsoluteError(linearReleaseGain(4, 4), 1.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(3, 4), 2.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(2, 4), 1.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(1, 4), 0.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(1, 1), 0.0f, 0.0001f);
    }
};

static SoundLibraryFileTypesTests soundLibraryFileTypesTests;
