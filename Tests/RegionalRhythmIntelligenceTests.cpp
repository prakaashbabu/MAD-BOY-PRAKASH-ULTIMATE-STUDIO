#include <JuceHeader.h>
#include "../Source/Office/Future/RegionalRhythmIntelligence.h"
class RegionalRhythmIntelligenceTests final : public juce::UnitTest
{
public:
 RegionalRhythmIntelligenceTests() : UnitTest("Regional Rhythm Intelligence", "Office") {}
 void runTest() override
 {
  using namespace mbp::office;
  beginTest("Bol model refuses classification before labelled training");
  TablaBolLearningModel model;
  expect(!model.isTrained());
  const auto prediction = model.classify({});
  expect(!prediction.accepted); expect(prediction.bol.isEmpty());
  expect(prediction.status.contains("untrained"));
  beginTest("Named tala references validate provenance and vibhag totals");
  const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MBP_TalaReferenceTests");
  root.deleteRecursively(); expect(root.createDirectory().wasOk());
  const auto file = root.getChildFile("references.json");
  expect(file.replaceWithText(R"({"format":"mbp-named-tala-reference-library","version":1,"talas":[{"name":"Fixture Cycle","beatCount":4,"vibhagLengths":[2,2],"accentWeights":[1,0.2,0.6,0.2],"source":"test fixture only"}]})"));
  NamedTalaReferenceLibrary library; juce::String report;
  expect(library.importReferenceFile(file, report)); expectEquals(library.size(), 1);
  juce::Array<double> profile { 1.0, 0.2, 0.6, 0.2 };
  const auto match = library.match(profile);
  expect(match.matched); expectEquals(match.talaName, juce::String("Fixture Cycle"));
  expect(match.status.contains("not certified"));
  expect(file.replaceWithText(R"({"format":"mbp-named-tala-reference-library","version":1,"talas":[{"name":"Bad","beatCount":4,"vibhagLengths":[3,2],"accentWeights":[1,0,0,0],"source":"fixture"}]})"));
  expect(!library.importReferenceFile(file, report));
  root.deleteRecursively();
 }
};
static RegionalRhythmIntelligenceTests regionalRhythmIntelligenceTests;
