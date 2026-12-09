#include "Boss1MidiComposer.h"
namespace mbp::office {
namespace {
int tempoOf(const juce::String& s) { int n=s.retainCharacters("0123456789").getIntValue(); return n>=30&&n<=300?n:110; }
int degree(int d,bool minor) {
 static constexpr int major[7]={0,2,4,5,7,9,11}, minorScale[7]={0,2,3,5,7,8,10};
 return (d/7)*12+(minor?minorScale[d%7]:major[d%7]);
}
void note(juce::MidiMessageSequence& seq,int ch,int pitch,int vel,double start,double end) {
 seq.addEvent(juce::MidiMessage::noteOn(ch,pitch,(juce::uint8)vel),start);
 seq.addEvent(juce::MidiMessage::noteOff(ch,pitch),end);
}
}
bool Boss1MidiComposer::exportMidi(const CompositionBrief& brief,const juce::File& destination,
 const Options& o,juce::String* error) {
 auto fail=[error](const juce::String& s){if(error)*error=s;return false;};
 if(destination==juce::File()||o.bars<1||o.bars>256||o.beatsPerBar<1||o.beatsPerBar>12||
    o.ticksPerQuarter<24||o.ticksPerQuarter>9600||o.rootMidiNote<0||o.rootMidiNote>108||
    o.velocity<1||o.velocity>127) return fail("Invalid MIDI export options.");
 const int bpm=tempoOf(brief.tempo),ppq=o.ticksPerQuarter,bar=ppq*o.beatsPerBar,total=bar*o.bars;
 const int root=o.rootMidiNote; const bool folk=brief.style.containsIgnoreCase("folk");
 juce::MidiFile file; file.setTicksPerQuarterNote(ppq);
 juce::MidiMessageSequence conductor;
 conductor.addEvent(juce::MidiMessage::tempoMetaEvent(60000000.0/bpm),0);
 conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(o.beatsPerBar,4),0);
 conductor.addEvent(juce::MidiMessage::endOfTrack(),total); conductor.updateMatchedPairs(); file.addTrack(conductor);
 juce::MidiMessageSequence lead,bass,harmony,drums;
 const int melody[8]={0,2,4,2,5,4,2,0};
 for(int b=0;b<o.bars;++b) {
  for(int beat=0;beat<o.beatsPerBar;++beat) {
   int t=b*bar+beat*ppq;
   note(bass,2,root-12+degree((b%4==3)?4:0,o.minor),96,t,t+ppq*3/4);
   int chord=(b%4==2)?3:((b%4==3)?4:0);
   for(int k=0;k<3;++k) note(harmony,3,root+degree(chord+k*2,o.minor),62,t,t+ppq*7/8);
   bool hit=folk?(beat==0||beat==2||(b%2==1&&beat==3)):(beat==0||beat==2);
   if(hit){int p=beat==0?36:38;drums.addEvent(juce::MidiMessage::noteOn(10,p,(juce::uint8)88),t);drums.addEvent(juce::MidiMessage::noteOff(10,p),t+ppq/4);}
  }
  for(int s=0;s<8;++s){int t=b*bar+s*ppq/2;int d=melody[(s+(b%2)*2)%8];
   note(lead,1,juce::jlimit(0,127,root+degree(d,o.minor)),o.velocity,t,t+ppq/3);}
 }
 for(auto* tr:{&lead,&bass,&harmony,&drums}){tr->addEvent(juce::MidiMessage::endOfTrack(),total);tr->updateMatchedPairs();file.addTrack(*tr);}
 auto dir=destination.getParentDirectory();
 if(!dir.exists()&&!dir.createDirectory().wasOk())return fail("Cannot create MIDI output folder.");
 juce::FileOutputStream stream(destination);if(!stream.openedOk())return fail("Cannot open MIDI output file.");
 if(!file.writeTo(stream))return fail("Standard MIDI file write failed.");
 stream.flush();if(error)error->clear();return stream.getStatus().wasOk();
}
}