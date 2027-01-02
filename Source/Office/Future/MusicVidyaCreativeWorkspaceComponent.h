#pragma once
#include <JuceHeader.h>
#include "OfficeRuntime.h"
#include "OfficeAdvancedServices.h"
#include <functional>
#include <vector>

namespace mbp::office
{

class AudioWaveformSelectionComponent final : public juce::Component
{
public:
    bool loadFile(const juce::File& audioFile, juce::String& report);
    juce::Range<double> getSelection() const noexcept { return { selectionStart, selectionEnd }; }
    double getDurationSeconds() const noexcept { return durationSeconds; }
    std::function<void(double, double)> onSelectionChanged;
    void paint(juce::Graphics& graphics) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
private:
    double timeAtX(float x) const noexcept;
    void updateSelection(double currentTime);
    std::vector<float> peakEnvelope;
    double durationSeconds = 0.0, selectionStart = 0.0, selectionEnd = 0.0, dragAnchor = 0.0;
};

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
        renderAudioButton { "RENDER INSTRUMENTAL WAV" }, loadWaveformButton { "LOAD AUDIO WAVEFORM" },
        replaceSectionButton { "REPLACE AUDIO SECTION" },
        separateStemsButton { "DEMUCS STEM SEPARATION" },
        generateAiInstrumentalButton { "AI INSTRUMENTAL (MUSICGEN)" };
    juce::ToggleButton advancedPhraseButton { "ADVANCED PHRASE DEVELOPMENT" };
    juce::Label statusLabel, knowledgeLabel, compositionLabel;
    juce::StringArray presetIds, listIds, entryIds, sourceIds;
    AudioWaveformSelectionComponent waveformSelection;
    juce::File lastGeneratedSongMidi, selectedSectionSource;
    std::unique_ptr<juce::FileChooser> fileChooser;
};
}
