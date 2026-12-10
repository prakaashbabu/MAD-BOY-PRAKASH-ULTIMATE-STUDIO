#include <JuceHeader.h>
#include "../Source/Office/Future/Boss3DocumentLearningIntelligence.h"
class Boss3DocumentLearningTests final : public juce::UnitTest {
public:
 Boss3DocumentLearningTests():UnitTest("BOSS-3 Document Music-Theory Evidence Index","Office-R&D"){}
 void runTest() override {
  using namespace mbp::office; beginTest("Indexes multilingual glossary hits with page provenance");
  Boss3DocumentLearningResult result; juce::String report;
  const auto ff=juce::String::charToString((juce::juce_wchar)0x000c);
  const auto input=juce::String("Raga and tala")+ff+juce::String("राग ताल")+ff+juce::String("ରାଗ ତାଳ");
  expect(Boss3DocumentLearningIntelligence::review(input,"source.pdf.txt",result,report));
  expectEquals(result.pageCount,3); expect(result.pageBoundariesPreserved);
  expect(result.totalMatches>=6); expect(result.sourceSha256.isNotEmpty());
  beginTest("Writes JSON and rejects empty source");
  const auto root=juce::File::getSpecialLocation(juce::File::tempDirectory)
   .getChildFile("MBP-DocTheory-"+juce::Uuid().toString().removeCharacters("{}-"));
  const auto output=root.getChildFile("evidence.json");
  expect(Boss3DocumentLearningIntelligence::writeReport(result,output,report)); expect(output.existsAsFile());
  Boss3DocumentLearningResult empty; expect(!Boss3DocumentLearningIntelligence::review({},"empty.txt",empty,report));
  root.deleteRecursively();
 }
};
static Boss3DocumentLearningTests boss3DocumentLearningTests;
