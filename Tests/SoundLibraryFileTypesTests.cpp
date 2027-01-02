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

        std::cout << "[SOUND TEST] SFZ tokenizer enforces bounded token count and token length" << std::endl;


        beginTest("SFZ tokenizer enforces bounded token count and token length");
        bool tokenLimitExceeded = false;
        const auto oversizedToken = tokenizeSfz(std::string(4097, 'x'), &tokenLimitExceeded);
        expect(tokenLimitExceeded);
        expect(oversizedToken.empty());
        std::string oversizedTokenList;
        for (int i = 0; i < 16385; ++i)
            oversizedTokenList += "x ";
        tokenLimitExceeded = false;
        const auto tooManyTokens = tokenizeSfz(oversizedTokenList, &tokenLimitExceeded);
        expect(tokenLimitExceeded);
        expect(tooManyTokens.empty());
        tokenLimitExceeded = false;
        const auto boundedTokens = tokenizeSfz("<region> sample=short.wav", &tokenLimitExceeded);
        expect(!tokenLimitExceeded);
        expectEquals(static_cast<int>(boundedTokens.size()), 2);
        const auto tokenLimitSfz = juce::File::createTempFile(".sfz");
        expect(tokenLimitSfz.replaceWithText("<region> sample=" + juce::String::repeatedString("x", 4097) + ".wav"));
        SfzPreset tokenLimitPreset;
        juce::String tokenLimitReport;
        expect(!parseSfzPreset(tokenLimitSfz, tokenLimitPreset, tokenLimitReport));
        expect(tokenLimitReport.contains("token count exceeds"));
        tokenLimitSfz.deleteFile();

        std::cout << "[SOUND TEST] Pitch and amplitude tracking clamp hostile MIDI note integers safely" << std::endl;


        beginTest("Pitch and amplitude tracking clamp hostile MIDI note integers safely");
        expectWithinAbsoluteError(samplePitchRatio(std::numeric_limits<int>::min(), 60), std::pow(2.0, -60.0 / 12.0), 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(std::numeric_limits<int>::max(), 60), std::pow(2.0, 67.0 / 12.0), 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(60, std::numeric_limits<int>::min()), 32.0, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(60, std::numeric_limits<int>::max()), std::pow(2.0, -67.0 / 12.0), 0.000001);
        expectWithinAbsoluteError(amplitudeKeyTrackGain(std::numeric_limits<int>::min(), 60, 1.0f),
                                  juce::Decibels::decibelsToGain(-60.0f), 0.0001f);
        expectWithinAbsoluteError(amplitudeKeyTrackGain(std::numeric_limits<int>::max(), 60, 1.0f),
                                  juce::Decibels::decibelsToGain(67.0f), 0.0001f);

        std::cout << "[SOUND TEST] Supported audio samples are previewable and loadable" << std::endl;


        beginTest("Supported audio samples are previewable and loadable");
        for (const auto* extension : { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" })
        {
            expect(isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
            expect(matchesLibraryCategory(extension, 1), extension);
            expect(!matchesLibraryCategory(extension, 2), extension);
            expect(!matchesLibraryCategory(extension, 3), extension);
        }

        std::cout << "[SOUND TEST] Audio extension matching is case-insensitive" << std::endl;


        beginTest("Audio extension matching is case-insensitive");
        expect(isAudioSampleExtension(".WAV"));
        expect(isAudioSampleExtension(".FlAc"));
        expect(isCataloguedLibraryExtension(".MP3"));

        std::cout << "[SOUND TEST] MIDI files are isolated by the MIDI filter" << std::endl;


        beginTest("MIDI files are isolated by the MIDI filter");
        for (const auto* extension : { ".mid", ".midi" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
            expect(matchesLibraryCategory(extension, 2), extension);
            expect(!matchesLibraryCategory(extension, 1), extension);
            expect(!matchesLibraryCategory(extension, 3), extension);
        }

        std::cout << "[SOUND TEST] Preset formats are isolated by the preset filter" << std::endl;


        beginTest("Preset formats are isolated by the preset filter");
        for (const auto* extension : { ".sf2", ".sfz", ".fst", ".fxp", ".fxb", ".nki", ".nksf" })
        {
            expect(!isAudioSampleExtension(extension), extension);
            expect(isCataloguedLibraryExtension(extension), extension);
            expect(matchesLibraryCategory(extension, 3), extension);
            expect(!matchesLibraryCategory(extension, 1), extension);
            expect(!matchesLibraryCategory(extension, 2), extension);
        }

        std::cout << "[SOUND TEST] All category includes each catalogued format only" << std::endl;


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

        std::cout << "[SOUND TEST] Sound Library byte limits and decoded-memory arithmetic are overflow-safe" << std::endl;


        beginTest("Sound Library byte limits and decoded-memory arithmetic are overflow-safe");
        expect(isWithinByteLimit(1, maximumSoundLibraryFileBytes));
        expect(isWithinByteLimit(maximumSoundLibraryFileBytes, maximumSoundLibraryFileBytes));
        expect(!isWithinByteLimit(0, maximumSoundLibraryFileBytes));
        expect(!isWithinByteLimit(-1, maximumSoundLibraryFileBytes));
        expect(!isWithinByteLimit(maximumSoundLibraryFileBytes + 1, maximumSoundLibraryFileBytes));
        expect(!isWithinByteLimit(1, 0));
        expect(!wouldExceedByteLimit(0, 1, 10));
        expect(!wouldExceedByteLimit(5, 5, 10));
        expect(wouldExceedByteLimit(5, 6, 10));
        expect(wouldExceedByteLimit(std::numeric_limits<std::int64_t>::max(), 1, 10));
        expect(wouldExceedByteLimit(-1, 1, 10));
        std::int64_t decodedBytes = -1;
        expect(calculateDecodedAudioBytes(2, 1024, 8192, decodedBytes));
        expectEquals(decodedBytes, static_cast<std::int64_t>(8192));
        expect(!calculateDecodedAudioBytes(0, 1024, 8192, decodedBytes));
        expectEquals(decodedBytes, static_cast<std::int64_t>(0));
        expect(!calculateDecodedAudioBytes(2, std::numeric_limits<std::int64_t>::max(), 8192, decodedBytes));
        expectEquals(decodedBytes, static_cast<std::int64_t>(0));
        expect(!calculateDecodedAudioBytes(2, 1024, 8191, decodedBytes));
        expectEquals(decodedBytes, static_cast<std::int64_t>(0));

        std::cout << "[SOUND TEST] Sound Library reader metadata uses one bounded policy for preview and instruments" << std::endl;


        beginTest("Sound Library reader metadata uses one bounded policy for preview and instruments");
        expect(isSupportedSoundLibraryReaderMetadata(1, 44100.0, 44100));
        expect(isSupportedSoundLibraryReaderMetadata(2, 384000.0, 46080000));
        expect(!isSupportedSoundLibraryReaderMetadata(0, 44100.0, 44100));
        expect(!isSupportedSoundLibraryReaderMetadata(3, 44100.0, 44100));
        expect(!isSupportedSoundLibraryReaderMetadata(2, 7999.0, 44100));
        expect(!isSupportedSoundLibraryReaderMetadata(2, 384001.0, 44100));
        expect(!isSupportedSoundLibraryReaderMetadata(2, std::numeric_limits<double>::infinity(), 44100));
        expect(!isSupportedSoundLibraryReaderMetadata(2, 44100.0, 0));
        expect(!isSupportedSoundLibraryReaderMetadata(2, 44100.0, std::numeric_limits<std::int64_t>::max()));

        std::cout << "[SOUND TEST] Sample instrument controls clamp to safe musical ranges" << std::endl;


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

        std::cout << "[SOUND TEST] Decoded audio buffers replace non-finite samples and bound extreme peaks" << std::endl;


        beginTest("Decoded audio buffers replace non-finite samples and bound extreme peaks");
        juce::AudioBuffer<float> decodedAudio(2, 6);
        decodedAudio.setSample(0, 0, 0.5f);
        decodedAudio.setSample(0, 1, std::numeric_limits<float>::quiet_NaN());
        decodedAudio.setSample(0, 2, std::numeric_limits<float>::infinity());
        decodedAudio.setSample(0, 3, -std::numeric_limits<float>::infinity());
        decodedAudio.setSample(0, 4, 1000.0f);
        decodedAudio.setSample(0, 5, -1000.0f);
        decodedAudio.setSample(1, 0, -0.25f);
        sanitizeDecodedAudioBuffer(decodedAudio);
        expectWithinAbsoluteError(decodedAudio.getSample(0, 0), 0.5f, 0.0001f);
        expectWithinAbsoluteError(decodedAudio.getSample(0, 1), 0.0f, 0.0001f);
        expectWithinAbsoluteError(decodedAudio.getSample(0, 2), 0.0f, 0.0001f);
        expectWithinAbsoluteError(decodedAudio.getSample(0, 3), 0.0f, 0.0001f);
        expectWithinAbsoluteError(decodedAudio.getSample(0, 4), 16.0f, 0.0001f);
        expectWithinAbsoluteError(decodedAudio.getSample(0, 5), -16.0f, 0.0001f);
        expectWithinAbsoluteError(decodedAudio.getSample(1, 0), -0.25f, 0.0001f);
        expect(std::isfinite(decodedAudio.getSample(0, 1)));

        std::cout << "[SOUND TEST] SFZ loop interpolation wraps the adjacent frame across the loop seam" << std::endl;


        beginTest("SFZ loop interpolation wraps the adjacent frame across the loop seam");
        auto interpolationFrames = sampleInterpolationIndices(5.25, 0, 8, 4, true);
        expectEquals(interpolationFrames[0], 5);
        expectEquals(interpolationFrames[1], 6);
        interpolationFrames = sampleInterpolationIndices(7.75, 0, 8, 4, true);
        expectEquals(interpolationFrames[0], 7);
        expectEquals(interpolationFrames[1], 4);
        interpolationFrames = sampleInterpolationIndices(7.75, 0, 8, 4, false);
        expectEquals(interpolationFrames[0], 7);
        expectEquals(interpolationFrames[1], 7);
        interpolationFrames = sampleInterpolationIndices(std::numeric_limits<double>::quiet_NaN(), 2, 8, 4, true);
        expectEquals(interpolationFrames[0], 2);
        expectEquals(interpolationFrames[1], 3);

        std::cout << "[SOUND TEST] SFZ exclusive classes choke only matching voices on the same MIDI channel" << std::endl;


        beginTest("SFZ exclusive classes choke only matching voices on the same MIDI channel");
        expect(shouldChokeExclusiveVoice(true, 1, 7, 1, 7));
        expect(!shouldChokeExclusiveVoice(true, 2, 7, 1, 7));
        expect(!shouldChokeExclusiveVoice(true, 1, 6, 1, 7));
        expect(!shouldChokeExclusiveVoice(false, 1, 7, 1, 7));
        expect(!shouldChokeExclusiveVoice(true, 1, 7, 1, 0));
        expect(!shouldChokeExclusiveVoice(true, 1, 0, 1, 7));

        std::cout << "[SOUND TEST] MIDI modulation wheel controls bounded vibrato pitch" << std::endl;


        beginTest("MIDI modulation wheel controls bounded vibrato pitch");
        expectWithinAbsoluteError(modulationPitchRatio(0, 0.0), 1.0, 0.000001);
        expectWithinAbsoluteError(modulationPitchRatio(127, 0.0), 1.0, 0.000001);
        expectWithinAbsoluteError(modulationPitchRatio(127, juce::MathConstants<double>::halfPi),
                                  std::pow(2.0, 50.0 / 1200.0), 0.000001);
        expectWithinAbsoluteError(modulationPitchRatio(127, -juce::MathConstants<double>::halfPi),
                                  std::pow(2.0, -50.0 / 1200.0), 0.000001);
        expectWithinAbsoluteError(modulationPitchRatio(64, juce::MathConstants<double>::halfPi),
                                  std::pow(2.0, (64.0 / 127.0) * 50.0 / 1200.0), 0.000001);
        expectWithinAbsoluteError(modulationPitchRatio(200, juce::MathConstants<double>::halfPi),
                                  std::pow(2.0, 50.0 / 1200.0), 0.000001);

        std::cout << "[SOUND TEST] MIDI channel volume and expression multiply independently with neutral defaults" << std::endl;


        beginTest("MIDI channel volume and expression multiply independently with neutral defaults");
        expectWithinAbsoluteError(midiChannelGain(127, 127), 1.0f, 0.0001f);
        expectWithinAbsoluteError(midiChannelGain(0, 127), 0.0f, 0.0001f);
        expectWithinAbsoluteError(midiChannelGain(127, 0), 0.0f, 0.0001f);
        expectWithinAbsoluteError(midiChannelGain(64, 127), 64.0f / 127.0f, 0.0001f);
        expectWithinAbsoluteError(midiChannelGain(127, 64), 64.0f / 127.0f, 0.0001f);
        expectWithinAbsoluteError(midiChannelGain(64, 64), (64.0f / 127.0f) * (64.0f / 127.0f), 0.0001f);
        expectWithinAbsoluteError(midiChannelGain(-10, 200), 0.0f, 0.0001f);

        std::cout << "[SOUND TEST] SFZ stereo pan preserves centre image and attenuates opposite side" << std::endl;


        beginTest("SFZ stereo pan preserves centre image and attenuates opposite side");
        auto panGains = stereoBalanceGains(0.0f);
        expectWithinAbsoluteError(panGains.left, 1.0f, 0.0001f);
        expectWithinAbsoluteError(panGains.right, 1.0f, 0.0001f);
        panGains = stereoBalanceGains(-100.0f);
        expectWithinAbsoluteError(panGains.left, 1.0f, 0.0001f);
        expectWithinAbsoluteError(panGains.right, 0.0f, 0.0001f);
        panGains = stereoBalanceGains(100.0f);
        expectWithinAbsoluteError(panGains.left, 0.0f, 0.0001f);
        expectWithinAbsoluteError(panGains.right, 1.0f, 0.0001f);
        panGains = stereoBalanceGains(std::numeric_limits<float>::quiet_NaN());
        expectWithinAbsoluteError(panGains.left, 1.0f, 0.0001f);
        expectWithinAbsoluteError(panGains.right, 1.0f, 0.0001f);

        std::cout << "[SOUND TEST] Root-note pitch mapping is chromatic and octave-correct" << std::endl;


        beginTest("Root-note pitch mapping is chromatic and octave-correct");
        expectWithinAbsoluteError(samplePitchRatio(60, 60), 1.0, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(72, 60), 2.0, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(48, 60), 0.5, 0.000001);
        expectWithinAbsoluteError(samplePitchRatio(61, 60), std::pow(2.0, 1.0 / 12.0), 0.000001);

        std::cout << "[SOUND TEST] Sample instrument attack envelope is monotonic and reaches unity" << std::endl;


        beginTest("Sample instrument attack envelope is monotonic and reaches unity");
        expectWithinAbsoluteError(linearAttackGain(4, 4), 0.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(3, 4), 1.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(2, 4), 2.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(1, 4), 1.0f, 0.0001f);
        expectWithinAbsoluteError(linearAttackGain(1, 1), 1.0f, 0.0001f);


        std::cout << "[SOUND TEST] Overlapping same-pitch notes release one oldest voice per note-off" << std::endl;



        beginTest("Overlapping same-pitch notes release one oldest voice per note-off");
        struct VoiceFixture { bool active; bool keyDown; int midiChannel; int midiNote; std::uint64_t startOrder; };
        std::array<VoiceFixture, 4> voices {{
            { true, true, 1, 60, 10 }, { true, true, 1, 60, 20 },
            { true, true, 2, 60, 30 }, { true, true, 1, 62, 40 }
        }};
        auto selectedVoice = findOldestMatchingVoiceIndex(voices, 1, 60);
        expectEquals(static_cast<int>(selectedVoice), 0);
        // A released voice remains active while its envelope tail renders.
        // It must no longer consume the next overlapping note-off.
        voices[selectedVoice].keyDown = false;
        expect(voices[selectedVoice].active);
        selectedVoice = findOldestMatchingVoiceIndex(voices, 1, 60);
        expectEquals(static_cast<int>(selectedVoice), 1);
        voices[selectedVoice].keyDown = false;
        expectEquals(static_cast<int>(findOldestMatchingVoiceIndex(voices, 1, 60)),
                     static_cast<int>(voices.size()));
        expectEquals(static_cast<int>(findOldestMatchingVoiceIndex(voices, 2, 60)), 2);
        expectEquals(static_cast<int>(findOldestMatchingVoiceIndex(voices, 1, 62)), 3);
        voices[2].keyDown = false;
        voices[3].active = false;
        expectEquals(static_cast<int>(findOldestMatchingVoiceIndex(voices, 2, 60)),
                     static_cast<int>(voices.size()));
        expectEquals(static_cast<int>(findOldestMatchingVoiceIndex(voices, 1, 62)),
                     static_cast<int>(voices.size()));

        std::cout << "[SOUND TEST] Voice stealing selects oldest active voice, not greatest sample position" << std::endl;


        beginTest("Voice stealing selects oldest active voice, not greatest sample position");
        voices = {{ { true, true, 1, 60, 90 }, { true, true, 1, 61, 10 },
                    { false, false, 1, 62, 1 }, { true, true, 1, 63, 50 } }};
        expectEquals(static_cast<int>(findOldestActiveVoiceIndex(voices)), 1);
        voices[1].active = false;
        expectEquals(static_cast<int>(findOldestActiveVoiceIndex(voices)), 3);
        voices[0].active = false;
        voices[3].active = false;
        expectEquals(static_cast<int>(findOldestActiveVoiceIndex(voices)),
                     static_cast<int>(voices.size()));

        std::cout << "[SOUND TEST] SFZ single-region mapping resolves sample and key range" << std::endl;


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

        std::cout << "[SOUND TEST] SFZ key opcodes accept MIDI numbers and pitch names" << std::endl;


        beginTest("SFZ key opcodes accept MIDI numbers and pitch names");
        int parsedKey = -1;
        expect(parseSfzMidiKey("60", parsedKey)); expectEquals(parsedKey, 60);
        expect(parseSfzMidiKey("C4", parsedKey)); expectEquals(parsedKey, 60);
        expect(parseSfzMidiKey("C#4", parsedKey)); expectEquals(parsedKey, 61);
        expect(parseSfzMidiKey("Db4", parsedKey)); expectEquals(parsedKey, 61);
        expect(parseSfzMidiKey("G9", parsedKey)); expectEquals(parsedKey, 127);
        expect(!parseSfzMidiKey("H4", parsedKey));
        expect(parseSfzMidiKey("C-1", parsedKey)); expectEquals(parsedKey, 0);
        expect(parseSfzMidiKey("B-1", parsedKey)); expectEquals(parsedKey, 11);
        expect(!parseSfzMidiKey("C10", parsedKey));
        expect(!parseSfzMidiKey("C999999999999999999999999999", parsedKey));
        expect(!parseSfzMidiKey("C-999999999999999999999999999", parsedKey));
        expect(!parseSfzMidiKey("128", parsedKey));

        std::cout << "[SOUND TEST] SFZ integer opcodes reject out-of-range and overflow values" << std::endl;


        beginTest("SFZ integer opcodes reject out-of-range and overflow values");
        const auto integerSfz = juce::File::createTempFile(".sfz");
        const auto integerSample = integerSfz.getSiblingFile("integer-zone.wav");
        expect(integerSample.replaceWithText("fixture"));
        SfzPreset integerPreset;
        const auto rejectsInteger = [&](const juce::String& opcode)
        {
            expect(integerSfz.replaceWithText("<region> sample=integer-zone.wav " + opcode));
            expect(!parseSfzPreset(integerSfz, integerPreset, sfzReport), opcode);
        };
        rejectsInteger("lovel=999999999999999999999999999");
        rejectsInteger("hivel=999999999999999999999999999");
        rejectsInteger("offset=999999999999999999999999999");
        rejectsInteger("loop_start=999999999999999999999999999");
        rejectsInteger("group=999999999999999999999999999");
        rejectsInteger("off_by=999999999999999999999999999");
        rejectsInteger("amp_velcurve_999999999999999999999999999=50");
        expect(integerSfz.replaceWithText("<region> sample=integer-zone.wav lovel=0 hivel=127 offset=0 loop_start=0 loop_end=1 group=128 off_by=128 amp_velcurve_127=100"));
        expect(parseSfzPreset(integerSfz, integerPreset, sfzReport), sfzReport);
        integerSfz.deleteFile();
        integerSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ floating-point opcodes reject overflow and underflow" << std::endl;


        beginTest("SFZ floating-point opcodes reject overflow and underflow");
        const auto floatSfz = juce::File::createTempFile(".sfz");
        const auto floatSample = floatSfz.getSiblingFile("float-zone.wav");
        expect(floatSample.replaceWithText("fixture"));
        SfzPreset floatPreset;
        const auto rejectsFloat = [&](const juce::String& opcode)
        {
            std::cout << "[SFZ FLOAT CASE START] " << opcode << std::endl;
            expect(floatSfz.replaceWithText("<region> sample=float-zone.wav " + opcode));
            const bool accepted = parseSfzPreset(floatSfz, floatPreset, sfzReport);
            std::cout << "[SFZ FLOAT CASE RESULT] " << opcode << " accepted=" << accepted << " report=" << sfzReport << std::endl;
            expect(!accepted, opcode);
        };
        rejectsFloat("volume=1e999");
        rejectsFloat("pan=1e-999");
        rejectsFloat("tune=-1e999");
        rejectsFloat("transpose=1e-999");
        rejectsFloat("ampeg_attack=1e999");
        rejectsFloat("amp_keytrack=1e-999");
        rejectsFloat("pitch_keytrack=1e999");
        rejectsFloat("pitch_veltrack=1e-999");
        rejectsFloat("amp_veltrack=1e999");
        rejectsFloat("amp_velcurve_64=1e-999");
        expect(floatSfz.replaceWithText("<region> sample=float-zone.wav volume=1.2e1 pan=-2.5e1 tune=1e1"));
        const bool parsedFloatPreset = parseSfzPreset(floatSfz, floatPreset, sfzReport);
        expect(parsedFloatPreset, sfzReport);
        expectEquals(static_cast<int>(floatPreset.regions.size()), 1);
        if (parsedFloatPreset && floatPreset.regions.size() == 1)
        {
            expectWithinAbsoluteError(floatPreset.regions[0].volumeDb, 12.0f, 0.0001f);
            expectWithinAbsoluteError(floatPreset.regions[0].pan, -25.0f, 0.0001f);
            expectWithinAbsoluteError(floatPreset.regions[0].tuneCents, 10.0f, 0.0001f);
        }
        floatSfz.deleteFile();
        floatSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ key alias sets low, high and root key with scope inheritance" << std::endl;


        beginTest("SFZ key alias sets low, high and root key with scope inheritance");
        const auto keyAliasSfz = juce::File::createTempFile(".sfz");
        const auto keyAliasSample = keyAliasSfz.getSiblingFile("key-alias.wav");
        expect(keyAliasSample.replaceWithText("fixture"));
        expect(keyAliasSfz.replaceWithText(
            "<global> key=C3\n"
            "<group> key=G3\n"
            "<region> sample=key-alias.wav\n"
            "<region> sample=key-alias.wav key=F#4\n"));
        SfzPreset keyAliasPreset;
        expect(parseSfzPreset(keyAliasSfz, keyAliasPreset, sfzReport), sfzReport);
        expectEquals(keyAliasPreset.regions[0].lowKey, 55);
        expectEquals(keyAliasPreset.regions[0].highKey, 55);
        expectEquals(keyAliasPreset.regions[0].rootKey, 55);
        expectEquals(keyAliasPreset.regions[1].lowKey, 66);
        expectEquals(keyAliasPreset.regions[1].highKey, 66);
        expectEquals(keyAliasPreset.regions[1].rootKey, 66);
        expect(keyAliasSfz.replaceWithText("<region> sample=key-alias.wav key=128"));
        expect(!parseSfzPreset(keyAliasSfz, keyAliasPreset, sfzReport));
        expect(sfzReport.contains("key opcodes"));
        keyAliasSfz.deleteFile();
        keyAliasSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ parser handles multiline opcodes, quoted sample paths and comments" << std::endl;


        beginTest("SFZ parser handles multiline opcodes, quoted sample paths and comments");
        const auto spacedSample = sfzFile.getSiblingFile("fixture sample.wav");
        expect(spacedSample.replaceWithText("fixture"));
        expect(sfzFile.replaceWithText(
            "<group> // group comment\n"
            "<region> /* region comment */\n"
            "sample=\"" + spacedSample.getFileName() + "\"\n"
            "lokey=C3 hikey=C5 pitch_keycenter=C4 volume=-3 pan=-35 tune=23.5\n"));
        expect(parseSfzSingleRegion(sfzFile, region, sfzReport), sfzReport);
        expectEquals(region.sampleFile.getFullPathName(), spacedSample.getFullPathName());
        expectEquals(region.lowKey, 48);
        expectEquals(region.highKey, 72);
        expectEquals(region.rootKey, 60);
        expectWithinAbsoluteError(region.volumeDb, -3.0f, 0.0001f);
        expectWithinAbsoluteError(region.pan, -35.0f, 0.0001f);
        expectWithinAbsoluteError(region.tuneCents, 23.5f, 0.0001f);
        sfzFile.deleteFile();
        spacedSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ parser rejects unterminated quotes and block comments" << std::endl;


        beginTest("SFZ parser rejects unterminated quotes and block comments");
        const auto malformedSfz = juce::File::createTempFile(".sfz");
        SfzPreset malformedOutput;
        expect(malformedSfz.replaceWithText("<region> sample=\"unfinished sample.wav\n"));
        expect(!parseSfzPreset(malformedSfz, malformedOutput, sfzReport));
        expect(sfzReport.contains("unterminated"));
        expect(malformedSfz.replaceWithText("<region> sample=missing.wav /* unfinished comment"));
        expect(!parseSfzPreset(malformedSfz, malformedOutput, sfzReport));
        expect(sfzReport.contains("unterminated"));
        malformedSfz.deleteFile();

        std::cout << "[SOUND TEST] SFZ multi-region presets preserve independent samples, ranges and roots" << std::endl;


        beginTest("SFZ multi-region presets preserve independent samples, ranges and roots");
        const auto multiSfz = juce::File::createTempFile(".sfz");
        const auto lowSample = multiSfz.getSiblingFile("low-zone.wav");
        const auto highSample = multiSfz.getSiblingFile("high-zone.wav");
        expect(lowSample.replaceWithText("fixture"));
        expect(highSample.replaceWithText("fixture"));
        expect(multiSfz.replaceWithText(
            "<region> sample=low-zone.wav lokey=C1 hikey=B3 pitch_keycenter=C2 volume=-4\n"
            "<region> sample=high-zone.wav lokey=C4 hikey=G9 pitch_keycenter=C5 volume=+2\n"));
        SfzPreset multiPreset;
        expect(parseSfzPreset(multiSfz, multiPreset, sfzReport), sfzReport);
        expectEquals(static_cast<int>(multiPreset.regions.size()), 2);
        expectEquals(multiPreset.regions[0].lowKey, 24);
        expectEquals(multiPreset.regions[0].highKey, 59);
        expectEquals(multiPreset.regions[0].rootKey, 36);
        expectEquals(multiPreset.regions[1].lowKey, 60);
        expectEquals(multiPreset.regions[1].highKey, 127);
        expectEquals(multiPreset.regions[1].rootKey, 72);
        expectWithinAbsoluteError(multiPreset.regions[0].volumeDb, -4.0f, 0.0001f);
        expectWithinAbsoluteError(multiPreset.regions[1].volumeDb, 2.0f, 0.0001f);
        expect(multiSfz.replaceWithText(
            "<global> pan=18 tune=-12\n"
            "<group> pan=-25\n"
            "<region> sample=low-zone.wav lokey=C1 hikey=B3 pitch_keycenter=C2\n"
            "<region> sample=high-zone.wav lokey=C4 hikey=G9 pitch_keycenter=C5 pan=42 tune=7\n"));
        expect(parseSfzPreset(multiSfz, multiPreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(multiPreset.regions[0].pan, -25.0f, 0.0001f);
        expectWithinAbsoluteError(multiPreset.regions[0].tuneCents, -12.0f, 0.0001f);
        expectWithinAbsoluteError(multiPreset.regions[1].pan, 42.0f, 0.0001f);
        expectWithinAbsoluteError(multiPreset.regions[1].tuneCents, 7.0f, 0.0001f);
        expectEquals(findSfzRegionForNote(multiPreset, 24), 0);
        expectEquals(findSfzRegionForNote(multiPreset, 59), 0);
        expectEquals(findSfzRegionForNote(multiPreset, 60), 1);
        expectEquals(findSfzRegionForNote(multiPreset, 127), 1);
        expectEquals(findSfzRegionForNote(multiPreset, 23), -1);

        std::cout << "[SOUND TEST] SFZ velocity zones select independent samples for soft and hard notes" << std::endl;


        beginTest("SFZ velocity zones select independent samples for soft and hard notes");
        const auto velocitySfz = juce::File::createTempFile(".sfz");
        const auto softSample = velocitySfz.getSiblingFile("soft-zone.wav");
        const auto hardSample = velocitySfz.getSiblingFile("hard-zone.wav");
        expect(softSample.replaceWithText("fixture"));
        expect(hardSample.replaceWithText("fixture"));
        expect(velocitySfz.replaceWithText(
            "<region> sample=soft-zone.wav lokey=C3 hikey=C5 lovel=0 hivel=79\n"
            "<region> sample=hard-zone.wav lokey=C3 hikey=C5 lovel=80 hivel=127\n"));
        SfzPreset velocityPreset;
        expect(parseSfzPreset(velocitySfz, velocityPreset, sfzReport), sfzReport);
        expectEquals(findSfzRegionForNote(velocityPreset, 60, 1), 0);
        expectEquals(findSfzRegionForNote(velocityPreset, 60, 79), 0);
        expectEquals(findSfzRegionForNote(velocityPreset, 60, 80), 1);
        expectEquals(findSfzRegionForNote(velocityPreset, 60, 127), 1);
        expectEquals(findSfzRegionForNote(velocityPreset, 60, 0), 0);
        expectEquals(findSfzRegionForNote(velocityPreset, 60, 128), -1);
        velocitySfz.deleteFile();
        softSample.deleteFile();
        hardSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ group opcodes are inherited and region opcodes override them" << std::endl;


        beginTest("SFZ group opcodes are inherited and region opcodes override them");
        const auto groupSfz = juce::File::createTempFile(".sfz");
        const auto groupSample = groupSfz.getSiblingFile("group-default.wav");
        expect(groupSample.replaceWithText("fixture"));
        expect(groupSfz.replaceWithText(
            "<group> sample=group-default.wav lokey=C3 hikey=C5 lovel=0 hivel=79 pitch_keycenter=C4\n"
            "<region>\n"
            "<region> lovel=80 hivel=127 pitch_keycenter=C5\n"));
        SfzPreset groupPreset;
        expect(parseSfzPreset(groupSfz, groupPreset, sfzReport), sfzReport);
        expectEquals(static_cast<int>(groupPreset.regions.size()), 2);
        for (const auto& inherited : groupPreset.regions)
        {
            expectEquals(inherited.lowKey, 48);
            expectEquals(inherited.highKey, 72);
            expectEquals(inherited.sampleFile.getFullPathName(), groupSample.getFullPathName());
        }
        expectEquals(groupPreset.regions[0].rootKey, 60);
        expectEquals(groupPreset.regions[0].lowVelocity, 0);
        expectEquals(groupPreset.regions[0].highVelocity, 79);
        expectEquals(groupPreset.regions[1].rootKey, 72);
        expectEquals(groupPreset.regions[1].lowVelocity, 80);
        expectEquals(groupPreset.regions[1].highVelocity, 127);
        groupSfz.deleteFile();
        groupSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ control default_path resolves quoted relative sample folders" << std::endl;


        beginTest("SFZ control default_path resolves quoted relative sample folders");
        const auto controlSfz = juce::File::createTempFile(".sfz");
        const auto sampleFolder = controlSfz.getParentDirectory().getChildFile("sfz-samples");
        expect(sampleFolder.createDirectory().wasOk());
        const auto controlSample = sampleFolder.getChildFile("quoted sample.wav");
        expect(controlSample.replaceWithText("fixture"));
        expect(controlSfz.replaceWithText(
            "<control> default_path=\"sfz-samples/\"\n"
            "<group> lokey=C3 hikey=C5\n"
            "<region> sample=\"quoted sample.wav\" pitch_keycenter=C4\n"));
        SfzPreset controlPreset;
        expect(parseSfzPreset(controlSfz, controlPreset, sfzReport), sfzReport);
        expectEquals(static_cast<int>(controlPreset.regions.size()), 1);
        expectEquals(controlPreset.regions.front().sampleFile.getFullPathName(), controlSample.getFullPathName());
        controlSfz.deleteFile();
        controlSample.deleteFile();
        sampleFolder.deleteFile();

        std::cout << "[SOUND TEST] SFZ global opcodes flow through groups and regions" << std::endl;


        beginTest("SFZ global opcodes flow through groups and regions");
        const auto globalSfz = juce::File::createTempFile(".sfz");
        const auto globalSample = globalSfz.getSiblingFile("global-default.wav");
        expect(globalSample.replaceWithText("fixture"));
        expect(globalSfz.replaceWithText(
            "<global> sample=global-default.wav lokey=C3 hikey=C5 pitch_keycenter=C4\n"
            "<group> lovel=0 hivel=79\n"
            "<region>\n"
            "<region> lovel=80 hivel=127 pitch_keycenter=C5\n"));
        SfzPreset globalPreset;
        expect(parseSfzPreset(globalSfz, globalPreset, sfzReport), sfzReport);
        expectEquals(static_cast<int>(globalPreset.regions.size()), 2);
        for (const auto& inherited : globalPreset.regions)
        {
            expectEquals(inherited.lowKey, 48);
            expectEquals(inherited.highKey, 72);
            expectEquals(inherited.sampleFile.getFullPathName(), globalSample.getFullPathName());
        }
        expectEquals(globalPreset.regions[0].rootKey, 60);
        expectEquals(globalPreset.regions[0].highVelocity, 79);
        expectEquals(globalPreset.regions[1].rootKey, 72);
        expectEquals(globalPreset.regions[1].lowVelocity, 80);
        expectEquals(globalPreset.regions[1].highVelocity, 127);
        globalSfz.deleteFile();
        globalSample.deleteFile();


        std::cout << "[SOUND TEST] SFZ ADSR opcodes inherit through global/group scopes and override per region" << std::endl;



        beginTest("SFZ ADSR opcodes inherit through global/group scopes and override per region");
        const auto adsrSfz = juce::File::createTempFile(".sfz");
        const auto adsrSample = adsrSfz.getSiblingFile("adsr-zone.wav");
        expect(adsrSample.replaceWithText("fixture"));
        expect(adsrSfz.replaceWithText(
            "<global> ampeg_attack=0.25 ampeg_decay=0.5 ampeg_sustain=65 ampeg_release=1.25\n"
            "<group> ampeg_decay=0.75\n"
            "<region> sample=adsr-zone.wav\n"
            "<region> sample=adsr-zone.wav ampeg_attack=0.01 ampeg_sustain=20 ampeg_release=0.2\n"));
        SfzPreset adsrPreset;
        expect(parseSfzPreset(adsrSfz, adsrPreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(adsrPreset.regions[0].attackSeconds, 0.25f, 0.0001f);
        expectWithinAbsoluteError(adsrPreset.regions[0].decaySeconds, 0.75f, 0.0001f);
        expectWithinAbsoluteError(adsrPreset.regions[0].sustainPercent, 65.0f, 0.0001f);
        expectWithinAbsoluteError(adsrPreset.regions[0].releaseSeconds, 1.25f, 0.0001f);
        expectWithinAbsoluteError(adsrPreset.regions[1].attackSeconds, 0.01f, 0.0001f);
        expectWithinAbsoluteError(adsrPreset.regions[1].sustainPercent, 20.0f, 0.0001f);
        expectWithinAbsoluteError(adsrPreset.regions[1].releaseSeconds, 0.2f, 0.0001f);
        expect(adsrSfz.replaceWithText("<region> sample=adsr-zone.wav ampeg_attack=30.1"));
        expect(!parseSfzPreset(adsrSfz, adsrPreset, sfzReport));
        expect(sfzReport.contains("30 seconds"));
        expect(adsrSfz.replaceWithText("<region> sample=adsr-zone.wav ampeg_sustain=101"));
        expect(!parseSfzPreset(adsrSfz, adsrPreset, sfzReport));
        expect(sfzReport.contains("0 and 100 percent"));
        adsrSfz.deleteFile();
        adsrSample.deleteFile();



        std::cout << "[SOUND TEST] SFZ delay and hold envelope opcodes inherit and override with bounded values" << std::endl;




        beginTest("SFZ delay and hold envelope opcodes inherit and override with bounded values");
        const auto delayHoldSfz = juce::File::createTempFile(".sfz");
        const auto delayHoldSample = delayHoldSfz.getSiblingFile("delay-hold-zone.wav");
        expect(delayHoldSample.replaceWithText("fixture"));
        expect(delayHoldSfz.replaceWithText(
            "<global> ampeg_delay=0.1 ampeg_attack=0.2 ampeg_hold=0.3 ampeg_decay=0.4\n"
            "<group> ampeg_hold=0.6\n"
            "<region> sample=delay-hold-zone.wav\n"
            "<region> sample=delay-hold-zone.wav ampeg_delay=0 ampeg_hold=0.05\n"));
        SfzPreset delayHoldPreset;
        expect(parseSfzPreset(delayHoldSfz, delayHoldPreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(delayHoldPreset.regions[0].delaySeconds, 0.1f, 0.0001f);
        expectWithinAbsoluteError(delayHoldPreset.regions[0].attackSeconds, 0.2f, 0.0001f);
        expectWithinAbsoluteError(delayHoldPreset.regions[0].holdSeconds, 0.6f, 0.0001f);
        expectWithinAbsoluteError(delayHoldPreset.regions[0].decaySeconds, 0.4f, 0.0001f);
        expectWithinAbsoluteError(delayHoldPreset.regions[1].delaySeconds, 0.0f, 0.0001f);
        expectWithinAbsoluteError(delayHoldPreset.regions[1].holdSeconds, 0.05f, 0.0001f);
        expect(delayHoldSfz.replaceWithText("<region> sample=delay-hold-zone.wav ampeg_delay=30.1"));
        expect(!parseSfzPreset(delayHoldSfz, delayHoldPreset, sfzReport));
        expect(sfzReport.contains("30 seconds"));
        expect(delayHoldSfz.replaceWithText("<region> sample=delay-hold-zone.wav ampeg_hold=-0.01"));
        expect(!parseSfzPreset(delayHoldSfz, delayHoldPreset, sfzReport));
        expect(sfzReport.contains("30 seconds"));
        delayHoldSfz.deleteFile();
        delayHoldSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ delay and hold select the correct initial envelope stage" << std::endl;


        beginTest("SFZ delay and hold select the correct initial envelope stage");
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 0, 0.4f, 100, 0), 0.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 0, 0.4f, 0, 100), 1.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 100, 0.4f, 0, 0), 1.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 0, 0.4f, 0, 0), 0.4f, 0.0001f);

        std::cout << "[SOUND TEST] SFZ loop_sustain inherits and exits loop on note release" << std::endl;


        beginTest("SFZ loop_sustain inherits and exits loop on note release");
        const auto sustainLoopSfz = juce::File::createTempFile(".sfz");
        const auto sustainLoopSample = sustainLoopSfz.getSiblingFile("sustain-loop-zone.wav");
        expect(sustainLoopSample.replaceWithText("fixture"));
        expect(sustainLoopSfz.replaceWithText(
            "<global> offset=20 end=980 loop_start=120 loop_end=720 loop_mode=loop_sustain\n"
            "<group> loop_start=160\n"
            "<region> sample=sustain-loop-zone.wav\n"
            "<region> sample=sustain-loop-zone.wav loop_mode=loop_continuous\n"
            "<region> sample=sustain-loop-zone.wav loop_mode=no_loop\n"));
        SfzPreset sustainLoopPreset;
        expect(parseSfzPreset(sustainLoopSfz, sustainLoopPreset, sfzReport), sfzReport);
        expect(sustainLoopPreset.regions[0].loopSustain);
        expect(!sustainLoopPreset.regions[0].loopContinuous);
        expectEquals(sustainLoopPreset.regions[0].loopStart, 160);
        expectEquals(sustainLoopPreset.regions[0].loopEnd, 720);
        expect(sustainLoopPreset.regions[1].loopContinuous);
        expect(!sustainLoopPreset.regions[1].loopSustain);
        expect(!sustainLoopPreset.regions[2].loopContinuous);
        expect(!sustainLoopPreset.regions[2].loopSustain);
        expect(sustainLoopSfz.replaceWithText("<region> sample=sustain-loop-zone.wav loop_mode=loop_sustain"));
        expect(parseSfzPreset(sustainLoopSfz, sustainLoopPreset, sfzReport), sfzReport);
        expect(sustainLoopPreset.regions[0].loopSustain);
        sustainLoopSfz.deleteFile();
        sustainLoopSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ sample offsets, end points and continuous loops inherit and override" << std::endl;


        beginTest("SFZ sample offsets, end points and continuous loops inherit and override");
        const auto loopSfz = juce::File::createTempFile(".sfz");
        const auto loopSample = loopSfz.getSiblingFile("loop-zone.wav");
        expect(loopSample.replaceWithText("fixture"));
        expect(loopSfz.replaceWithText(
            "<global> offset=100 end=900 loop_mode=loop_continuous loop_start=200 loop_end=800\n"
            "<group> loop_start=250\n"
            "<region> sample=loop-zone.wav\n"
            "<region> sample=loop-zone.wav offset=50 end=700 loop_start=250 loop_end=650 loop_mode=no_loop\n"));
        SfzPreset loopPreset;
        expect(parseSfzPreset(loopSfz, loopPreset, sfzReport), sfzReport);
        for (std::size_t regionIndex = 0; regionIndex < loopPreset.regions.size(); ++regionIndex)
        {
            const auto& region = loopPreset.regions[regionIndex];
            std::cout << "[SFZ LOOP DEBUG] region=" << regionIndex
                      << " offset=" << region.sampleOffset
                      << " end=" << region.sampleEnd
                      << " loopStart=" << region.loopStart
                      << " loopEnd=" << region.loopEnd
                      << " continuous=" << region.loopContinuous
                      << " sustain=" << region.loopSustain
                      << " oneShot=" << region.oneShot << std::endl;
        }
        expectEquals(loopPreset.regions[0].sampleOffset, 100);
        expectEquals(loopPreset.regions[0].sampleEnd, 900);
        expectEquals(loopPreset.regions[0].loopStart, 250);
        expectEquals(loopPreset.regions[0].loopEnd, 800);
        expect(loopPreset.regions[0].loopContinuous);
        expectEquals(loopPreset.regions[1].sampleOffset, 50);
        expectEquals(loopPreset.regions[1].sampleEnd, 700);
        expect(!loopPreset.regions[1].loopContinuous);
        expect(!loopPreset.regions[1].oneShot);
        expect(loopSfz.replaceWithText(
            "<global> loop_mode=one_shot\n"
            "<region> sample=loop-zone.wav\n"
            "<region> sample=loop-zone.wav loop_mode=loop_continuous\n"));
        expect(parseSfzPreset(loopSfz, loopPreset, sfzReport), sfzReport);
        expect(loopPreset.regions[0].oneShot);
        expect(!loopPreset.regions[0].loopContinuous);
        expect(!loopPreset.regions[1].oneShot);
        expect(loopPreset.regions[1].loopContinuous);
        expect(loopSfz.replaceWithText("<region> sample=loop-zone.wav loop_start=400"));
        expect(!parseSfzPreset(loopSfz, loopPreset, sfzReport));
        expect(sfzReport.contains("loop start/end"));
        expect(loopSfz.replaceWithText("<region> sample=loop-zone.wav offset=900 end=800"));
        expect(!parseSfzPreset(loopSfz, loopPreset, sfzReport));
        expect(sfzReport.contains("sample offset/end"));
        expect(loopSfz.replaceWithText("<region> sample=loop-zone.wav loop_mode=pingpong"));
        expect(!parseSfzPreset(loopSfz, loopPreset, sfzReport));
        expect(sfzReport.contains("loop_mode"));
        expect(loopSfz.replaceWithText("<region> sample=loop-zone.wav loop_mode=one_shot"));
        expect(parseSfzPreset(loopSfz, loopPreset, sfzReport), sfzReport);
        expect(loopPreset.regions[0].oneShot);
        loopSfz.deleteFile();
        loopSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ parser rejects malformed and empty opcode values" << std::endl;


        beginTest("SFZ parser rejects malformed and empty opcode values");
        const auto malformedOpcodeSfz = juce::File::createTempFile(".sfz");
        SfzPreset malformedOpcodePreset;
        expect(malformedOpcodeSfz.replaceWithText("<region> sample=missing.wav straytoken lokey=60"));
        expect(!parseSfzPreset(malformedOpcodeSfz, malformedOpcodePreset, sfzReport));
        expect(sfzReport.contains("malformed opcode token"));
        expect(malformedOpcodeSfz.replaceWithText("<control> default_path=\n<region> sample=missing.wav"));
        expect(!parseSfzPreset(malformedOpcodeSfz, malformedOpcodePreset, sfzReport));
        expect(sfzReport.contains("must not be empty"));
        expect(malformedOpcodeSfz.replaceWithText("<region> sample= lokey=60"));
        expect(!parseSfzPreset(malformedOpcodeSfz, malformedOpcodePreset, sfzReport));
        expect(sfzReport.contains("must not be empty"));
        malformedOpcodeSfz.deleteFile();

        std::cout << "[SOUND TEST] SFZ amp_keytrack inherits and applies per-key gain" << std::endl;


        beginTest("SFZ amp_keytrack inherits and applies per-key gain");
        const auto keyTrackSfz = juce::File::createTempFile(".sfz");
        const auto keyTrackSample = keyTrackSfz.getSiblingFile("key-track.wav");
        expect(keyTrackSample.replaceWithText("fixture"));
        expect(keyTrackSfz.replaceWithText(
            "<global> amp_keycenter=C4 amp_keytrack=1.5\n"
            "<group> amp_keycenter=G4\n"
            "<region> sample=key-track.wav\n"
            "<region> sample=key-track.wav amp_keytrack=-2\n"));
        SfzPreset keyTrackPreset;
        expect(parseSfzPreset(keyTrackSfz, keyTrackPreset, sfzReport), sfzReport);
        expectEquals(keyTrackPreset.regions[0].amplitudeKeyCenter, 67);
        expectWithinAbsoluteError(keyTrackPreset.regions[0].amplitudeKeyTrackDb, 1.5f, 0.0001f);
        expectWithinAbsoluteError(keyTrackPreset.regions[1].amplitudeKeyTrackDb, -2.0f, 0.0001f);
        expectWithinAbsoluteError(amplitudeKeyTrackGain(67, 60, 1.0f), juce::Decibels::decibelsToGain(7.0f), 0.0001f);
        expectWithinAbsoluteError(amplitudeKeyTrackGain(53, 60, 1.0f), juce::Decibels::decibelsToGain(-7.0f), 0.0001f);
        expectWithinAbsoluteError(amplitudeKeyTrackGain(60, 60, 12.0f), 1.0f, 0.0001f);
        expect(keyTrackSfz.replaceWithText("<region> sample=key-track.wav amp_keytrack=96.1"));
        expect(!parseSfzPreset(keyTrackSfz, keyTrackPreset, sfzReport));
        expect(sfzReport.contains("amp_keytrack"));
        expect(keyTrackSfz.replaceWithText("<region> sample=key-track.wav amp_keycenter=H4"));
        expect(!parseSfzPreset(keyTrackSfz, keyTrackPreset, sfzReport));
        expect(sfzReport.contains("amp_keycenter"));
        keyTrackSfz.deleteFile();
        keyTrackSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ pitch_keytrack inherits, overrides and scales sample transposition" << std::endl;


        beginTest("SFZ pitch_keytrack inherits, overrides and scales sample transposition");
        const auto pitchTrackSfz = juce::File::createTempFile(".sfz");
        const auto pitchTrackSample = pitchTrackSfz.getSiblingFile("pitch-track.wav");
        expect(pitchTrackSample.replaceWithText("fixture"));
        expect(pitchTrackSfz.replaceWithText(
            "<global> pitch_keytrack=100\n"
            "<group> pitch_keytrack=50\n"
            "<region> sample=pitch-track.wav pitch_keycenter=C4\n"
            "<region> sample=pitch-track.wav pitch_keytrack=0\n"));
        SfzPreset pitchTrackPreset;
        expect(parseSfzPreset(pitchTrackSfz, pitchTrackPreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(pitchTrackPreset.regions[0].pitchKeyTrack, 50.0f, 0.0001f);
        expectWithinAbsoluteError(pitchTrackPreset.regions[1].pitchKeyTrack, 0.0f, 0.0001f);
        expectWithinAbsoluteError(samplePitchRatio(72, 60, 100.0f), 2.0, 0.0001);
        expectWithinAbsoluteError(samplePitchRatio(72, 60, 50.0f), std::sqrt(2.0), 0.0001);
        expectWithinAbsoluteError(samplePitchRatio(72, 60, 0.0f), 1.0, 0.0001);
        expectWithinAbsoluteError(samplePitchRatio(72, 60, -100.0f), 0.5, 0.0001);
        expect(pitchTrackSfz.replaceWithText("<region> sample=pitch-track.wav pitch_keytrack=1200.1"));
        expect(!parseSfzPreset(pitchTrackSfz, pitchTrackPreset, sfzReport));
        expect(sfzReport.contains("pitch_keytrack"));
        pitchTrackSfz.deleteFile();
        pitchTrackSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ amp_veltrack inherits and scales velocity response" << std::endl;


        beginTest("SFZ amp_veltrack inherits and scales velocity response");
        const auto velocityTrackSfz = juce::File::createTempFile(".sfz");
        const auto velocityTrackSample = velocityTrackSfz.getSiblingFile("velocity-track.wav");
        expect(velocityTrackSample.replaceWithText("fixture"));
        expect(velocityTrackSfz.replaceWithText(
            "<global> amp_veltrack=50\n"
            "<group> amp_veltrack=25\n"
            "<region> sample=velocity-track.wav\n"
            "<region> sample=velocity-track.wav amp_veltrack=100\n"));
        SfzPreset velocityTrackPreset;
        expect(parseSfzPreset(velocityTrackSfz, velocityTrackPreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(velocityTrackPreset.regions[0].velocityTrack, 25.0f, 0.0001f);
        expectWithinAbsoluteError(velocityTrackPreset.regions[1].velocityTrack, 100.0f, 0.0001f);
        expectWithinAbsoluteError(velocityTrackGain(0.5f, 0.0f), 1.0f, 0.0001f);
        expectWithinAbsoluteError(velocityTrackGain(0.5f, 50.0f), 0.75f, 0.0001f);
        expectWithinAbsoluteError(velocityTrackGain(0.5f, 100.0f), 0.5f, 0.0001f);
        expectWithinAbsoluteError(velocityTrackGain(1.0f, 100.0f), 1.0f, 0.0001f);
        expect(velocityTrackSfz.replaceWithText("<region> sample=velocity-track.wav amp_veltrack=100.1"));
        expect(!parseSfzPreset(velocityTrackSfz, velocityTrackPreset, sfzReport));
        expect(sfzReport.contains("amp_veltrack"));
        velocityTrackSfz.deleteFile();
        velocityTrackSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ amp_velcurve_N inherits and interpolates velocity gain" << std::endl;


        beginTest("SFZ amp_velcurve_N inherits and interpolates velocity gain");
        const auto velocityCurveSfz = juce::File::createTempFile(".sfz");
        const auto velocityCurveSample = velocityCurveSfz.getSiblingFile("velocity-curve.wav");
        expect(velocityCurveSample.replaceWithText("fixture"));
        expect(velocityCurveSfz.replaceWithText(
            "<global> amp_velcurve_0=0 amp_velcurve_127=100\n"
            "<group> amp_velcurve_127=80\n"
            "<region> sample=velocity-curve.wav\n"
            "<region> sample=velocity-curve.wav amp_velcurve_64=50\n"));
        SfzPreset velocityCurvePreset;
        expect(parseSfzPreset(velocityCurveSfz, velocityCurvePreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(velocityCurvePreset.regions[0].amplitudeVelocityCurve[127], 80.0f, 0.0001f);
        expectWithinAbsoluteError(velocityCurvePreset.regions[1].amplitudeVelocityCurve[64], 50.0f, 0.0001f);
        expectWithinAbsoluteError(velocityCurveGain(64.0f / 127.0f, velocityCurvePreset.regions[0].amplitudeVelocityCurve), 80.0f * 64.0f / 12700.0f, 0.0001f);
        expectWithinAbsoluteError(velocityCurveGain(64.0f / 127.0f, velocityCurvePreset.regions[1].amplitudeVelocityCurve), 0.5f, 0.0001f);
        expectWithinAbsoluteError(velocityCurveGain(0.5f, defaultAmplitudeVelocityCurve()), 1.0f, 0.0001f);
        expect(velocityCurveSfz.replaceWithText("<region> sample=velocity-curve.wav amp_velcurve_128=50"));
        expect(!parseSfzPreset(velocityCurveSfz, velocityCurvePreset, sfzReport));
        expect(sfzReport.contains("amp_velcurve"));
        expect(velocityCurveSfz.replaceWithText("<region> sample=velocity-curve.wav amp_velcurve_64=nan"));
        expect(!parseSfzPreset(velocityCurveSfz, velocityCurvePreset, sfzReport));
        velocityCurveSfz.deleteFile();
        velocityCurveSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ transpose inherits, overrides and changes playback pitch in semitones" << std::endl;


        beginTest("SFZ transpose inherits, overrides and changes playback pitch in semitones");
        const auto transposeSfz = juce::File::createTempFile(".sfz");
        const auto transposeSample = transposeSfz.getSiblingFile("transpose.wav");
        expect(transposeSample.replaceWithText("fixture"));
        expect(transposeSfz.replaceWithText(
            "<global> transpose=12\n"
            "<group> transpose=-12\n"
            "<region> sample=transpose.wav tune=25\n"
            "<region> sample=transpose.wav transpose=7.5\n"));
        SfzPreset transposePreset;
        expect(parseSfzPreset(transposeSfz, transposePreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(transposePreset.regions[0].transposeSemitones, -12.0f, 0.0001f);
        expectWithinAbsoluteError(transposePreset.regions[1].transposeSemitones, 7.5f, 0.0001f);
        expectWithinAbsoluteError(std::pow(2.0, transposePreset.regions[0].transposeSemitones / 12.0), 0.5, 0.0001);
        expectWithinAbsoluteError(std::pow(2.0, transposePreset.regions[1].transposeSemitones / 12.0), std::pow(2.0, 0.625), 0.0001);
        expect(transposeSfz.replaceWithText("<region> sample=transpose.wav transpose=120.1"));
        expect(!parseSfzPreset(transposeSfz, transposePreset, sfzReport));
        expect(sfzReport.contains("transpose"));
        expect(transposeSfz.replaceWithText("<region> sample=transpose.wav transpose=nan"));
        expect(!parseSfzPreset(transposeSfz, transposePreset, sfzReport));
        transposeSfz.deleteFile();
        transposeSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ exclusive groups and off_by classes inherit and validate" << std::endl;


        beginTest("SFZ exclusive groups and off_by classes inherit and validate");
        const auto exclusiveSfz = juce::File::createTempFile(".sfz");
        const auto exclusiveSample = exclusiveSfz.getSiblingFile("exclusive.wav");
        expect(exclusiveSample.replaceWithText("fixture"));
        expect(exclusiveSfz.replaceWithText(
            "<global> group=1\n"
            "<group> off_by=2\n"
            "<region> sample=exclusive.wav\n"
            "<region> sample=exclusive.wav group=3 off_by=0\n"));
        SfzPreset exclusivePreset;
        expect(parseSfzPreset(exclusiveSfz, exclusivePreset, sfzReport), sfzReport);
        expectEquals(exclusivePreset.regions[0].exclusiveGroup, 1);
        expectEquals(exclusivePreset.regions[0].offBy, 2);
        expectEquals(exclusivePreset.regions[1].exclusiveGroup, 3);
        expectEquals(exclusivePreset.regions[1].offBy, 0);
        expect(exclusiveSfz.replaceWithText("<region> sample=exclusive.wav group=129"));
        expect(!parseSfzPreset(exclusiveSfz, exclusivePreset, sfzReport));
        expect(sfzReport.contains("group/off_by"));
        expect(exclusiveSfz.replaceWithText("<region> sample=exclusive.wav off_by=-1"));
        expect(!parseSfzPreset(exclusiveSfz, exclusivePreset, sfzReport));
        expect(sfzReport.contains("group/off_by"));
        exclusiveSfz.deleteFile();
        exclusiveSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ pitch_veltrack inherits, overrides and maps velocity to pitch" << std::endl;


        beginTest("SFZ pitch_veltrack inherits, overrides and maps velocity to pitch");
        const auto pitchVelocitySfz = juce::File::createTempFile(".sfz");
        const auto pitchVelocitySample = pitchVelocitySfz.getSiblingFile("pitch-velocity.wav");
        expect(pitchVelocitySample.replaceWithText("fixture"));
        expect(pitchVelocitySfz.replaceWithText(
            "<global> pitch_veltrack=1200\n"
            "<group> pitch_veltrack=-1200\n"
            "<region> sample=pitch-velocity.wav\n"
            "<region> sample=pitch-velocity.wav pitch_veltrack=600\n"));
        SfzPreset pitchVelocityPreset;
        expect(parseSfzPreset(pitchVelocitySfz, pitchVelocityPreset, sfzReport), sfzReport);
        expectWithinAbsoluteError(pitchVelocityPreset.regions[0].pitchVelocityTrackCents, -1200.0f, 0.0001f);
        expectWithinAbsoluteError(pitchVelocityPreset.regions[1].pitchVelocityTrackCents, 600.0f, 0.0001f);
        expectWithinAbsoluteError(pitchVelocityRatio(0.0f, 1200.0f), 1.0, 0.000001);
        expectWithinAbsoluteError(pitchVelocityRatio(1.0f, 1200.0f), 2.0, 0.000001);
        expectWithinAbsoluteError(pitchVelocityRatio(0.5f, 1200.0f), std::sqrt(2.0), 0.000001);
        expectWithinAbsoluteError(pitchVelocityRatio(1.0f, -1200.0f), 0.5, 0.000001);
        expect(pitchVelocitySfz.replaceWithText("<region> sample=pitch-velocity.wav pitch_veltrack=9600.1"));
        expect(!parseSfzPreset(pitchVelocitySfz, pitchVelocityPreset, sfzReport));
        expect(sfzReport.contains("pitch_veltrack"));
        expect(pitchVelocitySfz.replaceWithText("<region> sample=pitch-velocity.wav pitch_veltrack=nan"));
        expect(!parseSfzPreset(pitchVelocitySfz, pitchVelocityPreset, sfzReport));
        pitchVelocitySfz.deleteFile();
        pitchVelocitySample.deleteFile();

        std::cout << "[SOUND TEST] SFZ pan and tune opcodes reject out-of-range and non-finite values" << std::endl;


        beginTest("SFZ pan and tune opcodes reject out-of-range and non-finite values");
        const auto invalidPanTune = juce::File::createTempFile(".sfz");
        const auto invalidPanTuneSample = invalidPanTune.getSiblingFile("pan-tune.wav");
        expect(invalidPanTuneSample.replaceWithText("fixture"));
        expect(invalidPanTune.replaceWithText("<region> sample=pan-tune.wav pan=101"));
        expect(!parseSfzPreset(invalidPanTune, malformedOpcodePreset, sfzReport));
        expect(sfzReport.contains("pan"));
        expect(invalidPanTune.replaceWithText("<region> sample=pan-tune.wav tune=nan"));
        expect(!parseSfzPreset(invalidPanTune, malformedOpcodePreset, sfzReport));
        expect(sfzReport.contains("tune"));
        expect(invalidPanTune.replaceWithText("<region> sample=pan-tune.wav tune=1201"));
        expect(!parseSfzPreset(invalidPanTune, malformedOpcodePreset, sfzReport));
        expect(sfzReport.contains("tune"));
        invalidPanTune.deleteFile();
        invalidPanTuneSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ parser rejects inverted velocity zones" << std::endl;


        beginTest("SFZ parser rejects inverted velocity zones");
        const auto invalidVelocitySfz = juce::File::createTempFile(".sfz");
        const auto invalidVelocitySample = invalidVelocitySfz.getSiblingFile("invalid-velocity.wav");
        expect(invalidVelocitySample.replaceWithText("fixture"));
        expect(invalidVelocitySfz.replaceWithText(
            "<region> sample=invalid-velocity.wav lovel=100 hivel=20\n"));
        expect(!parseSfzPreset(invalidVelocitySfz, velocityPreset, sfzReport));
        expect(sfzReport.contains("invalid lovel/hivel"));
        invalidVelocitySfz.deleteFile();
        invalidVelocitySample.deleteFile();
        expectEquals(multiPreset.regions[0].sampleFile.getFullPathName(), lowSample.getFullPathName());
        expectEquals(multiPreset.regions[1].sampleFile.getFullPathName(), highSample.getFullPathName());
        SfzSingleRegion legacyRegion;
        expect(!parseSfzSingleRegion(multiSfz, legacyRegion, sfzReport));
        expect(sfzReport.contains("exactly one region"));
        multiSfz.deleteFile();
        lowSample.deleteFile();
        highSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ parser accepts the complete 32-region bank capacity" << std::endl;


        beginTest("SFZ parser accepts the complete 32-region bank capacity");
        const auto capacitySfz = juce::File::createTempFile(".sfz");
        const auto capacitySample = capacitySfz.getSiblingFile("capacity.wav");
        expect(capacitySample.replaceWithText("fixture"));
        juce::String capacityText;
        for (int i = 0; i < 32; ++i)
            capacityText += "<region> sample=capacity.wav lokey=0 hikey=127 pitch_keycenter=60\n";
        expect(capacitySfz.replaceWithText(capacityText));
        expect(parseSfzPreset(capacitySfz, multiPreset, sfzReport), sfzReport);
        expectEquals(static_cast<int>(multiPreset.regions.size()), 32);
        capacitySfz.deleteFile();
        capacitySample.deleteFile();

        std::cout << "[SOUND TEST] SFZ parser rejects unsupported region opcodes instead of ignoring them" << std::endl;


        beginTest("SFZ parser rejects unsupported region opcodes instead of ignoring them");
        const auto unsupportedSfz = juce::File::createTempFile(".sfz");
        const auto unsupportedSample = unsupportedSfz.getSiblingFile("unsupported.wav");
        expect(unsupportedSample.replaceWithText("fixture"));
        expect(unsupportedSfz.replaceWithText(
            "<region> sample=unsupported.wav lokey=0 hikey=127 ampeg_start=0.5\n"));
        expect(!parseSfzPreset(unsupportedSfz, multiPreset, sfzReport));
        expect(sfzReport.contains("unsupported region opcode"));
        unsupportedSfz.deleteFile();
        unsupportedSample.deleteFile();

        std::cout << "[SOUND TEST] SFZ presets reject more than 32 regions and invalid individual zones" << std::endl;


        beginTest("SFZ presets reject more than 32 regions and invalid individual zones");
        const auto oversizedSfz = juce::File::createTempFile(".sfz");
        juce::String oversizedText;
        for (int i = 0; i < 33; ++i)
            oversizedText += "<region> sample=missing.wav lokey=0 hikey=127\n";
        expect(oversizedSfz.replaceWithText(oversizedText));
        expect(!parseSfzPreset(oversizedSfz, multiPreset, sfzReport));
        expect(sfzReport.contains("32"));
        const auto invalidZoneSample = oversizedSfz.getSiblingFile("invalid-zone.wav");
        expect(invalidZoneSample.replaceWithText("fixture"));
        expect(oversizedSfz.replaceWithText("<region> sample=invalid-zone.wav lokey=90 hikey=20\n"));
        expect(!parseSfzPreset(oversizedSfz, multiPreset, sfzReport));
        expect(sfzReport.contains("invalid lokey/hikey"));
        invalidZoneSample.deleteFile();
        oversizedSfz.deleteFile();

        std::cout << "[SOUND TEST] SFZ invalid key range and volume are rejected" << std::endl;


        beginTest("SFZ invalid key range and volume are rejected");
        const auto invalidSfz=juce::File::createTempFile(".sfz");
        expect(invalidSfz.replaceWithText("<region> sample=missing.wav lokey=90 hikey=20 pitch_keycenter=60"));
        expect(!parseSfzSingleRegion(invalidSfz,region,sfzReport));
        expect(sfzReport.contains("invalid key range")||sfzReport.contains("existing supported"));
        expect(invalidSfz.replaceWithText("<region> sample=missing.wav volume=99"));
        expect(!parseSfzSingleRegion(invalidSfz,region,sfzReport));
        expect(sfzReport.contains("volume")); invalidSfz.deleteFile();


        std::cout << "[SOUND TEST] SFZ zero-duration ADSR starts at the correct envelope level" << std::endl;



        beginTest("SFZ zero-duration ADSR starts at the correct envelope level");
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 0, 0.0f), 0.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 0, 0.35f), 0.35f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 0, 1.0f), 1.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(0, 100, 0.35f), 1.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(100, 0, 0.35f), 0.0f, 0.0001f);
        expectWithinAbsoluteError(initialEnvelopeLevel(100, 100, 0.35f), 0.0f, 0.0001f);

        std::cout << "[SOUND TEST] Sample instrument release envelope reaches exact silence" << std::endl;


        beginTest("Sample instrument release envelope reaches exact silence");
        expectWithinAbsoluteError(linearReleaseGain(4, 4), 1.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(3, 4), 2.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(2, 4), 1.0f / 3.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(1, 4), 0.0f, 0.0001f);
        expectWithinAbsoluteError(linearReleaseGain(1, 1), 0.0f, 0.0001f);
    }
};

static SoundLibraryFileTypesTests soundLibraryFileTypesTests;
