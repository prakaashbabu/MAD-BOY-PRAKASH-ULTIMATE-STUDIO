#pragma once
#include "OfficeWorker.h"
#include "ArrangementComposer.h"
#include <vector>

namespace mbp::office
{
class MusicVidyaKnowledgeBase;
struct CompositionBrief
{
    juce::String objective;
    juce::String style;
    juce::String constraints;
    juce::String deliverable;
};
struct ComposerNote
{
    int pitch = 60;
    int velocity = 96;
    double startBeat = 0.0;
    double lengthBeats = 1.0;
};
class Boss1ComposerEngine final : public OfficeWorker
{
public:
    explicit Boss1ComposerEngine(OfficeCore& office, const MusicVidyaKnowledgeBase* knowledge = nullptr) noexcept;
    static CompositionBrief analyseBrief(const juce::String& instructions);
    static ArrangementComposer::Settings settingsFromInstructions(const juce::String& instructions);
    static ArrangementComposer::Arrangement composeArrangement(const juce::String& instructions);
    // Deterministic offline phrase generator. Notes are proposals until BOSS-2 approves the report.
    static std::vector<ComposerNote> composeNotes(const juce::String& instructions, int maximumNotes = 128);
    static bool writeMidiFile(const juce::File& destination, const std::vector<ComposerNote>& notes,
                              int midiChannel = 1, int ticksPerQuarterNote = 960);
protected:
    juce::String handleCommand(const OfficeMessage& command) override;
    juce::String reportSubject(const OfficeMessage& command) const override;
private:
    const MusicVidyaKnowledgeBase* knowledgeBase;
};
}
