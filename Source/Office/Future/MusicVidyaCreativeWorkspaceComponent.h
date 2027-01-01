#pragma once
#include <JuceHeader.h>
#include "OfficeRuntime.h"
#include "OfficeAdvancedServices.h"

namespace mbp::office
{
class MusicVidyaCreativeWorkspaceComponent final : public juce::Component
{
public:
    explicit MusicVidyaCreativeWorkspaceComponent(OfficeRuntime& runtime);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void refreshPresets();
    void refreshLists();
    void refreshEntries();
    void refreshSources();
    juce::String selectedPresetId() const;
    juce::String selectedListId() const;
    juce::String selectedEntryId() const;
    juce::String selectedSourceId() const;
    void setStatus(const juce::String& message, bool success = true);

    OfficeRuntime& officeRuntime;
    juce::ComboBox presetChoice, listChoice, entryChoice, sourceChoice, scaleChoice, meterChoice,
        phraseCountChoice, styleChoice, arcModeChoice, pitchModeChoice, melodyModeChoice, motifModeChoice;
    juce::TextEditor presetName, listName, entryTitle, entryContent, sourceReference, keyEditor, bpmEditor,
        songPromptEditor, songLyricsEditor, sectionStartEditor, sectionEndEditor;
    juce::TextButton createPresetButton { "NEW PRESET" }, renamePresetButton { "RENAME" },
        duplicatePresetButton { "DUPLICATE" }, deletePresetButton { "DELETE" },
        createListButton { "NEW LIST" }, renameListButton { "RENAME" },
        duplicateListButton { "DUPLICATE" }, deleteListButton { "DELETE" },
        moveListButton { "MOVE TO PRESET" }, addEntryButton { "SAVE CANDIDATE" },
        approveEntryButton { "APPROVE" }, rejectEntryButton { "REJECT" },
        deleteEntryButton { "DELETE ENTRY" }, exportPresetButton { "EXPORT PRESET" },
        generateMidiButton { "CREATE KNOWLEDGE-LED MIDI" },
        virtualMotifButton { "GENERATE VIRTUAL MOTIFS" },
        fullSongButton { "GENERATE FULL SONG" },
        renderAudioButton { "RENDER INSTRUMENTAL WAV" }, replaceSectionButton { "REPLACE AUDIO SECTION" },
        separateStemsButton { "DEMUCS STEM SEPARATION" };
    juce::ToggleButton advancedPhraseButton { "ADVANCED PHRASE DEVELOPMENT" };
    juce::Label statusLabel, knowledgeLabel, compositionLabel;
    juce::StringArray presetIds, listIds, entryIds, sourceIds;
    juce::File lastGeneratedSongMidi;
    std::unique_ptr<juce::FileChooser> fileChooser;
};
}
