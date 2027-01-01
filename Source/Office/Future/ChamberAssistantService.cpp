#include "ChamberAssistantService.h"
#include "OfficeAdvancedServices.h"
#include <algorithm>
#include <vector>
#include <utility>
#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace
{
bool writeNewFileExclusive(const juce::File& file, const juce::String& contents)
{
    const auto utf8 = contents.toUTF8();
    const auto* data = utf8.getAddress();
#if JUCE_WINDOWS
    const auto byteCount = static_cast<DWORD>(utf8.sizeInBytes() - 1);
    const auto handle = CreateFileW(file.getFullPathName().toWideCharPointer(), GENERIC_WRITE,
        0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool ok = (byteCount == 0 || (WriteFile(handle, data, byteCount, &written, nullptr)
        && written == byteCount));
    const bool closed = CloseHandle(handle) != 0;
    if (!ok || !closed)
        file.deleteFile();
    return ok && closed;
#else
    const auto handle = ::open(file.getFullPathName().toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (handle < 0)
        return false;
    std::size_t offset = 0;
    const auto total = static_cast<std::size_t>(utf8.sizeInBytes() - 1);
    while (offset < total)
    {
        const auto written = ::write(handle, data + offset, total - offset);
        if (written <= 0)
        {
            ::close(handle);
            ::unlink(file.getFullPathName().toRawUTF8());
            return false;
        }
        offset += static_cast<std::size_t>(written);
    }
    const bool ok = ::close(handle) == 0;
    if (!ok)
        ::unlink(file.getFullPathName().toRawUTF8());
    return ok;
#endif
}
}

namespace mbp::office
{
ChamberAssistantService::ChamberAssistantService(OfficeCore& office, juce::File permittedRoot)
    : OfficeWorker(office, MemberId::ChamberAssistant),
      rootDirectory(permittedRoot)
{
    // Deliberately no filesystem access here. The host must initialize the
    // selected workspace explicitly after construction.
}

bool ChamberAssistantService::initializeWorkspace(const juce::File& root)
{
    workspaceInitialized = false;
    // A workspace root must be an existing, real directory. Reject a symlink
    // root before creating managed folders in a location the user did not select.
    if (root == juce::File() || !root.isDirectory() || root.isSymbolicLink())
        return false;

    const auto normalizedRoot = root.getFullPathName();
    const juce::String areas[] { "BOSS-1", "BOSS-2", "BOSS-3", "Shared" };
    for (const auto& area : areas)
    {
        const auto areaFolder = juce::File(normalizedRoot).getChildFile(area);
        // Managed directories may pre-exist. Never follow a link supplied by
        // the workspace contents while preparing Office-owned storage.
        if (areaFolder.isSymbolicLink() || !areaFolder.createDirectory().wasOk()
            || !areaFolder.isDirectory() || areaFolder.isSymbolicLink())
            return false;

        const auto historyFolder = areaFolder.getChildFile("History");
        if (historyFolder.isSymbolicLink() || !historyFolder.createDirectory().wasOk()
            || !historyFolder.isDirectory() || historyFolder.isSymbolicLink())
            return false;
    }
    rootDirectory = normalizedRoot;
    workspaceInitialized = true;
    return true;
}

bool ChamberAssistantService::loadRootFromSettings(const ConfigService& settings)
{
    const auto path = settings.getString("chamber.rootPath").trim();
    return path.isNotEmpty() && initializeWorkspace(juce::File(path));
}

bool ChamberAssistantService::saveRootToSettings(ConfigService& settings) const
{
    if (!workspaceInitialized || !rootDirectory.isDirectory())
        return false;
    settings.setString("chamber.rootPath", rootDirectory.getFullPathName());
    return true;
}

bool ChamberAssistantService::importFile(const juce::File& source, const juce::String& relativePath)
{
    juce::File destination;
    if (!source.existsAsFile() || source.getSize() > maximumTransferBytes
        || !resolveSafePath(relativePath, destination) || destination.exists())
        return false;
    if (!destination.getParentDirectory().createDirectory())
        return false;
    return source.copyFileTo(destination);
}

bool ChamberAssistantService::exportFile(const juce::String& relativePath, const juce::File& destination)
{
    juce::File source;
    if (!resolveSafePath(relativePath, source) || !source.existsAsFile()
        || source.getSize() > maximumTransferBytes || destination == juce::File()
        || destination.exists())
        return false;
    if (!destination.getParentDirectory().createDirectory())
        return false;
    return source.copyFileTo(destination);
}

bool ChamberAssistantService::resolveSafePath(const juce::String& relativePath,
                                               juce::File& result) const
{
    if (!workspaceInitialized || rootDirectory == juce::File()
        || !rootDirectory.isDirectory() || rootDirectory.isSymbolicLink()
        || relativePath.isEmpty() || juce::File::isAbsolutePath(relativePath))
        return false;

    juce::StringArray parts;
    parts.addTokens(relativePath.replaceCharacter('\\', '/'), "/", "");
    juce::File candidate = rootDirectory;
    for (const auto& part : parts)
    {
        if (part == ".." || part == "." || part.isEmpty())
            return false;

        candidate = candidate.getChildFile(part);
        // Lexical containment alone is insufficient: an in-workspace symlink
        // can redirect reads or writes into an arbitrary external directory.
        if (candidate.isSymbolicLink())
            return false;
    }

    result = candidate;
    return result.isAChildOf(rootDirectory);
}

juce::String ChamberAssistantService::listFiles(const juce::String& relativePath) const
{
    juce::File folder = rootDirectory;
    if (relativePath.isNotEmpty() && !resolveSafePath(relativePath, folder))
        return "Rejected: path is outside the permitted Office folder.";
    // findChildFiles safely yields an empty result for an unavailable folder.
    std::vector<juce::File> entries;
    juce::Array<juce::File> found;
    folder.findChildFiles(found, juce::File::findFilesAndDirectories, false);
    for (const auto& entry : found)
        entries.push_back(entry);
    std::sort(entries.begin(), entries.end(),
        [](const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
        });

    juce::String output = "Files in " + folder.getRelativePathFrom(rootDirectory) + ":\n";
    constexpr std::size_t maximumEntries = 250;
    const auto count = juce::jmin(static_cast<int>(entries.size()),
                                  static_cast<int>(maximumEntries));
    for (int i = 0; i < count; ++i)
        output << "[ITEM] " << entries[static_cast<std::size_t>(i)].getFileName() << "\n";
    if (entries.size() > maximumEntries)
        output << "... listing capped at " << static_cast<int>(maximumEntries) << " entries.\n";
    return output;
}

juce::String ChamberAssistantService::readTextFile(const juce::String& relativePath) const
{
    juce::File file;
    if (!resolveSafePath(relativePath, file))
        return "Rejected: file path is outside the permitted folder.";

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
    const auto parent = file.getParentDirectory();
    if ((parent != rootDirectory && !parent.isAChildOf(rootDirectory))
        || !parent.createDirectory().wasOk())
        return "Rejected: could not create a safe parent folder.";
    // Reserve and write in one OS-level exclusive-create operation. Unlike
    // JUCE File::create(), CREATE_NEW/O_EXCL fails when the path already exists.
    if (!writeNewFileExclusive(file, contents))
        return "Rejected: refusing to overwrite an existing file or create the requested file.";
    return "Created: " + file.getRelativePathFrom(rootDirectory);
}

juce::String ChamberAssistantService::createAutoNamedTextFile(const juce::String& relativeFolder,
    const juce::String& requestedBaseName, const juce::String& requestedExtension,
    const juce::String& contents) const
{
    juce::File folder = rootDirectory;
    if (relativeFolder.isNotEmpty() && !resolveSafePath(relativeFolder, folder))
        return "Rejected: auto-name folder is outside the permitted Office folder.";
    if (!folder.createDirectory().wasOk() || !folder.isDirectory())
        return "Failed: could not create the requested auto-name folder.";

    auto extension = requestedExtension.trim().toLowerCase();
    if (extension.startsWithChar('.'))
        extension = extension.substring(1);
    const juce::StringArray allowedExtensions { "txt", "md", "csv", "json", "xml", "yaml", "yml", "log", "ini" };
    if (!allowedExtensions.contains(extension))
        return "Rejected: CREATE_AUTO supports only known text-file extensions.";
    if (contents.getNumBytesAsUTF8() > 1024 * 1024)
        return "Rejected: CREATE_AUTO content is limited to 1 MiB.";

    auto stem = requestedBaseName.trim().retainCharacters(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
    while (stem.startsWithChar('-') || stem.startsWithChar('_'))
        stem = stem.substring(1);
    if (stem.isEmpty())
        stem = "office-note";
    stem = stem.substring(0, juce::jmin(48, stem.length()));

    const auto timestamp = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S");
    // Exclusive creation plus a numeric suffix prevents overwrites even when
    // several workers request the same name during the same second.
    for (int suffix = 1; suffix <= 999; ++suffix)
    {
        const auto fileName = stem + "_" + timestamp + "_" + juce::String(suffix).paddedLeft('0', 3)
                            + "." + extension;
        const auto relativePath = relativeFolder.isEmpty() ? fileName : relativeFolder + "/" + fileName;
        juce::File file;
        if (!resolveSafePath(relativePath, file))
            return "Rejected: generated file path is outside the permitted Office folder.";
        if (!writeNewFileExclusive(file, contents))
            continue;
        return "Created: " + file.getRelativePathFrom(rootDirectory);
    }
    return "Failed: could not reserve a unique auto-generated filename.";
}

juce::String ChamberAssistantService::createFolder(const juce::String& relativePath) const
{
    juce::File folder;
    if (!resolveSafePath(relativePath, folder))
        return "Rejected: folder path is outside the permitted Office folder.";
    return folder.createDirectory().wasOk() ? "Created folder: " + relativePath
                                            : "Failed: could not create folder (or a file blocks this path).";
}

juce::String ChamberAssistantService::handleCommand(const OfficeMessage& command)
{
    if (!workspaceInitialized)
        return "Unavailable: select and initialize an Office workspace before using Chamber Assistant.";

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
            juce::File historyFile;
            if (!resolveSafePath(scope + "/History/assistant-history.log", historyFile))
                return "Rejected: the scoped audit-history path is not a safe workspace file.";
            if (scopedRequest == "HISTORY")
                return historyFile.loadFileAsString();
            if (!scopedRequest.startsWith("BACKUP:") && !scopedRequest.startsWith("RESTORE:"))
            {
                if (!historyFile.appendText(juce::Time::getCurrentTime().toISO8601(true)
                    + " | " + scopedRequest + "\n"))
                    return "Rejected: could not append to the scoped audit history.";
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
            else if (scopedRequest.startsWith("CREATE_AUTO:"))
            {
                const auto first = scopedRequest.indexOfChar('|');
                const auto second = first < 0 ? -1 : scopedRequest.indexOfChar('|', first + 1);
                const auto third = second < 0 ? -1 : scopedRequest.indexOfChar('|', second + 1);
                if (first < 0 || second < 0 || third < 0)
                    return "Rejected: scoped CREATE_AUTO syntax is AREA|CREATE_AUTO:<folder>|<base>|<extension>|<content>.";
                request = "CREATE_AUTO:" + scope + "/" + scopedRequest.substring(12, first).trim()
                    + "|" + scopedRequest.substring(first + 1, second)
                    + "|" + scopedRequest.substring(second + 1, third)
                    + "|" + scopedRequest.substring(third + 1);
            }
            else if (scopedRequest.startsWith("BATCH_CREATE:"))
            {
                const auto separator = scopedRequest.indexOfChar('|');
                if (separator < 0)
                    return "Rejected: scoped BATCH_CREATE syntax is AREA|BATCH_CREATE:<folder>|<json-array>.";
                request = "BATCH_CREATE:" + scope + "/" + scopedRequest.substring(13, separator).trim()
                    + "|" + scopedRequest.substring(separator + 1);
            }
            else if (scopedRequest.startsWith("CREATE:"))
            {
                const auto separator = scopedRequest.indexOfChar('|');
                if (separator < 0)
                    return "Rejected: scoped CREATE syntax is AREA|CREATE:<relative-file>|<text-content>.";
                request = "CREATE:" + scope + "/" + scopedRequest.substring(7, separator).trim()
                    + "|" + scopedRequest.substring(separator + 1);
            }
            else
                return "Rejected: scoped areas support LIST, READ, MKDIR, CREATE, CREATE_AUTO and BATCH_CREATE.";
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
    if (request.startsWith("BATCH_CREATE:"))
    {
        const auto batch = request.substring(13);
        const auto separator = batch.indexOfChar('|');
        if (separator < 0)
            return "Rejected: BATCH_CREATE syntax is BATCH_CREATE:<relative-folder>|<json-array>.";
        const auto relativeFolder = batch.substring(0, separator).trim();
        juce::File folder = rootDirectory;
        if (relativeFolder.isNotEmpty() && !resolveSafePath(relativeFolder, folder))
            return "Rejected: batch folder is outside the permitted Office workspace.";

        const auto batchJson = batch.substring(separator + 1);
        if (batchJson.getNumBytesAsUTF8() > 11 * 1024 * 1024)
            return "Rejected: BATCH_CREATE JSON is limited to 11 MiB.";
        const auto parsed = juce::JSON::parse(batchJson);
        const auto* items = parsed.getArray();
        if (items == nullptr || items->isEmpty() || items->size() > 50)
            return "Rejected: BATCH_CREATE requires a JSON array containing 1 to 50 file records.";

        struct BatchItem { juce::String name, extension, contents; };
        std::vector<BatchItem> validated;
        juce::int64 totalBytes = 0;
        const juce::StringArray allowedExtensions { "txt", "md", "csv", "json", "xml", "yaml", "yml", "log", "ini" };
        for (const auto& item : *items)
        {
            auto* object = item.getDynamicObject();
            if (object == nullptr)
                return "Rejected: every batch record must be a JSON object.";
            BatchItem record;
            record.name = object->getProperty("name").toString();
            record.extension = object->getProperty("extension").toString().trim().trimCharactersAtStart(".").toLowerCase();
            record.contents = object->getProperty("content").toString();
            if (record.name.trim().isEmpty() || !allowedExtensions.contains(record.extension)
                || record.contents.getNumBytesAsUTF8() > 1024 * 1024)
                return "Rejected: each batch record needs a name, a supported text extension and content up to 1 MiB.";
            totalBytes += record.contents.getNumBytesAsUTF8();
            if (totalBytes > 10 * 1024 * 1024)
                return "Rejected: total BATCH_CREATE content is limited to 10 MiB.";
            validated.push_back(std::move(record));
        }

        if (!folder.createDirectory().wasOk() && !folder.isDirectory())
            return "Failed: could not create the batch destination folder.";
        juce::String output;
        int created = 0;
        for (const auto& record : validated)
        {
            const auto result = createAutoNamedTextFile(relativeFolder, record.name,
                                                        record.extension, record.contents);
            if (!result.startsWith("Created:"))
                return "Batch partially completed: " + juce::String(created)
                    + " files created before failure.\n" + output
                    + juce::String(output.isNotEmpty() ? "\n" : "") + result;
            ++created;
            if (output.isNotEmpty())
                output << "\n";
            output << result;
        }
        return "Batch created " + juce::String(created) + " files:\n" + output;
    }
    if (request.startsWith("CREATE_AUTO:"))
    {
        const auto autoName = request.substring(12);
        const auto first = autoName.indexOfChar('|');
        const auto second = first < 0 ? -1 : autoName.indexOfChar('|', first + 1);
        const auto third = second < 0 ? -1 : autoName.indexOfChar('|', second + 1);
        if (first < 0 || second < 0 || third < 0)
            return "Rejected: CREATE_AUTO syntax is CREATE_AUTO:<relative-folder>|<base-name>|<extension>|<content>.";
        return createAutoNamedTextFile(autoName.substring(0, first).trim(),
            autoName.substring(first + 1, second), autoName.substring(second + 1, third),
            autoName.substring(third + 1));
    }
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
           "CREATE_AUTO:<folder>|<base-name>|<extension>|<content>, "
           "BACKUP:<absolute-backup-directory>, RESTORE:<absolute-backup-directory>|<empty-destination>. "
           "Scoped syntax: BOSS-1|LIST, BOSS-2|READ:<file>, BOSS-3|CREATE:<file>|<content>, "
           "SHARED|MKDIR:<folder>, BOSS-1|CREATE_AUTO:<folder>|<base>|<extension>|<content>, BOSS-1|HISTORY. Each area records requests in History/assistant-history.log. "
           "Existing files are never overwritten.";
}
}