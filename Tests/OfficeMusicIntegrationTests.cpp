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

        beginTest("BOSS-2 evidence ledger stores source provenance and review decision");
        const auto source = root.getChildFile("regional-rhythm-notes.txt");
        expect(source.replaceWithText("Dulduli rhythm reference notes."));
        ResearchEvidenceRecord record;
        expect(runtime.evidenceLedger().recordSource(source, "text", "unit-test",
            "Dulduli rhythm reference notes.", "Test fixture; not independent cultural verification.", &record));
        expect(record.evidenceId.isNotEmpty());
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
