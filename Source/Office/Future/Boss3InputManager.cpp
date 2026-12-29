#include "Boss3InputManager.h"
#include <juce_cryptography/juce_cryptography.h>
#include <memory>
namespace mbp::office {
namespace {
bool isLowerHexDigest(const juce::String& value) {
 if (value.length() != 64) return false;
 return value.retainCharacters("0123456789abcdef") == value;
}
juce::String safeStem(juce::String name) {
 const int dot=name.lastIndexOfChar('.');
 name=name.substring(0,dot>0?dot:name.length());
 name=name.retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
 return name.isEmpty()?"material":name.substring(0,48);
}
bool writeSegment(const juce::File& source,const juce::File& destination,juce::int64 offset,juce::int64 count,juce::String& error) {
 juce::FileInputStream input(source);
 if(!input.openedOk()||!input.setPosition(offset)){error="Could not seek to the requested source segment.";return false;}
 std::unique_ptr<juce::FileOutputStream> output(destination.createOutputStream());
 if(!output||!output->openedOk()){error="Could not create a staged segment file.";return false;}
 constexpr int bufferBytes=256*1024; juce::HeapBlock<char> buffer(bufferBytes); juce::int64 remaining=count;
 while(remaining>0) {
  const int request=(int)juce::jmin<juce::int64>(remaining,bufferBytes);
  const int received=input.read(buffer.getData(),request);
  if(received<=0||!output->write(buffer.getData(),(size_t)received)){
   error="Streaming intake stopped before the segment was completely written.";output->flush();destination.deleteFile();return false;
  }
  remaining-=received;
 }
 output->flush();
 if(!output->getStatus().wasOk()||destination.getSize()!=count){error="A staged segment failed its size or write-status check.";destination.deleteFile();return false;}
 return true;
}
}
Boss3InputManager::Boss3InputManager(juce::File stagingRoot):root(std::move(stagingRoot)){}
void Boss3InputManager::setStagingRoot(juce::File stagingRoot) { root = std::move(stagingRoot); }
bool Boss3InputManager::initialise(juce::String& error) {
 if(root==juce::File()||(!root.exists()&&!root.createDirectory().wasOk())||!root.isDirectory()){error="BOSS-3 staging directory could not be created.";return false;}
 return true;
}
juce::String Boss3InputManager::inspectStagingRecovery() const {
 auto* report = new juce::DynamicObject();
 report->setProperty("readOnly", true); report->setProperty("automaticDeletion", false);
 juce::Array<juce::var> entries; int complete=0, incomplete=0, invalid=0, needsReview=0;
 if (!root.isDirectory()) { report->setProperty("rootAvailable",false); report->setProperty("completeCount",0); report->setProperty("incompleteCount",0); report->setProperty("invalidCount",0); report->setProperty("needsReviewCount",0); report->setProperty("entries",entries); return juce::JSON::toString(juce::var(report),true); }
 report->setProperty("rootAvailable",true); juce::Array<juce::File> folders; root.findChildFiles(folders,juce::File::findDirectories,false);
 for (const auto& folder : folders) {
  const auto manifest=folder.getChildFile("input-manifest.json"); const auto temp=folder.getChildFile("input-manifest.json.tmp");
  juce::String state="incomplete", reason="Final manifest is missing; staging was not committed.";
  juce::StringArray expectedSegmentFiles, unexpectedSegmentFiles, unexpectedFiles, unexpectedDirectories;
  if (manifest.existsAsFile()) {
   const auto manifestBytes = manifest.getSize();
   const auto parsed = (manifestBytes > 0 && manifestBytes <= 1024 * 1024)
       ? juce::JSON::parse(manifest.loadFileAsString()) : juce::var();
   auto* object = parsed.getDynamicObject();
   const int schema=object!=nullptr?(int)object->getProperty("schemaVersion"):0;
   const auto inputId=object!=nullptr?object->getProperty("inputId").toString():juce::String();
   const auto sourceHash=object!=nullptr?object->getProperty("sha256").toString():juce::String();
   bool valid=object!=nullptr && (schema==1 || schema==2) && inputId.length()==32 && inputId.retainCharacters("0123456789abcdef")==inputId && folder.getFileName().startsWith(inputId+"_") && isLowerHexDigest(sourceHash);
   const auto segments=object!=nullptr?object->getProperty("segments"):juce::var(); auto* array=segments.getArray(); valid=valid && array!=nullptr && !array->isEmpty();
   const auto sourceBytes=object!=nullptr?(juce::int64)object->getProperty("byteSize"):0;
   const auto windowBytes=object!=nullptr?(juce::int64)object->getProperty("segmentBytes"):0;
   const auto overlapBytes=object!=nullptr?(juce::int64)object->getProperty("overlapBytes"):0;
   const auto stride=windowBytes-overlapBytes;
   const auto recordedMaximum=object!=nullptr?(juce::int64)object->getProperty("maximumInputBytes"):0;
   valid=valid && sourceBytes>0 && sourceBytes<=Boss3InputManager::maximumInputBytes
       && recordedMaximum==Boss3InputManager::maximumInputBytes
       && windowBytes==Boss3InputManager::segmentBytes
       && overlapBytes==Boss3InputManager::overlapBytes
       && stride>0;
   const auto expectedCount=valid?(sourceBytes<=windowBytes?1:1+(sourceBytes-windowBytes+stride-1)/stride):0;
   valid=valid && array!=nullptr && (juce::int64)array->size()==expectedCount;
   if(valid) for(int i=0;i<array->size();++i) {
    auto* segment=(*array)[i].getDynamicObject(); if(segment==nullptr){valid=false;break;}
    const auto name=segment->getProperty("file").toString();
    const auto expectedName="segment_"+juce::String(i+1).paddedLeft('0',4)+".bin";
    expectedSegmentFiles.add(expectedName);
    const auto file=folder.getChildFile(name);
    const auto bytes=(juce::int64)segment->getProperty("byteCount");
    const auto offset=(juce::int64)segment->getProperty("sourceOffset");
    const auto index=(int)segment->getProperty("index");
    const auto expectedOffset=(juce::int64)i*stride;
    const auto expectedBytes=juce::jmin(windowBytes,sourceBytes-expectedOffset);
    if(index!=i || offset!=expectedOffset || bytes!=expectedBytes || name!=expectedName || juce::File(name).getFileName()!=name || !file.existsAsFile() || file.getSize()!=bytes){valid=false;break;}
    if(schema>=2){const auto expectedHash=segment->getProperty("sha256").toString();if(!isLowerHexDigest(expectedHash) || juce::SHA256(file).toHexString()!=expectedHash){valid=false;break;}}
   }
   juce::Array<juce::File> stagedFiles, nestedFolders;
   folder.findChildFiles(stagedFiles,juce::File::findFiles,false);
   folder.findChildFiles(nestedFolders,juce::File::findDirectories,false);
   for(const auto& stagedFile:stagedFiles) {
    const auto stagedName=stagedFile.getFileName();
    const bool knownManifest=stagedName=="input-manifest.json";
    const bool knownSegment=expectedSegmentFiles.contains(stagedName);
    if(stagedName.startsWith("segment_") && stagedName.endsWith(".bin") && !knownSegment)
     unexpectedSegmentFiles.add(stagedName);
    else if(!knownManifest && !knownSegment)
     unexpectedFiles.add(stagedName);
   }
   for(const auto& nestedFolder:nestedFolders) unexpectedDirectories.add(nestedFolder.getFileName());
   if(!unexpectedSegmentFiles.isEmpty() || !unexpectedFiles.isEmpty() || !unexpectedDirectories.isEmpty()) valid=false;
   if(valid && schema==1){state="legacy-needs-review";reason="Legacy manifest has no per-segment hashes; content cannot be verified.";++needsReview;}
   else if(valid){state="complete-content-verified";reason="Manifest and every staged segment size and SHA-256 match.";++complete;}
   else {state="invalid";reason="Manifest schema, segment size or segment SHA-256 verification failed.";++invalid;}
  } else { ++incomplete; if(temp.existsAsFile()) reason="Temporary manifest exists but final commit marker is missing."; }
  auto* entry=new juce::DynamicObject(); entry->setProperty("folder",folder.getFileName()); entry->setProperty("state",state); entry->setProperty("reason",reason);
  juce::Array<juce::var> unexpectedSegmentNames, unexpectedFileNames, unexpectedDirectoryNames;
  for(const auto& unexpectedName:unexpectedSegmentFiles) unexpectedSegmentNames.add(unexpectedName);
  for(const auto& unexpectedName:unexpectedFiles) unexpectedFileNames.add(unexpectedName);
  for(const auto& unexpectedName:unexpectedDirectories) unexpectedDirectoryNames.add(unexpectedName);
  entry->setProperty("unexpectedSegmentFiles",unexpectedSegmentNames);
  entry->setProperty("unexpectedSegmentFileCount",unexpectedSegmentFiles.size());
  entry->setProperty("unexpectedFiles",unexpectedFileNames);
  entry->setProperty("unexpectedFileCount",unexpectedFiles.size());
  entry->setProperty("unexpectedDirectories",unexpectedDirectoryNames);
  entry->setProperty("unexpectedDirectoryCount",unexpectedDirectories.size());
  entries.add(juce::var(entry));
 }
 report->setProperty("completeCount",complete); report->setProperty("incompleteCount",incomplete); report->setProperty("invalidCount",invalid); report->setProperty("needsReviewCount",needsReview); report->setProperty("entries",entries);
 return juce::JSON::toString(juce::var(report),true);
}
bool Boss3InputManager::loadStagedDescriptor(const juce::String& rawInputId,
    Boss3InputDescriptor& descriptor, juce::String& error) const
{
 error.clear();
 const auto inputId = rawInputId.trim().toLowerCase();
 if (inputId.length() != 32 || inputId.retainCharacters("0123456789abcdef") != inputId)
 { error = "Staged input ID must be a 32-character hexadecimal identifier."; return false; }
 if (!root.isDirectory())
 { error = "BOSS-3 staging directory is unavailable."; return false; }

 juce::Array<juce::File> folders;
 root.findChildFiles(folders, juce::File::findDirectories, false);
 juce::File folder;
 for (const auto& candidate : folders)
 {
  if (candidate.getFileName().startsWith(inputId + "_"))
  {
   if (folder != juce::File())
   { error = "More than one staging folder matches this input ID."; return false; }
   folder = candidate;
  }
 }
 if (folder == juce::File())
 { error = "No staged input matches the requested ID."; return false; }

 const auto manifestFile = folder.getChildFile("input-manifest.json");
 if (!manifestFile.existsAsFile() || manifestFile.getSize() <= 0 || manifestFile.getSize() > 1024 * 1024)
 { error = "Staged input manifest is missing or exceeds the 1 MiB safety limit."; return false; }
 const auto parsed = juce::JSON::parse(manifestFile.loadFileAsString());
 auto* object = parsed.getDynamicObject();
 if (object == nullptr || static_cast<int>(object->getProperty("schemaVersion")) != 2
     || object->getProperty("inputId").toString() != inputId)
 { error = "Staged input manifest is invalid or uses an unsupported schema."; return false; }

 Boss3InputDescriptor loaded;
 loaded.inputId = inputId;
 loaded.sourceName = object->getProperty("sourceName").toString();
 loaded.sourcePath = object->getProperty("sourcePath").toString();
 loaded.sha256 = object->getProperty("sha256").toString();
 loaded.extension = object->getProperty("extension").toString().toLowerCase();
 loaded.kind = classifyExtension(loaded.extension);
 loaded.byteSize = static_cast<juce::int64>(object->getProperty("byteSize"));
 loaded.manifestFile = manifestFile;
 if (loaded.sourceName.isEmpty() || !isLowerHexDigest(loaded.sha256)
     || loaded.kind == Boss3InputKind::Unknown || loaded.byteSize <= 0
     || loaded.byteSize > maximumInputBytes
     || object->getProperty("kind").toString() != kindName(loaded.kind)
     || static_cast<juce::int64>(object->getProperty("maximumInputBytes")) != maximumInputBytes
     || static_cast<juce::int64>(object->getProperty("segmentBytes")) != segmentBytes
     || static_cast<juce::int64>(object->getProperty("overlapBytes")) != overlapBytes)
 { error = "Staged input metadata failed validation."; return false; }

 const auto segmentValue = object->getProperty("segments");
 const auto* segments = segmentValue.getArray();
 const auto stride = segmentBytes - overlapBytes;
 const auto expectedCount = loaded.byteSize <= segmentBytes ? 1
     : 1 + (loaded.byteSize - segmentBytes + stride - 1) / stride;
 if (segments == nullptr || static_cast<juce::int64>(segments->size()) != expectedCount)
 { error = "Staged input segment list does not match the declared source size."; return false; }

 for (int i = 0; i < segments->size(); ++i)
 {
  auto* item = (*segments)[i].getDynamicObject();
  const auto expectedName = "segment_" + juce::String(i + 1).paddedLeft('0', 4) + ".bin";
  if (item == nullptr || static_cast<int>(item->getProperty("index")) != i
      || item->getProperty("file").toString() != expectedName
      || static_cast<juce::int64>(item->getProperty("sourceOffset")) != static_cast<juce::int64>(i) * stride)
  { error = "Staged input segment metadata is invalid."; return false; }

  const auto offset = static_cast<juce::int64>(i) * stride;
  const auto expectedBytes = juce::jmin(segmentBytes, loaded.byteSize - offset);
  const auto byteCount = static_cast<juce::int64>(item->getProperty("byteCount"));
  const auto expectedHash = item->getProperty("sha256").toString();
  const auto segmentFile = folder.getChildFile(expectedName);
  if (byteCount != expectedBytes || !isLowerHexDigest(expectedHash)
      || !segmentFile.existsAsFile() || segmentFile.getSize() != byteCount
      || juce::SHA256(segmentFile).toHexString() != expectedHash)
  { error = "A staged segment is missing, has invalid size metadata, or failed SHA-256 verification."; return false; }

  Boss3InputSegment segment;
  segment.file = segmentFile;
  segment.sourceOffset = offset;
  segment.byteCount = byteCount;
  segment.sha256 = expectedHash;
  loaded.segments.add(segment);
 }
 descriptor = std::move(loaded);
 return true;
}

bool Boss3InputManager::reassembleStagedInput(const juce::String& inputId,
    juce::File& outputFile, juce::String& error) const
{
 Boss3InputDescriptor descriptor;
 if (!loadStagedDescriptor(inputId, descriptor, error))
  return false;

 // Keep reconstructed outputs outside the staging folder: the recovery
 // inspector treats unexpected files inside a staged-input folder as corruption.
 const auto outputDirectory = root.getParentDirectory().getChildFile("Reassembled");
 if (!outputDirectory.createDirectory().wasOk() && !outputDirectory.isDirectory())
 { error = "Could not create the BOSS-3 reassembly output directory."; return false; }
 const auto destination = outputDirectory
     .getChildFile("reassembled_" + descriptor.inputId + "." + descriptor.extension);
 if (!destination.create().wasOk())
 { error = "Refusing to overwrite an existing reassembled file."; return false; }

 std::unique_ptr<juce::FileOutputStream> output(destination.createOutputStream());
 if (output == nullptr || !output->openedOk())
 { destination.deleteFile(); error = "Could not open the reassembled output file."; return false; }

 constexpr int bufferBytes = 256 * 1024;
 juce::HeapBlock<char> buffer(bufferBytes);
 for (int index = 0; index < descriptor.segments.size(); ++index)
 {
  const auto& segment = descriptor.segments.getReference(index);
  juce::FileInputStream inputStream(segment.file);
  const auto skipBytes = index == 0 ? 0 : overlapBytes;
  if (!inputStream.openedOk() || !inputStream.setPosition(skipBytes))
  {
   output.reset();
   destination.deleteFile();
   error = "Could not open or seek a staged segment during reassembly.";
   return false;
  }
  juce::int64 remaining = segment.byteCount - skipBytes;
  while (remaining > 0)
  {
   const int request = static_cast<int>(juce::jmin<juce::int64>(remaining, bufferBytes));
   const int received = inputStream.read(buffer.getData(), request);
   if (received <= 0 || !output->write(buffer.getData(), static_cast<size_t>(received)))
   {
    output->flush();
    output.reset();
    destination.deleteFile();
    error = "A staged segment could not be fully reassembled.";
    return false;
   }
   remaining -= received;
  }
 }
 output->flush();
 const bool writeOk = output->getStatus().wasOk();
 output.reset();
 if (!writeOk || destination.getSize() != descriptor.byteSize
     || juce::SHA256(destination).toHexString() != descriptor.sha256)
 {
  destination.deleteFile();
  error = "Reassembled file failed its declared size or source SHA-256 check.";
  return false;
 }
 outputFile = destination;
 error = "Reassembled and SHA-256 verified: " + destination.getFullPathName();
 return true;
}

Boss3InputKind Boss3InputManager::classifyExtension(const juce::String& raw) noexcept {
 const auto ext=raw.trimCharactersAtStart(".").toLowerCase();
 if(juce::StringArray{"wav","wave","mp3","flac","aiff","aif","ogg","m4a","aac"}.contains(ext))return Boss3InputKind::Audio;
 if(ext=="mid"||ext=="midi")return Boss3InputKind::Midi;
 if(ext=="pdf")return Boss3InputKind::Pdf;
 if(juce::StringArray{"doc","docx","odt","rtf","txt","md","html","htm","epub"}.contains(ext))return (ext=="txt"||ext=="md")?Boss3InputKind::Text:Boss3InputKind::Document;
 if(juce::StringArray{"png","jpg","jpeg","tif","tiff","bmp","webp"}.contains(ext))return Boss3InputKind::Image;
 return Boss3InputKind::Unknown;
}
juce::String Boss3InputManager::kindName(Boss3InputKind kind) {
 switch(kind){case Boss3InputKind::Audio:return "audio";case Boss3InputKind::Midi:return "midi";case Boss3InputKind::Pdf:return "pdf";case Boss3InputKind::Document:return "document";case Boss3InputKind::Image:return "image";case Boss3InputKind::Text:return "text";default:return "unknown";}
}
bool Boss3InputManager::stage(const juce::File& source,Boss3InputDescriptor& descriptor,juce::String& error) {
 error.clear();if(!initialise(error))return false;
 if(!source.existsAsFile()){error="Selected BOSS-3 input does not exist.";return false;}
 const auto size=source.getSize();
 if(size<=0||size>maximumInputBytes){error="BOSS-3 accepts files from 1 byte up to 400 MB.";return false;}
 const auto extension=source.getFileExtension().trimCharactersAtStart(".").toLowerCase();
 const auto kind=classifyExtension(extension);
 if(kind==Boss3InputKind::Unknown){error="Unsupported BOSS-3 input type. Accepted types: audio, MIDI, PDF, common documents, images and text.";return false;}
 Boss3InputDescriptor staged;staged.inputId=juce::Uuid().toString().removeCharacters("{}-");staged.sourceName=source.getFileName();staged.sourcePath=source.getFullPathName();staged.extension=extension;staged.kind=kind;staged.byteSize=size;
 // JUCE's file SHA-256 path avoids allocating a whole-file MemoryBlock.
 staged.sha256=juce::SHA256(source).toHexString();
 const auto directory=root.getChildFile(staged.inputId+"_"+safeStem(source.getFileName()));
 if(!directory.createDirectory().wasOk()&&!directory.isDirectory()){error="Could not create the isolated BOSS-3 staging folder.";return false;}
 const auto stride=segmentBytes-overlapBytes;
 const auto count=size<=segmentBytes?1:1+(size-segmentBytes+stride-1)/stride;
 for(juce::int64 index=0;index<count;++index) {
  const auto offset=index*stride;const auto bytes=juce::jmin(segmentBytes,size-offset);
  Boss3InputSegment segment;segment.sourceOffset=offset;segment.byteCount=bytes;
  segment.file=directory.getChildFile("segment_"+juce::String(index+1).paddedLeft('0',4)+".bin");
  if(bytes<=0||!writeSegment(source,segment.file,offset,bytes,error)){directory.deleteRecursively();return false;}
  segment.sha256=juce::SHA256(segment.file).toHexString();
  staged.segments.add(segment);
 }
 // Re-fingerprint after copying: reject a source that changed during staging.
 if (!source.existsAsFile() || source.getSize() != size
     || juce::SHA256(source).toHexString() != staged.sha256)
 {
  error = "The source changed while BOSS-3 was staging it; the incomplete intake was discarded.";
  directory.deleteRecursively();
  return false;
 }
 auto* manifest=new juce::DynamicObject();manifest->setProperty("schemaVersion",2);manifest->setProperty("inputId",staged.inputId);manifest->setProperty("sourceName",staged.sourceName);manifest->setProperty("sourcePath",staged.sourcePath);manifest->setProperty("sha256",staged.sha256);manifest->setProperty("extension",staged.extension);manifest->setProperty("kind",kindName(staged.kind));manifest->setProperty("byteSize",staged.byteSize);manifest->setProperty("maximumInputBytes",maximumInputBytes);manifest->setProperty("segmentBytes",segmentBytes);manifest->setProperty("overlapBytes",overlapBytes);manifest->setProperty("createdAt",juce::Time::getCurrentTime().toISO8601(true));
 juce::Array<juce::var> segments;
 for(int i=0;i<staged.segments.size();++i){const auto& segment=staged.segments.getReference(i);auto* item=new juce::DynamicObject();item->setProperty("index",i);item->setProperty("file",segment.file.getFileName());item->setProperty("sourceOffset",segment.sourceOffset);item->setProperty("byteCount",segment.byteCount);item->setProperty("sha256",segment.sha256);segments.add(juce::var(item));}
 manifest->setProperty("segments",segments);staged.manifestFile=directory.getChildFile("input-manifest.json");
 const auto manifestTemp = directory.getChildFile("input-manifest.json.tmp");
 const auto manifestText = juce::JSON::toString(juce::var(manifest),true);
 if (!manifestTemp.replaceWithText(manifestText))
 {
  error="Could not write the temporary BOSS-3 manifest; staged data was preserved for recovery inspection.";
  return false;
 }
 // Read back the temporary record before it can become the completion marker.
 const auto readBackText=manifestTemp.loadFileAsString();
 const auto readBack=juce::JSON::parse(readBackText);
 auto* readBackObject=readBack.getDynamicObject();
 const auto readBackSegments=readBackObject!=nullptr?readBackObject->getProperty("segments"):juce::var();
 auto* readBackArray=readBackSegments.getArray();
 const bool readBackValid=readBackObject!=nullptr
     && (int)readBackObject->getProperty("schemaVersion")==2
     && readBackObject->getProperty("inputId").toString()==staged.inputId
     && readBackObject->getProperty("sha256").toString()==staged.sha256
     && (juce::int64)readBackObject->getProperty("byteSize")==staged.byteSize
     && readBackArray!=nullptr
     && readBackArray->size()==staged.segments.size()
     && !readBackText.isEmpty();
 if (!readBackValid)
 {
  error="Temporary BOSS-3 manifest failed read-back validation; staged data was preserved for recovery inspection.";
  return false;
 }
 if (staged.manifestFile.existsAsFile())
 {
  error="A final BOSS-3 manifest already exists; refusing to overwrite the completion marker.";
  return false;
 }
 if (!manifestTemp.moveFileTo(staged.manifestFile))
 {
  error="Could not publish the validated BOSS-3 manifest; staged data was preserved for recovery inspection.";
  return false;
 }
 descriptor=std::move(staged);return true;
}
}
