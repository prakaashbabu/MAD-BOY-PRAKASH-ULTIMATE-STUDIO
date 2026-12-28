#include "ChamberAssistantService.h"
#include <algorithm>
#include <vector>
namespace mbp::office
{
namespace
{
bool isSupportedTextExtension(const juce::String& extension)
{
    const auto ext=extension.toLowerCase();
    return ext==".txt"||ext==".md"||ext==".csv"||ext==".json"||ext==".xml"||ext==".yaml"||ext==".yml"||ext==".log"||ext==".ini";
}
}
ChamberAssistantService::ChamberAssistantService(OfficeCore& office, juce::File permittedRoot)
    : OfficeWorker(office, MemberId::ChamberAssistant) { setPermittedRoot(permittedRoot); }
bool ChamberAssistantService::setPermittedRoot(const juce::File& root)
{
    if (root == juce::File() || root.isSymbolicLink()
        || (!root.isDirectory() && !root.createDirectory())) return false;
    const auto canonical=root.getFullPathName();
    if (canonical.isEmpty()) return false;
    // Build and validate the candidate root before changing the active root.
    // A partial folder-creation failure must not strand the service on a broken path.
    const auto candidateRoot = juce::File(canonical);
    for (const auto* folder : { "BOSS1","BOSS2","BOSS3","Shared" })
        if (!candidateRoot.getChildFile(folder).createDirectory()) return false;
    rootDirectory = candidateRoot;
    return true;
}
bool ChamberAssistantService::loadRootFromSettings(const ConfigService& settings)
{
    const auto path=settings.getString("chamber.rootPath").trim();
    const juce::File savedRoot(path);
    return path.isNotEmpty() && savedRoot.isDirectory() && setPermittedRoot(savedRoot);
}
bool ChamberAssistantService::saveRootToSettings(ConfigService& settings) const
{
    if (!rootDirectory.isDirectory()) return false;
    settings.setString("chamber.rootPath",rootDirectory.getFullPathName());
    return true;
}
bool ChamberAssistantService::resolveSafePath(const juce::String& relativePath,juce::File& result) const
{
    if (rootDirectory==juce::File()||relativePath.isEmpty()||juce::File::isAbsolutePath(relativePath)) return false;
    juce::StringArray parts; parts.addTokens(relativePath.replaceCharacter('\\','/'),"/","");
    for(const auto& part:parts) if(part==".."||part=="."||part.isEmpty()) return false;
    // Lexical containment alone is insufficient: an in-root symlink can
    // redirect reads or writes outside the user's selected Chamber folder.
    // Walk every existing component and reject links before using the path.
    auto candidate = rootDirectory;
    for (const auto& part : parts)
    {
        candidate = candidate.getChildFile(part);
        if (candidate.isSymbolicLink())
            return false;
        if (candidate.exists() && !candidate.isAChildOf(rootDirectory))
            return false;
    }
    result = candidate;
    return result.isAChildOf(rootDirectory);
}
bool ChamberAssistantService::importFile(const juce::File& source,const juce::String& relative)
{
    juce::File destination;
    if(!source.existsAsFile()||source.getSize()>64*1024*1024||!resolveSafePath(relative,destination)||destination.exists()) return false;
    if(!destination.getParentDirectory().createDirectory()) return false;
    return source.copyFileTo(destination);
}
bool ChamberAssistantService::exportFile(const juce::String& relative,const juce::File& destination)
{
    juce::File source;
    if(!resolveSafePath(relative,source)||!source.existsAsFile()||source.getSize()>64*1024*1024
        ||destination==juce::File()||destination.exists()) return false;
    if(!destination.getParentDirectory().createDirectory()) return false;
    return source.copyFileTo(destination);
}
juce::String ChamberAssistantService::listFiles(const juce::String& relative) const
{
    juce::File folder=rootDirectory;
    if(relative.isNotEmpty()&&!resolveSafePath(relative,folder)) return "Rejected: path outside permitted Office folder.";
    if(!folder.isDirectory()) return "Not a directory: "+relative;
    juce::Array<juce::File> entries; folder.findChildFiles(entries,juce::File::findFilesAndDirectories,false);
    std::vector<juce::File> sorted; for(const auto& item:entries) sorted.push_back(item);
    std::sort(sorted.begin(),sorted.end(),[](const juce::File&a,const juce::File&b){if(a.isDirectory()!=b.isDirectory())return a.isDirectory();return a.getFileName().compareIgnoreCase(b.getFileName())<0;});
    juce::String output="Files in "+folder.getRelativePathFrom(rootDirectory)+":\n";
    const int count=juce::jmin(250,static_cast<int>(sorted.size()));
    for(int i=0;i<count;++i) output<<(sorted[(size_t)i].isDirectory()?"[DIR] ":"[FILE] ")<<sorted[(size_t)i].getFileName()<<"\n";
    return output;
}
juce::String ChamberAssistantService::readTextFile(const juce::String& relative) const
{
    juce::File file;
    if(!resolveSafePath(relative,file)||!file.existsAsFile()) return "Rejected: file does not exist or path is outside the permitted folder.";
    if(!isSupportedTextExtension(file.getFileExtension())||file.getSize()>1024*1024) return "Rejected: text preview supports known text formats up to 1 MiB.";
    return file.loadFileAsString();
}
juce::String ChamberAssistantService::createDirectory(const juce::String& relative) const
{
    juce::File folder; if(!resolveSafePath(relative,folder)) return "Rejected: directory path is outside the permitted Office folder.";
    if(folder.isDirectory()) return "Directory already exists: "+relative;
    return folder.createDirectory().wasOk()?"Directory created: "+relative:"Failed to create directory: "+relative;
}
juce::String ChamberAssistantService::writeTextFile(const juce::String& relative,const juce::String& contents) const
{
    juce::File file;
    if(!resolveSafePath(relative,file)||!isSupportedTextExtension(file.getFileExtension())||contents.length()>1024*1024||file.exists())
        return "Rejected: unsafe path, unsupported extension, oversized content or existing destination; existing files are never overwritten.";
    if(!file.getParentDirectory().createDirectory()) return "Failed to create destination folder.";
    return file.replaceWithText(contents)?"File created: "+relative:"Failed to write file: "+relative;
}
juce::String ChamberAssistantService::handleCommand(const OfficeMessage& command)
{
    const auto request=command.payload.trim();
    if(request=="LIST") return listFiles({});
    if(request.startsWith("LIST:")) return listFiles(request.substring(5).trim());
    if(request.startsWith("READ:")) return readTextFile(request.substring(5).trim());
    if(request.startsWith("CREATE_DIR:")) return createDirectory(request.substring(11).trim());
    if(request.startsWith("WRITE:")) { const auto body=request.substring(6); const int split=body.indexOfChar('\n'); if(split<=0)return "Rejected: WRITE:<relative-file> followed by newline and contents."; return writeTextFile(body.substring(0,split).trim(),body.substring(split+1)); }
    return "Supported: LIST, LIST:<folder>, READ:<text-file>, CREATE_DIR:<folder>, WRITE:<file> plus newline/content. Root is settings-backed; imports/exports use explicit safe paths.";
}
}
