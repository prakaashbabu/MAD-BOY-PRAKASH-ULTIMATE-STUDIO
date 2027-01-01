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
