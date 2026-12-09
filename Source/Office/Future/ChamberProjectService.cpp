#include "ChamberProjectService.h"
namespace mbp::office {
namespace {
juce::String extensionWithoutDot(const juce::File& file) {
    const auto extension = file.getFileExtension();
    return extension.startsWithChar('.') ? extension.substring(1) : extension;
}
}
ChamberProjectService::ChamberProjectService(juce::File r){if(r.isDirectory())permittedRoot=r.getFullPathName();}
bool ChamberProjectService::isReady() const noexcept{return permittedRoot.isDirectory();}
bool ChamberProjectService::resolve(const juce::String& p,juce::File& out) const{
 if(!isReady()||p.trim().isEmpty()||juce::File::isAbsolutePath(p)||p.containsChar('\\'))return false;
 juce::StringArray parts;parts.addTokens(p,"/","");
 for(const auto& x:parts)if(x.isEmpty()||x=="."||x=="..")return false;
 out=permittedRoot.getChildFile(p);return out.isAChildOf(permittedRoot);
}
bool ChamberProjectService::allowed(const juce::String& ext){
 static const juce::StringArray a{"txt","md","csv","json","xml","yaml","yml","log","ini"};
 return a.contains(ext.toLowerCase());
}
juce::String ChamberProjectService::list(const juce::String& p) const{
 juce::File d=permittedRoot;if(p.isNotEmpty()&&!resolve(p,d))return "Rejected: unsafe folder path.";
 if(!d.isDirectory())return "Not a directory.";juce::Array<juce::File> a;d.findChildFiles(a,juce::File::findFilesAndDirectories,false);a.sort();
 juce::String s="PROJECT FILES\n";int n=juce::jmin(250,a.size());
 for(int i=0;i<n;++i)s<<(a.getReference(i).isDirectory()?"[DIR] ":"[FILE] ")<<a.getReference(i).getFileName()<<"\n";
 if(a.isEmpty())s<<"(empty)\n";if(a.size()>n)s<<"Listing capped at 250 entries.\n";return s;
}
juce::String ChamberProjectService::read(const juce::String& p) const{
 juce::File f;if(!resolve(p,f)||!f.existsAsFile()||!allowed(extensionWithoutDot(f)))return "Rejected: only existing allow-listed text files can be read.";
 if(f.getSize()>1024*1024)return "Rejected: 1 MiB read limit.";return f.loadFileAsString();
}
bool ChamberProjectService::create(const juce::String& p,const juce::String& text,juce::String* error) const{
 auto fail=[error](const juce::String& e){if(error)*error=e;return false;};juce::File f;
 if(!resolve(p,f))return fail("Rejected: unsafe relative path.");
 if(!allowed(f.getFileExtension().trimCharactersLeading(".")))return fail("Rejected: extension is not allow-listed.");
 if(text.getNumBytesAsUTF8()>1024*1024)return fail("Rejected: 1 MiB create limit.");
 if(f.exists())return fail("Rejected: CREATE never overwrites existing files.");
 auto d=f.getParentDirectory();if(!d.exists()&&!d.createDirectory().wasOk())return fail("Could not create subfolder.");
 if(!f.create().wasOk()||!f.replaceWithText(text))return fail("File creation failed.");
 if(error)error->clear();return true;
}
}