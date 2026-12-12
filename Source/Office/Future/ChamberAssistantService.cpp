#include "ChamberAssistantService.h"
#include "OfficeAdvancedServices.h"
#include <algorithm>
#include <vector>

namespace mbp::office
{
ChamberAssistantService::ChamberAssistantService(OfficeCore& office, juce::File permittedRoot)
    : OfficeWorker(office, MemberId::ChamberAssistant)
{
    setPermittedRoot(permittedRoot);
}

bool ChamberAssistantService::setPermittedRoot(const juce::File& root)
{
    // Avoid relying on isDirectory() immediately after creating a directory.
    // On some Windows runners that metadata probe caused the test process to fault.
    if (root.existsAsFile())
        return false;
    if (!root.exists() && !root.createDirectory().wasOk())
        return false;
    const auto normalizedRoot = root.getFullPathName();
    const juce::String areas[] { "BOSS-1", "BOSS-2", "BOSS-3", "Shared" };
    for (const auto& area : areas)
    {
        const auto areaFolder = juce::File(normalizedRoot).getChildFile(area);
        if (!areaFolder.exists() && !areaFolder.createDirectory().wasOk())
            return false;
        if (areaFolder.existsAsFile())
            return false;
        const auto historyFolder = areaFolder.getChildFile("History");
        if (!historyFolder.exists() && !historyFolder.createDirectory().wasOk())
            return false;
        if (historyFolder.existsAsFile())
            return false;
    }
    rootDirectory = normalizedRoot;
    return true;
}

bool ChamberAssistantService::resolveSafePath(const juce::String& relativePath,
                                               juce::File& result) const
{
    if (rootDirectory == juce::File() || relativePath.isEmpty()
        || juce::File::isAbsolutePath(relativePath))
        return false;

    juce::StringArray parts;
    parts.addTokens(relativePath.replaceCharacter('\\', '/'), "/", "");
    for (const auto& part : parts)
        if (part == ".." || part == "." || part.isEmpty())
            return false;

    result = rootDirectory.getChildFile(relativePath);
    return result.isAChildOf(rootDirectory);
}

juce::String ChamberAssistantService::listFiles(const juce::String& relativePath) const
{
    juce::File folder = rootDirectory;
    if (relativePath.isNotEmpty() && !resolveSafePath(relativePath, folder))
        return "Rejected: path is outside the permitted Office folder.";
    if (!folder.exists() || folder.existsAsFile())
        return "Not a directory: " + relativePath;

    std::vector<juce::File> entries;
    juce::Array<juce::File> found;
    folder.findChildFiles(found, juce::File::findFilesAndDirectories, false);
    for (const auto& entry : found)
        entries.push_back(entry);
    std::sort(entries.begin(), entries.end(),
        [](const juce::File& a, const juce::File& b)
        {
            if (a.isDirectory() != b.isDirectory())
                return a.isDirectory();
            return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
        });

    juce::String output = "Files in " + folder.getRelativePathFrom(rootDirectory) + ":\n";
    constexpr std::size_t maximumEntries = 250;
    const auto count = juce::jmin(static_cast<int>(entries.size()),
                                  static_cast<int>(maximumEntries));
    for (int i = 0; i < count; ++i)
        output << (entries[static_cast<std::size_t>(i)].isDirectory() ? "[DIR] " : "[FILE] ")
               << entries[static_cast<std::size_t>(i)].getFileName() << "\n";
    if (entries.size() > maximumEntries)
        output << "... listing capped at " << static_cast<int>(maximumEntries) << " entries.\n";
    return output;
}

juce::String ChamberAssistantService::readTextFile(const juce::String& relativePath) const
{
    juce::File file;
    if (!resolveSafePath(relativePath, file) || !file.existsAsFile())
        return "Rejected: file does not exist or path is outside the permitted folder.";

    const auto extension = file.getFileExtension().toLowerCase();
    const bool textLike = extension == ".txt" || extension == ".md" || extension == ".csv"
                       || extension == ".json" || extension == ".xml" || extension == ".yaml"
                       || extension == ".yml" || extension == ".log" || extension == ".ini";
    if (!textLike)
        return "Rejected: preview is limited to known text-file extensions.";
    constexpr juce::int64 maximumPreviewBytes = 1024 * 1024;
    if (file.getSize() > maximumPreviewBytes)
        return "Rejected: text preview is limited to 1 MiB.";
    return file.loadFileAsString();
}

juce::String ChamberAssistantService::createTextFile(const juce::String& relativePath,
                                                       const juce::String& contents) const
{
    juce::File file;
    if (!resolveSafePath(relativePath, file))
        return "Rejected: file path is outside the permitted Office folder.";
    const auto extension = file.getFileExtension().toLowerCase();
    const bool textLike = extension == ".txt" || extension == ".md" || extension == ".csv"
                       || extension == ".json" || extension == ".xml" || extension == ".yaml"
                       || extension == ".yml" || extension == ".log" || extension == ".ini";
    if (!textLike)
        return "Rejected: CREATE supports only known text-file extensions.";
    if (contents.getNumBytesAsUTF8() > 1024 * 1024)
        return "Rejected: CREATE content is limited to 1 MiB.";
    if (file.exists())
        return "Rejected: refusing to overwrite an existing file.";
    const auto parent = file.getParentDirectory();
    if ((parent != rootDirectory && !parent.isAChildOf(rootDirectory))
        || !parent.createDirectory().wasOk())
        return "Rejected: could not create a safe parent folder.";
    if (!file.create().wasOk())
        return "Rejected: could not create the file.";
    if (!file.replaceWithText(contents))
    {
        file.deleteFile();
        return "Failed: file write did not complete.";
    }
    return "Created: " + file.getRelativePathFrom(rootDirectory);
}

juce::String ChamberAssistantService::createFolder(const juce::String& relativePath) const
{
    juce::File folder;
    if (!resolveSafePath(relativePath, folder))
        return "Rejected: folder path is outside the permitted Office folder.";
    if (folder.exists())
        return folder.isDirectory() ? "Already exists: " + relativePath
                                    : "Rejected: a file already uses this path.";
    return folder.createDirectory().wasOk() ? "Created folder: " + relativePath
                                            : "Failed: could not create folder.";
}

juce::String ChamberAssistantService::handleCommand(const OfficeMessage& command)
{
    auto request = command.payload.trim();
    // Scoped syntax: BOSS-1|LIST, BOSS-2|CREATE:notes/plan.md|...
    // Each area is confined to its own folder; traversal remains rejected by resolveSafePath.
    const auto scopeSeparator = request.indexOfChar('|');
    if (scopeSeparator > 0)
    {
        const auto scope = request.substring(0, scopeSeparator).trim().toUpperCase();
        const bool validScope = scope == "BOSS-1" || scope == "BOSS-2"
                             || scope == "BOSS-3" || scope == "SHARED";
        if (validScope)
        {
            const auto scopedRequest = request.substring(scopeSeparator + 1).trim();
            const auto areaFolder = rootDirectory.getChildFile(scope);
            const auto historyFile = areaFolder.getChildFile("History").getChildFile("assistant-history.log");
            if (scopedRequest == "HISTORY")
                return historyFile.existsAsFile() ? historyFile.loadFileAsString()
                                                  : "No history recorded for " + scope + ".";
            if (!scopedRequest.startsWith("BACKUP:") && !scopedRequest.startsWith("RESTORE:"))
            {
                if (!historyFile.existsAsFile())
                    historyFile.create();
                historyFile.appendText(juce::Time::getCurrentTime().toISO8601(true)
                    + " | " + scopedRequest + "\n");
            }
            if (scopedRequest.startsWith("BACKUP:") || scopedRequest.startsWith("RESTORE:"))
                return "Rejected: BACKUP and RESTORE are workspace-wide operations; use them without an area scope.";
            if (scopedRequest == "LIST")
                request = "LIST:" + scope;
            else if (scopedRequest.startsWith("LIST:"))
                request = "LIST:" + scope + "/" + scopedRequest.substring(5).trim();
            else if (scopedRequest.startsWith("READ:"))
                request = "READ:" + scope + "/" + scopedRequest.substring(5).trim();
            else if (scopedRequest.startsWith("MKDIR:"))
                request = "MKDIR:" + scope + "/" + scopedRequest.substring(6).trim();
            else if (scopedRequest.startsWith("CREATE:"))
            {
                const auto separator = scopedRequest.indexOfChar('|');
                if (separator < 0)
                    return "Rejected: scoped CREATE syntax is AREA|CREATE:<relative-file>|<text-content>.";
                request = "CREATE:" + scope + "/" + scopedRequest.substring(7, separator).trim()
                    + "|" + scopedRequest.substring(separator + 1);
            }
            else
                return "Rejected: scoped areas support LIST, READ, MKDIR and CREATE.";
        }
    }

    if (request == "LIST")
        return listFiles({});
    if (request.startsWith("LIST:"))
        return listFiles(request.substring(5).trim());
    if (request.startsWith("READ:"))
        return readTextFile(request.substring(5).trim());
    if (request.startsWith("MKDIR:"))
        return createFolder(request.substring(6).trim());
    if (request.startsWith("CREATE:"))
    {
        const auto separator = request.indexOfChar('|');
        if (separator < 0)
            return "Rejected: CREATE syntax is CREATE:<relative-file>|<text-content>.";
        return createTextFile(request.substring(7, separator).trim(),
                              request.substring(separator + 1));
    }
    if (request.startsWith("BACKUP:"))
    {
        const auto destination = juce::File(request.substring(7).trim());
        juce::String report;
        const bool ok = OfficeWorkspaceBackup::create(rootDirectory, destination, report);
        return ok ? "BACKUP succeeded: " + report : "BACKUP failed: " + report;
    }
    if (request.startsWith("RESTORE:"))
    {
        const auto separator = request.indexOfChar('|');
        if (separator < 0)
            return "Rejected: RESTORE syntax is RESTORE:<backup-directory>|<empty-destination>.";
        const auto backup = juce::File(request.substring(8, separator).trim());
        const auto destination = juce::File(request.substring(separator + 1).trim());
        juce::String report;
        const bool ok = OfficeWorkspaceBackup::restore(backup, destination, report);
        return ok ? "RESTORE succeeded: " + report : "RESTORE failed: " + report;
    }
    return "Supported requests: LIST, LIST:<relative-folder>, READ:<relative-text-file>, "
           "MKDIR:<relative-folder>, CREATE:<relative-text-file>|<content>, "
           "BACKUP:<absolute-backup-directory>, RESTORE:<absolute-backup-directory>|<empty-destination>. "
           "Scoped syntax: BOSS-1|LIST, BOSS-2|READ:<file>, BOSS-3|CREATE:<file>|<content>, "
           "SHARED|MKDIR:<folder>, BOSS-1|HISTORY. Each area records requests in History/assistant-history.log. "
           "Existing files are never overwritten.";
}
}
