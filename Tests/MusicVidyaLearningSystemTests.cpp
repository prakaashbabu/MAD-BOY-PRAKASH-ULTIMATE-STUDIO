#include <JuceHeader.h>
#include "../Source/Office/Future/MusicVidyaLearningSystem.h"

class MusicVidyaLearningSystemTests final : public juce::UnitTest
{
public:
    MusicVidyaLearningSystemTests() : UnitTest("Music Vidya Learning System Integrity", "Office-R&D") {}

    void runTest() override
    {
        using namespace mbp::office;
        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-MusicVidya-" + juce::Uuid().toString().removeCharacters("{}-"));
        const auto source = root.getChildFile("odia_folk_notes.txt");
        juce::String error;

        beginTest("Ingest validates categories and detects exact duplicates");
        MusicVidyaLearningSystem learning(root.getChildFile("library"));
        expect(learning.initialise(error));
        expect(learning.researchState() == ResearchQueueState::Off);
        LearningMaterial notClaimed;
        expect(!learning.claimNextResearchItem(notClaimed));
        expect(source.replaceWithText("Odia folk rhythm study notes.\n"));
        LearningMaterial material;
        expect(learning.ingest(source, "odia-folk", material, error));
        expect(material.categoryConfirmed);
        LearningMaterial duplicate;
        expect(!learning.ingest(source, "odia-folk", duplicate, error));
        LearningMaterial invalidCategory;
        expect(!learning.ingest(source, "category-that-does-not-exist", invalidCategory, error));
        beginTest("User-defined categories persist and auto-classified material stays unconfirmed");
        LearningCategory customCategory;
        expect(learning.createCategory("Regional Field Recordings", customCategory, error));
        const auto autoSource = root.getChildFile("odia_folk_auto.txt");
        expect(autoSource.replaceWithText("A separate Odia folk field recording description."));
        LearningMaterial autoClassified;
        expect(learning.ingest(autoSource, {}, autoClassified, error));
        expect(!autoClassified.categoryConfirmed);
        expectEquals(autoClassified.suggestedCategoryId, juce::String("odia-folk"));
        auto categoryReload = MusicVidyaLearningSystem(root.getChildFile("library"));
        juce::String categoryReloadError;
        expect(categoryReload.initialise(categoryReloadError));
        bool customCategoryFound = false;
        for (const auto& category : categoryReload.categories())
            if (category.id == customCategory.id) customCategoryFound = true;
        expect(customCategoryFound);

        beginTest("Library intake accepts files above the former 64 MiB cap up to the shared 400 MiB limit");
        const auto largeSource = root.getChildFile("large-odia-reference.txt");
        {
            juce::FileOutputStream largeOutput(largeSource);
            expect(largeOutput.openedOk());
            expect(largeOutput.setPosition(64LL * 1024 * 1024 + 1));
            expect(largeOutput.writeByte(0x41));
            largeOutput.flush();
        }
        expectEquals(largeSource.getSize(), (juce::int64)(64LL * 1024 * 1024 + 2));
        LearningMaterial largeMaterial;
        expect(learning.ingest(largeSource, "odia-folk", largeMaterial, error), error);
        expectEquals(largeMaterial.fileSize, largeSource.getSize());
        expect(largeMaterial.checksum.length() == 64);
        largeSource.deleteFile();

        beginTest("Research queue claim is persisted and safely paused after restart");
        expect(learning.setResearchEnabled(true, error));
        LearningMaterial claimed;
        expect(learning.claimNextResearchItem(claimed));
        expectEquals(claimed.id, material.id);
        MusicVidyaLearningSystem recovered(root.getChildFile("library"));
        expect(recovered.initialise(error));
        expect(recovered.researchState() == ResearchQueueState::Paused);
        expect(recovered.pendingResearchIds().contains(material.id));
        expect(!recovered.claimNextResearchItem(claimed));
        expect(recovered.setResearchEnabled(true, error));
        expect(recovered.claimNextResearchItem(claimed));
        expect(recovered.isActiveResearchItem(material.id));
        expect(recovered.setResearchEnabled(false, error));
        expect(recovered.researchState() == ResearchQueueState::Off);
        expect(recovered.pendingResearchIds().contains(material.id));
        expect(!recovered.isActiveResearchItem(material.id));
        expect(!recovered.completeResearch(material.id,
            "A stale BOSS-3 report must not complete after RESEARCH OFF.", error),
            "Disabling research must invalidate the active claim and reject late completion.");
        expect(recovered.pendingResearchIds().contains(material.id));
        expect(recovered.setResearchEnabled(true, error));
        expect(recovered.claimNextResearchItem(claimed));
        expect(recovered.isActiveResearchItem(material.id));
        expect(recovered.completeResearch(material.id, "Evidence-backed research report.", error));
        expect(recovered.setCategory(material.id, "sambalpuri-folk", true, error));
        bool reclassificationResetResearch = false;
        for (const auto& item : recovered.materials())
            if (item.id == material.id)
                reclassificationResetResearch = !item.deepResearchComplete
                    && item.state == LearningReviewState::AwaitingResearch;
        expect(reclassificationResetResearch);
        expect(recovered.pendingResearchIds().contains(material.id));
        LearningMaterial reclassified;
        expect(recovered.claimNextResearchItem(reclassified));
        expectEquals(reclassified.id, material.id);
        expect(recovered.completeResearch(material.id, "Re-reviewed after category change.", error));
        LearningMaterial largeClaim;
        expect(recovered.claimNextResearchItem(largeClaim));
        expectEquals(largeClaim.id, largeMaterial.id);
        expect(recovered.isActiveResearchItem(largeMaterial.id));
        expect(recovered.setCategory(largeMaterial.id, "sambalpuri-folk", true, error));
        expect(!recovered.isActiveResearchItem(largeMaterial.id));
        expect(!recovered.completeResearch(largeMaterial.id, "Stale report from the previous category.", error));
        expect(recovered.pendingResearchIds().contains(largeMaterial.id));
        expect(recovered.claimNextResearchItem(largeClaim));
        expectEquals(largeClaim.id, largeMaterial.id);
        expect(recovered.completeResearch(largeMaterial.id, "Large source integrity and intake verified after reclassification.", error));

        beginTest("Failed state persistence rolls research completion back without losing the active claim");
        const auto rollbackRoot=root.getChildFile("rollback-library");
        MusicVidyaLearningSystem rollbackLearning(rollbackRoot);
        expect(rollbackLearning.initialise(error));
        const auto rollbackSource=root.getChildFile("rollback-source.txt");
        expect(rollbackSource.replaceWithText("Transactional evidence source."));
        LearningMaterial rollbackMaterial;
        expect(rollbackLearning.ingest(rollbackSource,"odia-folk",rollbackMaterial,error));
        expect(rollbackLearning.setResearchEnabled(true,error));
        LearningMaterial rollbackClaim;
        expect(rollbackLearning.claimNextResearchItem(rollbackClaim));
        const auto statePath=rollbackRoot.getChildFile("learning-state.json");
        expect(statePath.deleteFile());
        expect(statePath.createDirectory().wasOk());
        expect(!rollbackLearning.setCategory(rollbackMaterial.id, "sambalpuri-folk", true, error));
        expect(rollbackLearning.isActiveResearchItem(rollbackMaterial.id));
        bool categoryWasRolledBack = false;
        for (const auto& item : rollbackLearning.materials())
            if (item.id == rollbackMaterial.id)
                categoryWasRolledBack = item.categoryId == "odia-folk"
                    && item.state == LearningReviewState::AwaitingResearch;
        expect(categoryWasRolledBack);
        expect(!rollbackLearning.completeResearch(rollbackMaterial.id,"This report must roll back.",error));
        expect(rollbackLearning.isActiveResearchItem(rollbackMaterial.id));
        bool completionWasRolledBack=false;
        for(const auto& item:rollbackLearning.materials())
            if(item.id==rollbackMaterial.id)
                completionWasRolledBack=!item.deepResearchComplete && item.state==LearningReviewState::AwaitingResearch;
        expect(completionWasRolledBack);
        expect(!rollbackRoot.getChildFile("research-reports").getChildFile(rollbackMaterial.id+".txt").existsAsFile());
        expect(!rollbackLearning.failResearch(rollbackMaterial.id,"This failure report must roll back.",error));
        expect(rollbackLearning.isActiveResearchItem(rollbackMaterial.id));
        expect(!rollbackRoot.getChildFile("research-reports").getChildFile(rollbackMaterial.id+".error.txt").existsAsFile());
        statePath.deleteRecursively();

        beginTest("Preset proposals require completed source research and explicit review");
        PresetProposal proposal;
        proposal.name = "Sambalpuri folk starter";
        proposal.categoryId = "sambalpuri-folk";
        proposal.summary = "User-reviewed starter profile";
        proposal.sourceMaterialIds.add(material.id);
        expect(recovered.submitPresetProposal(proposal, error));
        const auto proposals = recovered.proposals();
        expectEquals(proposals.size(), 1);
        juce::String review;
        expect(recovered.validatePresetProposal(proposals.getReference(0).id, true, review, error));
        expect(recovered.approvePresetProposal(proposals.getReference(0).id, true, error));
        expect(recovered.setCategory(material.id, "odia-folk", true, error));
        const auto invalidatedProposals = recovered.proposals();
        expect(!invalidatedProposals.getReference(0).validatedByBoss2);
        expect(!invalidatedProposals.getReference(0).approvedByUser);
        LearningMaterial finalReview;
        expect(recovered.claimNextResearchItem(finalReview));
        expectEquals(finalReview.id, material.id);
        expect(recovered.completeResearch(material.id, "Research refreshed after source reclassification.", error));

        beginTest("Research refuses managed material modified after ingestion");
        const auto tamperSource = root.getChildFile("tamper-source.txt");
        expect(tamperSource.replaceWithText("Original verified research source."));
        LearningMaterial tamperMaterial;
        expect(recovered.ingest(tamperSource, "odia-folk", tamperMaterial, error));
        expect(juce::File(tamperMaterial.path).replaceWithText("Modified after ingestion."));
        expect(recovered.setResearchEnabled(true, error));
        LearningMaterial shouldNotClaim;
        expect(!recovered.claimNextResearchItem(shouldNotClaim));
        bool tamperMarkedRejected = false;
        for (const auto& item : recovered.materials())
            if (item.id == tamperMaterial.id)
                tamperMarkedRejected = item.state == LearningReviewState::Rejected;
        expect(tamperMarkedRejected);
        expect(root.getChildFile("library").getChildFile("research-reports")
            .getChildFile(tamperMaterial.id + ".error.txt").existsAsFile());
        MusicVidyaLearningSystem tamperReload(root.getChildFile("library"));
        expect(tamperReload.initialise(error));
        bool rejectedStatePersisted = false;
        for (const auto& item : tamperReload.materials())
            if (item.id == tamperMaterial.id)
                rejectedStatePersisted = item.state == LearningReviewState::Rejected;
        expect(rejectedStatePersisted);
        expect(!tamperReload.pendingResearchIds().contains(tamperMaterial.id));

        source.deleteFile();
        root.deleteRecursively();
    }
};

static MusicVidyaLearningSystemTests musicVidyaLearningSystemTests;
