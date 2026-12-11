#include "Boss3DocumentLearningIntelligence.h"
#include <juce_cryptography/juce_cryptography.h>
#include <cstring>
namespace mbp::office {
namespace {
struct Term { const char* id; const char* text; const char* language; };
const Term glossary[] = {
 {"raga","raga","en"},{"raga","raag","en"},{"tala","tala","en"},{"tala","taal","en"},
 {"swar","swar","en"},{"swar","svara","en"},{"laya","laya","en"},{"matra","matra","en"},
 {"theka","theka","en"},{"mukhda","mukhda","en"},{"antara","antara","en"},
 {"alap","alap","en"},{"taan","taan","en"},{"meend","meend","en"},{"gamak","gamak","en"},
 {"raga","राग","hi"},{"tala","ताल","hi"},{"swar","स्वर","hi"},{"laya","लय","hi"},
 {"matra","मात्रा","hi"},{"sam","सम","hi"},{"khali","खाली","hi"},{"alap","आलाप","hi"},{"taan","तान","hi"},
 {"raga","ରାଗ","or"},{"tala","ତାଳ","or"},{"swar","ସ୍ୱର","or"},{"laya","ଲୟ","or"},
 {"matra","ମାତ୍ରା","or"},{"sam","ସମ","or"},{"khali","ଖାଲି","or"},{"alap","ଆଲାପ","or"},{"taan","ତାନ","or"}
};
juce::var matchVar(const DocumentTheoryMatch& m) {
 auto* o=new juce::DynamicObject(); o->setProperty("page",m.pageNumber);
 o->setProperty("termId",m.termId); o->setProperty("matchedText",m.matchedText);
 o->setProperty("glossaryLanguage",m.languageTag); return juce::var(o);
}
}
juce::String Boss3DocumentLearningResult::summary() const {
 return "Source: "+sourceName+"; pages indexed: "+juce::String(pageCount)
  +"; glossary matches: "+juce::String(totalMatches)+"; script counts: "+scriptSummary
  +"; page boundaries preserved: "+(pageBoundariesPreserved?"yes":"no")
  +". Matches are navigation hints, not semantic conclusions.";
}
bool Boss3DocumentLearningIntelligence::review(const juce::String& text,const juce::String& name,
 Boss3DocumentLearningResult& result,juce::String& report) {
 result={};
 if(text.isEmpty()||text.length()>16*1024*1024){report="Extracted text must contain 1–16 MiB-equivalent UTF-8 text characters.";return false;}
 result.sourceName=name.isNotEmpty()?name:"unnamed-source";
 const auto utf8=text.toUTF8();
 juce::MemoryBlock utf8Bytes;
 utf8Bytes.append(utf8.getAddress(), std::strlen(utf8.getAddress()));
 result.sourceSha256=juce::SHA256(utf8Bytes).toHexString();
 result.pageBoundariesPreserved=text.containsChar((juce::juce_wchar)0x000c);
 juce::StringArray pageTexts;
 if(result.pageBoundariesPreserved) pageTexts.addTokens(text,juce::String::charToString((juce::juce_wchar)0x000c),{});
 else pageTexts.add(text);
 if(pageTexts.size()>5000){report="Document exceeds the 5000-page indexing safety limit.";return false;}
 int latin=0,devanagari=0,odia=0,other=0;
 for(int i=0;i<text.length();++i) {
  const auto c=text[i];
  if((c>='A'&&c<='Z')||(c>='a'&&c<='z'))++latin;
  else if(c>=0x0900&&c<=0x097f)++devanagari;
  else if(c>=0x0b00&&c<=0x0b7f)++odia;
  else if(c>0x7f&&!juce::CharacterFunctions::isWhitespace(c))++other;
 }
 result.scriptSummary="Latin="+juce::String(latin)+", Devanagari="+juce::String(devanagari)
  +", Odia="+juce::String(odia)+", other-non-ASCII="+juce::String(other)+" (counts, not language identification)";
 for(int p=0;p<pageTexts.size();++p) {
  DocumentTheoryPage page; page.pageNumber=p+1; page.characterCount=pageTexts[p].length();
  for(const auto& term:glossary) if(pageTexts[p].containsIgnoreCase(juce::String(term.text))) {
   DocumentTheoryMatch m; m.pageNumber=p+1; m.termId=term.id; m.matchedText=term.text; m.languageTag=term.language;
   page.matches.add(m); ++result.totalMatches;
  }
  result.pages.add(page);
 }
 result.pageCount=result.pages.size(); report=result.summary(); return true;
}
bool Boss3DocumentLearningIntelligence::writeReport(const Boss3DocumentLearningResult& result,
 const juce::File& destination,juce::String& report) {
 if(destination==juce::File()||destination.isDirectory()){report="A valid JSON report destination file is required.";return false;}
 auto* root=new juce::DynamicObject(); root->setProperty("schemaVersion",1);
 root->setProperty("sourceName",result.sourceName); root->setProperty("sourceSha256",result.sourceSha256);
 root->setProperty("scriptCounts",result.scriptSummary); root->setProperty("pageBoundariesPreserved",result.pageBoundariesPreserved);
 root->setProperty("pageCount",result.pageCount); root->setProperty("totalGlossaryMatches",result.totalMatches);
 root->setProperty("evidenceBoundary","Term occurrence only; no semantic interpretation, translation or authoritative claim.");
 juce::Array<juce::var> pages;
 for(const auto& page:result.pages) {
  auto* p=new juce::DynamicObject(); p->setProperty("page",page.pageNumber);
  p->setProperty("characterCount",page.characterCount); juce::Array<juce::var> matches;
  for(const auto& match:page.matches)matches.add(matchVar(match));
  p->setProperty("matches",matches); pages.add(juce::var(p));
 }
 root->setProperty("pages",pages);
 if(!destination.getParentDirectory().createDirectory()||!destination.replaceWithText(juce::JSON::toString(juce::var(root),true))) {
  report="Could not write the structured JSON evidence report."; return false;
 }
 report="Structured document evidence report saved."; return true;
}
}
