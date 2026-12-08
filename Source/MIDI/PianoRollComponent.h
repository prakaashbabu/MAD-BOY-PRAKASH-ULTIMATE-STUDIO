#pragma once
#include <JuceHeader.h>
#include "PianoRollModel.h"
#include "../UI/Theme.h"

namespace mbp
{
class PianoRollComponent final : public juce::Component,
                                 private juce::FileDragAndDropTarget
{
public:
    explicit PianoRollComponent(PianoRollModel& model);
    ~PianoRollComponent() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void refresh();
    void importMidi(const juce::File&);
    void exportMidi(const juce::File&);
    void pushUndo();
    void undo();
    void redo();
    std::int64_t snap(std::int64_t tick) const noexcept;
    int keyAt(float y) const noexcept;
    std::int64_t tickAt(float x) const noexcept;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    PianoRollModel& model;
    juce::ComboBox trackBox, snapBox, lengthBox, scaleBox;
    juce::TextButton drawButton { "DRAW" }, selectButton { "SELECT" },
        undoButton { "UNDO" }, redoButton { "REDO" }, quantizeButton { "QUANTIZE" },
        importButton { "IMPORT MIDI" }, exportButton { "EXPORT MIDI" },
        clearButton { "CLEAR TRACK" };
    juce::Label hint;
    juce::Viewport viewport;
    juce::Component grid;
    int selectedTrack = 0;
    int selectedKey = 60;
    std::uint64_t selectedNote = 0;
    std::int64_t viewStart = 0;
    double pixelsPerBeat = 72.0;
    int snapTicks = 240;
    int defaultLength = 480;
    bool drawMode = true;
    bool dragging = false;
    bool resizing = false;
    float dragStartX = 0.0f, dragStartY = 0.0f;
    std::int64_t originalStart = 0, originalLength = 0;
    int originalKey = 60;
    std::vector<juce::ValueTree> undoStates, redoStates;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoRollComponent)
};
}
