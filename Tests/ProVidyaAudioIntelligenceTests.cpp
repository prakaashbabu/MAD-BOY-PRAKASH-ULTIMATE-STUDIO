#include <JuceHeader.h>
#include "../Source/Office/Future/OfficeAdvancedServices.h"
#include <cmath>
class ProVidyaAudioIntelligenceTests final : public juce::UnitTest {
public:
 ProVidyaAudioIntelligenceTests():UnitTest("PRO VIDYA Fundamental Audio Intelligence","Office-BOSS3"){}
 void runTest() override {
  using namespace mbp::office;
  beginTest("Silence yields finite descriptors and a twelve-bin chroma profile");
  juce::AudioBuffer<float> silence(1,48000);silence.clear();
  const auto silent=OfficeAudioAnalyzer::analyse(silence,48000.0);
  expectEquals(silent.chromaProfile.size(),12);
  expect(std::isfinite(silent.rms));expect(std::isfinite(silent.spectralCentroidHz));
  beginTest("A regular percussive pulse yields a reviewable tempo estimate");
  {
   constexpr double rate=48000.0;
   constexpr int samples=48000*12;
   juce::AudioBuffer<float> pulse(1,samples);pulse.clear();
   for(int beat=0;beat<24;++beat){
    const int start=beat*24000;
    for(int i=0;i<1800 && start+i<samples;++i){
     const float decay=std::exp(-static_cast<float>(i)/350.0f);
     pulse.setSample(0,start+i,0.8f*decay*static_cast<float>(std::sin(
      juce::MathConstants<double>::twoPi*1200.0*i/rate)));
    }
   }
   const auto rhythm=OfficeAudioAnalyzer::analyse(pulse,rate);
   expect(rhythm.estimatedTempoBpm>0.0,"Periodic transients should yield a tempo candidate.");
   expectWithinAbsoluteError(rhythm.estimatedTempoBpm,120.0,8.0);
   expect(rhythm.tempoConfidence>0.05);
   expect(rhythm.advancedMusic.rhythm.tempoBpm>0.0);
   expectWithinAbsoluteError(rhythm.advancedMusic.rhythm.tempoBpm,120.0,8.0);
  }
  beginTest("A stable tone produces measurable level, pitch and spectral features");
  juce::AudioBuffer<float> tone(1,48000);
  for(int i=0;i<tone.getNumSamples();++i)tone.setSample(0,i,0.25f*(float)std::sin(2.0*juce::MathConstants<double>::pi*440.0*i/48000.0));
  const auto result=OfficeAudioAnalyzer::analyse(tone,48000.0);
  expect(result.rms>0.1);expect(result.peak>0.2);expectEquals(result.chromaProfile.size(),12);
  expect(result.spectralCentroidHz>0.0);expect(result.zeroCrossingRate>0.0);
  expect(result.sectionEnergyRms.size()>0);
  expect(result.advancedMusic.arrangement.size()>0);
  expect(result.summary().contains("advanced music intelligence"));
  expect(result.summary().contains("Indian classical:"));
  expect(result.summary().contains("regional music:"));
  expect(result.indianClassical.tonicMidi >= 0,"The integrated classical pass should expose an estimated tonic.");
  expect(result.indianClassical.ragaCandidate.isEmpty(),"No raga label may be assigned without reviewed profiles.");
  expect(result.indianClassical.talaCandidate.isEmpty(),"No tala label may be assigned without reviewed profiles.");
  expect(result.regionalMusic.matches.isEmpty(),"No regional style may be assigned without reviewed profiles.");
 }
};
static ProVidyaAudioIntelligenceTests proVidyaAudioIntelligenceTests;
