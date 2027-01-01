#include <JuceHeader.h>
#include "../Source/Resources/SoundLibraryFileTypes.h"
#include "../Source/Resources/SfzPreset.h"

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


        beginTest("SFZ single-region mapping resolves sample and key range");
        const auto sfzFile=juce::File::createTempFile(".sfz");
        const auto sampleFile=sfzFile.getSiblingFile(sfzFile.getFileNameWithoutExtension()+".wav");
        expect(sampleFile.replaceWithText("fixture"));
        expect(sfzFile.replaceWithText("<group> lovel=1\n<region> sample="+sampleFile.getFileName()+" lokey=48 hikey=84 pitch_keycenter=60 volume=-6"));
        SfzSingleRegion region; juce::String sfzReport;
        expect(parseSfzSingleRegion(sfzFile,region,sfzReport),sfzReport);
        expectEquals(region.lowKey,48); expectEquals(region.highKey,84); expectEquals(region.rootKey,60);
        expect(!sfzRegionContainsNote(region,47));
        expect(sfzRegionContainsNote(region,48));
        expect(sfzRegionContainsNote(region,60));
        expect(sfzRegionContainsNote(region,84));
        expect(!sfzRegionContainsNote(region,85));
        expectWithinAbsoluteError(region.volumeDb,-6.0f,0.0001f);
        expectEquals(region.sampleFile.getFullPathName(),sampleFile.getFullPathName());
        sfzFile.deleteFile(); sampleFile.deleteFile();

        beginTest("SFZ key opcodes accept MIDI numbers and pitch names");
        int parsedKey = -1;
        expect(parseSfzMidiKey("60", parsedKey)); expectEquals(parsedKey, 60);
        expect(parseSfzMidiKey("C4", parsedKey)); expectEquals(parsedKey, 60);
        expect(parseSfzMidiKey("C#4", parsedKey)); expectEquals(parsedKey, 61);
        expect(parseSfzMidiKey("Db4", parsedKey)); expectEquals(parsedKey, 61);
        expect(parseSfzMidiKey("G9", parsedKey)); expectEquals(parsedKey, 127);
        expect(!parseSfzMidiKey("H4", parsedKey));
        expect(!parseSfzMidiKey("C10", parsedKey));
        expect(!parseSfzMidiKey("128", parsedKey));

        beginTest("SFZ parser handles multiline opcodes, quoted sample paths and comments");
        const auto spacedSample = sfzFile.getSiblingFile("fixture sample.wav");
        expect(spacedSample.replaceWithText("fixture"));
        expect(sfzFile.replaceWithText(
            "<group> // group comment\n"
            "<region> /* region comment */\n"
            "sample=\"" + spacedSample.getFileName() + "\"\n"
            "lokey=C3 hikey=C5 pitch_keycenter=C4 volume=-3\n"));
        expect(parseSfzSingleRegion(sfzFile, region, sfzReport), sfzReport);
        expectEquals(region.sampleFile.getFullPathName(), spacedSample.getFullPathName());
        expectEquals(region.lowKey, 48);
        expectEquals(region.highKey, 72);
        expectEquals(region.rootKey, 60);
        expectWithinAbsoluteError(region.volumeDb, -3.0f, 0.0001f);
        sfzFile.deleteFile();
        spacedSample.deleteFile();

        beginTest("SFZ multi-region files are rejected");
        const auto multiSfz=juce::File::createTempFile(".sfz");
        expect(multiSfz.replaceWithText("<region> sample=one.wav lokey=0 hikey=60\n<region> sample=two.wav lokey=61 hikey=127"));
        expect(!parseSfzSingleRegion(multiSfz,region,sfzReport));
        expect(sfzReport.contains("one region")); multiSfz.deleteFile();

        beginTest("SFZ invalid key range and volume are rejected");
        const auto invalidSfz=juce::File::createTempFile(".sfz");
        expect(invalidSfz.replaceWithText("<region> sample=missing.wav lokey=90 hikey=20 pitch_keycenter=60"));
        expect(!parseSfzSingleRegion(invalidSfz,region,sfzReport));
        expect(sfzReport.contains("invalid key range")||sfzReport.contains("existing supported"));
        expect(invalidSfz.replaceWithText("<region> sample=missing.wav volume=99"));
        expect(!parseSfzSingleRegion(invalidSfz,region,sfzReport));
        expect(sfzReport.contains("volume")); invalidSfz.deleteFile();


        beginTest("Sample instrument release envelope reaches exact silence");
        expectWithinAbsoluteError(linearReleaseGain(4, 4), 1.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(3, 4), 2.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(2, 4), 1.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(1, 4), 0.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(1, 1), 0.0f, 0.0001f);
    }
};

static SoundLibraryFileTypesTests soundLibraryFileTypesTests;
