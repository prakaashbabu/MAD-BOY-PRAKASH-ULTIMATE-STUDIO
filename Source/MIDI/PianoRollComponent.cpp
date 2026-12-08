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
void PianoRollComponent::paintGrid(juce::Graphics& g)\n{\n    const auto width=getWidth();\n    g.fillAll(Theme::background);\n    g.setColour(Theme::panelRaised); g.fillRect(0,0,width,gridTop);\n    for(int row=0;row<128;++row)\n    {\n        const int key=127-row, y=gridTop+row*keyHeight;\n        const bool black=(key%12==1||key%12==3||key%12==6||key%12==8||key%12==10);\n        g.setColour(black?juce::Colour(0xff111a25):juce::Colour(0xff1a2836));\n        g.fillRect(0,y,keyboardWidth,keyHeight);\n        g.setColour(Theme::muted.withAlpha(0.55f)); g.setFont(10.0f);\n        if(key%12==0) g.drawText(keyName(key),2,y,keyboardWidth-4,keyHeight,juce::Justification::centredLeft);\n        const auto rowColour=(key%12==0)?juce::Colour(0xff31465a):juce::Colour(0xff202f3d);\n        g.setColour(rowColour);g.drawHorizontalLine(y,width);\n        g.setColour((key%12==1||key%12==3||key%12==6||key%12==8||key%12==10)?juce::Colour(0xff131f2b):juce::Colour(0xff202d3a));\n        g.fillRect(keyboardWidth,y,width-keyboardWidth,keyHeight);\n    }\n    const double beatW=pixelsPerBeat;\n    for(int beat=0;beat<40;++beat){const float x=keyboardWidth+(float)(beat*beatW);if(x>width)break;g.setColour(beat%4==0?juce::Colour(0xff49647b):juce::Colour(0xff263a4c));g.drawVerticalLine((int)x,gridTop,gridTop+128*keyHeight);if(beat%4==0){g.setColour(Theme::ice);g.setFont(11.0f);g.drawText("BAR "+juce::String(beat/4+1),(int)x+3,5,65,18,juce::Justification::centredLeft);}}\n    const auto notes=model.getTrackSnapshot(selectedTrack).notes;\n    for(const auto& n:notes){const float x=keyboardWidth+(float)((n.startTick-viewStart)/960.0*pixelsPerBeat);const float w=juce::jmax(4.0f,(float)(n.lengthTicks/960.0*pixelsPerBeat));const int y=gridTop+(127-n.key)*keyHeight;const bool selected=n.id==selectedNote;g.setColour(selected?Theme::ice:Theme::sky);g.fillRoundedRectangle(x+1.0f,(float)y+1.0f,w-2.0f,(float)keyHeight-2.0f,3.0f);g.setColour(Theme::background.withAlpha(0.85f));g.drawVerticalLine((int)(x+w-4),y+2,y+keyHeight-2);}\n    const int vy=gridTop+128*keyHeight;g.setColour(Theme::panelRaised);g.fillRect(0,vy,width,velocityHeight);g.setColour(Theme::muted);g.drawText("VELOCITY",4,vy+4,keyboardWidth-8,16,juce::Justification::centred);\n    for(const auto& n:notes){const float x=keyboardWidth+(float)((n.startTick-viewStart)/960.0*pixelsPerBeat);const float bh=(n.velocity/127.0f)*(velocityHeight-24);g.setColour(n.id==selectedNote?Theme::ice:Theme::glow);g.fillRect(x+2.0f,(float)vy+velocityHeight-bh-2.0f,juce::jmax(3.0f,(float)(pixelsPerBeat*snapTicks/960.0)-4.0f),bh);}\n}\nvoid PianoRollComponent::paint(juce::Graphics& g)
{
    g.fillAll(Theme::panel);
    g.setColour(Theme::panelRaised);g.fillRoundedRectangle(0,0,(float)getWidth(),42,8);
}
void PianoRollComponent::resized()
{
    auto r=getLocalBounds();auto top=r.removeFromTop(42).reduced(4,3);
    trackBox.setBounds(top.removeFromLeft(154));top.removeFromLeft(5);
    drawButton.setBounds(top.removeFromLeft(56));selectButton.setBounds(top.removeFromLeft(64));top.removeFromLeft(6);
    undoButton.setBounds(top.removeFromLeft(52));redoButton.setBounds(top.removeFromLeft(52));top.removeFromLeft(5);
    snapBox.setBounds(top.removeFromLeft(72));lengthBox.setBounds(top.removeFromLeft(72));scaleBox.setBounds(top.removeFromLeft(105));top.removeFromLeft(5);
    quantizeButton.setBounds(top.removeFromLeft(82));importButton.setBounds(top.removeFromLeft(92));exportButton.setBounds(top.removeFromLeft(92));clearButton.setBounds(top.removeFromLeft(94));
    hint.setBounds(r.removeFromBottom(22));viewport.setBounds(r);
}
void PianoRollComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto p=e.getEventRelativeTo(&grid).position; if(p.x<keyboardWidth||p.y<gridTop||p.y>=gridTop+128*keyHeight)return;
    const auto tick=snap(tickAt(p.x));const int key=keyAt(p.y);const auto notes=model.getTrackSnapshot(selectedTrack).notes;
    for(auto it=notes.rbegin();it!=notes.rend();++it)
    {
        const float x=keyboardWidth+(it->startTick-viewStart)/960.0*pixelsPerBeat;
        const float w=it->lengthTicks/960.0*pixelsPerBeat;
        const float y=gridTop+(127-it->key)*keyHeight;
        if(p.x>=x&&p.x<=x+w&&p.y>=y&&p.y<=y+keyHeight)
        {
            selectedNote=it->id;selectedKey=it->key;originalKey=it->key;originalStart=it->startTick;originalLength=it->lengthTicks;
            resizing=p.x>=x+w-7;dragging=true;dragStartX=p.x;dragStartY=p.y;return;
        }
    }
    if(drawMode){pushUndo();selectedNote=model.addNote(selectedTrack,key,tick,defaultLength);selectedKey=key;refresh();}
    else selectedNote=0;
}
void PianoRollComponent::mouseDrag(const juce::MouseEvent& e)
{
    if(!dragging||selectedNote==0)return;const auto p=e.getEventRelativeTo(&grid).position;
    const auto delta=static_cast<std::int64_t>((p.x-dragStartX)/pixelsPerBeat*960.0);
    if(resizing)model.resizeNote(selectedTrack,selectedNote,juce::jmax<std::int64_t>(60,snap(originalLength+delta)));
    else model.moveNote(selectedTrack,selectedNote,snap(juce::jmax<std::int64_t>(0,originalStart+delta)),keyAt(p.y));
    refresh();
}
void PianoRollComponent::mouseUp(const juce::MouseEvent&){dragging=false;resizing=false;}
void PianoRollComponent::mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& w)
{
    if(e.mods.isCtrlDown()){pixelsPerBeat=juce::jlimit(24.0,180.0,pixelsPerBeat*(w.deltaY>0?1.12:0.89));refresh();}
    else viewport.getVerticalScrollBar().setCurrentRangeStart(viewport.getVerticalScrollBar().getCurrentRangeStart()-w.deltaY*180.0);
}
void PianoRollComponent::importMidi(const juce::File& f)
{
    juce::FileInputStream in(f);if(!in.openedOk())return;juce::MidiFile mf;if(!mf.readFrom(in))return;
    pushUndo();const int n=juce::jmin(PianoRollModel::trackCount,mf.getNumTracks());
    for(int i=0;i<n;++i){model.clearTrack(i);auto* seq=mf.getTrack(i);for(int j=0;j<seq->getNumEvents();++j){auto* ev=seq->getEventPointer(j);if(!ev->message.isNoteOn())continue;const auto start=static_cast<std::int64_t>(ev->message.getTimeStamp()*PianoRollModel::ticksPerQuarter);std::int64_t end=start+480; for(int k=j+1;k<seq->getNumEvents();++k){const auto& off=seq->getEventPointer(k)->message;if((off.isNoteOff()||(off.isNoteOn()&&off.getVelocity()==0))&&off.getNoteNumber()==ev->message.getNoteNumber()){end=static_cast<std::int64_t>(off.getTimeStamp());break;}}model.addNote(i,ev->message.getNoteNumber(),start,juce::jmax<std::int64_t>(60,end-start),ev->message.getVelocity());}}
    selectedTrack=0;trackBox.setSelectedId(1);refresh();
}
void PianoRollComponent::exportMidi(const juce::File& f)
{
    juce::MidiFile mf;mf.setTicksPerQuarterNote(PianoRollModel::ticksPerQuarter);
    for(int t=0;t<PianoRollModel::trackCount;++t){juce::MidiMessageSequence seq;for(const auto& n:model.getTrackSnapshot(t).notes){auto on=juce::MidiMessage::noteOn(t+1,n.key,(juce::uint8)n.velocity);auto off=juce::MidiMessage::noteOff(t+1,n.key);on.setTimeStamp((double)n.startTick);off.setTimeStamp((double)(n.startTick+n.lengthTicks));seq.addEvent(on);seq.addEvent(off);}seq.updateMatchedPairs();mf.addTrack(seq);}
    juce::FileOutputStream out(f);if(out.openedOk()){mf.writeTo(out);out.flush();}
}
bool PianoRollComponent::isInterestedInFileDrag(const juce::StringArray& files){for(const auto& f:files)if(f.endsWithIgnoreCase(".mid")||f.endsWithIgnoreCase(".midi"))return true;return false;}
void PianoRollComponent::filesDropped(const juce::StringArray& files,int,int){if(!files.isEmpty())importMidi(juce::File(files[0]));}
}
