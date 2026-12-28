#include <JuceHeader.h>
#include "../Source/Office/Boss2IntelligentCore.h"
#include "../Source/Office/Future/OfficeCoordinator.h"
#include "../Source/Office/Future/MusicVidyaKnowledgeBase.h"
#include "../Source/FI/FITrackOffice.h"

class OfficeMusicIntegrationTests final : public juce::UnitTest
{
public:
    OfficeMusicIntegrationTests() : UnitTest("Office BOSS and Music Vidya Integration", "Office-Music") {}
    void runTest() override
    {
        using namespace mbp::office;
        beginTest("All three offline curriculum datasets load and are shared");
        MusicVidyaKnowledgeBase knowledge;
        expect(knowledge.isReady());
        expectEquals(knowledge.datasetCount(), 3);
        expect(knowledge.hasLanguage("Hindi"));
        expect(knowledge.hasLanguage("Odia"));
        expect(knowledge.hasLanguage("Sambalpuri"));
        expect(knowledge.contextFor("Sambalpuri folk song").containsIgnoreCase("Dulduli"));

        beginTest("BOSS-3 research -> BOSS-2 review -> BOSS-1 composition relay");
        OfficeCore transport;
        Boss2IntelligentCore boss2(transport, &knowledge);
        juce::File tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-Office-Music-Integration-Test");
        tempRoot.createDirectory();
        OfficeCoordinator workers(transport, tempRoot, &knowledge);

        const auto researchId = boss2.delegateTask(MemberId::Boss3Research,
            "Research Sambalpuri rhythm", "Research Sambalpuri Dulduli ensemble, instruments and rhythm.");
        expect(researchId.isNotEmpty());
        expect(workers.tick() > 0);
        expectEquals(boss2.collectReports(), 1);
        const auto* researchTask = boss2.findTask(researchId);
        expect(researchTask != nullptr);
        expect(researchTask != nullptr && researchTask->latestReport.containsIgnoreCase("MUSIC VIDYA DATA REVIEWED"));
        expect(boss2.reviewTask(researchId, true, "BOSS-2 accepts research protocol and passes findings to composition."));

        const auto composerId = boss2.delegateTask(MemberId::Boss1Composer,
            "Compose Sambalpuri folk brief",
            "Create a 105 BPM Sambalpuri folk arrangement with Dhol, Madal, Muhuri, Nishan and call-and-response.",
            TaskPriority::High, researchId);
        expect(composerId.isNotEmpty());
        expect(workers.tick() > 0);
        expectEquals(boss2.collectReports(), 1);
        const auto* composerTask = boss2.findTask(composerId);
        expect(composerTask != nullptr);
        expect(composerTask != nullptr && composerTask->latestReport.containsIgnoreCase("MUSIC VIDYA CONTEXT USED"));
        expect(composerTask != nullptr && composerTask->instructions.containsIgnoreCase("BOSS-2 MUSIC RULES"));
        expect(boss2.reviewTask(composerId, true, "Composition brief reviewed by BOSS-2."));


        beginTest("BOSS-1 uses distinct offline grammars for supported arrangement styles");
        const auto folk = Boss1ComposerEngine::composeNotes("Sambalpuri folk root 60 bars 2");
        const auto classical = Boss1ComposerEngine::composeNotes("Indian classical raga root 60 bars 2");
        const auto rock = Boss1ComposerEngine::composeNotes("rock minor root 60 bars 2");
        const auto electronic = Boss1ComposerEngine::composeNotes("EDM root 60 bars 2");
        expect(folk.size() > 0 && classical.size() > 0 && rock.size() > 0 && electronic.size() > 0);
        expect(folk.size() == classical.size() && folk.size() == rock.size());
        expect(folk[0].pitch != -1 && classical[0].pitch != -1);
        bool folkDiffersFromRock = false, rockDiffersFromElectronic = false;
        for (size_t i = 0; i < folk.size(); ++i)
        {
            if (folk[i].pitch != rock[i].pitch || folk[i].lengthBeats != rock[i].lengthBeats)
                folkDiffersFromRock = true;
            if (rock[i].pitch != electronic[i].pitch || rock[i].velocity != electronic[i].velocity)
                rockDiffersFromElectronic = true;
        }
        expect(folkDiffersFromRock);
        expect(rockDiffersFromElectronic);

        beginTest("BOSS-1 composes a validated four-role arrangement from the Office brief");
        const auto fullArrangement = Boss1ComposerEngine::composeArrangement(
            "105 BPM Sambalpuri folk root 62 bars 4 sections 8 minor");
        expect(fullArrangement.valid);
        expectEquals(static_cast<int>(fullArrangement.tracks.size()), 4);
        expectEquals(static_cast<int>(fullArrangement.sections.size()), 8);
        expectEquals(fullArrangement.settings.bpm, 105);
        expectEquals(fullArrangement.tracks[0].midiChannel, 1);
        expectEquals(fullArrangement.tracks[3].midiChannel, 10);
        const auto classicalArrangement = Boss1ComposerEngine::composeArrangement(
            "Indian classical 90 BPM root 60 bars 2 sections 3");
        expect(classicalArrangement.valid);
        expect(classicalArrangement.tracks[0].notes.size() > 0);
        expectEquals(static_cast<int>(classicalArrangement.sections.size()), 3);
        expectEquals(classicalArrangement.settings.bpm, 90);

        beginTest("BOSS-1 Office report carries both legacy melody data and four-role proposal");
        const auto roleTask = boss2.delegateTask(MemberId::Boss1Composer,
            "Full arrangement report", "Compose 105 BPM Sambalpuri folk root 62 bars 4 sections 8.");
        expect(roleTask.isNotEmpty());
        expect(workers.tick() > 0);
        expectEquals(boss2.collectReports(), 1);
        const auto* roleReport = boss2.findTask(roleTask);
        expect(roleReport != nullptr);
        expect(roleReport != nullptr && roleReport->latestReport.contains("MIDI_NOTE_DATA_V1"));
        expect(roleReport != nullptr && roleReport->latestReport.contains("ARRANGEMENT_ROLE_DATA_V1"));
        expect(roleReport != nullptr && roleReport->latestReport.contains("ARRANGEMENT_ROLE_DATA_END"));
        expect(boss2.reviewTask(roleTask, true, "BOSS-2 reviewed the four-role proposal."));

        beginTest("Approved four-role BOSS-1 result is applied to FI as four MIDI tracks");
        mbp::fi::FITrackOffice roleFi(boss2);
        expect(roleFi.applyApprovedArrangementReport(roleTask));
        expectEquals(roleFi.activeTrackCount(), 4);
        expect(roleFi.getTrack(0).notes.size() > 0);
        expect(roleFi.getTrack(1).notes.size() > 0);
        expect(roleFi.getTrack(2).notes.size() > 0);
        expect(roleFi.getTrack(3).notes.size() > 0);
        expectEquals(roleFi.totalUsedSlots(), 4);


        beginTest("BOSS-1 generated MIDI proposal reaches FI only after BOSS-2 approval");
        auto fi = std::make_unique<mbp::fi::FITrackOffice>(boss2);
        expectEquals(fi->createTrack("Lead", 1), 0);
        const auto composeTask = fi->requestTrackWork(0, mbp::fi::FITrackOffice::Operation::Regenerate,
            "Compose a 105 BPM Sambalpuri folk melody in minor, root 60, bars 2.");
        expect(composeTask.isNotEmpty());
        expect(workers.tick() > 0);
        expectEquals(boss2.collectReports(), 1);
        const auto* proposed = boss2.findTask(composeTask);
        expect(proposed != nullptr && proposed->latestReport.contains("MIDI_NOTE_DATA_V1"));
        expect(!fi->applyApprovedComposerReport(composeTask));
        expect(fi->approveAndApplyComposerResult(composeTask, "BOSS-2 approved the generated MIDI proposal."));
        expect(fi->getTrack(0).notes.size() > 0);
        const auto midiOutput = tempRoot.getChildFile("boss1-proposal.mid");
        expect(Boss1ComposerEngine::writeMidiFile(midiOutput, Boss1ComposerEngine::composeNotes("root 60 bars 2")));
        expect(midiOutput.existsAsFile() && midiOutput.getSize() > 32);
        const auto midiFinding = Boss3ResearchEngine::inspectMidiFile(midiOutput);
        expect(midiFinding.methodology.contains("Pitch-class distribution="));
        expect(midiFinding.methodology.contains("Most frequent pitch class="));
        expect(midiFinding.methodology.contains("Rhythm profile="));
        expect(midiFinding.methodology.contains("most common inter-onset interval="));
        expect(midiFinding.limitation.contains("not a detected key or raga"));
        expect(midiFinding.limitation.contains("not a tala or tempo estimate"));

        beginTest("BOSS-3 ingests bounded text and text-based PDF sources");
        const auto textSource = tempRoot.getChildFile("lecture-notes.txt");
        expect(textSource.replaceWithText("Dulduli rhythm\nCall and response"));
        const auto textFinding = Boss3ResearchEngine::ingestTextFile(textSource);
        expect(textFinding.methodology.contains("Dulduli rhythm"));

        const auto ingestTaskId = boss2.delegateTask(MemberId::Boss3Research,
            "Ingest lecture notes", "INGEST_TEXT:" + textSource.getFullPathName());
        expect(ingestTaskId.isNotEmpty());
        expect(workers.tick() > 0);
        expectEquals(boss2.collectReports(), 1);
        const auto* ingestTask = boss2.findTask(ingestTaskId);
        expect(ingestTask != nullptr && ingestTask->latestReport.contains("EVIDENCE_LEDGER_ID:"));
        expect(workers.evidenceLedger().loadRecords().size() > 0);
        expect(boss2.reviewTask(ingestTaskId, true, "BOSS-2 reviewed the source provenance record."));
        const auto pdfSource = tempRoot.getChildFile("music-notes.pdf");
        expect(pdfSource.replaceWithText("%PDF-1.4\nBT (Dhol rhythm and tala) Tj ET\n%%EOF"));
        const auto pdfFinding = Boss3ResearchEngine::inspectPdfFile(pdfSource);
        expect(pdfFinding.methodology.contains("Dhol rhythm"));
        expect(pdfFinding.limitation.containsIgnoreCase("OCR"));

        beginTest("Chamber Assistant remembers root and safely imports/exports files");
        mbp::ConfigService chamberConfig;
        const auto customRoot = tempRoot.getChildFile("CustomChamber");
        expect(workers.assistant().setPermittedRoot(customRoot));
        expect(workers.assistant().saveRootToSettings(chamberConfig));
        expectEquals(chamberConfig.getString("chamber.rootPath"), customRoot.getFullPathName());
        ChamberAssistantService restoredAssistant(transport, tempRoot.getChildFile("TemporaryRoot"));
        expect(restoredAssistant.loadRootFromSettings(chamberConfig));
        expectEquals(restoredAssistant.permittedRoot().getFullPathName(), customRoot.getFullPathName());
        mbp::ConfigService missingRootConfig;
        missingRootConfig.setString("chamber.rootPath", tempRoot.getChildFile("removed-root").getFullPathName());
        expect(!restoredAssistant.loadRootFromSettings(missingRootConfig));
        const auto external = tempRoot.getChildFile("incoming.txt");
        expect(external.replaceWithText("import payload"));
        expect(workers.assistant().importFile(external, "Shared/incoming.txt"));
        const auto exported = tempRoot.getChildFile("exported.txt");
        expect(workers.assistant().exportFile("Shared/incoming.txt", exported));
        expectEquals(exported.loadFileAsString(), juce::String("import payload"));
        expect(!workers.assistant().importFile(external, "../escape.txt"));
        expect(!workers.assistant().exportFile("Shared/incoming.txt", exported));


        beginTest("BOSS-2 music rule engine builds presets and evaluates melody");
        const auto preset = boss2.buildMusicPresetFor("Sambalpuri folk 105 BPM");
        expectEquals(preset.style, juce::String("sambalpuri_kosli"));
        expect(preset.rhythmRoles.contains("dhol"));
        std::vector<MusicNoteEvent> notes {{60, 0.0, 1.0, 100}, {62, 1.0, 1.0, 95}, {64, 2.0, 1.0, 90}};
        const auto evaluation = boss2.evaluateMusicMelody(notes, preset);
        expect(evaluation.compliance >= 0.0 && evaluation.compliance <= 100.0);
        const auto ruleCatalog = boss2.exportMusicRuleCatalog();
        expect(ruleCatalog.isObject());
        expect(ruleCatalog.getProperty("rules", {}).isArray());
        expect(ruleCatalog.getProperty("rules", {}).getArray() != nullptr
               && ruleCatalog.getProperty("rules", {}).getArray()->size() >= 15);
        tempRoot.deleteRecursively();
    }
};
static OfficeMusicIntegrationTests officeMusicIntegrationTests;
