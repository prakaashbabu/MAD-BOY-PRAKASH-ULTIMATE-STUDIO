#include "Boss2MusicKnowledgeAccess.h"

namespace mbp::office::music {
namespace {
juce::var intArray(const std::vector<int>& values) {
    juce::Array<juce::var> out;
    for (const auto value : values) out.add(value);
    return juce::var(out);
}

juce::var stringArray(const juce::StringArray& values) {
    juce::Array<juce::var> out;
    for (const auto& value : values) out.add(value);
    return juce::var(out);
}

const char* evidenceName(EvidenceLevel level) noexcept {
    switch (level) {
        case EvidenceLevel::GovernmentCulturalRecord: return "government-cultural-record";
        case EvidenceLevel::UniversityCurriculum: return "university-curriculum";
        case EvidenceLevel::ScholarlyStudy: return "scholarly-study";
        case EvidenceLevel::PractitionerVerified: return "practitioner-verified";
        default: return "unverified";
    }
}

juce::var talaToVar(const TalaDefinition& tala) {
    auto* item = new juce::DynamicObject();
    item->setProperty("id", tala.id);
    item->setProperty("name", tala.name);
    item->setProperty("beatsPerCycle", tala.beatsPerCycle);
    item->setProperty("vibhagSizes", intArray(tala.vibhagSizes));
    item->setProperty("taliBeatNumbers", intArray(tala.taliBeatNumbers));
    item->setProperty("khaliBeatNumbers", intArray(tala.khaliBeatNumbers));
    item->setProperty("structurallyValid", tala.isStructurallyValid());
    return juce::var(item);
}

juce::var folkInstrumentToVar(const FolkInstrumentKnowledge& record) {
    auto* item = new juce::DynamicObject();
    item->setProperty("id", record.id);
    item->setProperty("localName", record.localName);
    item->setProperty("family", record.family);
    item->setProperty("documentedUse", record.documentedUse);
    item->setProperty("evidence", evidenceName(record.evidence));
    item->setProperty("sourceRecord", record.sourceRecord);
    item->setProperty("hasDocumentedEvidence", hasDocumentedEvidence(record.evidence));
    return juce::var(item);
}

juce::var folkFormToVar(const FolkFormKnowledge& record) {
    auto* item = new juce::DynamicObject();
    item->setProperty("id", record.id);
    item->setProperty("name", record.name);
    item->setProperty("region", record.region);
    item->setProperty("documentedContext", record.documentedContext);
    item->setProperty("performanceNotes", record.performanceNotes);
    item->setProperty("evidence", evidenceName(record.evidence));
    item->setProperty("sourceRecord", record.sourceRecord);
    item->setProperty("hasDocumentedEvidence", hasDocumentedEvidence(record.evidence));
    return juce::var(item);
}

juce::var folkInstrumentsToVar(const std::vector<FolkInstrumentKnowledge>& records) {
    juce::Array<juce::var> out;
    for (const auto& record : records) out.add(folkInstrumentToVar(record));
    return juce::var(out);
}

juce::var folkFormsToVar(const std::vector<FolkFormKnowledge>& records) {
    juce::Array<juce::var> out;
    for (const auto& record : records) out.add(folkFormToVar(record));
    return juce::var(out);
}
} // namespace

const Boss2MusicKnowledgeAccess& Boss2MusicKnowledgeAccess::shared() noexcept {
    static const Boss2MusicKnowledgeAccess instance;
    return instance;
}

const std::array<SwaraPosition, 12>& Boss2MusicKnowledgeAccess::swaraPositions() const noexcept {
    return hindustaniChromaticPositions();
}

const std::vector<TalaDefinition>& Boss2MusicKnowledgeAccess::commonTalas() const {
    return commonHindustaniTalas();
}

const std::vector<FolkInstrumentKnowledge>& Boss2MusicKnowledgeAccess::sambalpuriInstruments() const {
    return sambalpurInstrumentKnowledge();
}

const std::vector<FolkFormKnowledge>& Boss2MusicKnowledgeAccess::sambalpuriForms() const {
    return sambalpurDanceAndSongKnowledge();
}

const std::vector<FolkInstrumentKnowledge>& Boss2MusicKnowledgeAccess::odissiInstruments() const {
    return odissiMusicInstrumentKnowledge();
}

juce::var Boss2MusicKnowledgeAccess::exportSnapshot() const {
    auto* root = new juce::DynamicObject();
    root->setProperty("schema", schemaName());
    root->setProperty("schemaVersion", schemaVersion);
    root->setProperty("owner", "BOSS-2");
    root->setProperty("access", "read-only");
    root->setProperty("curriculum", curriculumData.exportCatalog());
    root->setProperty("musicRules", ruleData.exportRuleCatalog());

    juce::Array<juce::var> swaras;
    for (const auto& swara : swaraPositions()) {
        auto* item = new juce::DynamicObject();
        item->setProperty("degree", static_cast<int>(swara.degree));
        item->setProperty("variant", static_cast<int>(swara.variant));
        item->setProperty("semitoneFromSa", swara.semitoneFromSa);
        item->setProperty("label", swara.label);
        swaras.add(juce::var(item));
    }
    root->setProperty("hindustaniChromaticPositions", juce::var(swaras));

    juce::Array<juce::var> talas;
    for (const auto& tala : commonTalas()) talas.add(talaToVar(tala));
    root->setProperty("commonHindustaniTalas", juce::var(talas));

    root->setProperty("sambalpuriInstruments", folkInstrumentsToVar(sambalpuriInstruments()));
    root->setProperty("sambalpuriForms", folkFormsToVar(sambalpuriForms()));
    root->setProperty("odissiInstruments", folkInstrumentsToVar(odissiInstruments()));

    auto* capabilities = new juce::DynamicObject();
    capabilities->setProperty("ragaGrammarValidator", true);
    capabilities->setProperty("talaPatternValidator", true);
    capabilities->setProperty("instrumentCapabilityChecker", true);
    capabilities->setProperty("ornamentValidator", true);
    capabilities->setProperty("creativeMelodyVariation", true);
    capabilities->setProperty("instrumentProfilesPopulated", false);
    capabilities->setProperty("verifiedRagaProfilesPopulated", false);
    capabilities->setProperty("verifiedRegionalThekaPatternsPopulated", false);
    root->setProperty("capabilities", juce::var(capabilities));

    auto* policy = new juce::DynamicObject();
    policy->setProperty("unknownEvidence", "retain-as-unverified; do-not-promote-to-authoritative-rule");
    policy->setProperty("researchWriteback", "BOSS-3 proposals require BOSS-2 review");
    policy->setProperty("composerWriteback", "BOSS-1 output does not mutate knowledge");
    root->setProperty("governance", juce::var(policy));
    return juce::var(root);
}

} // namespace mbp::office::music
