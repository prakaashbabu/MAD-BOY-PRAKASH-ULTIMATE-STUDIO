#pragma once
#include <JuceHeader.h>
#include <vector>

namespace mbp::office::music {

enum class EvidenceLevel { GovernmentCulturalRecord, UniversityCurriculum, ScholarlyStudy, PractitionerVerified, Unverified };

struct FolkInstrumentKnowledge {
    juce::String id;
    juce::String localName;
    juce::String family;
    juce::String documentedUse;
    EvidenceLevel evidence = EvidenceLevel::Unverified;
    juce::String sourceRecord;
};

struct FolkFormKnowledge {
    juce::String id;
    juce::String name;
    juce::String region;
    juce::String documentedContext;
    juce::String performanceNotes;
    EvidenceLevel evidence = EvidenceLevel::Unverified;
    juce::String sourceRecord;
};

const std::vector<FolkInstrumentKnowledge>& sambalpurInstrumentKnowledge();
const std::vector<FolkFormKnowledge>& sambalpurDanceAndSongKnowledge();
const std::vector<FolkInstrumentKnowledge>& odissiMusicInstrumentKnowledge();

// True only when the record's provenance is stronger than an unverified hypothesis.
bool hasDocumentedEvidence(EvidenceLevel level) noexcept;

} // namespace mbp::office::music
