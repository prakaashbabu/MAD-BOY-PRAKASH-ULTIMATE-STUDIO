#include <JuceHeader.h>
#include <cmath>
#include "../Source/Office/Future/OfficeAdvancedServices.h"
#include "../Source/Office/Future/RegionalArtistValidation.h"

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
        std::cerr << "[OFFICE ADV TEST] before mono sine analysis" << std::endl;
        const auto analysis = OfficeAudioAnalyzer::analyse(tone, 48000.0);
        std::cerr << "[OFFICE ADV TEST] after mono sine analysis" << std::endl;
        expect(analysis.estimatedPitchHz > 205.0 && analysis.estimatedPitchHz < 235.0);
        expect(analysis.rms > 0.30 && analysis.rms < 0.40);
        juce::AudioBuffer<float> chord(1, 48000);
        for (int i = 0; i < chord.getNumSamples(); ++i)
            chord.setSample(0, i, 0.25f * std::sin(juce::MathConstants<double>::twoPi * 220.0 * i / 48000.0)
                                  + 0.25f * std::sin(juce::MathConstants<double>::twoPi * 330.0 * i / 48000.0));
        std::cerr << "[OFFICE ADV TEST] before polyphonic analysis" << std::endl;
        const auto polyphonic = OfficeAudioAnalyzer::analyse(chord, 48000.0);
        std::cerr << "[OFFICE ADV TEST] after polyphonic analysis" << std::endl;
        expect(polyphonic.prominentPitchHz.size() >= 2);

        beginTest("Stereo analysis includes tonal content from both channels");
        juce::AudioBuffer<float> stereo(2, 48000);
        for (int i = 0; i < stereo.getNumSamples(); ++i)
        {
            stereo.setSample(0, i, 0.35f * std::sin(juce::MathConstants<double>::twoPi * 220.0 * i / 48000.0));
            stereo.setSample(1, i, 0.35f * std::sin(juce::MathConstants<double>::twoPi * 330.0 * i / 48000.0));
        }
        std::cerr << "[OFFICE ADV TEST] before stereo analysis" << std::endl;
        const auto stereoAnalysis = OfficeAudioAnalyzer::analyse(stereo, 48000.0);
        std::cerr << "[OFFICE ADV TEST] after stereo analysis" << std::endl;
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
        std::cerr << "[OFFICE ADV TEST] before pulse analysis" << std::endl;
        const auto pulse = OfficeAudioAnalyzer::analyse(clicks, 48000.0);
        std::cerr << "[OFFICE ADV TEST] after pulse analysis" << std::endl;
        expect(pulse.estimatedTempoBpm > 108.0 && pulse.estimatedTempoBpm < 132.0);

        beginTest("Tala analysis exposes cautious cycle and subdivision hypotheses");
        juce::AudioBuffer<float> accented(1, 48000 * 12);
        accented.clear();
        for (int beat = 0; beat < 24; ++beat)
        {
            const int at = beat * 24000;
            const float amplitude = (beat % 4 == 0) ? 1.0f : 0.35f;
            for (int sample = 0; sample < 180; ++sample)
                accented.setSample(0, at + sample, sample == 0 ? amplitude : 0.0f);
        }
        std::cerr << "[OFFICE ADV TEST] before tala analysis" << std::endl;
        const auto talaHypothesis = OfficeAudioAnalyzer::analyse(accented, 48000.0);
        std::cerr << "[OFFICE ADV TEST] after tala analysis" << std::endl;
        expect(talaHypothesis.estimatedTempoBpm > 108.0 && talaHypothesis.estimatedTempoBpm < 132.0);
        expect(talaHypothesis.beatAccentProfile.size() > 0);
        expect(talaHypothesis.talaAnalysisSummary.contains("named tala"));
        expect(talaHypothesis.cycleLengthCandidate == 0 || talaHypothesis.cycleLengthCandidate >= 3);
        std::cerr << "[OFFICE ADV TEST] tala assertions complete" << std::endl;

        beginTest("Artist review packet requires source-linked consent and practitioner approval");
        const auto reviewRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP_RegionalReviewTests");
        reviewRoot.deleteRecursively();
        expect(reviewRoot.createDirectory().wasOk());
        ResearchEvidenceLedger ledger(reviewRoot.getChildFile("evidence.jsonl"));
        juce::Array<juce::var> performances;
        const char* performerNames[] = { "Performer A", "Performer B", "Performer A" };
        for (int i = 0; i < 3; ++i)
        {
            const auto source = reviewRoot.getChildFile("performance-" + juce::String(i) + ".wav");
            expect(source.replaceWithText("source evidence " + juce::String(i)));
            ResearchEvidenceRecord record;
            expect(ledger.recordSource(source, "wav", "artist review fixture", "fixture",
                                       "test source only", &record));
            auto* performance = new juce::DynamicObject();
            performance->setProperty("performerName", performerNames[i]);
            performance->setProperty("sourceEvidenceId", record.evidenceId);
            performance->setProperty("sha256", record.sha256);
            performance->setProperty("region", "Western Odisha");
            performance->setProperty("context", "folk performance");
            performance->setProperty("consentGranted", true);
            performances.add(juce::var(performance));
        }
        auto* reviewer = new juce::DynamicObject();
        reviewer->setProperty("name", "Practitioner reviewer");
        reviewer->setProperty("qualification", "Community music practitioner");
        reviewer->setProperty("scope", "Sambalpuri folk");
        reviewer->setProperty("attestation", "I reviewed the supplied recordings.");
        reviewer->setProperty("decision", "approve");
        juce::Array<juce::var> reviewers; reviewers.add(juce::var(reviewer));
        auto* packetObject = new juce::DynamicObject();
        packetObject->setProperty("tradition", "sambalpuri_kosli");
        packetObject->setProperty("subStyle", "Dalkhai variant (review fixture)");
        packetObject->setProperty("region", "Western Odisha");
        packetObject->setProperty("languageVariety", "Sambalpuri");
        packetObject->setProperty("performanceContext", "Community dance song");
        packetObject->setProperty("reviewDate", "2026-12-10");
        packetObject->setProperty("performances", performances);
        packetObject->setProperty("reviewers", reviewers);
        packetObject->setProperty("variantNotes", "Fixture only; no musical claims.");
        packetObject->setProperty("limitations", "Automated test fixture.");
        // Keep a JUCE var owner alive across validation calls. A temporary var(packetObject)
        // releases the DynamicObject when the call returns, leaving packetObject dangling.
        juce::var packetVar(packetObject);
        juce::String artistReport;
        std::cerr << "[OFFICE ADV TEST] before artist packet validation" << std::endl;
        expect(RegionalArtistValidation::validatePacket(packetVar, ledger, artistReport));
        std::cerr << "[OFFICE ADV TEST] after artist packet validation" << std::endl;
        std::cerr << "[OFFICE ADV TEST] before artist report assertion" << std::endl;
        expect(artistReport.contains("not independently certified"));
        std::cerr << "[OFFICE ADV TEST] after artist report assertion" << std::endl;
        // Build a detached invalid fixture instead of mutating nested DynamicObjects
        // shared by JUCE var/Array copies (which can alias the original packet).
        std::cerr << "[OFFICE ADV TEST] before detached tamper fixture" << std::endl;
        juce::Array<juce::var> wrongHashPerformances;
        for (int i = 0; i < performances.size(); ++i)
        {
            std::cerr << "[OFFICE ADV TEST] detach performance index=" << i << std::endl;
            const auto* original = performances.getReference(i).getDynamicObject();
            if (original == nullptr)
                continue;
            auto* detached = new juce::DynamicObject();
            detached->setProperty("performerName", original->getProperty("performerName"));
            detached->setProperty("sourceEvidenceId", original->getProperty("sourceEvidenceId"));
            detached->setProperty("sha256", original->getProperty("sha256"));
            detached->setProperty("region", original->getProperty("region"));
            detached->setProperty("context", original->getProperty("context"));
            detached->setProperty("consentGranted", original->getProperty("consentGranted"));
            wrongHashPerformances.add(juce::var(detached));
            std::cerr << "[OFFICE ADV TEST] detached performance index=" << i << std::endl;
        }
        std::cerr << "[OFFICE ADV TEST] detached fixture size=" << wrongHashPerformances.size() << std::endl;
        juce::String invalidHash;
        for (int i = 0; i < 64; ++i) invalidHash << "0";
        if (wrongHashPerformances.size() > 0)
        {
            auto* firstDetached = wrongHashPerformances.getReference(0).getDynamicObject();
            if (firstDetached != nullptr)
                firstDetached->setProperty("sha256", invalidHash);
        }
        std::cerr << "[OFFICE ADV TEST] tampered fixture ready" << std::endl;
        packetObject->setProperty("performances", wrongHashPerformances);
        std::cerr << "[OFFICE ADV TEST] tampered packet assembled" << std::endl;
        std::cerr << "[OFFICE ADV TEST] before tampered hash rejection" << std::endl;
        expect(!RegionalArtistValidation::validatePacket(packetVar, ledger, artistReport));
        std::cerr << "[OFFICE ADV TEST] after tampered hash rejection" << std::endl;
        packetObject->setProperty("performances", juce::Array<juce::var>());
        std::cerr << "[OFFICE ADV TEST] before missing performances rejection" << std::endl;
        expect(!RegionalArtistValidation::validatePacket(packetVar, ledger, artistReport));
        std::cerr << "[OFFICE ADV TEST] after missing performances rejection" << std::endl;
        reviewRoot.deleteRecursively();

        std::cerr << "[OFFICE ADV TEST] artist review complete" << std::endl;
        beginTest("Composer writes independently editable MIDI tracks");
        auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MBP_OfficeAdvancedTests");
        std::cerr << "[OFFICE ADV TEST] backup tests complete" << std::endl;
        root.deleteRecursively();
        std::cerr << "[OFFICE ADV TEST] suite body complete" << std::endl;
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
        juce::FileInputStream midiStream(midiFile);
        juce::MidiFile parsed;
        expect(parsed.readFrom(midiStream));
        expectEquals(parsed.getNumTracks(), 5);
        std::cerr << "[OFFICE ADV TEST] composer MIDI complete" << std::endl;

        beginTest("Lyrics-to-MIDI creates separate vocal and accompaniment parts");
        CompositionBrief lyricBrief = brief;
        lyricBrief.style = "Sambalpuri";
        const auto lyricMidi = root.getChildFile("lyrics.mid");
        expect(Boss1MidiComposer::renderLyrics(lyricBrief, "ମୋ ମାଟି ମୋ ଗୀତ", "Sambalpuri", lyricMidi, message));
        juce::FileInputStream lyricStream(lyricMidi);
        juce::MidiFile lyricParsed;
        expect(lyricParsed.readFrom(lyricStream));
        expectEquals(lyricParsed.getNumTracks(), 5);
        std::cerr << "[OFFICE ADV TEST] lyrics MIDI complete" << std::endl;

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
