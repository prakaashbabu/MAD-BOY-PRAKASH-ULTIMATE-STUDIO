#pragma once
#include "StepMidiGenerator.h"
#include "../Core/ConfigService.h"
#include <array>
#include <atomic>
namespace mbp {
class MultiTrackArrangement {
public:
 static constexpr int trackCount=8;
 struct TrackInfo { juce::String name,instrument; int midiChannel=1; float volume=.8f,pan=0; bool muted=false,solo=false,locked=false; StepMidiGenerator::Parameters generator; };
 MultiTrackArrangement(); TrackInfo getTrack(int) const; void setTrack(int,const TrackInfo&) noexcept;
 void setMute(int,bool) noexcept; void setSolo(int,bool) noexcept; void setLock(int,bool) noexcept; void setVolumePan(int,float,float) noexcept;
 void setInstrumentName(int,const juce::String&) noexcept;
 bool regenerateTrack(int,std::uint32_t) noexcept; void regenerateAll(std::uint32_t) noexcept;
 void prepare(double) noexcept; void reset() noexcept; void setHostTransport(bool,bool,double,double,bool) noexcept; void generateMidi(juce::MidiBuffer&,int);
 void saveToConfig(ConfigService&) const; void loadFromConfig(const ConfigService&) noexcept;
private:
 struct Track { juce::String name,instrument; StepMidiGenerator generator; std::atomic<float> volume{.8f},pan{0}; std::atomic<bool> muted{false},solo{false},locked{false}; std::atomic<int> lastVolumeCC{-1},lastPanCC{-1}; };
 std::array<Track,trackCount> tracks;
};
}