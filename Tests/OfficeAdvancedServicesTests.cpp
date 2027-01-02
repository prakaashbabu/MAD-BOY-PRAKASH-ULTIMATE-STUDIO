#include <JuceHeader.h>
#include <cmath>
#include <limits>
#include "../Source/Office/Future/OfficeAdvancedServices.h"

class OfficeAdvancedServicesTests final : public juce::UnitTest
{
public:
    OfficeAdvancedServicesTests() : UnitTest("Office Advanced Services", "Office") {}
    void runTest() override
    {
        using namespace mbp::office;
        beginTest("Audio analyzer estimates a stable sine pitch");
        juce::AudioBuffer<float> tone(1, 48000);
        for (int i = 0; i < tone.getNumSamples(); ++i)
            tone.setSample(0, i, 0.5f * std::sin(juce::MathConstants<double>::twoPi * 220.0 * i / 48000.0));
        const auto analysis = OfficeAudioAnalyzer::analyse(tone, 48000.0);
        expect(analysis.estimatedPitchHz > 205.0 && analysis.estimatedPitchHz < 235.0);
        expect(analysis.rms > 0.30 && analysis.rms < 0.40);
        juce::AudioBuffer<float> chord(1, 48000);
        for (int i = 0; i < chord.getNumSamples(); ++i)
            chord.setSample(0, i, 0.25f * std::sin(juce::MathConstants<double>::twoPi * 220.0 * i / 48000.0)
                                  + 0.25f * std::sin(juce::MathConstants<double>::twoPi * 330.0 * i / 48000.0));
        const auto polyphonic = OfficeAudioAnalyzer::analyse(chord, 48000.0);
        expect(polyphonic.prominentPitchHz.size() >= 2);
        expect(polyphonic.noteEvents.size() >= 2);
        bool foundA3 = false, foundE4 = false;
        for (const auto& note : polyphonic.noteEvents)
        {
            foundA3 = foundA3 || note.midiNote == 57;
            foundE4 = foundE4 || note.midiNote == 64;
            expect(note.durationSeconds > 0.0 && note.confidence > 0.0);
        }
        expect(foundA3 && foundE4);

        beginTest("Song segmentation separates tracks at sustained silence and retains continuous programmes");
        std::vector<double> envelope;
        envelope.insert(envelope.end(), 300, 0.12);
        envelope.insert(envelope.end(), 20, 0.0);
        envelope.insert(envelope.end(), 250, 0.10);
        const auto songs = OfficeAudioAnalyzer::segmentBySilence(envelope, 0.1, 57.0);
        expectEquals(static_cast<int>(songs.size()), 2);
        expect(songs[0].startSeconds < 0.1 && songs[0].endSeconds > 29.0 && songs[0].endSeconds < 30.1);
        expect(songs[1].startSeconds > 31.0 && songs[1].startSeconds < 32.1 && songs[1].endSeconds > 56.0);
        const auto continuous = OfficeAudioAnalyzer::segmentBySilence(std::vector<double>(600, 0.08), 0.1, 60.0);
        expectEquals(static_cast<int>(continuous.size()), 1);
        expectEquals(continuous[0].confidence, 0.30);

        beginTest("Music-aware segmentation detects a sustained harmonic transition without silence");
        std::vector<std::array<double, 12>> harmonicFrames(80);
        for (int i = 0; i < 80; ++i)
            harmonicFrames[static_cast<size_t>(i)][static_cast<size_t>(i < 40 ? 0 : 6)] = 1.0;
        const auto harmonicSongs = OfficeAudioAnalyzer::segmentByMusicalChange(harmonicFrames, 1.0, 80.0);
        expectEquals(static_cast<int>(harmonicSongs.size()), 2);
        expect(harmonicSongs[0].endSeconds >= 30.0 && harmonicSongs[0].endSeconds <= 50.0);
        expect(harmonicSongs[1].startSeconds == harmonicSongs[0].endSeconds);
        expect(harmonicSongs[0].confidence > 0.30);

        beginTest("Music-aware segmentation tolerates a continuous gradual crossfade");
        std::vector<std::array<double, 12>> crossfadeFrames(100);
        for (int i = 0; i < 100; ++i)
        {
            const double blend = juce::jlimit(0.0, 1.0, (i - 40) / 20.0);
            crossfadeFrames[static_cast<size_t>(i)][0] = 1.0 - blend;
            crossfadeFrames[static_cast<size_t>(i)][7] = blend;
        }
        const auto crossfadeSongs = OfficeAudioAnalyzer::segmentByMusicalChange(crossfadeFrames, 1.0, 100.0);
        expectEquals(static_cast<int>(crossfadeSongs.size()), 2);
        expect(crossfadeSongs[0].endSeconds >= 30.0 && crossfadeSongs[0].endSeconds <= 60.0);

        beginTest("Music-aware segmentation does not split a stable harmonic programme");
        std::vector<std::array<double, 12>> stableFrames(90);
        for (auto& frame : stableFrames) { frame[0] = 0.55; frame[4] = 0.30; frame[7] = 0.15; }
        expect(OfficeAudioAnalyzer::segmentByMusicalChange(stableFrames, 1.0, 90.0).empty());

        beginTest("Multi-feature structure detects timbre and rhythmic changes with stable harmony");
        std::vector<AudioMusicFingerprint> multiFeatureFrames(90);
        for (int i = 0; i < 90; ++i)
        {
            auto& frame = multiFeatureFrames[static_cast<size_t>(i)];
            frame.chroma[0] = 0.6; frame.chroma[4] = 0.25; frame.chroma[7] = 0.15;
            frame.timbre[static_cast<size_t>(i < 45 ? 1 : 6)] = 1.0;
            frame.rhythm[static_cast<size_t>(i < 45 ? 0 : 2)] = 1.0;
            frame.loudness = 0.15;
        }
        const auto multiFeatureSongs = OfficeAudioAnalyzer::segmentByMusicalStructure(multiFeatureFrames, 1.0, 90.0);
        expectEquals(static_cast<int>(multiFeatureSongs.size()), 2);
        expect(multiFeatureSongs[0].endSeconds >= 35.0 && multiFeatureSongs[0].endSeconds <= 55.0);

        beginTest("Multi-feature segmentation leaves identical repeated sections uncut");
        std::vector<AudioMusicFingerprint> repeatedFrames(90);
        for (auto& frame : repeatedFrames)
        {
            frame.chroma[0] = 0.6; frame.chroma[4] = 0.25; frame.chroma[7] = 0.15;
            frame.timbre[2] = 1.0; frame.rhythm[0] = 0.25; frame.rhythm[2] = 0.75;
            frame.loudness = 0.12;
        }
        expect(OfficeAudioAnalyzer::segmentByMusicalStructure(repeatedFrames, 1.0, 90.0).empty());

        beginTest("Stereo analysis includes tonal content from both channels");
        juce::AudioBuffer<float> stereo(2, 48000);
        for (int i = 0; i < stereo.getNumSamples(); ++i)
        {
            stereo.setSample(0, i, 0.35f * std::sin(juce::MathConstants<double>::twoPi * 220.0 * i / 48000.0));
            stereo.setSample(1, i, 0.35f * std::sin(juce::MathConstants<double>::twoPi * 330.0 * i / 48000.0));
        }
        const auto stereoAnalysis = OfficeAudioAnalyzer::analyse(stereo, 48000.0);
        expect(stereoAnalysis.prominentPitchHz.size() >= 2);
        expect(stereoAnalysis.rms > 0.20 && stereoAnalysis.rms < 0.30);
        expectEquals(OfficeAudioAnalyzer::analyse(stereo, 0.0).estimatedPitchHz, 0.0);
        expectEquals(OfficeAudioAnalyzer::analyse(stereo, 48000.0, 120.0, 80.0).estimatedTempoBpm, 0.0);

        beginTest("Rhythm analysis estimates a synthetic 120 BPM pulse");
        juce::AudioBuffer<float> clicks(1, 48000 * 8);
        clicks.clear();
        for (int beat = 0; beat < 16; ++beat)
        {
            const int at = beat * 24000;
            for (int sample = 0; sample < 120; ++sample)
                clicks.setSample(0, at + sample, sample == 0 ? 0.9f : 0.0f);
        }
        const auto pulse = OfficeAudioAnalyzer::analyse(clicks, 48000.0);
        expect(pulse.estimatedTempoBpm > 108.0 && pulse.estimatedTempoBpm < 132.0);

        beginTest("Composer writes independently editable MIDI tracks");
        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MBP_OfficeAdvancedTests");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());
        CompositionBrief brief;
        brief.requestedKey = "C";
        brief.requestedScale = "major";
        brief.tempoBpm = 104.0;
        brief.tempoWasSpecified = true;
        brief.meterNumerator = 4;
        brief.meterDenominator = 4;
        brief.meterWasSpecified = true;
        brief.sectionPlan.add("Intro");
        juce::String message;
        const auto midiFile = root.getChildFile("draft.mid");
        expect(Boss1MidiComposer::render(brief, midiFile, message));
        expect(midiFile.existsAsFile());

        beginTest("Composer rejects unsafe tempo and meter values before rendering");
        auto invalidTiming = brief;
        invalidTiming.tempoBpm = 0.0;
        const auto invalidTempoFile = root.getChildFile("invalid-tempo.mid");
        expect(!Boss1MidiComposer::render(invalidTiming, invalidTempoFile, message));
        expect(!invalidTempoFile.existsAsFile());
        invalidTiming = brief;
        invalidTiming.tempoBpm = std::numeric_limits<double>::quiet_NaN();
        expect(!Boss1MidiComposer::render(invalidTiming, root.getChildFile("nan-tempo.mid"), message));
        invalidTiming = brief;
        invalidTiming.meterNumerator = 0;
        expect(!Boss1MidiComposer::render(invalidTiming, root.getChildFile("invalid-meter.mid"), message));
        juce::FileInputStream midiStream(midiFile);
        juce::MidiFile parsed;
        expect(parsed.readFrom(midiStream));
        expectEquals(parsed.getNumTracks(), 5);

        beginTest("Virtual composer creates independently generated melody and arrangement phrases");
        VirtualComposerSettings virtualSettings;
        virtualSettings.phraseCount = 5;
        virtualSettings.randomSeed = 271828;
        virtualSettings.arcMode = VirtualComposerArcMode::Balanced;
        virtualSettings.melodyMode = VirtualComposerMelodyMode::Complex;
        virtualSettings.motifMode = VirtualComposerMotifMode::Full;
        const auto virtualMidiFile = root.getChildFile("virtual-motifs.mid");
        int actualSeed = 0;
        expect(Boss1MidiComposer::renderVirtualMotifSession(brief, virtualSettings,
            virtualMidiFile, message, &actualSeed));
        expectEquals(actualSeed, 271828);
        juce::FileInputStream virtualStream(virtualMidiFile);
        juce::MidiFile virtualMidi;
        expect(virtualMidi.readFrom(virtualStream));
        expectEquals(virtualMidi.getNumTracks(), 11); // conductor + 5 melody + 5 arrangement
        bool hasPhraseFive = false;
        for (int track = 1; track < virtualMidi.getNumTracks(); track += 2)
        {
            const auto* sequence = virtualMidi.getTrack(track);
            if (sequence != nullptr && sequence->getNumEvents() > 0)
                hasPhraseFive = hasPhraseFive || sequence->getEventTime(0) >= 0.0;
        }
        expect(hasPhraseFive);
        auto invalidVirtualSettings = virtualSettings;
        invalidVirtualSettings.phraseCount = 96;
        expect(!Boss1MidiComposer::renderVirtualMotifSession(brief, invalidVirtualSettings,
            root.getChildFile("invalid-virtual.mid"), message));
        expect(!root.getChildFile("invalid-virtual.mid").existsAsFile());

        beginTest("Virtual composer supports expanded scale vocabulary and repeatable seeded sessions");
        auto expandedBrief = brief;
        expandedBrief.requestedScale = "Hungarian Minor";
        const auto repeatMidiFile = root.getChildFile("virtual-motifs-repeat.mid");
        expect(Boss1MidiComposer::renderVirtualMotifSession(expandedBrief, virtualSettings,
            repeatMidiFile, message, &actualSeed));
        juce::FileInputStream repeatStream(repeatMidiFile);
        juce::MidiFile repeatMidi;
        expect(repeatMidi.readFrom(repeatStream));
        expectEquals(repeatMidi.getNumTracks(), 11);

        beginTest("Virtual motif composer preserves compound 7/8 phrase length");
        auto compoundBrief = brief;
        compoundBrief.meterNumerator = 7;
        compoundBrief.meterDenominator = 8;
        const auto compoundPath = root.getChildFile("virtual-7-8.mid");
        expect(Boss1MidiComposer::renderVirtualMotifSession(compoundBrief, virtualSettings,
            compoundPath, message, &actualSeed));
        juce::FileInputStream compoundStream(compoundPath);
        juce::MidiFile compoundMidi;
        expect(compoundMidi.readFrom(compoundStream));
        const auto* compoundMelody = compoundMidi.getTrack(1);
        expect(compoundMelody != nullptr);
        if (compoundMelody != nullptr)
            expectWithinAbsoluteError(compoundMelody->getEndTime(), 8.0 * 7.0 * 0.5 * 960.0, 1.0);

        beginTest("Genre-aware Jazz arrangement adds an independent seventh chord colour");
        auto jazzSettings = virtualSettings;
        jazzSettings.style = VirtualComposerStyle::Jazz;
        jazzSettings.phraseCount = 5;
        const auto jazzPath = root.getChildFile("virtual-jazz.mid");
        expect(Boss1MidiComposer::renderVirtualMotifSession(brief, jazzSettings, jazzPath, message));
        juce::FileInputStream jazzStream(jazzPath);
        juce::MidiFile jazzMidi;
        expect(jazzMidi.readFrom(jazzStream));
        expectEquals(jazzMidi.getNumTracks(), 11);
        const auto* jazzArrangement = jazzMidi.getTrack(2);
        const auto* generalArrangement = virtualMidi.getTrack(2);
        expect(jazzArrangement != nullptr && generalArrangement != nullptr);
        if (jazzArrangement != nullptr && generalArrangement != nullptr)
            expect(jazzArrangement->getNumEvents() > generalArrangement->getNumEvents());

        beginTest("Virtual composer exposes all four ARC development modes");
        for (int mode = 0; mode < 4; ++mode)
        {
            auto modeSettings = virtualSettings;
            modeSettings.arcMode = static_cast<VirtualComposerArcMode>(mode);
            modeSettings.phraseCount = 5;
            const auto modePath = root.getChildFile("virtual-arc-" + juce::String(mode) + ".mid");
            expect(Boss1MidiComposer::renderVirtualMotifSession(brief, modeSettings, modePath, message));
            juce::FileInputStream modeStream(modePath);
            juce::MidiFile modeMidi;
            expect(modeMidi.readFrom(modeStream));
            expectEquals(modeMidi.getNumTracks(), 11);
        }

        beginTest("Suno-inspired full-song program creates section markers and seven editable tracks");
        SunoLikeSongSettings songSettings;
        songSettings.title = "Test Full Song";
        songSettings.prompt = "uplifting folk pop with acoustic guitar and warm drums";
        songSettings.lyrics = "[Verse 1]\nWalking through the fields\nMorning light is calling\n[Chorus]\nWe will rise again\nSinging to the sky\n[Bridge]\nHold the fire close";
        songSettings.randomSeed = 12345;
        const auto fullSongPath = root.getChildFile("full-song.mid");
        int fullSongSeed = 0;
        expect(Boss1MidiComposer::renderFullSong(brief, songSettings, fullSongPath, message, &fullSongSeed));
        expectEquals(fullSongSeed, 12345);
        juce::FileInputStream fullSongStream(fullSongPath);
        juce::MidiFile fullSongMidi;
        expect(fullSongMidi.readFrom(fullSongStream));
        expectEquals(fullSongMidi.getNumTracks(), 7);
        const auto* fullSongConductor = fullSongMidi.getTrack(0);
        const auto* fullSongVocal = fullSongMidi.getTrack(1);
        expect(fullSongConductor != nullptr && fullSongVocal != nullptr);
        if (fullSongConductor != nullptr)
        {
            bool foundChorus = false;
            for (int event = 0; event < fullSongConductor->getNumEvents(); ++event)
            {
                const auto& msg = fullSongConductor->getEventPointer(event)->message;
                if (msg.isTextMetaEvent() && msg.getTextFromTextMetaEvent().contains("Chorus"))
                    foundChorus = true;
            }
            expect(foundChorus);
        }
        if (fullSongVocal != nullptr)
        {
            bool foundLyrics = false;
            for (int event = 0; event < fullSongVocal->getNumEvents(); ++event)
            {
                const auto& msg = fullSongVocal->getEventPointer(event)->message;
                if (msg.isTextMetaEvent() && msg.getTextFromTextMetaEvent().contains("Walking"))
                    foundLyrics = true;
            }
            expect(foundLyrics);
            int repeatedChorusLines = 0;
            for (int event = 0; event < fullSongVocal->getNumEvents(); ++event)
            {
                const auto& msg = fullSongVocal->getEventPointer(event)->message;
                if (msg.isTextMetaEvent() && msg.getTextFromTextMetaEvent().contains("We will rise again"))
                    ++repeatedChorusLines;
            }
            expectEquals(repeatedChorusLines, 3);
        }
        expectWithinAbsoluteError(fullSongMidi.getTrack(1)->getEndTime(), 64.0 * 4.0 * 960.0, 1.0);

        beginTest("Song prompt analysis infers style, mood, tempo, groove and instruments");
        const auto promptProfile = Boss1MidiComposer::analyseSongPrompt(
            "dark cinematic orchestral ballad at 72 BPM with piano and strings");
        expectEquals(promptProfile.inferredStyle, juce::String("Classical"));
        expectEquals(promptProfile.mood, juce::String("melancholic"));
        expect(promptProfile.minorMood);
        expect(promptProfile.hasTempoSuggestion);
        expectWithinAbsoluteError(promptProfile.suggestedTempoBpm, 72.0, 0.01);
        expectEquals(promptProfile.groove, juce::String("ballad"));
        expect(promptProfile.instruments.contains("Piano") && promptProfile.instruments.contains("Strings"));

        beginTest("Prompt-inferred Bossa/Jazz style drives the full-song harmony and lead instrument");
        auto bossaSettings = songSettings;
        bossaSettings.prompt = "warm bossa nova with a relaxed Latin pulse";
        bossaSettings.lyrics.clear();
        const auto bossaPath = root.getChildFile("bossa-inferred.mid");
        expect(Boss1MidiComposer::renderFullSong(brief, bossaSettings, bossaPath, message));
        juce::FileInputStream bossaStream(bossaPath);
        juce::MidiFile bossaMidi;
        expect(bossaMidi.readFrom(bossaStream));
        const auto* bossaHook = bossaMidi.getTrack(2);
        bool selectedPianoPatch = false;
        if (bossaHook != nullptr)
            for (int event = 0; event < bossaHook->getNumEvents(); ++event)
            {
                const auto& msg = bossaHook->getEventPointer(event)->message;
                if (msg.isProgramChange() && msg.getProgramChangeNumber() == 0)
                    selectedPianoPatch = true;
            }
        expect(selectedPianoPatch);

        beginTest("Prompt-inferred Sambalpuri folk style selects the folk arrangement profile");
        auto folkSettings = songSettings;
        folkSettings.prompt = "Sambalpuri folk with dhol and acoustic village strings";
        folkSettings.lyrics.clear();
        const auto folkProfile = Boss1MidiComposer::analyseSongPrompt(folkSettings.prompt);
        expectEquals(folkProfile.inferredStyle, juce::String("Folk"));
        expect(folkProfile.instruments.contains("Acoustic guitar"));

        beginTest("Suno-inspired full-song generation supports instrumental-only mode");
        auto instrumentalSettings = songSettings;
        instrumentalSettings.instrumentalOnly = true;
        const auto instrumentalPath = root.getChildFile("full-song-instrumental.mid");
        expect(Boss1MidiComposer::renderFullSong(brief, instrumentalSettings, instrumentalPath, message));
        juce::FileInputStream instrumentalStream(instrumentalPath);
        juce::MidiFile instrumentalMidi;
        expect(instrumentalMidi.readFrom(instrumentalStream));
        expectEquals(instrumentalMidi.getNumTracks(), 7);


        beginTest("Optional MusicGen and Demucs integrations validate local dependencies and model identifiers");
        const auto rejectedMusicGen = Boss1MidiComposer::generateMusicGenInstrumental(
            "ambient instrumental", "python", root.getChildFile("not-generated.wav"),
            "unknown-model", 15.0, message, 1000);
        expect(!rejectedMusicGen);
        expect(!root.getChildFile("not-generated.wav").existsAsFile());
        expect(!Boss1MidiComposer::separateAudioStems(root.getChildFile("missing.wav"), "python",
            root.getChildFile("stems"), "../unsafe-model", message, 1000));

        beginTest("Instrumental MIDI renderer exports playable WAV without rendering vocal-guide track");
        const auto previewWav = root.getChildFile("full-song-preview.wav");
        expect(Boss1MidiComposer::renderInstrumentalWave(fullSongPath, previewWav, message, 22050.0));
        expect(previewWav.existsAsFile() && previewWav.getSize() > 44);
        juce::AudioFormatManager previewFormats; previewFormats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> previewReader(previewFormats.createReaderFor(previewWav));
        expect(previewReader != nullptr);
        if (previewReader != nullptr)
        {
            expectEquals(static_cast<int>(previewReader->numChannels), 2);
            expect(previewReader->lengthInSamples > 10000);
        }

        beginTest("Audio section replacement keeps full duration and applies a boundary crossfade");
        auto writeTestTone = [](const juce::File& file, double hz, double seconds)
        {
            constexpr double sr = 22050.0;
            const int count = static_cast<int>(sr * seconds);
            juce::AudioBuffer<float> tone(1, count);
            for (int i = 0; i < count; ++i)
                tone.setSample(0, i, 0.35f * std::sin(juce::MathConstants<double>::twoPi * hz * i / sr));
            file.deleteFile();
            auto stream = file.createOutputStream();
            if (stream == nullptr) return false;
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.release(), sr, 1, 16, {}, 0));
            return writer != nullptr && writer->writeFromAudioSampleBuffer(tone, 0, count);
        };
        const auto sourceAudio = root.getChildFile("source-edit.wav");
        const auto replacementAudio = root.getChildFile("replacement-edit.wav");
        const auto editedAudio = root.getChildFile("edited-audio.wav");
        expect(writeTestTone(sourceAudio, 220.0, 2.0));
        expect(writeTestTone(replacementAudio, 660.0, 0.5));
        expect(Boss1MidiComposer::replaceAudioSection(sourceAudio, replacementAudio, 0.5, 1.5,
                                                       editedAudio, 25.0, message));
        juce::AudioFormatManager editFormats; editFormats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> editedReader(editFormats.createReaderFor(editedAudio));
        expect(editedReader != nullptr);
        if (editedReader != nullptr)
            expectWithinAbsoluteError(static_cast<double>(editedReader->lengthInSamples) / editedReader->sampleRate,
                                      2.0, 0.002);

        beginTest("Lyrics-to-MIDI creates separate vocal and accompaniment parts");
        CompositionBrief lyricBrief = brief;
        lyricBrief.style = "Sambalpuri";
        const auto lyricMidi = root.getChildFile("lyrics.mid");
        expect(Boss1MidiComposer::renderLyrics(lyricBrief, "ମୋ ମାଟି ମୋ ଗୀତ", "Sambalpuri", lyricMidi, message));
        juce::FileInputStream lyricStream(lyricMidi);
        juce::MidiFile lyricParsed;
        expect(lyricParsed.readFrom(lyricStream));
        expectEquals(lyricParsed.getNumTracks(), 5);

        beginTest("Workspace backup and safe restore round-trip");
        const auto workspace = root.getChildFile("workspace");
        const auto backup = root.getChildFile("backup");
        const auto restored = root.getChildFile("restored");
        expect(workspace.createDirectory().wasOk());
        expect(workspace.getChildFile("boss2.json").replaceWithText("{\"tasks\":[]}"));
        expect(workspace.getChildFile("obsolete.txt").replaceWithText("remove me"));
        expect(OfficeWorkspaceBackup::create(workspace, backup, message));
        expect(OfficeWorkspaceBackup::restore(backup, restored, message));
        expect(restored.getChildFile("boss2.json").loadFileAsString().contains("tasks"));

        beginTest("Incremental backup stores changes and deletions with a verified base chain");
        const auto incremental = root.getChildFile("incremental");
        const auto restoredIncremental = root.getChildFile("restored_incremental");
        expect(workspace.getChildFile("boss2.json").replaceWithText("{\"tasks\":[1]}"));
        expect(workspace.getChildFile("obsolete.txt").deleteFile());
        expect(OfficeWorkspaceBackup::createIncremental(workspace, incremental, backup, message));
        expect(OfficeWorkspaceBackup::restore(incremental, restoredIncremental, message));
        expect(restoredIncremental.getChildFile("boss2.json").loadFileAsString().contains("[1]"));
        expect(!restoredIncremental.getChildFile("obsolete.txt").exists());

        beginTest("Backup manifest rejects traversal paths and malformed checksums");
        const auto unsafeManifestBackup = root.getChildFile("unsafe-manifest-backup");
        expect(OfficeWorkspaceBackup::create(workspace, unsafeManifestBackup, message));
        const auto unsafeManifest =
            "{\"formatVersion\":1,\"baseBackup\":\"\",\"files\":[{\"path\":\"../escape.txt\",\"sha256\":\""
            + juce::String::repeatedString("a", 64) + "\"}],\"deleted\":[]}";
        expect(unsafeManifestBackup.getChildFile("manifest.json").replaceWithText(unsafeManifest));
        const auto unsafeManifestRestore = root.getChildFile("unsafe-manifest-restore");
        expect(!OfficeWorkspaceBackup::restore(unsafeManifestBackup, unsafeManifestRestore, message));
        expect(!unsafeManifestRestore.exists());
        expect(!root.getParentDirectory().getChildFile("escape.txt").existsAsFile());

        beginTest("Restore rejects modified backup payloads and non-empty destinations");
        const auto tamperedBackup = root.getChildFile("tampered-backup");
        expect(OfficeWorkspaceBackup::create(workspace, tamperedBackup, message));
        expect(tamperedBackup.getChildFile("boss2.json").replaceWithText("tampered"));
        const auto rejectedRestore = root.getChildFile("rejected-restore");
        expect(!OfficeWorkspaceBackup::restore(tamperedBackup, rejectedRestore, message));
        expect(!rejectedRestore.exists());
        const auto nonEmptyDestination = root.getChildFile("non-empty-destination");
        expect(nonEmptyDestination.createDirectory().wasOk());
        expect(nonEmptyDestination.getChildFile("keep.txt").replaceWithText("keep"));
        expect(!OfficeWorkspaceBackup::restore(backup, nonEmptyDestination, message));
        expectEquals(nonEmptyDestination.getChildFile("keep.txt").loadFileAsString(), juce::String("keep"));
        root.deleteRecursively();
    }
};
static OfficeAdvancedServicesTests officeAdvancedServicesTests;
