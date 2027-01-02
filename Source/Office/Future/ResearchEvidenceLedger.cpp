#include "ResearchEvidenceLedger.h"
#include <juce_cryptography/juce_cryptography.h>
#include <memory>

namespace
{
constexpr juce::int64 maximumEvidenceLedgerBytes = 64LL * 1024 * 1024;
constexpr juce::int64 maximumEvidenceSourceBytes = 64LL * 1024 * 1024;
}

namespace mbp::office {
namespace {
juce::var encode(const ResearchEvidenceRecord& r)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("recordType", "research-evidence");
    o->setProperty("evidenceId", r.evidenceId);
    o->setProperty("sourcePath", r.sourcePath);
    o->setProperty("sourceType", r.sourceType);
    o->setProperty("sha256", r.sha256);
    o->setProperty("byteSize", r.byteSize);
    o->setProperty("capturedAt", r.capturedAt);
    o->setProperty("extractionMethod", r.extractionMethod);
    o->setProperty("extractedText", r.extractedText);
    o->setProperty("limitations", r.limitations);
    o->setProperty("reviewStatus", static_cast<int>(r.reviewStatus));
    o->setProperty("reviewNote", r.reviewNote);
    return juce::var(o);
}
}

ResearchEvidenceLedger::ResearchEvidenceLedger(juce::File f) : ledgerFile(std::move(f)) {}

bool ResearchEvidenceLedger::isReady() const
{
    if (ledgerFile == juce::File() || ledgerFile.isDirectory())
        return false;
    const auto parent = ledgerFile.getParentDirectory();
    if (ledgerFile.existsAsFile() && ledgerFile.getSize() > maximumEvidenceLedgerBytes)
        return false;
    return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}

bool ResearchEvidenceLedger::recordSource(const juce::File& source,
                                          const juce::String& type,
                                          const juce::String& method,
                                          const juce::String& text,
                                          const juce::String& limits,
                                          ResearchEvidenceRecord* output)
{
    const juce::ScopedLock lock(ledgerLock);
    if (!isReady() || !source.existsAsFile() || source.getSize() <= 0
        || source.getSize() > maximumEvidenceSourceBytes
        || ledgerFile.getSize() > maximumEvidenceLedgerBytes - 8192
        || type.trim().isEmpty() || method.trim().isEmpty())
        return false;

    juce::MemoryBlock data;
    if (!source.loadFileAsData(data))
        return false;

    ResearchEvidenceRecord record;
    record.evidenceId = juce::Uuid().toString();
    record.sourcePath = source.getFullPathName();
    record.sourceType = type.trim();
    record.sha256 = juce::SHA256(data).toHexString();
    record.byteSize = static_cast<juce::int64>(data.getSize());
    record.capturedAt = juce::Time::getCurrentTime().toISO8601(true);
    record.extractionMethod = method.trim();
    record.extractedText = text.substring(0, 24000);
    record.limitations = limits.substring(0, 4000);

    std::unique_ptr<juce::FileOutputStream> stream(ledgerFile.createOutputStream());
    if (!stream || !stream->openedOk() || !stream->setPosition(ledgerFile.getSize()))
        return false;
    if (!stream->writeText(juce::JSON::toString(encode(record), true) + "\n", false, false, "\n"))
        return false;
    stream->flush();
    if (!stream->getStatus().wasOk())
        return false;

    if (output != nullptr)
        *output = record;
    return true;
}

bool ResearchEvidenceLedger::setReviewStatus(const juce::String& id,
                                             EvidenceReviewStatus status,
                                             const juce::String& note)
{
    const juce::ScopedLock lock(ledgerLock);
    if (!isReady() || ledgerFile.getSize() > maximumEvidenceLedgerBytes - 8192
        || id.trim().isEmpty() || static_cast<int>(status) < 0
        || static_cast<int>(status) > 3 || note.trim().isEmpty())
        return false;

    bool evidenceExists = false;
    for (const auto& row : loadRecords())
        if (row.getProperty("recordType", {}).toString() == "research-evidence"
            && row.getProperty("evidenceId", {}).toString() == id)
            evidenceExists = true;
    if (!evidenceExists)
        return false;

    auto* object = new juce::DynamicObject();
    object->setProperty("recordType", "evidence-review");
    object->setProperty("evidenceId", id);
    object->setProperty("reviewStatus", static_cast<int>(status));
    object->setProperty("reviewNote", note.substring(0, 4000));
    object->setProperty("reviewedAt", juce::Time::getCurrentTime().toISO8601(true));

    std::unique_ptr<juce::FileOutputStream> stream(ledgerFile.createOutputStream());
    if (!stream || !stream->openedOk() || !stream->setPosition(ledgerFile.getSize()))
        return false;
    if (!stream->writeText(juce::JSON::toString(juce::var(object), true) + "\n", false, false, "\n"))
        return false;
    stream->flush();
    return stream->getStatus().wasOk();
}

juce::Array<juce::var> ResearchEvidenceLedger::loadRecords() const
{
    const juce::ScopedLock lock(ledgerLock);
    juce::Array<juce::var> records;
    if (!ledgerFile.existsAsFile() || ledgerFile.getSize() > maximumEvidenceLedgerBytes)
        return records;

    juce::StringArray lines;
    lines.addLines(ledgerFile.loadFileAsString());
    for (const auto& line : lines)
    {
        juce::var value;
        if (juce::JSON::parse(line, value).wasOk() && value.isObject())
            records.add(value);
    }
    return records;
}

bool ResearchEvidenceLedger::verifySourceIntegrity(const juce::String& id, juce::String& report) const
{
    if (id.trim().isEmpty())
    {
        report = "Evidence ID is required.";
        return false;
    }

    const auto records = loadRecords();
    const juce::var* matching = nullptr;
    for (const auto& row : records)
    {
        if (row.getProperty("recordType", {}).toString() == "research-evidence"
            && row.getProperty("evidenceId", {}).toString() == id)
            matching = &row;
    }
    if (matching == nullptr)
    {
        report = "Evidence record was not found.";
        return false;
    }

    const juce::File source(matching->getProperty("sourcePath", {}).toString());
    if (!source.existsAsFile())
    {
        report = "Original evidence source is missing; integrity cannot be verified.";
        return false;
    }
    const auto expectedSize = static_cast<juce::int64>(matching->getProperty("byteSize", 0));
    if (expectedSize <= 0 || expectedSize > maximumEvidenceSourceBytes
        || source.getSize() != expectedSize)
    {
        report = "Evidence source changed after capture: byte size differs from the captured size or exceeds the 64 MB verification limit.";
        return false;
    }
    juce::MemoryBlock data;
    if (!source.loadFileAsData(data))
    {
        report = "Original evidence source could not be read.";
        return false;
    }

    const auto expectedHash = matching->getProperty("sha256", {}).toString();
    const auto actualHash = juce::SHA256(data).toHexString();
    if (data.getSize() != static_cast<size_t>(expectedSize)
        || !actualHash.equalsIgnoreCase(expectedHash))
    {
        report = "Evidence source changed after capture; SHA-256 or byte size differs.";
        return false;
    }

    report = "Evidence source integrity verified: SHA-256 and byte size match the captured record.";
    return true;
}

bool ResearchEvidenceLedger::latestReviewStatus(const juce::String& id,
                                                EvidenceReviewStatus& status,
                                                juce::String& note) const
{
    if (id.trim().isEmpty())
        return false;

    bool found = false;
    for (const auto& row : loadRecords())
    {
        if (row.getProperty("recordType", {}).toString() != "evidence-review"
            || row.getProperty("evidenceId", {}).toString() != id)
            continue;
        const int rawStatus = static_cast<int>(row.getProperty("reviewStatus", -1));
        if (rawStatus < 0 || rawStatus > 3)
            continue;
        // Append-only JSONL order is authoritative; later review events supersede earlier ones.
        status = static_cast<EvidenceReviewStatus>(rawStatus);
        note = row.getProperty("reviewNote", {}).toString();
        found = true;
    }
    return found;
}
}
