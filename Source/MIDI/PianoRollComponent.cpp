#include "PianoRollComponent.h"
#include <algorithm>

namespace mbp
{
namespace
{
constexpr int keyHeight = 14;
constexpr int keyboardWidth = 54;
constexpr int gridTop = 54;
constexpr int velocityHeight = 92;
juce::String keyName(int key)
{
    static const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return juce::String(names[key % 12]) + juce::String(key / 12 - 1);
}
}

PianoRollComponent::PianoRollComponent(PianoRollModel& m) : model(m), grid(*this)
{
    setOpaque(false);
    for (int i=0;i<PianoRollModel::trackCount;++i)
    {
        const auto t=model.getTrack(i);
        trackBox.addItem(t.name, i+1);
    }
    trackBox.setSelectedId(1);
    trackBox.onChange=[this]{ selectedTrack=trackBox.getSelectedId()-1; selectedNote=0; refresh(); };
    addAndMakeVisible(trackBox);
    for (auto item : { std::pair<const char*,int>{"1/4",960}, {"1/8",480}, {"1/16",240}, {"1/32",120}, {"1/64",60} })
        snapBox.addItem(item.first, item.second);
    snapBox.setSelectedId(240);
    snapBox.onChange=[this]{snapTicks=snapBox.getSelectedId();};
    addAndMakeVisible(snapBox);
    lengthBox.addItem("1/4",1); lengthBox.addItem("1/8",2); lengthBox.addItem("1/16",3); lengthBox.addItem("1/2",4);
    lengthBox.setSelectedId(2);
    lengthBox.onChange=[this]{ const int id=lengthBox.getSelectedId(); defaultLength=id==1?960:(id==2?480:(id==3?240:1920)); };
    addAndMakeVisible(lengthBox);
    scaleBox.addItem("CHROMATIC",1); scaleBox.addItem("MAJOR",2); scaleBox.addItem("MINOR",3);
    scaleBox.setSelectedId(1); addAndMakeVisible(scaleBox);
    drawButton.setClickingTogglesState(true); drawButton.setToggleState(true,juce::dontSendNotification);
    drawButton.onClick=[this]{drawMode=true; drawButton.setToggleState(true,juce::dontSendNotification);selectButton.setToggleState(false,juce::dontSendNotification);};
    selectButton.setClickingTogglesState(true);
    selectButton.onClick=[this]{drawMode=false;selectButton.setToggleState(true,juce::dontSendNotification);drawButton.setToggleState(false,juce::dontSendNotification);};
    for(auto* b:{&drawButton,&selectButton,&undoButton,&redoButton,&quantizeButton,&importButton,&exportButton,&clearButton}) addAndMakeVisible(*b);
    undoButton.onClick=[this]{undo();};
    redoButton.onClick=[this]{redo();};
    quantizeButton.onClick=[this]{pushUndo();model.quantizeTrack(selectedTrack,snapTicks);refresh();};
    clearButton.onClick=[this]{pushUndo();model.clearTrack(selectedTrack);selectedNote=0;refresh();};
    importButton.onClick=[this]{auto* chooser=new juce::FileChooser("Import MIDI",juce::File{},"*.mid;*.midi");chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[this,chooser](const juce::FileChooser& c){if(c.getResult().existsAsFile())importMidi(c.getResult());delete chooser;});};
    exportButton.onClick=[this]{auto* chooser=new juce::FileChooser("Export MIDI",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("MAD_BOY_PianoRoll.mid"),"*.mid");chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[this,chooser](const juce::FileChooser& c){if(c.getResult()!=juce::File{})exportMidi(c.getResult());delete chooser;});};
    hint.setText("DRAW: click to add • drag note to move • drag right edge to resize • wheel: vertical scroll / Ctrl+wheel: zoom",juce::dontSendNotification);
    hint.setColour(juce::Label::textColourId,Theme::muted); hint.setFont(juce::Font(11.0f)); addAndMakeVisible(hint);
    viewport.setViewedComponent(&grid,false); viewport.setScrollBarsShown(true,true); addAndMakeVisible(viewport);
    refresh();
}
PianoRollComponent::~PianoRollComponent(){viewport.setViewedComponent(nullptr,false);}
void PianoRollComponent::pushUndo(){undoStates.push_back(model.toValueTree());if(undoStates.size()>64)undoStates.erase(undoStates.begin());redoStates.clear();}
void PianoRollComponent::undo(){if(undoStates.empty())return;redoStates.push_back(model.toValueTree());auto s=undoStates.back();undoStates.pop_back();model.fromValueTree(s);refresh();}
void PianoRollComponent::redo(){if(redoStates.empty())return;undoStates.push_back(model.toValueTree());auto s=redoStates.back();redoStates.pop_back();model.fromValueTree(s);refresh();}
std::int64_t PianoRollComponent::snap(std::int64_t t) const noexcept{return snapTicks>0?juce::jmax<std::int64_t>(0,((t+snapTicks/2)/snapTicks)*snapTicks):t;}
std::int64_t PianoRollComponent::tickAt(float x) const noexcept{return viewStart+static_cast<std::int64_t>(juce::jmax(0.0f,x-keyboardWidth)/pixelsPerBeat*960.0);}
int PianoRollComponent::keyAt(float y) const noexcept{return juce::jlimit(0,127,127-static_cast<int>((y-gridTop)/keyHeight));}
void PianoRollComponent::refresh()
{
    const auto& t=model.getTrack(selectedTrack);
    const int contentW=keyboardWidth+juce::jmax(240,static_cast<int>(pixelsPerBeat*16.0));
    grid.setSize(contentW,gridTop+128*keyHeight+velocityHeight);
    grid.repaint(); repaint();
}
void PianoRollComponent::paintGrid(juce::Graphics& g)
{
    const int width = getWidth();
    g.fillAll(Theme::background);
    g.setColour(Theme::panelRaised);
    g.fillRect(0, 0, width, gridTop);

    for (int row = 0; row < 128; ++row)
    {
        const int key = 127 - row;
        const int y = gridTop + row * keyHeight;
        const bool black = key % 12 == 1 || key % 12 == 3 || key % 12 == 6
                        || key % 12 == 8 || key % 12 == 10;
        g.setColour(black ? juce::Colour(0xff111a25) : juce::Colour(0xff1a2836));
        g.fillRect(0, y, keyboardWidth, keyHeight);
        if (key % 12 == 0)
        {
            g.setColour(Theme::muted);
            g.setFont(10.0f);
            g.drawText(keyName(key), 2, y, keyboardWidth - 4, keyHeight,
                       juce::Justification::centredLeft);
        }
        g.setColour(key % 12 == 0 ? juce::Colour(0xff49647b) : juce::Colour(0xff263747));
        g.drawHorizontalLine(y, 0.0f, (float) width);
        g.setColour(black ? juce::Colour(0xff131f2b) : juce::Colour(0xff202d3a));
        g.fillRect(keyboardWidth, y, width - keyboardWidth, keyHeight);
    }

    for (int beat = 0; beat < 64; ++beat)
    {
        const float x = keyboardWidth + (float) (beat * pixelsPerBeat);
        if (x >= width) break;
        g.setColour(beat % 4 == 0 ? juce::Colour(0xff49647b) : juce::Colour(0xff263a4c));
        g.drawVerticalLine((int) x, gridTop, gridTop + 128 * keyHeight);
        if (beat % 4 == 0)
        {
            g.setColour(Theme::ice);
            g.setFont(11.0f);
            g.drawText("BAR " + juce::String(beat / 4 + 1), (int) x + 3, 5, 65, 18,
                       juce::Justification::centredLeft);
        }
    }

    const auto notes = model.getTrackSnapshot(selectedTrack).notes;
    for (const auto& note : notes)
    {
        const float x = keyboardWidth + (float) ((note.startTick - viewStart) / 960.0 * pixelsPerBeat);
        const float w = juce::jmax(4.0f, (float) (note.lengthTicks / 960.0 * pixelsPerBeat));
        const int y = gridTop + (127 - note.key) * keyHeight;
        g.setColour(note.id == selectedNote ? Theme::ice : Theme::sky);
        g.fillRoundedRectangle(x + 1.0f, (float) y + 1.0f, juce::jmax(2.0f, w - 2.0f),
                               (float) keyHeight - 2.0f, 3.0f);
        g.setColour(Theme::background.withAlpha(0.85f));
        g.drawVerticalLine((int) (x + w - 4.0f), y + 2, y + keyHeight - 2);
    }

    const int velocityY = gridTop + 128 * keyHeight;
    g.setColour(Theme::panelRaised);
    g.fillRect(0, velocityY, width, velocityHeight);
    g.setColour(Theme::muted);
    g.drawText("VELOCITY", 4, velocityY + 4, keyboardWidth - 8, 16,
               juce::Justification::centred);
    for (const auto& note : notes)
    {
        const float x = keyboardWidth + (float) ((note.startTick - viewStart) / 960.0 * pixelsPerBeat);
        const float barHeight = (note.velocity / 127.0f) * (velocityHeight - 24.0f);
        g.setColour(note.id == selectedNote ? Theme::ice : Theme::glow);
        g.fillRect(x + 2.0f, (float) velocityY + velocityHeight - barHeight - 2.0f,
                   juce::jmax(3.0f, (float) (pixelsPerBeat * snapTicks / 960.0) - 4.0f),
                   barHeight);
    }
}
