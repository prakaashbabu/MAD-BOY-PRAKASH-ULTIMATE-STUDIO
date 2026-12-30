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
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    if (ledgerFile == juce::File() || ledgerFile.isDirectory())
        return false;
    const auto parent = ledgerFile.getParentDirectory();
    return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}

bool ResearchEvidenceLedger::recordSource(const juce::File& source,
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
                                          const juce::String& type,
                                          const juce::String& method,
                                          const juce::String& text,
                                          const juce::String& limits,
                                          ResearchEvidenceRecord* output)
{
    if (!isReady() || hasCorruptRecords() || !source.existsAsFile() || source.getSize() <= 0
        || source.getSize() > maximumEvidenceBytes || type.trim().isEmpty()
        || method.trim().isEmpty())
        return false;

    ResearchEvidenceRecord record;
    record.evidenceId = juce::Uuid().toString();
    record.sourcePath = source.getFullPathName();
    record.sourceType = type.trim();
    record.byteSize = source.getSize();
    record.sha256 = juce::SHA256(source).toHexString();
    if (source.getSize() != record.byteSize)
        return false;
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

bool ResearchEvidenceLedger::setSourceProvenanceReview(const juce::StringArray& ids,
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    const juce::StringArray& groups, const juce::String& reviewer, const juce::String& note)
{
    if (!isReady() || hasCorruptRecords() || ids.size() < 2 || ids.size() > 100
        || ids.size() != groups.size() || reviewer.trim().isEmpty() || note.trim().isEmpty()) return false;
    const auto records = loadRecords();
    juce::StringArray seenIds;
    juce::Array<juce::var> entries;
    for (int i = 0; i < ids.size(); ++i)
    {
        const auto id = ids[i].trim();
        const auto group = groups[i].trim();
        if (id.isEmpty() || group.isEmpty() || seenIds.contains(id)) return false;
        bool exists = false;
        for (const auto& row : records)
            if (row.getProperty("recordType", {}).toString() == "research-evidence"
                && row.getProperty("evidenceId", {}).toString() == id) exists = true;
        if (!exists) return false;
        seenIds.add(id);
        auto* entry = new juce::DynamicObject();
        entry->setProperty("evidenceId", id);
        entry->setProperty("sourceGroupId", group);
        entries.add(juce::var(entry));
    }
    auto* event = new juce::DynamicObject();
    event->setProperty("recordType", "evidence-provenance-review");
    event->setProperty("entries", entries);
    event->setProperty("reviewerId", reviewer.trim());
    event->setProperty("reviewNote", note.trim().substring(0, 4000));
    event->setProperty("reviewedAt", juce::Time::getCurrentTime().toISO8601(true));
    event->setProperty("transactionId", juce::Uuid().toString());
    std::unique_ptr<juce::FileOutputStream> stream(ledgerFile.createOutputStream());
    if (!stream || !stream->openedOk() || !stream->setPosition(ledgerFile.getSize())
        || !stream->writeText(juce::JSON::toString(juce::var(event), true) + "\n", false, false, "\n")) return false;
    stream->flush();
    return stream->getStatus().wasOk();
}

juce::String ResearchEvidenceLedger::reviewedSourceGroup(const juce::String& id) const
{
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    if (hasCorruptRecords() || id.trim().isEmpty()) return {};
    juce::String group;
    for (const auto& row : loadRecords())
    {
        if (row.getProperty("recordType", {}).toString() != "evidence-provenance-review"
            || row.getProperty("reviewerId", {}).toString().trim().isEmpty()
            || row.getProperty("reviewNote", {}).toString().trim().isEmpty()) continue;
        const auto entriesValue = row.getProperty("entries", {});
        const auto* entries = entriesValue.getArray();
        if (entries == nullptr) continue;
        for (const auto& entry : *entries)
            if (entry.getProperty("evidenceId", {}).toString() == id)
                group = entry.getProperty("sourceGroupId", {}).toString();
    }
    return group;
}

bool ResearchEvidenceLedger::setReviewStatus(const juce::String& id,
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
                                             EvidenceReviewStatus status,
                                             const juce::String& note)
{
    juce::StringArray ids;
    ids.add(id);
    return setReviewStatuses(ids, status, note);
}

bool ResearchEvidenceLedger::setReviewStatuses(const juce::StringArray& ids,
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
                                               EvidenceReviewStatus status,
                                               const juce::String& note)
{
    return setReviewStatusesForTask(ids, status, note, {}, {}, juce::Uuid().toString());
}

bool ResearchEvidenceLedger::setReviewStatusesForTask(const juce::StringArray& ids,
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    EvidenceReviewStatus status, const juce::String& note, const juce::String& taskId,
    const juce::String& reviewerId, const juce::String& transactionId)
{
    if (!isReady() || hasCorruptRecords() || ids.isEmpty() || ids.size() > 100
        || static_cast<int>(status) < 0 || static_cast<int>(status) > 3
        || note.trim().isEmpty())
        return false;

    juce::StringArray uniqueIds;
    juce::Array<juce::var> evidenceArray;
    const auto records = loadRecords();
    for (const auto& id : ids)
    {
        const auto cleanId = id.trim();
        if (cleanId.isEmpty() || uniqueIds.contains(cleanId))
            return false;
        bool exists = false;
        for (const auto& row : records)
            if (row.getProperty("recordType", {}).toString() == "research-evidence"
                && row.getProperty("evidenceId", {}).toString() == cleanId)
                exists = true;
        if (!exists)
            return false;
        uniqueIds.add(cleanId);
        evidenceArray.add(cleanId);
    }

    if (transactionId.trim().isEmpty() || (taskId.isEmpty() != reviewerId.isEmpty())) return false;
    auto* object = new juce::DynamicObject();
    object->setProperty("recordType", "evidence-review-batch");
    object->setProperty("evidenceIds", evidenceArray);
    object->setProperty("reviewStatus", static_cast<int>(status));
    object->setProperty("reviewNote", note.substring(0, 4000));
    object->setProperty("reviewedAt", juce::Time::getCurrentTime().toISO8601(true));
    object->setProperty("transactionId", transactionId.trim());
    if (taskId.isNotEmpty()) {
        object->setProperty("taskId", taskId.trim());
        object->setProperty("reviewerId", reviewerId.trim());
    }

    const auto payload = juce::JSON::toString(juce::var(object), true) + "\n";
    std::unique_ptr<juce::FileOutputStream> stream(ledgerFile.createOutputStream());
    if (!stream || !stream->openedOk() || !stream->setPosition(ledgerFile.getSize())
        || !stream->writeText(payload, false, false, "\n"))
        return false;
    stream->flush();
    return stream->getStatus().wasOk();
}

juce::Array<juce::var> ResearchEvidenceLedger::findReviewTransactionsForTask(const juce::String& taskId) const
{
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    juce::Array<juce::var> matches;
    if (taskId.trim().isEmpty() || hasCorruptRecords()) return matches;
    for (const auto& row : loadRecords())
        if (row.getProperty("recordType", {}).toString() == "evidence-review-batch"
            && row.getProperty("taskId", {}).toString() == taskId)
            matches.add(row);
    return matches;
}

ResearchEvidenceLedgerDiagnostics ResearchEvidenceLedger::inspectIntegrity() const
{
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    ResearchEvidenceLedgerDiagnostics result;
    if (!ledgerFile.existsAsFile())
        return result;

    const auto contents = ledgerFile.loadFileAsString();
    if (contents.isEmpty())
    {
        if (ledgerFile.getSize() > 0)
        {
            result.readable = false;
            result.malformedLineNumber = 1;
            result.malformedLinePreview = "[non-empty file could not be decoded as text]";
        }
        return result;
    }

    juce::StringArray lines;
    lines.addLines(contents);
    for (int index = 0; index < lines.size(); ++index)
    {
        const auto& line = lines[index];
        if (line.trim().isEmpty())
            continue;
        juce::var value;
        if (!juce::JSON::parse(line, value).wasOk() || !value.isObject())
        {
            result.readable = false;
            result.malformedLineNumber = index + 1;
            result.malformedLinePreview = line.substring(0, 160);
            break;
        }
        ++result.validRecordCount;
    }
    return result;
}

bool ResearchEvidenceLedger::hasCorruptRecords() const
{
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    return !inspectIntegrity().readable;
}

juce::Array<juce::var> ResearchEvidenceLedger::loadRecords() const
{
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    juce::Array<juce::var> records;
    // Never expose a partial history as if it were the complete audit ledger.
    if (hasCorruptRecords())
        return records;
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

bool ResearchEvidenceLedger::verifySourceIntegrity(const juce::String& id, juce::String& report) const
{
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
    if (hasCorruptRecords())
    {
        report = "Evidence ledger contains a malformed or truncated JSONL record; integrity review is blocked pending recovery.";
        return false;
    }
    if (id.trim().isEmpty())
    {
        report = "Evidence ID is required.";
        return false;
    }

    const auto records = loadRecords();
    // Keep an owning var copy rather than retaining an address into JUCE Array
    // storage. This makes the selected record's lifetime explicit and stable
    // if the container implementation or surrounding code changes.
    juce::var matchingRecord;
    bool foundMatchingRecord = false;
    for (const auto& row : records)
    {
        if (row.getProperty("recordType", {}).toString() == "research-evidence"
            && row.getProperty("evidenceId", {}).toString() == id)
        {
            matchingRecord = row;
            foundMatchingRecord = true;
        }
    }
    if (!foundMatchingRecord)
    {
        report = "Evidence record was not found.";
        return false;
    }

    const juce::File source(matchingRecord.getProperty("sourcePath", {}).toString());
    if (!source.existsAsFile())
    {
        report = "Original evidence source is missing; integrity cannot be verified.";
        return false;
    }
    const auto expectedSize = static_cast<juce::int64>(matchingRecord.getProperty("byteSize", 0));
    if (expectedSize <= 0 || expectedSize > maximumEvidenceBytes
        || source.getSize() != expectedSize)
    {
        report = "Evidence source size differs from the captured size or exceeds the 400 MiB verification limit.";
        return false;
    }
    const auto expectedHash = matchingRecord.getProperty("sha256", {}).toString();
    const auto actualHash = juce::SHA256(source).toHexString();
    if (source.getSize() != expectedSize || !actualHash.equalsIgnoreCase(expectedHash))
    {
        report = "Evidence source changed after capture; SHA-256 or byte size differs.";
        return false;
    }

    report = "Evidence source integrity verified: SHA-256 and byte size match the captured record.";
    return true;
}

bool ResearchEvidenceLedger::latestReviewStatus(const juce::String& id,
    std::lock_guard<std::recursive_mutex> ledgerLock(ledgerMutex);
                                                EvidenceReviewStatus& status,
                                                juce::String& note) const
{
    if (hasCorruptRecords())
        return false;
    bool found = false;
    juce::int64 latestReviewTime = 0;
    for (const auto& row : loadRecords())
    {
        const auto recordType = row.getProperty("recordType", {}).toString();
        bool applies = recordType == "evidence-review"
            && row.getProperty("evidenceId", {}).toString() == id;
        if (recordType == "evidence-review-batch") {
            const auto evidenceIdsValue = row.getProperty("evidenceIds", {});
            const auto* ids = evidenceIdsValue.getArray();
            if (ids != nullptr)
                for (const auto& value : *ids)
                    if (value.toString() == id) applies = true;
        }
        if (!applies) continue;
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
