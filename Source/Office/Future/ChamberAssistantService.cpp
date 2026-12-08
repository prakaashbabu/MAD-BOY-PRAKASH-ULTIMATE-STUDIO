#include "ChamberAssistantService.h"

namespace mbp::office
{
ChamberAssistantService::ChamberAssistantService(OfficeCore& office, juce::File permittedRoot)
    : OfficeWorker(office, MemberId::ChamberAssistant)
{
    setPermittedRoot(permittedRoot);
}

bool ChamberAssistantService::setPermittedRoot(const juce::File& root)
{
    if (!root.isDirectory())
        return false;
    rootDirectory = root.getFullPathName();
    return true;
}

bool ChamberAssistantService::resolveSafePath(const juce::String& relativePath,
                                               juce::File& result) const
{
    if (rootDirectory == juce::File() || relativePath.isEmpty())
        return false;
    const juce::File supplied(relativePath);
    if (supplied.isAbsolutePath())
        return false;
    juce::StringArray parts;
    parts.addTokens(relativePath.replaceCharacter('\\', '/'), "/", "");
    for (const auto& part : parts)
        if (part == ".." || part == "." || part.isEmpty())
            return false;
    result = rootDirectory.getChildFile(relativePath);
    return result == rootDirectory || result.isAChildOf(rootDirectory);
}

juce::String ChamberAssistantService::listFiles(const juce::String& relativePath) const
{
    juce::File folder = rootDirectory;
    if (relativePath.isNotEmpty() && !resolveSafePath(relativePath, folder))
        return "Rejected: path is outside the permitted Office folder.";
    if (!folder.isDirectory())
        return "Not a directory: " + relativePath;
    juce::String output = "Files in " + folder.getRelativePathFrom(rootDirectory) + ":\n";
    juce::Array<juce::File> entries;
    folder.findChildFiles(entries, juce::File::findFilesAndDirectories, false);
    for (const auto& entry : entries)
        output << (entry.isDirectory() ? "[DIR] " : "[FILE] ")
               << entry.getFileName() << "\n";
    return output;
}

juce::String ChamberAssistantService::readTextFile(const juce::String& relativePath) const
{
    juce::File file;
    if (!resolveSafePath(relativePath, file) || !file.existsAsFile())
        return "Rejected: file does not exist or path is outside the permitted folder.";
    if (file.getSize() > 1024 * 1024)
        return "Rejected: text preview is limited to 1 MiB.";
    juce::String content;
    if (!file.readFileAsString(content))
        return "Could not read file.";
    return content;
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
    return "Supported requests: LIST, LIST:<relative-folder>, READ:<relative-text-file>. "
           "All paths are restricted to the configured Office folder; write/delete operations are not enabled.";
}
}
