#include "Boss2MusicKnowledgeBase.h"
#include <algorithm>

namespace mbp::office {
namespace {
juce::String langName(MusicLanguage x) {
 switch(x) {
  case MusicLanguage::Hindi: return "Hindi";
  case MusicLanguage::Odia: return "Odia";
  case MusicLanguage::Sambalpuri: return "Sambalpuri/Kosli";
  default: return "Common";
 }
}
juce::String levelName(MusicLevel x) {
 switch(x) {
  case MusicLevel::Intermediate: return "Intermediate";
  case MusicLevel::Advanced: return "Advanced";
  case MusicLevel::Practical: return "Practical";
  default: return "Foundation";
 }
}
juce::var lessonVar(const MusicLesson& x) {
 auto* o=new juce::DynamicObject();
 o->setProperty("id",x.id); o->setProperty("title",x.title);
 o->setProperty("topic",x.topic); o->setProperty("summary",x.summary);
 o->setProperty("practice",x.practice); o->setProperty("language",langName(x.language));
 o->setProperty("level",levelName(x.level)); return juce::var(o);
}
juce::var instrumentVar(const MusicInstrument& x) {
 auto* o=new juce::DynamicObject();
 o->setProperty("id",x.id); o->setProperty("name",x.name);
 o->setProperty("family",x.family); o->setProperty("role",x.role);
 o->setProperty("studyNotes",x.studyNotes); o->setProperty("language",langName(x.language));
 return juce::var(o);
}
}

Boss2MusicKnowledgeBase::Boss2MusicKnowledgeBase() { buildCurriculum(); buildInstruments(); }

void Boss2MusicKnowledgeBase::buildCurriculum() {
 auto a=[this](const char* id,const char* title,const char* topic,const char* summary,
               const char* practice,MusicLanguage language,MusicLevel level) {
  lessonCatalog.push_back({id,title,topic,summary,practice,language,level});
 };
 a("MUS-001","स्वर, सप्तक और श्रुति","स्वर-अभ्यास","सा रे ग म प ध नि; शुद्ध, कोमल, तीव्र; मंद्र, मध्य, तार सप्तक।","तानपुरा/ड्रोन पर सा पकड़ें और आरोह-अवरोह गुनगुनाएँ।",MusicLanguage::Common,MusicLevel::Foundation);
 a("MUS-002","लय, मात्रा और ताल","ताल-आधार","मात्रा, विभाग, सम, ताली, खाली, ठेका; विलंबित, मध्य, द्रुत।","कहरवा, दादरा, तीनताल और झपताल की गिनती करें।",MusicLanguage::Common,MusicLevel::Foundation);
 a("MUS-003","राग, स्केल और धुन","स्वर-संरचना","राग की पहचान, आरोह-अवरोह, वादी-संवादी और लोकधुन से अंतर।","राग-वाक्य और स्वतंत्र लोकधुन की तुलना करें।",MusicLanguage::Common,MusicLevel::Intermediate);
 a("MUS-004","गायकी के अलंकार","स्वर-सज्जा","आलाप, मींड, मुरकी, गमक, खटका और तान।","एक पंक्ति को सीधे और अलंकार सहित गाएँ।",MusicLanguage::Common,MusicLevel::Intermediate);
 a("HIN-001","हिन्दी गीत-रचना","गीत लेखन","मुखड़ा, अंतरा, हुक लाइन, तुक, मात्रा, भाव और उच्चारण।","चार पंक्तियों का मुखड़ा लिखकर शब्द-जोर चिन्हित करें।",MusicLanguage::Hindi,MusicLevel::Foundation);
 a("HIN-002","हिन्दी लोक और सुगम संगीत","शैली अध्ययन","कजरी, चैती, बिरहा, सोहर, भजन और लोकगीत।","एक मौलिक लोक-प्रेरित गीत का मुखड़ा-अंतरा और ताल-चक्र बनाएँ।",MusicLanguage::Hindi,MusicLevel::Intermediate);
 a("HIN-003","ग़ज़ल और भाव-गायकी","काव्य एवं गायन","शेर, मिसरा, रदीफ़, क़ाफ़िया, बहर का परिचय और अदायगी।","दो मौलिक शेरों में रदीफ़-क़ाफ़िया पहचानकर धुन बनाएँ।",MusicLanguage::Hindi,MusicLevel::Advanced);
 a("HIN-004","आधुनिक/फिल्मी अरेंजमेंट","व्यवस्था","इंट्रो, मुखड़ा, अंतरा, ब्रिज, आउट्रो; स्ट्रिंग, पैड, बेस, ड्रम।","16-बार अरेंजमेंट का सेक्शन मैप बनाएँ।",MusicLanguage::Hindi,MusicLevel::Practical);
 a("ODI-001","ओड़िशी संगीत परिचय","परंपरा","ओड़िशी संगीत की स्वतंत्र ऐतिहासिक पहचान, राग, ताल और गायकी।","स्वर-सज्जा, ताल-चक्र और गायन शैली का अभ्यास करें।",MusicLanguage::Odia,MusicLevel::Foundation);
 a("ODI-002","ओड़िया भक्ति और कीर्तन","भक्ति संगीत","जगन्नाथ भजन, जनाना, कीर्तन, सामूहिक गायन और संगति।","मुख्य गायन, प्रत्युत्तर और ताल-वाद्य की अलग रचना करें।",MusicLanguage::Odia,MusicLevel::Intermediate);
 a("ODI-003","ओड़िया काव्य-गीत रूप","रचना-विधा","गीतगोविन्द परंपरा, चम्पू, चौपदी, चउतीशा और छन्द।","मौलिक पंक्तियों का पाठ-विभाजन और गेय उच्चारण मानचित्र बनाएँ।",MusicLanguage::Odia,MusicLevel::Advanced);
 a("ODI-004","ओड़िया उच्चारण और आधुनिक गीत","भाषा-गायन","मानक ओड़िया/क्षेत्रीय शब्द, स्वर-प्रवाह और आधुनिक अरेंजमेंट।","ओड़िया बोलों को भाषा बदले बिना गाने योग्य रखें।",MusicLanguage::Odia,MusicLevel::Practical);
 a("SAM-001","सम्बलपुरी/कोसली भाषा और गीत-भाव","भाषा-संरक्षण","पश्चिमी ओड़िशा की बोली, उच्चारण, मुहावरे और सांस्कृतिक संदर्भ।","गीत के शब्द स्थानीय बोलचाल और भाव के अनुरूप स्वयं लिखें।",MusicLanguage::Sambalpuri,MusicLevel::Foundation);
 a("SAM-002","ଡାଲଖାଇ / डालखाई और रसारकेली","लोक-शैली","नृत्य-संगीत, सामूहिक गायन, उत्सवी प्रसंग और लय।","ताल-चक्र, गायन प्रवेश और नृत्य संकेतों के लिए मौलिक अभ्यास तैयार करें।",MusicLanguage::Sambalpuri,MusicLevel::Intermediate);
 a("SAM-003","कर्मा, हुमो-बाउली, कोइसाबाड़ी","लोक-परंपरा","कर्मा, हुमो-बाउली, कोइसाबाड़ी, झुमर और क्षेत्रीय रूप।","प्रत्येक शैली के लिए अलग गति, वाक्य-विन्यास और ताल अभ्यास बनाएँ।",MusicLanguage::Sambalpuri,MusicLevel::Intermediate);
 a("SAM-004","सम्बलपुरी ढोल और मादल","ताल-वाद्य","ढोल/मादल स्ट्रोक, बोल, आवर्तन और नृत्य-संबंध।","अपना स्ट्रोक-मैप बनाएँ; पारंपरिक बोल होने का दावा बिना पुष्टि न करें।",MusicLanguage::Sambalpuri,MusicLevel::Practical);
 a("SAM-005","निशान और ताशा","ताल-वाद्य","गहरी ध्वनि, तेज संगति और समूह वादन।","लो-फ्रीक्वेंसी प्रहार, रोल, एक्सेंट और आवर्तन का MIDI अभ्यास बनाएँ।",MusicLanguage::Sambalpuri,MusicLevel::Practical);
 a("SAM-006","मुहुरी और लोक-धुन","सुषिर वाद्य","मुहुरी की मुख्य धुन, phrase, सांस और अलंकरण।","स्वर-सीमा, वाक्य-लंबाई और अलंकरण के लिए मौलिक धुन लिखें।",MusicLanguage::Sambalpuri,MusicLevel::Advanced);
 a("SAM-007","लोकधुन से आधुनिक अरेंजमेंट","आधुनिक रूपांतरण","परंपरागत शैलीगत गुणों को आधुनिक बेस, कीबोर्ड और ड्रम से जोड़ना।","एक मौलिक motif पर acoustic और hybrid अरेंजमेंट बनाएँ।",MusicLanguage::Sambalpuri,MusicLevel::Practical);
 a("DAW-001","BPM, मीटर और MIDI समय","डिजिटल संगीत","BPM, time signature, PPQ, bar/beat/tick और quantization।","100–110 BPM पर 4/4 और 6/8 के अलग प्रोजेक्ट बनाएँ।",MusicLanguage::Common,MusicLevel::Practical);
 a("DAW-002","मेलोडी, कॉर्ड, बेस और पर्कशन","अरेंजमेंट","स्वतंत्र ट्रैक, रेंज, voice-leading और वाद्य भूमिका।","मुख्य धुन, बेस, हार्मनी और पर्कशन अलग MIDI ट्रैक में रखें।",MusicLanguage::Common,MusicLevel::Practical);
 a("DAW-003","ऑडियो से संगीत विश्लेषण","सिग्नल विश्लेषण","टेम्पो, onset, pitch contour, spectral features और confidence scoring।","विश्लेषण के हर अनुमान के साथ confidence और verification status रखें।",MusicLanguage::Common,MusicLevel::Advanced);
 a("DAW-004","मिक्सिंग, निर्यात और जाँच","उत्पादन","gain staging, EQ, pan, dynamics, loudness और MIDI validation।","FL Studio 20.7.2 में प्रत्येक ट्रैक और SwarPlug 3 patch जाँचें।",MusicLanguage::Common,MusicLevel::Practical);
 a("COMP-001","मौलिक रचना और शैली-विकास","रचनात्मकता","शैलीगत विशेषताओं का अभ्यास करते हुए नई धुन, ताल और बोल बनाना।","किसी मौजूदा गीत की नकल किए बिना अपना motif, lyrics और arrangement तैयार करें।",MusicLanguage::Common,MusicLevel::Foundation);
}

void Boss2MusicKnowledgeBase::buildInstruments() {
 auto a=[this](const char* id,const char* name,const char* family,const char* role,const char* notes,MusicLanguage language) {
  instrumentCatalog.push_back({id,name,family,role,notes,language});
 };
 a("SAM-DHOL","ढोल","Percussion","मुख्य लोक-ताल और नृत्य pulse","अलग-अलग स्ट्रोक के लिए editable MIDI articulation map।",MusicLanguage::Sambalpuri);
 a("SAM-MADAL","मादल","Percussion","लय-संगति","दोनों हाथों के प्रहार, खुले/बंद स्वर और ताल-चक्र।",MusicLanguage::Sambalpuri);
 a("SAM-NISHAN","निशान","Percussion","गहरी समूह-ताल","low-frequency attacks, resonance और ensemble placement।",MusicLanguage::Sambalpuri);
 a("SAM-TASHA","ताशा","Percussion","तेज rhythmic decoration","rolls, accents और ensemble interaction।",MusicLanguage::Sambalpuri);
 a("SAM-MUHURI","मुहुरी","Wind","मुख्य melodic line","solo phrase, pitch contour और ornamentation।",MusicLanguage::Sambalpuri);
 a("SAM-FLUTE","बाँसुरी","Wind","melodic response/fills","phrase length, breath gaps और pitch range।",MusicLanguage::Sambalpuri);
 a("SAM-GINI","गिनी/झांझ","Metal percussion","ताल की झंकार","subdivision, accent और rhythmic placement।",MusicLanguage::Sambalpuri);
 a("ODI-MARDALA","मर्दल","Percussion","ओड़िशी ताल-संगति","ओड़िशी ताल-परंपरा और stroke articulation।",MusicLanguage::Odia);
 a("IND-TABLA","तबला","Percussion","हिन्दुस्तानी ताल-संगति","बोल, कायदा, ठेका और लयकारी।",MusicLanguage::Hindi);
 a("IND-DHOLAK","ढोलक","Percussion","लोकगीत/भजन ताल","क्षेत्रीय ठेकों और हाथ की तकनीक में अंतर।",MusicLanguage::Hindi);
 a("IND-HARMONIUM","हारमोनियम","Keyboard/wind","स्वर-आधार और संगति","स्वर-शुद्धि और chordal use।",MusicLanguage::Common);
 a("IND-TANPURA","तानपुरा","Drone","स्वर-आधार","सुर पकड़ने और tonal reference का अभ्यास।",MusicLanguage::Common);
 a("IND-KEYS","कीबोर्ड/सिंथ","Electronic keyboard","आधुनिक harmonic layer","लोक-धुन को ढकने के बजाय support layer रखें।",MusicLanguage::Common);
 a("IND-BASS","बेस","Bass","harmonic foundation","root movement और rhythm pocket के अनुरूप रखें।",MusicLanguage::Common);
}

std::vector<MusicLesson> Boss2MusicKnowledgeBase::findLessons(const juce::String& q,MusicLanguage l) const {
 std::vector<MusicLesson> out;
 for(const auto& x:lessonCatalog) {
  if(l!=MusicLanguage::Common && x.language!=l && x.language!=MusicLanguage::Common) continue;
  const auto haystack=x.id+" "+x.title+" "+x.topic+" "+x.summary;
  if(q.trim().isEmpty() || haystack.containsIgnoreCase(q.trim())) out.push_back(x);
 }
 return out;
}
const MusicLesson* Boss2MusicKnowledgeBase::findLesson(const juce::String& id) const noexcept {
 for(const auto& x:lessonCatalog) if(x.id==id) return &x;
 return nullptr;
}
const MusicInstrument* Boss2MusicKnowledgeBase::findInstrument(const juce::String& id) const noexcept {
 for(const auto& x:instrumentCatalog) if(x.id==id) return &x;
 return nullptr;
}
bool Boss2MusicKnowledgeBase::recordAssessment(const juce::String& id,int score,const juce::String& notes) {
 if(!findLesson(id) || score<0 || score>100) return false;
 assessmentLog.push_back({id,juce::Time::getCurrentTime().toISO8601(true),notes,score,score>=70});
 return true;
}
double Boss2MusicKnowledgeBase::completionPercent() const noexcept {
 if(lessonCatalog.empty()) return 0.0;
 int passedLessons=0;
 for(const auto& lesson:lessonCatalog)
  if(std::any_of(assessmentLog.begin(),assessmentLog.end(),[&lesson](const MusicAssessment& a){return a.lessonId==lesson.id && a.passed;})) ++passedLessons;
 return 100.0*passedLessons/static_cast<double>(lessonCatalog.size());
}
double Boss2MusicKnowledgeBase::averageScore() const noexcept {
 if(assessmentLog.empty()) return 0.0;
 int total=0; for(const auto& a:assessmentLog) total+=a.score;
 return static_cast<double>(total)/assessmentLog.size();
}
juce::String Boss2MusicKnowledgeBase::buildReport() const {
 return "BOSS-2 MUSIC VIDYA\nLessons: "+juce::String(static_cast<int>(lessonCatalog.size()))
  +"\nInstrument profiles: "+juce::String(static_cast<int>(instrumentCatalog.size()))
  +"\nAssessments: "+juce::String(static_cast<int>(assessmentLog.size()))
  +"\nCompletion: "+juce::String(completionPercent(),1)+"%"
  +"\nAverage score: "+juce::String(averageScore(),1)
  +"\nPass threshold: 70/100";
}
juce::var Boss2MusicKnowledgeBase::exportCatalog() const {
 auto* root=new juce::DynamicObject(); juce::Array<juce::var> lessons,instruments;
 for(const auto& x:lessonCatalog) lessons.add(lessonVar(x));
 for(const auto& x:instrumentCatalog) instruments.add(instrumentVar(x));
 root->setProperty("schemaVersion",2); root->setProperty("module","BOSS-2 Music Vidya");
 root->setProperty("lessons",lessons); root->setProperty("instruments",instruments);
 return juce::var(root);
}
bool Boss2MusicKnowledgeBase::saveProgress(const juce::File& f,juce::String* error) const {
 if(f==juce::File()) {if(error)*error="Invalid progress file.";return false;}
 auto* root=new juce::DynamicObject(); juce::Array<juce::var> rows;
 for(const auto& a:assessmentLog) {
  auto* row=new juce::DynamicObject(); row->setProperty("lessonId",a.lessonId);
  row->setProperty("assessedAt",a.assessedAt); row->setProperty("notes",a.notes);
  row->setProperty("score",a.score); row->setProperty("passed",a.passed); rows.add(juce::var(row));
 }
 root->setProperty("schemaVersion",1); root->setProperty("assessments",rows);
 auto parent=f.getParentDirectory();
 if(!parent.exists() && !parent.createDirectory().wasOk()){if(error)*error="Cannot create progress folder.";return false;}
 const bool ok=f.replaceWithText(juce::JSON::toString(juce::var(root),true));
 if(error)*error=ok?juce::String():juce::String("Could not write progress file.");
 return ok;
}
bool Boss2MusicKnowledgeBase::loadProgress(const juce::File& f,juce::String* error) {
 if(!f.existsAsFile()){if(error)*error="Progress file does not exist.";return false;}
 const auto parsed=juce::JSON::parse(f.loadFileAsString()); auto* root=parsed.getDynamicObject();
 if(!root || !root->hasProperty("assessments") || !root->getProperty("assessments").isArray()){if(error)*error="Invalid music progress JSON.";return false;}
 std::vector<MusicAssessment> loaded;
 for(const auto& item:*root->getProperty("assessments").getArray()) {
  auto* row=item.getDynamicObject(); if(!row) continue;
  const auto id=row->getProperty("lessonId").toString(); const int score=static_cast<int>(row->getProperty("score"));
  if(findLesson(id) && score>=0 && score<=100)
   loaded.push_back({id,row->getProperty("assessedAt").toString(),row->getProperty("notes").toString(),score,static_cast<bool>(row->getProperty("passed"))});
 }
 assessmentLog=std::move(loaded); if(error)error->clear(); return true;
}
}
