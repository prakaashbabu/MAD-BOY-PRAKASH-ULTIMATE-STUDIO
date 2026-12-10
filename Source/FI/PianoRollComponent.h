#pragma once
#include <JuceHeader.h>
#include "FITrackOffice.h"
#include <functional>
#include <memory>

namespace mbp::fi
{
class PianoRollComponent final : public juce::Component
{
public:
    PianoRollComponent(FITrackOffice& office, std::function<int()> selectedTrack);
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh();
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
private:
    void exportMidi(bool allTracks);
    FITrackOffice& fi;
    std::function<int()> getSelectedTrack;
    juce::TextButton undoButton { "UNDO" }, redoButton { "REDO" },
        clearButton { "CLEAR NOTES" }, exportButton { "EXPORT TRACK" },
        exportAllButton { "EXPORT ALL TRACKS" };
    juce::Label help, tempoLabel;
    juce::Slider tempoSlider;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> gridBounds;
    int draggingNoteIndex = -1;
    int dragTrackId = -1;
    int dragStartX = 0;
    int dragStartY = 0;
    int dragMode = 0; // 1 = resize, 2 = move, 3 = velocity edit
    double dragOriginalLength = 0.25;
    double dragOriginalStart = 0.0;
    int dragOriginalPitch = 60;
    int dragOriginalVelocity = 96;
    std::vector<FITrackOffice::NoteEvent> dragNotes;
    static constexpr int firstPitch = 48;
    static constexpr int pitchRows = 36;
    static constexpr int stepsPerBar = 16;
    static constexpr int visibleBars = 4;
};
}
