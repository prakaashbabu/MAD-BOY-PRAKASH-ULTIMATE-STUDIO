#include "ChamberAssistantService.h"
#include <algorithm>
#include <vector>

namespace mbp::office
{
namespace
{
bool isSupportedTextExtension(const juce::String& extension)
{
    const auto ext = extension.toLowerCase();
    return ext == ".txt" || ext == ".md" || ext == ".csv" || ext == ".json"
        || ext == ".xml" || ext == ".yaml" || ext == ".yml" || ext == ".log"
        || ext == ".ini";
}
}

ChamberAssistantService::ChamberAssistantService(OfficeCore& office, juce::File permittedRoot)
    : OfficeWorker(office, MemberId::ChamberAssistant)
{
    setPermittedRoot(permittedRoot);
}

bool ChamberAssistantService::setPermittedRoot(const juce::File& root)
{
    if (!root.isDirectory() && !root.createDirectory())
        return false;
    rootDirectory = root.getFullPathName();

    // Keep the four Office work areas separate. Existing user files are preserved.
    for (const auto* folder : { "BOSS1", "BOSS2", "BOSS3", "Shared" })
        if (!rootDirectory.getChildFile(folder).createDirectory())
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
    if (!isSupportedTextExtension(file.getFileExtension()))
        return "Rejected: preview is limited to known text-file extensions.";
    constexpr juce::int64 maximumPreviewBytes = 1024 * 1024;
    if (file.getSize() > maximumPreviewBytes)
        return "Rejected: text preview is limited to 1 MiB.";
    return file.loadFileAsString();
}

juce::String ChamberAssistantService::createDirectory(const juce::String& relativePath) const
{
    juce::File folder;
    if (!resolveSafePath(relativePath, folder))
        return "Rejected: directory path is outside the permitted Office folder.";
    if (folder.isDirectory())
        return "Directory already exists: " + relativePath;
    return folder.createDirectory().wasOk()
        ? "Directory created: " + relativePath
        : "Failed to create directory: " + relativePath;
}

juce::String ChamberAssistantService::writeTextFile(const juce::String& relativePath,
                                                     const juce::String& contents) const
{
    juce::File file;
    if (!resolveSafePath(relativePath, file))
        return "Rejected: file path is outside the permitted Office folder.";
    if (!isSupportedTextExtension(file.getFileExtension()))
        return "Rejected: writes are limited to .txt, .md, .csv, .json, .xml, .yaml, .yml, .log and .ini.";
    constexpr int maximumWriteCharacters = 1024 * 1024;
    if (contents.length() > maximumWriteCharacters)
        return "Rejected: text write is limited to 1 MiB.";
    if (file.exists())
        return "Rejected: file already exists; existing files are never overwritten.";
    const auto parent = file.getParentDirectory();
    if (!parent.isAChildOf(rootDirectory) || !parent.createDirectory())
        return "Failed to create the destination folder.";
    return file.create().wasOk() && file.replaceWithText(contents)
        ? "File created: " + relativePath
        : "Failed to write file: " + relativePath;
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
    if (request.startsWith("CREATE_DIR:"))
        return createDirectory(request.substring(11).trim());
    if (request.startsWith("WRITE:"))
    {
        const auto body = request.substring(6);
        const int separator = body.indexOfChar('\n');
        if (separator <= 0)
            return "Rejected: WRITE syntax is WRITE:<relative-file> followed by a newline and file contents.";
        return writeTextFile(body.substring(0, separator).trim(), body.substring(separator + 1));
    }
    return "Supported requests: LIST, LIST:<relative-folder>, READ:<relative-text-file>, "
           "CREATE_DIR:<relative-folder>, WRITE:<relative-text-file> followed by newline and contents. "
           "All paths stay inside the configured Office folder; existing files are never overwritten.";
}
}
