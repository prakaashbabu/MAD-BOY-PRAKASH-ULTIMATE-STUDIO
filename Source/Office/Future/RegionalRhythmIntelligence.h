#pragma once
#include <JuceHeader.h>
#include <array>
#include <map>
#include <vector>
namespace mbp::office {
struct TablaBolPrediction { juce::String bol; double confidence=0.0, margin=0.0; bool accepted=false; juce::String status="untrained"; };
struct NamedTalaMatch { juce::String talaName; int beatCount=0; double confidence=0.0; bool matched=false; juce::String source, status="no_reference"; };
// User-labelled recordings only; no fabricated training data or shipped bol claims.
class TablaBolLearningModel {
public:
 bool trainFromLabelledManifest(const juce::File&, juce::String&);
 bool save(const juce::File&, juce::String&) const;
 bool load(const juce::File&, juce::String&);
 TablaBolPrediction classify(const juce::File&) const;
 bool isTrained() const noexcept { return !centroids.empty(); }
private:
 using FeatureVector=std::array<double,6>;
 std::map<juce::String,FeatureVector> centroids;
 std::map<juce::String,int> sampleCounts;
 static bool extractFeatures(const juce::File&,FeatureVector&,juce::String&);
};
// Provenance-bearing imported profiles; similarity is never cultural certification.
class NamedTalaReferenceLibrary {
public:
 bool importReferenceFile(const juce::File&,juce::String&);
 NamedTalaMatch match(const juce::Array<double>&) const;
 int size() const noexcept { return (int) references.size(); }
private:
 struct Reference { juce::String name,source; int beats=0; juce::Array<int> vibhagLengths; juce::Array<double> accentWeights; };
 std::vector<Reference> references;
};
}
