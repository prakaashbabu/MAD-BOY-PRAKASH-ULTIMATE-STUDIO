#pragma once
#include <JuceHeader.h>
namespace mbp::office {
enum class LearningMaterialKind { Pdf, Audio, Midi, Text, Document, Image, Unknown };
enum class LearningReviewState { Uploaded, Classified, AwaitingResearch, Researched, Validated, Approved, Rejected };
enum class ResearchQueueState { Off, Running, Paused };
struct LearningCategory { juce::String id, label; bool userDefined = false; };
struct LearningMaterial {
 juce::String id, path, fileName, extension, categoryId, suggestedCategoryId, language, contentKind, checksum;
 LearningMaterialKind kind = LearningMaterialKind::Unknown;
 LearningReviewState state = LearningReviewState::Uploaded;
 bool categoryConfirmed = false, deepResearchComplete = false;
 juce::int64 fileSize = 0; double durationSeconds = 0.0; juce::StringArray tags;
};
struct PresetProposal {
 juce::String id, name, categoryId, summary; juce::StringArray sourceMaterialIds;
 bool validatedByBoss2 = false, approvedByUser = false;
};
class MusicVidyaLearningSystem {
public:
 explicit MusicVidyaLearningSystem(const juce::File& libraryRoot);
 bool initialise(juce::String& error);
 bool setLibraryRoot(const juce::File& newRoot, juce::String& error);
 juce::Array<LearningCategory> categories() const;
 juce::Array<LearningMaterial> materials() const;
 juce::Array<PresetProposal> proposals() const;
 bool ingest(const juce::File& source, const juce::String& optionalCategoryId, LearningMaterial& result, juce::String& error);
 bool createCategory(const juce::String& label, LearningCategory& result, juce::String& error);
 bool setCategory(const juce::String& materialId, const juce::String& categoryId, bool userConfirmed, juce::String& error);
 void setResearchEnabled(bool enabled);
 ResearchQueueState researchState() const;
 juce::StringArray pendingResearchIds() const;
 bool claimNextResearchItem(LearningMaterial& result);
 bool resumeActiveResearch(const juce::String& materialId, juce::String& error);
 bool completeResearch(const juce::String& materialId, const juce::String& report, juce::String& error);
 bool failResearch(const juce::String& materialId, const juce::String& reason, juce::String& error);
 bool submitPresetProposal(const PresetProposal& proposal, juce::String& error);
 bool validatePresetProposal(const juce::String& proposalId, bool acceptedByBoss2, juce::String& review, juce::String& error);
 bool approvePresetProposal(const juce::String& proposalId, bool approvedByUser, juce::String& error);
private:
 juce::File root, materialDirectory, reportsDirectory, stateFile;
 juce::Array<LearningCategory> categoryItems; juce::Array<LearningMaterial> materialItems; juce::Array<PresetProposal> presetItems;
 ResearchQueueState queueState = ResearchQueueState::Off; juce::String activeResearchId;
 bool saveState(juce::String& error) const; bool loadState(juce::String& error);
 static LearningMaterialKind kindFromExtension(const juce::String& extension);
 static juce::String categoryFor(const juce::String& extension, const juce::String& fileName);
 static juce::String makeId(); int materialIndex(const juce::String& id) const; int proposalIndex(const juce::String& id) const;
};
}
