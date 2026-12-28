#include <juce_cryptography/juce_cryptography.h>
#include "ResearchEvidenceLedger.h"
#include <memory>

namespace mbp::office
{
namespace
{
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

ResearchEvidenceLedger::ResearchEvidenceLedger(juce::File f)
    : ledgerFile(std::move(f))
{
}

bool ResearchEvidenceLedger::isReady() const
{
    if (ledgerFile == juce::File() || ledgerFile.isDirectory())
        return false;

    const auto parent = ledgerFile.getParentDirectory();
    return parent.exists() ? parent.isDirectory() : parent.createDirectory().wasOk();
}

bool ResearchEvidenceLedger::setLedgerFile(const juce::File& nextFile)
{
    if (nextFile == juce::File() || nextFile.isDirectory() || nextFile.getFileName().isEmpty())
        return false;

    const auto parent = nextFile.getParentDirectory();
    if (!parent.exists() && !parent.createDirectory())
        return false;

    if (nextFile == ledgerFile)
        return true;

    // Preserve accumulated evidence history when the user changes the Chamber root.
    // If both roots already contain records, merge append-only lines exactly once.
    if (ledgerFile.existsAsFile())
    {
        if (nextFile.existsAsFile())
        {
            juce::StringArray merged;
            merged.addLines(nextFile.loadFileAsString());
            juce::StringArray sourceLines;
            sourceLines.addLines(ledgerFile.loadFileAsString());
            for (const auto& line : sourceLines)
                if (line.trim().isNotEmpty() && !merged.contains(line))
                    merged.add(line);

            if (!nextFile.replaceWithText(merged.joinIntoString("\n") + "\n"))
                return false;
        }
        else if (!ledgerFile.copyFileTo(nextFile))
        {
            return false;
        }
    }

    ledgerFile = nextFile;
    return true;
}

bool ResearchEvidenceLedger::recordSource(const juce::File& source,
    const juce::String& type, const juce::String& method, const juce::String& text,
    const juce::String& limits, ResearchEvidenceRecord* output)
{
    // BOSS-3 extraction accepts files up to 400 MiB. Hash them as a stream rather
    // than loading the entire source into RAM or silently dropping evidence above
    // the old 64 MiB ledger-only limit.
    constexpr juce::int64 maximumEvidenceBytes = 400LL * 1024 * 1024;
    if (!isReady() || !source.existsAsFile() || source.getSize() <= 0
        || source.getSize() > maximumEvidenceBytes || type.trim().isEmpty()
        || method.trim().isEmpty())
        return false;

    const auto sourceSize = source.getSize();
    const auto sourceModified = source.getLastModificationTime();
    juce::FileInputStream input(source);
    if (!input.openedOk())
        return false;

    const juce::SHA256 digest(input);
    if (input.getStatus().failed() || source.getSize() != sourceSize
        || source.getLastModificationTime() != sourceModified)
        return false;

    ResearchEvidenceRecord r;
    r.evidenceId = juce::Uuid().toString();
    r.sourcePath = source.getFullPathName();
    r.sourceType = type.trim();
    r.sha256 = digest.toHexString();
    r.byteSize = sourceSize;
    r.capturedAt = juce::Time::getCurrentTime().toISO8601(true);
    r.extractionMethod = method.trim();
    r.extractedText = text.substring(0, 24000);
    r.limitations = limits.substring(0, 4000);

    std::unique_ptr<juce::FileOutputStream> stream(ledgerFile.createOutputStream());
    if (!stream || !stream->openedOk() || !stream->setPosition(ledgerFile.getSize()))
        return false;

    if (!stream->writeText(juce::JSON::toString(encode(r), true) + "\n", false, false, "\n"))
        return false;

    stream->flush();
    if (!stream->getStatus().wasOk())
        return false;

    if (output != nullptr)
        *output = r;
    return true;
}

bool ResearchEvidenceLedger::setReviewStatus(const juce::String& id,
    EvidenceReviewStatus status, const juce::String& note)
{
    if (!isReady() || id.trim().isEmpty() || static_cast<int>(status) < 0
        || static_cast<int>(status) > 3 || note.trim().isEmpty())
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
    juce::Array<juce::var> output;
    if (!ledgerFile.existsAsFile())
        return output;

    juce::StringArray lines;
    lines.addLines(ledgerFile.loadFileAsString());
    for (const auto& line : lines)
    {
        juce::var value;
        if (juce::JSON::parse(line, value).wasOk() && value.isObject())
            output.add(value);
    }
    return output;
}
}
