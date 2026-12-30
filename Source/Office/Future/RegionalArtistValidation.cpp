#include "RegionalArtistValidation.h"
#include <set>
#include <string>

namespace mbp::office
{
namespace
{
bool hasText(const juce::var& value, const char* key)
{
    return value.getProperty(key, {}).toString().trim().isNotEmpty();
}
bool isSha256(const juce::String& value)
{
    if (value.length() != 64) return false;
    for (int i = 0; i < value.length(); ++i)
    {
        const auto c = value[i];
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!hex) return false;
    }
    return true;
}
}

bool RegionalArtistValidation::validatePacket(const juce::var& packet,
                                               const ResearchEvidenceLedger& ledger,
                                               juce::String& report)
{
    if (!packet.isObject())
    { report = "Packet root must be a JSON object."; return false; }
    const auto tradition = packet.getProperty("tradition", {}).toString().trim().toLowerCase();
    if (tradition != "odia" && tradition != "sambalpuri_kosli")
    { report = "tradition must be odia or sambalpuri_kosli."; return false; }
    for (const auto* field : { "subStyle", "region", "languageVariety", "performanceContext", "reviewDate" })
        if (!hasText(packet, field))
        { report = juce::String("Missing required review context: ") + field; return false; }

    const auto performances = packet.getProperty("performances", {});
    if (!performances.isArray() || performances.getArray()->size() < 3)
    { report = "At least three independently sourced representative performances are required."; return false; }
    std::set<std::string> evidenceIds, performers;
    for (const auto& performance : *performances.getArray())
    {
        const auto evidenceId = performance.getProperty("sourceEvidenceId", {}).toString().trim();
        const auto performer = performance.getProperty("performerName", {}).toString().trim();
        const auto hash = performance.getProperty("sha256", {}).toString().trim();
        if (evidenceId.isEmpty() || performer.isEmpty()
            || !static_cast<bool>(performance.getProperty("consentGranted", false))
            || !hasText(performance, "region") || !hasText(performance, "context")
            || !isSha256(hash))
        { report = "Each performance needs performer, region, context, consent and a SHA-256 source hash."; return false; }
        if (!evidenceIds.insert(evidenceId.toStdString()).second)
        { report = "Each performance must reference a distinct BOSS-3 evidence record."; return false; }
        performers.insert(performer.toLowerCase().toStdString());
        juce::String integrity;
        if (!ledger.verifySourceIntegrity(evidenceId, integrity))
        { report = "Source evidence verification failed for " + evidenceId + ": " + integrity; return false; }
        bool ledgerHashMatches = false;
        for (const auto& evidence : ledger.loadRecords())
            if (evidence.getProperty("recordType", {}).toString() == "research-evidence"
                && evidence.getProperty("evidenceId", {}).toString() == evidenceId
                && evidence.getProperty("sha256", {}).toString().equalsIgnoreCase(hash))
                ledgerHashMatches = true;
        if (!ledgerHashMatches)
        { report = "Packet SHA-256 does not match the BOSS-3 evidence ledger for " + evidenceId + "."; return false; }
    }
    if (performers.size() < 2)
    { report = "At least two distinct performers or credited ensembles are required."; return false; }

    const auto reviewers = packet.getProperty("reviewers", {});
    if (!reviewers.isArray() || reviewers.getArray()->isEmpty())
    { report = "At least one named practitioner review is required."; return false; }
    bool approved = false;
    for (const auto& reviewer : *reviewers.getArray())
    {
        if (!hasText(reviewer, "name") || !hasText(reviewer, "qualification")
            || !hasText(reviewer, "scope") || !hasText(reviewer, "attestation"))
        { report = "Each reviewer must provide name, qualification, review scope and attestation."; return false; }
        if (reviewer.getProperty("decision", {}).toString().equalsIgnoreCase("approve"))
            approved = true;
    }
    if (!approved)
    { report = "No practitioner reviewer recorded an explicit approve decision."; return false; }
    if (!hasText(packet, "variantNotes") || !hasText(packet, "limitations"))
    { report = "Record regional variants and known limitations before accepting the packet."; return false; }

    report = "Packet complete: three distinct BOSS-3 evidence sources passed SHA-256 integrity checks, "
             "at least two performers are represented, and a practitioner approval is recorded. "
             "Reviewer identity/credentials and musical judgement are human attestations, not independently certified by the software.";
    return true;
}
}
