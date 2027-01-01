#include <JuceHeader.h>
#include <limits>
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

  beginTest("Bol model loader rejects duplicate labels without accepting malformed model");
  const auto modelFile = root.getChildFile("bol-model.json");
  expect(modelFile.replaceWithText(R"({"format":"mbp-tabla-bol-centroid-model","version":1,"labels":[{"bol":"Na","samples":2,"centroid":[0.1,0.2,0.1,0.2,0.3,0.4]},{"bol":"Na","samples":2,"centroid":[0.1,0.2,0.1,0.2,0.3,0.4]}]})"));
  TablaBolLearningModel malformedModel;
  expect(!malformedModel.load(modelFile, report));
  expect(!malformedModel.isTrained());
  expect(library.importReferenceFile(file, report)); expectEquals(library.size(), 1);
  juce::Array<double> profile { 1.0, 0.2, 0.6, 0.2 };
  const auto match = library.match(profile);
  expect(match.matched); expectEquals(match.talaName, juce::String("Fixture Cycle"));
  expect(match.status.contains("not certified"));
  expect(file.replaceWithText(R"({"format":"mbp-named-tala-reference-library","version":1,"talas":[{"name":"Bad","beatCount":4,"vibhagLengths":[3,2],"accentWeights":[1,0,0,0],"source":"fixture"}]})"));
  expect(!library.importReferenceFile(file, report));
  expectEquals(library.size(), 1, "Failed import must preserve the last valid reference library.");

  beginTest("Tala matching rejects non-finite or non-normalized profiles");
  juce::Array<double> invalidProfile { 1.0, 0.2, std::numeric_limits<double>::quiet_NaN(), 0.2 };
  const auto invalidMatch = library.match(invalidProfile);
  expect(!invalidMatch.matched);
  expect(invalidMatch.status.contains("invalid accent profile"));
  juce::Array<double> outOfRangeProfile { 1.0, 0.2, 1.4, 0.2 };
  expect(!library.match(outOfRangeProfile).matched);

  beginTest("Tala library rejects duplicate names case-insensitively without replacing active references");
  expect(file.replaceWithText(R"({"format":"mbp-named-tala-reference-library","version":1,"talas":[{"name":"Dadra","beatCount":4,"vibhagLengths":[2,2],"accentWeights":[1,0.2,0.6,0.2],"source":"fixture A"},{"name":"dadra","beatCount":4,"vibhagLengths":[2,2],"accentWeights":[1,0.2,0.6,0.2],"source":"fixture B"}]})"));
  expect(!library.importReferenceFile(file, report));
  expectEquals(library.size(), 1);
  root.deleteRecursively();
 }
};
static RegionalRhythmIntelligenceTests regionalRhythmIntelligenceTests;
