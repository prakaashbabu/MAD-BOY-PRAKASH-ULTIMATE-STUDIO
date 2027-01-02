#include <JuceHeader.h>
#include <cmath>
#include <limits>
#include "../Source/Office/Boss2IntelligentCore.h"
#include "../Source/Office/Future/OfficeCoordinator.h"
#include "../Source/Office/Future/MusicVidyaKnowledgeBase.h"

class OfficeMusicIntegrationTests final : public juce::UnitTest
{
public:
    OfficeMusicIntegrationTests() : UnitTest("Office BOSS and Music Vidya Integration", "Office") {}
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

        beginTest("BOSS-2 music rule engine rejects non-finite and invalid MIDI event data");
        Boss2MusicRuleEngine rules;
        MusicPresetRequest invalidTempo;
        invalidTempo.style = MusicStyleId::Sambalpuri;
        invalidTempo.targetBpm = std::numeric_limits<double>::quiet_NaN();
        const auto safePreset = rules.buildPreset(invalidTempo);
        expect(std::isfinite(safePreset.defaultBpm));
        expect(safePreset.defaultBpm >= safePreset.bpmMin && safePreset.defaultBpm <= safePreset.bpmMax);
        std::vector<MusicNoteEvent> badBeat {{60, std::numeric_limits<double>::quiet_NaN(), 1.0, 100}};
        const auto badBeatResult = rules.evaluateMelody(badBeat, safePreset);
        expect(badBeatResult.hardViolation);
        std::vector<MusicNoteEvent> badDuration {{60, 0.0, std::numeric_limits<double>::infinity(), 100}};
        expect(rules.evaluateMelody(badDuration, safePreset).hardViolation);
        std::vector<MusicNoteEvent> badVelocity {{60, 0.0, 1.0, 128}};
        expect(rules.evaluateMelody(badVelocity, safePreset).hardViolation);

        beginTest("Raga scale candidate abstains unless tonic and pitch evidence are sufficient");
        std::vector<MusicNoteEvent> bhupali;
        const int bhupaliNotes[] = { 60, 62, 64, 67, 69 };
        for (int repeat = 0; repeat < 5; ++repeat)
            for (int i = 0; i < 5; ++i)
                bhupali.push_back({ bhupaliNotes[i], static_cast<double>(repeat * 5 + i), 0.5, 100 });
        const auto ragaCandidate = rules.recognizeRagaScaleCandidate(bhupali, 0);
        expect(ragaCandidate.candidateAvailable);
        expect(ragaCandidate.candidateName.containsIgnoreCase("Bhupali"));
        expect(ragaCandidate.evidenceUrl.startsWith("https://ncert.nic.in/"));
        expect(ragaCandidate.limitation.containsIgnoreCase("does not establish"));
        expectEquals(ragaCandidate.tonicPitchClass, 0);

        const auto noTonic = rules.recognizeRagaScaleCandidate(bhupali, -1);
        expect(!noTonic.candidateAvailable);
        const auto tooShort = rules.recognizeRagaScaleCandidate(
            std::vector<MusicNoteEvent> { {60, 0.0, 1.0, 100} }, 0);
        expect(!tooShort.candidateAvailable);

        beginTest("Evidence-linked tala candidate recognition is confidence-gated");
        std::vector<MusicNoteEvent> teentaal;
        for (int cycle = 0; cycle < 4; ++cycle)
            for (int beat = 0; beat < 16; ++beat)
                teentaal.push_back({60, static_cast<double>(cycle * 16 + beat), 0.25,
                    (beat == 0 || beat == 4 || beat == 12) ? 118 : (beat == 8 ? 42 : 72)});
        const auto tala = rules.recognizeTalaFromPercussion(teentaal);
        expect(tala.recognized);
        expectEquals(tala.talaName, juce::String("Teentaal"));
        expectEquals(tala.matras, 16);
        expect(tala.evidenceUrl.startsWith("https://ncert.nic.in/"));
        expect(tala.limitation.containsIgnoreCase("percussion-only"));

        std::vector<MusicNoteEvent> shortPhrase {{60, 0.0, 0.25, 120}, {60, 1.0, 0.25, 40}};
        const auto insufficient = rules.recognizeTalaFromPercussion(shortPhrase);
        expect(!insufficient.recognized);
        expectEquals(insufficient.matras, 0);

        beginTest("BOSS-2 music rule engine builds presets and evaluates melody");
        const auto preset = boss2.buildMusicPresetFor("Sambalpuri folk 105 BPM");
        expectEquals(preset.style, juce::String("sambalpuri_kosli"));
        expect(preset.rhythmRoles.contains("dhol"));
        std::vector<MusicNoteEvent> notes {{60, 0.0, 1.0, 100}, {62, 1.0, 1.0, 95}, {64, 2.0, 1.0, 90}};
        const auto evaluation = boss2.evaluateMusicMelody(notes, preset);
        expect(evaluation.compliance >= 0.0 && evaluation.compliance <= 100.0);
        const auto presetJson = preset.toVar();
        expect(presetJson.getProperty("generationPolicy", {}).toString().containsIgnoreCase("confidence-tagged"));
        expect(presetJson.getProperty("rhythmRoles", {}).isArray());
        const auto ruleCatalog = boss2.exportMusicRuleCatalog();
        expect(ruleCatalog.isObject());
        expect(ruleCatalog.getProperty("rules", {}).isArray());
        expect(ruleCatalog.getProperty("rules", {}).getArray() != nullptr
               && ruleCatalog.getProperty("rules", {}).getArray()->size() >= 15);
        tempRoot.deleteRecursively();
    }
};
static OfficeMusicIntegrationTests officeMusicIntegrationTests;
