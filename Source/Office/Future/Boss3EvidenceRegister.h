#pragma once
#include <JuceHeader.h>
#include <vector>
namespace mbp::office {
enum class EvidenceConfidence { Unrated, Low, Medium, High };
struct EvidenceEntry { juce::String claim,source,accessedAt,method,notes; EvidenceConfidence confidence=EvidenceConfidence::Unrated; };
class Boss3EvidenceRegister {
public:
 bool add(EvidenceEntry); bool remove(std::size_t);
 const std::vector<EvidenceEntry>& entries() const noexcept{return data;}
 juce::var toJson() const; bool save(const juce::File&) const; bool load(const juce::File&);
 juce::String makeReport() const;
private: std::vector<EvidenceEntry> data;
};
}