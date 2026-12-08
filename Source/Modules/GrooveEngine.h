#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace mbp {
class GrooveEngine final {
public:
 enum Mode { Machine=0, Hybrid=1, Human=2 };
 enum Profile { Bass=0, Pluck, Lead, Pad, Drums, Piano, Strings, Vocal };
 struct Settings { int mode=Hybrid, profile=Bass; float timingHumanizeMs=4.0f; int velocityHumanize=8, swingPercent=50; std::uint32_t seed=1; };
 static Settings profileDefaults(int p) noexcept {
  Settings s; s.profile=clampProfile(p);
  switch(s.profile) {
   case Bass:s.timingHumanizeMs=2;s.velocityHumanize=4;s.swingPercent=51;break;
   case Pluck:s.timingHumanizeMs=7;s.velocityHumanize=12;s.swingPercent=57;break;
   case Lead:s.timingHumanizeMs=4;s.velocityHumanize=7;s.swingPercent=52;break;
   case Pad:s.timingHumanizeMs=1;s.velocityHumanize=3;s.swingPercent=50;break;
   case Drums:s.timingHumanizeMs=9;s.velocityHumanize=18;s.swingPercent=58;break;
   case Piano:s.timingHumanizeMs=6;s.velocityHumanize=13;s.swingPercent=53;break;
   case Strings:s.timingHumanizeMs=3;s.velocityHumanize=5;s.swingPercent=50;break;
   case Vocal:s.timingHumanizeMs=5;s.velocityHumanize=9;s.swingPercent=52;break;
   default:break;
  } return s;
 }
 static int velocityForStep(int base,int step,const Settings& s) noexcept {
  const int m=clampMode(s.mode); if(m==Machine||s.velocityHumanize<=0)return clampVelocity(base);
  static constexpr float scales[8]={.55f,.95f,.65f,.30f,1.f,.85f,.45f,.60f};
  const int n=static_cast<int>(hashStep(step,s.seed^0x9e3779b9u)%201u)-100;
  const float amount=s.velocityHumanize*(m==Human?1.f:.5f)*scales[clampProfile(s.profile)];
  return clampVelocity(base+static_cast<int>(std::lround((n/100.f)*amount)));
 }
 static double stepDurationSamples(double base,int step,double rate,const Settings& s) noexcept {
  if(base<=0||rate<=0||clampMode(s.mode)==Machine)return std::max(1.0,base);
  static constexpr float scales[8]={.35f,1.f,.65f,.20f,1.f,.75f,.30f,.55f};
  const int p=clampProfile(s.profile); const double swing=std::max(50,std::min(75,s.swingPercent))/100.0;
  const double offset=((step&1)==0?1.0:-1.0)*base*(swing-.5)*.5;
  const double factor=(s.mode==Human?1.0:.5)*scales[p];
  const double delta=jitter(step+1,rate,s,factor)-jitter(step,rate,s,factor);
  return std::max(base*.25,std::min(base*1.75,base+offset+delta));
 }
private:
 static int clampMode(int v) noexcept{return std::max(0,std::min(2,v));}
 static int clampProfile(int v) noexcept{return std::max(0,std::min(7,v));}
 static int clampVelocity(int v) noexcept{return std::max(1,std::min(127,v));}
 static std::uint32_t hashStep(int step,std::uint32_t seed) noexcept {
  std::uint32_t x=static_cast<std::uint32_t>(step)+seed+0x9e3779b9u;x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;
 }
 static double jitter(int step,double rate,const Settings& s,double factor) noexcept {
  const int n=static_cast<int>(hashStep(step,s.seed^0x85ebca6bu)%201u)-100;
  const double ms=std::max(0.0,std::min(25.0,static_cast<double>(s.timingHumanizeMs)));
  return (n/100.0)*ms*.001*rate*factor;
 }
};
}
