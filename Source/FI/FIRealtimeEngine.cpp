#include "FIRealtimeEngine.h"
#include <cmath>
namespace mbp::fi
{
namespace
{
const std::array<const char*, FIRealtimeEngine::sectionCount> sectionNames {
    "Intro", "Verse A", "Pre-Chorus", "Chorus", "Verse B", "Bridge", "Final Chorus", "Outro"
};
}
FIRealtimeEngine::FIRealtimeEngine() noexcept
{
    static constexpr std::array<std::uint16_t,8> legacyMasks {0x1111,0x2222,0x4444,0x0f0f,0x5555,0x3333,0x8888,0x00ff};
    for(int i=0;i<maximumTracks;++i){auto p=tracks[(size_t)i].generator.getParameters();p.midiChannel=(i%16)+1;p.enabled=true;p.rootNote=i==0?36:60;p.stepMask=i<8?legacyMasks[(size_t)i]:0x1111;tracks[(size_t)i].generator.setParameters(p);}
    for (int section=0; section<sectionCount; ++section)
        for (int track=0; track<maximumTracks; ++track) {
            const auto base=tracks[(size_t)track].generator.getParameters().stepMask;
            const auto shift=static_cast<unsigned int>((section*2)&15);
            sectionMasks[(size_t)section][(size_t)track]=shift==0?base:static_cast<std::uint16_t>((base<<shift)|(base>>(16u-shift)));
        }
    for (int i=0; i<40; ++i) {
        auto p=percussionPads[(size_t)i].generator.getParameters();
        p.midiChannel=10; p.rootNote=36+i; p.fixedPitch=true; p.velocity=96; p.stepMask=static_cast<std::uint16_t>(1u<<(i%16));
        p.enabled=false; percussionPads[(size_t)i].enabled.store(false); percussionPads[(size_t)i].generator.setParameters(p);
    }
}
void FIRealtimeEngine::prepare(double rate) noexcept { for(auto& t:tracks)t.generator.prepare(rate); for(auto& p:percussionPads)p.generator.prepare(rate); }
void FIRealtimeEngine::setHostTransport(bool a,bool p,double b,double q,bool qa) noexcept { for(auto& t:tracks)t.generator.setHostTransport(a,p,b,q,qa); for(auto& pad:percussionPads)pad.generator.setHostTransport(a,p,b,q,qa); }
void FIRealtimeEngine::setTrack(int i,const StepMidiGenerator::Parameters& p,bool active,bool muted,bool solo,float volume,float pan) noexcept
{
 if(i<0||i>=maximumTracks)return;auto& t=tracks[(size_t)i];auto safe=p; safe.midiChannel=juce::jlimit(1,16,p.midiChannel);
 t.generator.setParameters(safe);sectionMasks[(size_t)activeSection][(size_t)i]=safe.stepMask;t.active.store(active,std::memory_order_relaxed);t.muted.store(muted,std::memory_order_relaxed);t.solo.store(solo,std::memory_order_relaxed);
 t.volume.store(juce::jlimit(0.0f,1.0f,volume),std::memory_order_relaxed);t.pan.store(juce::jlimit(-1.0f,1.0f,pan),std::memory_order_relaxed);
}
StepMidiGenerator::Parameters FIRealtimeEngine::getParameters(int i) const noexcept { return i>=0&&i<maximumTracks?tracks[(size_t)i].generator.getParameters():StepMidiGenerator::Parameters{}; }
void FIRealtimeEngine::setPad(int index,bool enabled,bool muted,bool locked,int velocity,std::uint16_t mask) noexcept
{
 juce::ignoreUnused(locked);
 if(index<0||index>=40)return;
 auto& pad=percussionPads[(size_t)index];
 pad.enabled.store(enabled,std::memory_order_relaxed);
 pad.muted.store(muted,std::memory_order_relaxed);
 pad.velocity.store(juce::jlimit(1,127,velocity),std::memory_order_relaxed);
 pad.stepMask.store(mask,std::memory_order_relaxed);
 auto p=pad.generator.getParameters();p.enabled=true;p.velocity=juce::jlimit(1,127,velocity);p.stepMask=mask;p.rootNote=36+index;p.fixedPitch=true;p.midiChannel=10;pad.generator.setParameters(p);
}
void FIRealtimeEngine::generateMidi(juce::MidiBuffer& out,int samples)
{
 bool anySolo=false;for(const auto& t:tracks)anySolo=anySolo||(t.active.load(std::memory_order_relaxed)&&t.solo.load(std::memory_order_relaxed));
 for(int i=0;i<maximumTracks;++i){auto& t=tracks[(size_t)i];const bool active=t.active.load(std::memory_order_relaxed);
  const auto p0=t.generator.getParameters();const int ch=p0.midiChannel;
  const int vol=juce::jlimit(0,127,(int)std::lround(t.volume.load(std::memory_order_relaxed)*127.0f));
  const int pan=juce::jlimit(0,127,(int)std::lround((t.pan.load(std::memory_order_relaxed)+1.0f)*63.5f));
  if(active&&t.lastVolumeCC.exchange(vol)!=vol)out.addEvent(juce::MidiMessage::controllerEvent(ch,7,vol),0);
  if(active&&t.lastPanCC.exchange(pan)!=pan)out.addEvent(juce::MidiMessage::controllerEvent(ch,10,pan),0);
  auto p=p0;const bool requested=p.enabled;p.enabled=requested&&active&&!t.muted.load(std::memory_order_relaxed)&&(!anySolo||t.solo.load(std::memory_order_relaxed));
  t.generator.setParameters(p);t.generator.generateMidi(out,samples);if(p.enabled!=requested){p.enabled=requested;t.generator.setParameters(p);}
 }
 for(int i=0;i<40;++i){
  auto& pad=percussionPads[(size_t)i];auto p=pad.generator.getParameters();
  p.enabled=pad.enabled.load(std::memory_order_relaxed)&&!pad.muted.load(std::memory_order_relaxed);
  p.velocity=pad.velocity.load(std::memory_order_relaxed);p.stepMask=pad.stepMask.load(std::memory_order_relaxed);
  pad.generator.setParameters(p);pad.generator.generateMidi(out,samples);
 }
}
juce::String FIRealtimeEngine::getSectionName(int section)
{
 return section>=0&&section<sectionCount?juce::String(sectionNames[(size_t)section]):juce::String{};
}
void FIRealtimeEngine::setActiveSection(int section) noexcept
{
 if(section<0||section>=sectionCount||section==activeSection)return;
 for(int i=0;i<maximumTracks;++i){auto p=getParameters(i);p.stepMask=sectionMasks[(size_t)section][(size_t)i];tracks[(size_t)i].generator.setParameters(p);}
 activeSection=section;
}
int FIRealtimeEngine::getSectionBars(int section) const noexcept
{
 return section>=0&&section<sectionCount?sectionBars[(size_t)section]:4;
}
void FIRealtimeEngine::setSectionBars(int section,int bars) noexcept
{
 if(section>=0&&section<sectionCount)sectionBars[(size_t)section]=juce::jlimit(1,64,bars);
}
void FIRealtimeEngine::saveToConfig(ConfigService& c) const
{
 c.setInt("fi.realtime.activeSection",activeSection);
 for(int section=0;section<sectionCount;++section){const auto prefix="fi.realtime.section."+juce::String(section)+".";c.setInt(prefix+"bars",sectionBars[(size_t)section]);for(int track=0;track<maximumTracks;++track)c.setInt(prefix+"track."+juce::String(track)+".mask",sectionMasks[(size_t)section][(size_t)track]);}

 for(int i=0;i<40;++i){const auto p=percussionPads[(size_t)i].generator.getParameters();const auto k="fi.realtime.pad."+juce::String(i)+".";c.setInt(k+"enabled",percussionPads[(size_t)i].enabled.load()?1:0);c.setInt(k+"velocity",p.velocity);c.setInt(k+"mask",p.stepMask);}
 for(int i=0;i<maximumTracks;++i){const auto k="fi.realtime.track."+juce::String(i)+".";const auto p=getParameters(i);
  c.setInt(k+"mask",p.stepMask);c.setInt(k+"root",p.rootNote);c.setInt(k+"scale",p.scale);c.setInt(k+"velocity",p.velocity);
  c.setInt(k+"enabled",p.enabled);c.setInt(k+"tempo",(int)std::lround(p.tempoBpm*100.0f));c.setInt(k+"division",p.stepDivision);c.setInt(k+"gate",(int)std::lround(p.gate*1000.0f));}
}
void FIRealtimeEngine::loadFromConfig(const ConfigService& c) noexcept
{
 for(int i=0;i<40;++i){const auto k="fi.realtime.pad."+juce::String(i)+".";const int velocity=juce::jlimit(1,127,c.getInt(k+"velocity",96));const auto mask=static_cast<std::uint16_t>(c.getInt(k+"mask",1u<<(i%16)));setPad(i,c.getInt(k+"enabled",0)!=0,false,false,velocity,mask);}
 for(int i=0;i<maximumTracks;++i){const auto k="fi.realtime.track."+juce::String(i)+".";auto p=getParameters(i);
  p.stepMask=(std::uint16_t)c.getInt(k+"mask",p.stepMask);p.rootNote=juce::jlimit(0,127,c.getInt(k+"root",p.rootNote));
  p.scale=juce::jlimit(0,1,c.getInt(k+"scale",p.scale));p.velocity=juce::jlimit(1,127,c.getInt(k+"velocity",p.velocity));
  p.enabled=c.getInt(k+"enabled",p.enabled?1:0)!=0;p.tempoBpm=juce::jlimit(30.0f,300.0f,c.getInt(k+"tempo",11000)/100.0f);
  p.stepDivision=c.getInt(k+"division",p.stepDivision);p.gate=juce::jlimit(0.1f,1.0f,c.getInt(k+"gate",780)/1000.0f);tracks[(size_t)i].generator.setParameters(p);}
 for(int section=0;section<sectionCount;++section){const auto prefix="fi.realtime.section."+juce::String(section)+".";sectionBars[(size_t)section]=juce::jlimit(1,64,c.getInt(prefix+"bars",sectionBars[(size_t)section]));for(int track=0;track<maximumTracks;++track){const auto key=prefix+"track."+juce::String(track)+".mask";sectionMasks[(size_t)section][(size_t)track]=static_cast<std::uint16_t>(c.getInt(key,sectionMasks[(size_t)section][(size_t)track]));}}
 activeSection=0;setActiveSection(juce::jlimit(0,sectionCount-1,c.getInt("fi.realtime.activeSection",0)));
}
}
