#include "ResearchEvidenceLedger.h"
#include <juce_cryptography/juce_cryptography.h>
#include <memory>

namespace mbp::office {
namespace {
juce::var encode(const ResearchEvidenceRecord& r)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("recordType", "research-evidence");
    o->setProperty("evidenceId", r.evidenceId);
    o->setProperty("taskId", r.taskId);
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

bool ResearchEvidenceLedger::setLedgerFile(const juce::File& newFile, juce::String& error)
{
    if (newFile == juce::File() || newFile.isDirectory())
    {
        error = "Invalid research evidence ledger path.";
        return false;
    }
    const auto parent = newFile.getParentDirectory();
    if (!parent.createDirectory().wasOk() && !parent.isDirectory())
    {
        error = "Could not create the BOSS-3 evidence folder.";
        return false;
    }
    if (ledgerFile.existsAsFile() && !newFile.existsAsFile()
        && !ledgerFile.copyFileTo(newFile))
    {
        error = "Could not migrate the BOSS-3 evidence ledger.";
        return false;
    }
    ledgerFile = newFile;
    return isReady();
}

bool ResearchEvidenceLedger::importLegacyFile(const juce::File& legacyFile, juce::String& error)
{
    if (!legacyFile.existsAsFile() || ledgerFile.existsAsFile())
        return true;
    if (!ledgerFile.getParentDirectory().createDirectory().wasOk()
        && !ledgerFile.getParentDirectory().isDirectory())
    {
        error = "Could not create the new evidence ledger folder.";
        return false;
    }
    if (!legacyFile.copyFileTo(ledgerFile))
    {
        error = "Could not import the legacy BOSS-3 evidence ledger.";
        return false;
    }
    return true;
}

bool ResearchEvidenceLedger::isReady() const
{
    if (ledgerFile == juce::File() || ledgerFile.isDirectory())
        return false;
    const auto parent = ledgerFile.getParentDirectory();
    return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}

bool ResearchEvidenceLedger::recordSource(const juce::File& source,
                                          const juce::String& type,
                                          const juce::String& method,
                                          const juce::String& text,
                                          const juce::String& limits,
                                          ResearchEvidenceRecord* output,
                                          const juce::String& taskId)
{
    if (!isReady() || !source.existsAsFile() || source.getSize() <= 0
        || source.getSize() > 64 * 1024 * 1024 || type.trim().isEmpty()
        || method.trim().isEmpty())
        return false;

    juce::MemoryBlock data;
    if (!source.loadFileAsData(data))
        return false;

    ResearchEvidenceRecord record;
    record.evidenceId = juce::Uuid().toString();
    record.taskId = taskId.trim();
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
    if (!isReady() || id.trim().isEmpty() || static_cast<int>(status) < 0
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
    juce::Array<juce::var> records;
    if (!ledgerFile.existsAsFile())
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

bool ResearchEvidenceLedger::verifySourceIntegrity(const juce::String& id, juce::String& report,
                                                    const juce::String& expectedTaskId) const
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
    if (expectedTaskId.isNotEmpty()
        && matching->getProperty("taskId", {}).toString() != expectedTaskId)
    {
        report = "Evidence record is not bound to the selected BOSS-3 task.";
        return false;
    }

    const juce::File source(matching->getProperty("sourcePath", {}).toString());
    if (!source.existsAsFile())
    {
        report = "Original evidence source is missing; integrity cannot be verified.";
        return false;
    }
    const auto expectedSize = static_cast<juce::int64>(matching->getProperty("byteSize", 0));
    if (expectedSize <= 0 || expectedSize > 64 * 1024 * 1024
        || source.getSize() != expectedSize)
    {
        report = "Evidence source changed: its byte size differs from the captured size or exceeds the 64 MB verification limit.";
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

bool ResearchEvidenceLedger::latestEvidenceForTask(const juce::String& taskId, juce::String& evidenceId) const
{
    evidenceId.clear();
    if (taskId.trim().isEmpty())
        return false;
    for (const auto& row : loadRecords())
        if (row.getProperty("recordType", {}).toString() == "research-evidence"
            && row.getProperty("taskId", {}).toString() == taskId)
            evidenceId = row.getProperty("evidenceId", {}).toString();
    return evidenceId.isNotEmpty();
}

bool ResearchEvidenceLedger::latestReviewStatus(const juce::String& id,
                                                EvidenceReviewStatus& status,
                                                juce::String& note) const
{
    bool found = false;
    juce::int64 latestReviewTime = 0;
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
