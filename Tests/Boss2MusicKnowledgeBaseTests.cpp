#include <JuceHeader.h>
#include "../Source/Office/Future/Boss2MusicKnowledgeBase.h"
class Boss2MusicKnowledgeBaseTests final : public juce::UnitTest {
public:
 Boss2MusicKnowledgeBaseTests() : UnitTest("BOSS-2 Music Knowledge Base","Office") {}
 void runTest() override {
  using namespace mbp::office;
  Boss2MusicKnowledgeBase kb;
  beginTest("Hindi, Odia, Sambalpuri and common music curriculum");
  expect(kb.lessons().size()>=24);
  expect(kb.findLessons({},MusicLanguage::Hindi).size()>=4);
  expect(kb.findLessons({},MusicLanguage::Odia).size()>=4);
  expect(kb.findLessons({},MusicLanguage::Sambalpuri).size()>=7);
  expect(kb.findLesson("SAM-004")!=nullptr);
  expect(kb.findLesson("ODI-001")!=nullptr);
  expect(kb.findLesson("HIN-003")!=nullptr);
  beginTest("Instrument profiles");
  expect(kb.instruments().size()>=14);
  expect(kb.findInstrument("SAM-DHOL")!=nullptr);
  expect(kb.findInstrument("SAM-MUHURI")!=nullptr);
  expect(kb.findInstrument("IND-TABLA")!=nullptr);
  beginTest("Search and assessment validation");
  expect(!kb.findLessons("ताल").empty());
  expect(!kb.recordAssessment("UNKNOWN",90));
  expect(!kb.recordAssessment("SAM-004",101));
  expect(kb.recordAssessment("SAM-004",84,"Practice score."));
  expect(kb.recordAssessment("HIN-001",60,"Practice lyric meter."));
  expect(kb.completionPercent()>0.0);
  expect(kb.averageScore()>0.0);
  beginTest("Code-generated catalog and progress round-trip");
  const auto data=kb.exportCatalog();
  expect(data.getDynamicObject()!=nullptr);
  expect(data.getProperty("lessons",{}).isArray());
  expect(data.getProperty("instruments",{}).isArray());
  auto file=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("boss2-music-progress-test.json");
  juce::String error;
  expect(kb.saveProgress(file,&error));
  Boss2MusicKnowledgeBase restored;
  expect(restored.loadProgress(file,&error));
  expect(restored.assessments().size()==2);
  file.deleteFile();
 }
};
static Boss2MusicKnowledgeBaseTests boss2MusicKnowledgeBaseTests;
