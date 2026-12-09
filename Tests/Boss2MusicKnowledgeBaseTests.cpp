#include <JuceHeader.h>
#include "../Source/Office/Future/Boss2MusicKnowledgeBase.h"
class Boss2MusicKnowledgeBaseTests final:public juce::UnitTest{
public:Boss2MusicKnowledgeBaseTests():UnitTest("BOSS-2 Music Knowledge Base","Office"){}
void runTest()override{using namespace mbp::office;Boss2MusicKnowledgeBase kb;
beginTest("Three language tracks and common foundation");expect(kb.lessons().size()>=20);expect(kb.findLessons({},MusicLanguage::Hindi).size()>=4);expect(kb.findLessons({},MusicLanguage::Odia).size()>=4);expect(kb.findLessons({},MusicLanguage::Sambalpuri).size()>=7);expect(kb.findLesson("SAM-004")!=nullptr);expect(kb.findLesson("ODI-001")!=nullptr);expect(kb.findLesson("HIN-003")!=nullptr);
beginTest("Research references and instrument profiles");expect(kb.references().size()>=12);expect(kb.findReference("YT-OLD-FOLK")!=nullptr);expect(kb.findReference("YT-DHOL")!=nullptr);expect(kb.instruments().size()>=10);
beginTest("Search and assessment validation");expect(!kb.findLessons("ताल").empty());expect(!kb.recordAssessment("UNKNOWN",90));expect(!kb.recordAssessment("SAM-004",101));expect(kb.recordAssessment("SAM-004",84,"Reviewed by local musician."));expect(kb.recordAssessment("HIN-001",60,"Practice lyric meter."));expect(kb.completionPercent()>0);expect(kb.averageScore()>0);
beginTest("JSON export and progress round-trip");auto data=kb.exportCatalog();expect(data.getDynamicObject()!=nullptr);expect(data.getProperty("lessons",{}).isArray());auto f=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("boss2-music-progress-test.json");juce::String err;expect(kb.saveProgress(f,&err));Boss2MusicKnowledgeBase restored;expect(restored.loadProgress(f,&err));expect(restored.assessments().size()==2);f.deleteFile();}};
static Boss2MusicKnowledgeBaseTests boss2MusicKnowledgeBaseTests;
