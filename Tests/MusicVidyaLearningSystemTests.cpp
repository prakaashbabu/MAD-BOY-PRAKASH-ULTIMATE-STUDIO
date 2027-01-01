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
        expect(source.replaceWithText("Odia folk rhythm study notes.\n"));
        LearningMaterial material;
        expect(learning.ingest(source, "odia-folk", material, error));
        expect(material.categoryConfirmed);
        LearningMaterial duplicate;
        expect(!learning.ingest(source, "odia-folk", duplicate, error));
        LearningMaterial invalidCategory;
        expect(!learning.ingest(source, "category-that-does-not-exist", invalidCategory, error));

        beginTest("Research queue claim is persisted and safely paused after restart");
        learning.setResearchEnabled(true);
        LearningMaterial claimed;
        expect(learning.claimNextResearchItem(claimed));
        expectEquals(claimed.id, material.id);
        MusicVidyaLearningSystem recovered(root.getChildFile("library"));
        expect(recovered.initialise(error));
        expect(recovered.researchState() == ResearchQueueState::Paused);
        expect(recovered.pendingResearchIds().contains(material.id));
        recovered.setResearchEnabled(true);
        expect(recovered.claimNextResearchItem(claimed));
        expect(recovered.completeResearch(material.id, "Evidence-backed research report.", error));

        beginTest("Managed material tampering is rejected during library recovery");
    const auto managedPath = juce::File(recovered.materials().getReference(0).path);
    expect(managedPath.replaceWithText("tampered material payload"));
    MusicVidyaLearningSystem tamperedRecovery(root.getChildFile("library"));
    juce::String integrityError;
    expect(!tamperedRecovery.initialise(integrityError));
    expect(integrityError.contains("integrity check failed"));
    expect(managedPath.replaceWithText("Odia folk rhythm study notes.\n"));

    beginTest("Preset proposals require completed source research and explicit review");
        PresetProposal proposal;
        proposal.name = "Odia folk starter";
        proposal.categoryId = "odia-folk";
        proposal.summary = "User-reviewed starter profile";
        proposal.sourceMaterialIds.add(material.id);
        expect(recovered.submitPresetProposal(proposal, error));
        const auto proposals = recovered.proposals();
        expectEquals(proposals.size(), 1);
        juce::String review;
        expect(recovered.validatePresetProposal(proposals.getReference(0).id, true, review, error));
        expect(recovered.approvePresetProposal(proposals.getReference(0).id, true, error));

        source.deleteFile();
        root.deleteRecursively();
    }
};

static MusicVidyaLearningSystemTests musicVidyaLearningSystemTests;
