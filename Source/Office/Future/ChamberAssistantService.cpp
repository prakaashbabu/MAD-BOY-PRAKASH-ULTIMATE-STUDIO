#include "ChamberAssistantService.h"
#include "OfficeAdvancedServices.h"
#include <algorithm>
#include <vector>

namespace mbp::office
{
namespace
{
juce::File assistantRootSettingsFile()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio")
        .getChildFile("Office").getChildFile("assistant-root.txt");
}
}

ChamberAssistantService::ChamberAssistantService(OfficeCore& office, juce::File permittedRoot)
    : OfficeWorker(office, MemberId::ChamberAssistant)
{
    setPermittedRoot(permittedRoot, false);
}

bool ChamberAssistantService::setPermittedRoot(const juce::File& root, bool persistSelection)
{
    if (root == juce::File())
        return false;
    if (!root.isDirectory() && !root.createDirectory().wasOk())
        return false;

    const auto canonicalRoot = juce::File(root.getFullPathName());
    const juce::StringArray officeAreas {
        "BOSS-1 Composer", "BOSS-2 Intelligent Core", "BOSS-3 R&D",
        "Shared", "Backups"
    };
    for (const auto& area : officeAreas)
        if (!canonicalRoot.getChildFile(area).createDirectory().wasOk()
            && !canonicalRoot.getChildFile(area).isDirectory())
            return false;

    rootDirectory = canonicalRoot;
    if (!persistSelection)
        return true;
    const auto settings = assistantRootSettingsFile();
    if (!settings.getParentDirectory().createDirectory().wasOk()
        && !settings.getParentDirectory().isDirectory())
        return false;
    if (!settings.replaceWithText(rootDirectory.getFullPathName()))
        return false;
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
    if (!folder.isDirectory())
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
    const auto request = command.payload.trim();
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
           "Existing files are never overwritten.";
}
}
