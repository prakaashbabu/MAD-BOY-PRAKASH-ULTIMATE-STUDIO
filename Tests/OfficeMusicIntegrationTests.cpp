#include <JuceHeader.h>
#include <memory>
#include "../Source/Office/Future/OfficeRuntime.h"
#include "../Source/Office/Future/MusicVidyaKnowledgeBase.h"
#include "../Source/FI/FITrackOffice.h"

class OfficeMusicIntegrationTests final : public juce::UnitTest
{
public:
    OfficeMusicIntegrationTests() : UnitTest("Office BOSS and Music Vidya Integration", "Office-Music") {}

    void runTest() override
    {
        using namespace mbp::office;
        using namespace mbp::fi;

        beginTest("Offline curriculum datasets load and expose regional context");
        MusicVidyaKnowledgeBase knowledge;
        expect(knowledge.isReady());
        expectEquals(knowledge.datasetCount(), 3);
        expect(knowledge.hasLanguage("Hindi"));
        expect(knowledge.hasLanguage("Odia"));
        expect(knowledge.hasLanguage("Sambalpuri"));
        expect(knowledge.contextFor("Sambalpuri folk song").containsIgnoreCase("Dulduli"));

        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-Office-Music-Integration-Test");
        beginTest("Universal theory never assumes a major scale for regional or custom requests");
        Boss2MusicRuleEngine musicRules;
        for (const auto style : { MusicStyleId::Hindustani, MusicStyleId::Odia,
                                  MusicStyleId::Sambalpuri, MusicStyleId::Custom })
        {
            MusicPresetRequest request;
            request.style = style;
            request.rootPitchClass = 2;
            const auto preset = musicRules.buildPreset(request);
            expect(preset.scalePitchClasses.isEmpty());
            expect(!static_cast<bool>(preset.toVar().getProperty("scaleConstraintEnabled", true)));
            expect(preset.generationPolicy.contains("no scale is assumed"));
        }

        beginTest("Unspecified scale leaves pitch membership open; explicit scale is enforced");
        MusicPresetRequest openRequest;
        openRequest.style = MusicStyleId::Hindustani;
        const auto openPreset = musicRules.buildPreset(openRequest);
        const std::vector<MusicNoteEvent> testNotes {
            { 61, 0.0, 1.0, 90 }, { 63, 1.0, 1.0, 90 },
            { 66, 2.0, 1.0, 90 }, { 68, 3.0, 1.0, 90 }
        };
        const auto openEvaluation = musicRules.evaluateMelody(testNotes, openPreset);
        expectEquals(openEvaluation.compliance, 100.0);
        expect(openEvaluation.findings.isEmpty());

        MusicPresetRequest constrainedRequest;
        constrainedRequest.style = MusicStyleId::Custom;
        constrainedRequest.rootPitchClass = 2;
        constrainedRequest.scalePitchClasses.add(0);
        constrainedRequest.scalePitchClasses.add(2);
        constrainedRequest.scalePitchClasses.add(14);
        const auto constrainedPreset = musicRules.buildPreset(constrainedRequest);
        expectEquals(constrainedPreset.scalePitchClasses.size(), 2);
        expectEquals(constrainedPreset.scalePitchClasses[0], 0);
        expectEquals(constrainedPreset.scalePitchClasses[1], 2);
        expect(static_cast<bool>(constrainedPreset.toVar().getProperty("scaleConstraintEnabled", false)));
        const auto constrainedEvaluation = musicRules.evaluateMelody(testNotes, constrainedPreset);
        expect(constrainedEvaluation.compliance < 100.0);
        bool scaleFinding = false;
        for (const auto& finding : constrainedEvaluation.findings)
            scaleFinding = scaleFinding || finding.ruleId == "PIT-002";
        expect(scaleFinding);

        root.deleteRecursively();
        expect(root.createDirectory().wasOk());
        OfficeRuntime runtime(root.getChildFile("Assistant"), root.getChildFile("office-events.jsonl"));
        runtime.boss2().setReviewerIdentityProvider([] { return juce::String("music-test-reviewer"); });

        beginTest("BOSS-3 research request is delivered through BOSS-2 for review");
        const auto researchId = runtime.boss2().delegateTask(MemberId::Boss3Research,
            "Research Sambalpuri rhythm", "Research Sambalpuri Dulduli ensemble, instruments and rhythm.");
        expect(researchId.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* researchTask = runtime.boss2().findTask(researchId);
        expect(researchTask != nullptr);
        if (researchTask != nullptr)
        {
            expect(researchTask->status == TaskStatus::AwaitingReview);
            expect(researchTask->latestReport.containsIgnoreCase("BOSS-3 RESEARCH PLAN"));
        }
        const auto researchSource = root.getChildFile("research-plan-evidence.txt");
        expect(researchSource.replaceWithText("Local research plan fixture; source provenance test."));
        ResearchEvidenceRecord researchEvidence;
        expect(runtime.evidenceLedger().recordSource(researchSource, "text", "unit-test",
            "Local research plan fixture; source provenance test.",
            "Synthetic test evidence; not a verified regional claim.", &researchEvidence));
        expect(researchEvidence.evidenceId.isNotEmpty());
        expect(runtime.boss2().reviewTaskWithEvidence(researchId, researchEvidence.evidenceId, true,
            "BOSS-2 accepts the research intake protocol after evidence integrity review."));

        beginTest("PRO VIDYA extraction remains pending until explicit BOSS-2 evidence approval");
        const auto queuedSource = root.getChildFile("queued-pro-vidya-source.txt");
        expect(queuedSource.replaceWithText("Synthetic local source for explicit research approval lifecycle."));
        LearningMaterial queuedMaterial;
        juce::String learningError;
        expect(runtime.learningSystem().ingest(queuedSource, {}, queuedMaterial, learningError), learningError);
        const auto learningCategories = runtime.learningSystem().categories();
        expect(!learningCategories.isEmpty());
        if (!learningCategories.isEmpty())
            expect(runtime.learningSystem().setCategory(queuedMaterial.id,
                learningCategories.getReference(0).id, true, learningError), learningError);
        expect(runtime.learningSystem().setResearchEnabled(true, learningError), learningError);
        LearningMaterial claimedMaterial;
        expect(runtime.learningSystem().claimNextResearchItem(claimedMaterial));
        expectEquals(claimedMaterial.id, queuedMaterial.id);
        const auto queuedTaskId = runtime.boss2().delegateTask(MemberId::Boss3Research,
            "[MV:" + queuedMaterial.id + "] " + queuedMaterial.fileName,
            "Research this local source and return a structured evidence review.", TaskPriority::High);
        expect(queuedTaskId.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* queuedTask = runtime.boss2().findTask(queuedTaskId);
        expect(queuedTask != nullptr);
        if (queuedTask != nullptr)
            expect(queuedTask->status == TaskStatus::AwaitingReview,
                "A completed extraction must remain awaiting review until the explicit approval action.");
        expect(runtime.learningSystem().isActiveResearchItem(queuedMaterial.id),
            "The material claim remains active while BOSS-2 review is pending.");
        ResearchEvidenceRecord queuedEvidence;
        const auto managedSource = juce::File(queuedMaterial.path);
        expect(runtime.evidenceLedger().recordSource(managedSource, "text", "unit-test",
            "Synthetic PRO VIDYA source captured for review.", "Automated extraction is provisional.",
            &queuedEvidence));
        expect(queuedEvidence.evidenceId.isNotEmpty());
        runtime.boss2().setReviewerIdentityProvider([] { return juce::String(); });
        expect(!runtime.boss2().reviewTaskWithEvidence(queuedTaskId, queuedEvidence.evidenceId, true,
            "Approval without an authenticated reviewer must fail closed."));
        auto* stillPending = runtime.boss2().findTask(queuedTaskId);
        expect(stillPending != nullptr && stillPending->status == TaskStatus::AwaitingReview);
        runtime.boss2().setReviewerIdentityProvider([] { return juce::String("invalid\nreviewer"); });
        expect(!runtime.boss2().reviewTaskWithEvidence(queuedTaskId, queuedEvidence.evidenceId, true,
            "A reviewer identity containing a newline must be rejected."));
        runtime.boss2().setReviewerIdentityProvider([] { return juce::String("invalid\rreviewer"); });
        expect(!runtime.boss2().reviewTaskWithEvidence(queuedTaskId, queuedEvidence.evidenceId, true,
            "A reviewer identity containing a carriage return must be rejected."));
        auto identityCalls = std::make_shared<int>(0);
        runtime.boss2().setReviewerIdentityProvider([identityCalls]
        {
            return ++(*identityCalls) == 1 ? juce::String("unit-test-reviewer") : juce::String();
        });
        expect(!runtime.boss2().reviewTaskWithEvidence(queuedTaskId, queuedEvidence.evidenceId, true,
            "A reviewer identity change during approval must not leave accepted evidence."));
        auto* pendingAfterIdentityChange = runtime.boss2().findTask(queuedTaskId);
        expect(pendingAfterIdentityChange != nullptr
            && pendingAfterIdentityChange->status == TaskStatus::AwaitingReview);
        EvidenceReviewStatus compensatedStatus = EvidenceReviewStatus::Unreviewed;
        juce::String compensatedNote;
        expect(runtime.evidenceLedger().latestReviewStatus(queuedEvidence.evidenceId,
            compensatedStatus, compensatedNote));
        expect(compensatedStatus == EvidenceReviewStatus::NeedsFollowUp,
            "Failed task approval must append a compensating NeedsFollowUp evidence event.");

        runtime.boss2().setReviewerIdentityProvider([] { return juce::String("unit-test-reviewer"); });
        expect(runtime.boss2().reviewTaskWithEvidence(queuedTaskId, queuedEvidence.evidenceId, true,
            "Explicit BOSS-2 approval after inspecting the research report."));
        const auto* approvedQueuedTask = runtime.boss2().findTask(queuedTaskId);
        expect(approvedQueuedTask != nullptr);
        if (approvedQueuedTask != nullptr)
            expect(approvedQueuedTask->status == TaskStatus::Approved);
        expect(runtime.learningSystem().completeResearch(queuedMaterial.id,
            approvedQueuedTask != nullptr ? approvedQueuedTask->latestReport : juce::String(), learningError),
            learningError);
        bool queuedResearchComplete = false;
        for (const auto& material : runtime.learningSystem().materials())
            if (material.id == queuedMaterial.id) queuedResearchComplete = material.deepResearchComplete;
        expect(queuedResearchComplete);
        expect(!runtime.learningSystem().isActiveResearchItem(queuedMaterial.id));

        beginTest("PRO VIDYA queue restart reclaims an unapproved material without losing its identity");
        const auto recoveryRoot = root.getChildFile("pro-vidya-queue-recovery");
        MusicVidyaLearningSystem firstSession(recoveryRoot);
        juce::String recoveryError;
        expect(firstSession.initialise(recoveryError), recoveryError);
        const auto recoverySource = root.getChildFile("pro-vidya-recovery-source.txt");
        expect(recoverySource.replaceWithText("Source retained for queue restart recovery."));
        LearningMaterial recoveryMaterial;
        expect(firstSession.ingest(recoverySource, {}, recoveryMaterial, recoveryError), recoveryError);
        const auto recoveryCategories = firstSession.categories();
        expect(!recoveryCategories.isEmpty());
        if (!recoveryCategories.isEmpty())
            expect(firstSession.setCategory(recoveryMaterial.id,
                recoveryCategories.getReference(0).id, true, recoveryError), recoveryError);
        expect(firstSession.setResearchEnabled(true, recoveryError), recoveryError);
        LearningMaterial firstClaim;
        expect(firstSession.claimNextResearchItem(firstClaim));
        expectEquals(firstClaim.id, recoveryMaterial.id);

        MusicVidyaLearningSystem restoredSession(recoveryRoot);
        expect(restoredSession.initialise(recoveryError), recoveryError);
        expect(restoredSession.researchState() == ResearchQueueState::Paused,
            "Restart must restore a running queue as paused.");
        expect(!restoredSession.isActiveResearchItem(recoveryMaterial.id),
            "An interrupted claim must not remain silently active after restart.");
        expect(restoredSession.setResearchEnabled(true, recoveryError), recoveryError);
        LearningMaterial restoredClaim;
        expect(restoredSession.claimNextResearchItem(restoredClaim));
        expectEquals(restoredClaim.id, recoveryMaterial.id,
            "The same unfinished source must be reclaimed before another item is dispatched.");

        beginTest("BOSS-1 FI proposal is reviewed by BOSS-2 before atomic application");
        FITrackOffice fi(runtime.boss2());
        const int bassTrack = fi.createTrack("Bass", 2);
        expectEquals(bassTrack, 0);
        const auto proposalId = fi.requestTrackWork(bassTrack, FITrackOffice::Operation::Regenerate,
            "Tempo BPM: 110\nMeter: 4/4\nRoot MIDI note: 60\n"
            "Scale: MAJOR\nStyle: ODIA / SAMBALPURI FOLK");
        expect(proposalId.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* proposal = runtime.boss2().findTask(proposalId);
        expect(proposal != nullptr);
        if (proposal != nullptr)
        {
            expect(proposal->status == TaskStatus::AwaitingReview);
            expect(proposal->latestReport.contains("MIDI_NOTE_DATA_V1"));
            expect(proposal->latestReport.contains("deterministic"));
        }
        expect(fi.approveAndApplyComposerResult(proposalId,
            "BOSS-2 reviewed the generated FI MIDI proposal."));
        expectEquals(static_cast<int>(fi.getTrack(bassTrack).notes.size()), 32);
        if (!fi.getTrack(bassTrack).notes.empty())
        {
            expectEquals(fi.getTrack(bassTrack).notes.front().note, 36);
            expectEquals(fi.getTrack(bassTrack).notes.front().velocity, 96);
        }

        beginTest("BOSS-1 four-role arrangement flows through BOSS-2 approval into FI atomically");
        const auto arrangementTaskId = runtime.boss2().delegateTask(MemberId::Boss1Composer,
            "Generate complete FI arrangement",
            "ARRANGEMENT REQUEST: create an Odia folk arrangement\nTempo BPM: 104\nMeter: 4/4\nScale: Kafi\n");
        expect(arrangementTaskId.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* arrangementTask = runtime.boss2().findTask(arrangementTaskId);
        expect(arrangementTask != nullptr);
        if (arrangementTask != nullptr)
        {
            expect(arrangementTask->status == TaskStatus::AwaitingReview);
            expect(arrangementTask->latestReport.contains("ARRANGEMENT_ROLE_DATA_V1"));
        }
        expect(runtime.boss2().reviewTask(arrangementTaskId, true, "Reviewed four-role draft for integration test."));
        expect(fi.applyApprovedArrangementReport(arrangementTaskId));
        expectEquals(fi.activeTrackCount(), 4);
        expectEquals(fi.getTrack(0).name, juce::String("Main Melody"));
        expectEquals(fi.getTrack(3).midiChannel, 10);
        expect(!fi.getTrack(0).notes.empty());
        expectEquals(static_cast<int>(fi.getTrack(0).notes.size()), 64);
        expect(fi.setActiveSection(1));
        expectEquals(static_cast<int>(fi.getTrack(0).notes.size()), 64);
        for (const auto& note : fi.getTrack(0).notes) expect(note.startBeat < 16.0);
        expect(fi.setActiveSection(0));

        beginTest("BOSS-2 parses common explicit scales but does not flatten raga names");
        const auto majorPreset = runtime.boss2().buildMusicPresetFor("Style: Custom\nScale: MAJOR");
        expectEquals(majorPreset.scalePitchClasses.size(), 7);
        expectEquals(majorPreset.scalePitchClasses[2], 4);
        const auto minorPreset = runtime.boss2().buildMusicPresetFor("Style: Custom\nScale: natural minor");
        expectEquals(minorPreset.scalePitchClasses.size(), 7);
        expectEquals(minorPreset.scalePitchClasses[2], 3);
        const auto ragaPreset = runtime.boss2().buildMusicPresetFor("Style: Hindustani\nScale: Kafi");
        expect(ragaPreset.scalePitchClasses.isEmpty());
        expect(ragaPreset.generationPolicy.contains("no scale constraint was fabricated"));

        beginTest("BOSS-2 evidence ledger stores source provenance and review decision");
        const auto source = root.getChildFile("regional-rhythm-notes.txt");
        expect(source.replaceWithText("Dulduli rhythm reference notes."));
        ResearchEvidenceRecord record;
        expect(runtime.evidenceLedger().recordSource(source, "text", "unit-test",
            "Dulduli rhythm reference notes.", "Test fixture; not independent cultural verification.", &record));
        expect(record.evidenceId.isNotEmpty());
        expect(ResearchEvidenceLedger::maximumEvidenceBytes == 400LL * 1024LL * 1024LL);
        juce::String integrityReport;
        expect(runtime.evidenceLedger().verifySourceIntegrity(record.evidenceId, integrityReport));
        expect(integrityReport.containsIgnoreCase("SHA-256"));
        expect(runtime.evidenceLedger().setReviewStatus(record.evidenceId,
            EvidenceReviewStatus::NeedsFollowUp, "Needs a cited regional source."));
        EvidenceReviewStatus review = EvidenceReviewStatus::Unreviewed;
        juce::String note;
        expect(runtime.evidenceLedger().latestReviewStatus(record.evidenceId, review, note));
        expect(review == EvidenceReviewStatus::NeedsFollowUp);
        expect(note.contains("cited regional source"));

        root.deleteRecursively();
    }
};

static OfficeMusicIntegrationTests officeMusicIntegrationTests;
