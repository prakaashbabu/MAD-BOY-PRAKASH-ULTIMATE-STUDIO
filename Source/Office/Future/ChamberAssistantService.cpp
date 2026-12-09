#include "ChamberAssistantService.h"
namespace mbp::office {
ChamberAssistantService::ChamberAssistantService(OfficeCore& office,juce::File root):OfficeWorker(office,MemberId::ChamberAssistant){setPermittedRoot(root);}
bool ChamberAssistantService::setPermittedRoot(const juce::File& root){if(!root.isDirectory())return false;rootDirectory=root.getFullPathName();return true;}
bool ChamberAssistantService::resolveSafePath(const juce::String& relativePath,juce::File& result) const {
 if(rootDirectory==juce::File()||relativePath.isEmpty()||juce::File::isAbsolutePath(relativePath))return false;
 juce::StringArray parts; parts.addTokens(relativePath.replaceCharacter('\\','/'),"/","");
 for(const auto& part:parts)if(part==".."||part=="."||part.isEmpty())return false;
 result=rootDirectory.getChildFile(relativePath); return result.isAChildOf(rootDirectory);
}
juce::String ChamberAssistantService::listFiles(const juce::String& relativePath) const {
 juce::File folder=rootDirectory;
 if(relativePath.isNotEmpty()&&!resolveSafePath(relativePath,folder))return "Rejected: path is outside the permitted Office folder.";
 if(!folder.isDirectory())return "Not a directory: "+relativePath;
 juce::String out="Files in "+folder.getRelativePathFrom(rootDirectory)+":\n";
 juce::Array<juce::File> entries; folder.findChildFiles(entries,juce::File::findFilesAndDirectories,false);
 for(const auto& e:entries)out<<(e.isDirectory()?"[DIR] ":"[FILE] ")<<e.getFileName()<<"\n";
 if(entries.isEmpty())out<<"(empty)\n"; return out;
}
juce::String ChamberAssistantService::readTextFile(const juce::String& relativePath) const {
 juce::File file;
 if(!resolveSafePath(relativePath,file)||!file.existsAsFile())return "Rejected: file does not exist or path is outside the permitted folder.";
 if(file.getSize()>1024*1024)return "Rejected: text preview is limited to 1 MiB.";
 return file.loadFileAsString();
}
juce::String ChamberAssistantService::handleCommand(const OfficeMessage& c) {
 const auto request=c.payload.trim();
 if(request=="HELP")return "Commands: HELP | STATUS | LIST | LIST:<relative-folder> | READ:<relative-text-file>. Read-only; paths confined to configured Office folder; preview limit 1 MiB.";
 if(request=="STATUS")return rootDirectory.isDirectory()?"Chamber Assistant ready. Permitted root: "+rootDirectory.getFullPathName():"Chamber Assistant not configured.";
 if(request=="LIST")return listFiles({});
 if(request.startsWith("LIST:"))return listFiles(request.substring(5).trim());
 if(request.startsWith("READ:"))return readTextFile(request.substring(5).trim());
 return "Unknown command. Send HELP for supported read-only commands.";
}
}
