#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3AdvancedMusicIntelligence.h"
#include <cmath>
class ProVidyaAdvancedMusicTests final : public juce::UnitTest {
public:
 ProVidyaAdvancedMusicTests():UnitTest("PRO VIDYA Advanced Music Intelligence","Office-BOSS3"){}
 void runTest() override {
  using namespace mbp::office;
  beginTest("Rejects invalid source separation configuration");
  juce::String report;juce::Array<juce::File> outputs;
  expect(!Boss3AdvancedMusicIntelligence::runLocalSourceSeparation({}, {}, outputs, 1000, report));
  beginTest("Produces bounded arrangement regions from a tonal signal");
  juce::AudioBuffer<float> tone(1,48000);
  for(int i=0;i<tone.getNumSamples();++i)tone.setSample(0,i,0.2f*(float)std::sin(2.0*juce::MathConstants<double>::pi*440.0*i/48000.0));
  const auto analysis=Boss3AdvancedMusicIntelligence::analyse(tone,48000.0,4.0);
  expect(analysis.arrangement.size()>0);
  expect(analysis.summary().contains("Harmony candidates"));
  beginTest("Audio-to-MIDI validates input and can create a MIDI draft");
  const auto invalid=juce::File::createTempFile(".mid");
  expect(!Boss3AdvancedMusicIntelligence::exportAudioToMidi(tone,0.0,invalid,report));
  const auto output=juce::File::createTempFile(".mid");
  expect(Boss3AdvancedMusicIntelligence::exportAudioToMidi(tone,48000.0,output,report));
  expect(output.getSize()>0);
  invalid.deleteFile();output.deleteFile();
 }
};
static ProVidyaAdvancedMusicTests proVidyaAdvancedMusicTests;
