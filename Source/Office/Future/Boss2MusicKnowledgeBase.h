#pragma once
#include <JuceHeader.h>
#include <vector>
namespace mbp::office {
enum class MusicLanguage { Common=0, Hindi, Odia, Sambalpuri };
enum class MusicLevel { Foundation=0, Intermediate, Advanced, Practical };
enum class MusicSourceKind { BookOrPaper=0, YouTubeChannel, YouTubeSearch, ReferenceRecording };
struct MusicLesson { juce::String id,title,topic,summary,practice; MusicLanguage language=MusicLanguage::Common; MusicLevel level=MusicLevel::Foundation; };
struct MusicReference { juce::String id,title,url,purpose,rightsNote; MusicLanguage language=MusicLanguage::Common; MusicSourceKind kind=MusicSourceKind::YouTubeSearch; };
struct MusicInstrument { juce::String id,name,family,role,studyNotes; MusicLanguage language=MusicLanguage::Common; };
struct MusicAssessment { juce::String lessonId,assessedAt,notes; int score=0; bool passed=false; };
class Boss2MusicKnowledgeBase {
public:
 Boss2MusicKnowledgeBase();
 const std::vector<MusicLesson>& lessons() const noexcept { return lessonCatalog; }
 const std::vector<MusicReference>& references() const noexcept { return referenceCatalog; }
 const std::vector<MusicInstrument>& instruments() const noexcept { return instrumentCatalog; }
 std::vector<MusicLesson> findLessons(const juce::String&,MusicLanguage=MusicLanguage::Common) const;
 const MusicLesson* findLesson(const juce::String&) const noexcept;
 const MusicReference* findReference(const juce::String&) const noexcept;
 bool recordAssessment(const juce::String&,int,const juce::String& notes = {});
 const std::vector<MusicAssessment>& assessments() const noexcept { return assessmentLog; }
 double completionPercent() const noexcept;
 double averageScore() const noexcept;
 juce::String buildReport() const;
 juce::var exportCatalog() const;
 bool saveProgress(const juce::File&,juce::String* error=nullptr) const;
 bool loadProgress(const juce::File&,juce::String* error=nullptr);
private:
 void buildCurriculum(); void buildReferences(); void buildInstruments();
 std::vector<MusicLesson> lessonCatalog;
 std::vector<MusicReference> referenceCatalog;
 std::vector<MusicInstrument> instrumentCatalog;
 std::vector<MusicAssessment> assessmentLog;
};
}
