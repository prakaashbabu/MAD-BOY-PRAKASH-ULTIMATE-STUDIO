#include "Boss2MusicKnowledgeBase.h"
#include <algorithm>
namespace mbp::office {
namespace {
juce::String langName(MusicLanguage x){switch(x){case MusicLanguage::Hindi:return "Hindi";case MusicLanguage::Odia:return "Odia";case MusicLanguage::Sambalpuri:return "Sambalpuri/Kosli";default:return "Common";}}
juce::String levelName(MusicLevel x){switch(x){case MusicLevel::Intermediate:return "Intermediate";case MusicLevel::Advanced:return "Advanced";case MusicLevel::Practical:return "Practical";default:return "Foundation";}}
juce::var lessonVar(const MusicLesson& x){auto* o=new juce::DynamicObject();o->setProperty("id",x.id);o->setProperty("title",x.title);o->setProperty("topic",x.topic);o->setProperty("summary",x.summary);o->setProperty("practice",x.practice);o->setProperty("language",langName(x.language));o->setProperty("level",levelName(x.level));return juce::var(o);}
juce::var refVar(const MusicReference& x){auto* o=new juce::DynamicObject();o->setProperty("id",x.id);o->setProperty("title",x.title);o->setProperty("url",x.url);o->setProperty("purpose",x.purpose);o->setProperty("rightsNote",x.rightsNote);o->setProperty("language",langName(x.language));o->setProperty("kind",static_cast<int>(x.kind));return juce::var(o);}
juce::var instrumentVar(const MusicInstrument& x){auto* o=new juce::DynamicObject();o->setProperty("id",x.id);o->setProperty("name",x.name);o->setProperty("family",x.family);o->setProperty("role",x.role);o->setProperty("studyNotes",x.studyNotes);o->setProperty("language",langName(x.language));return juce::var(o);}
}
Boss2MusicKnowledgeBase::Boss2MusicKnowledgeBase(){buildCurriculum();buildReferences();buildInstruments();}
void Boss2MusicKnowledgeBase::buildCurriculum(){
 auto a=[this](const char*i,const char*t,const char*p,const char*s,const char*r,MusicLanguage l,MusicLevel v){lessonCatalog.push_back({i,t,p,s,r,l,v});};
 a("MUS-001","स्वर, सप्तक और श्रुति","स्वर-अभ्यास","सा रे ग म प ध नि; शुद्ध, कोमल, तीव्र; मंद्र, मध्य, तार सप्तक।","तानपुरा/ड्रोन पर सा पकड़ें और आरोह-अवरोह गुनगुनाएँ।",MusicLanguage::Common,MusicLevel::Foundation);
 a("MUS-002","लय, मात्रा और ताल","ताल-आधार","मात्रा, विभाग, सम, ताली, खाली, ठेका; विलंबित, मध्य, द्रुत।","कहरवा, दादरा, तीनताल और झपताल की गिनती करें।",MusicLanguage::Common,MusicLevel::Foundation);
 a("MUS-003","राग, स्केल और धुन","स्वर-संरचना","राग की पहचान, आरोह-अवरोह, वादी-संवादी और लोकधुन से अंतर।","राग-वाक्य और स्वतंत्र लोकधुन की तुलना करें।",MusicLanguage::Common,MusicLevel::Intermediate);
 a("MUS-004","गायकी के अलंकार","स्वर-सज्जा","आलाप, मींड, मुरकी, गमक, खटका और तान।","एक पंक्ति को सीधे और अलंकार सहित गाएँ।",MusicLanguage::Common,MusicLevel::Intermediate);
 a("HIN-001","हिन्दी गीत-रचना","गीत लेखन","मुखड़ा, अंतरा, हुक लाइन, तुक, मात्रा, भाव और उच्चारण।","चार पंक्तियों का मुखड़ा लिखकर शब्द-जोर चिन्हित करें।",MusicLanguage::Hindi,MusicLevel::Foundation);
 a("HIN-002","हिन्दी लोक और सुगम संगीत","शैली अध्ययन","कजरी, चैती, बिरहा, सोहर, भजन और लोकगीत।","एक लोकगीत का मुखड़ा-अंतरा और ताल-चक्र लिखें।",MusicLanguage::Hindi,MusicLevel::Intermediate);
 a("HIN-003","ग़ज़ल और भाव-गायकी","काव्य एवं गायन","शेर, मिसरा, रदीफ़, क़ाफ़िया, बहर का परिचय और अदायगी।","दो शेरों में रदीफ़-क़ाफ़िया पहचानकर धुन बनाएँ।",MusicLanguage::Hindi,MusicLevel::Advanced);
 a("HIN-004","आधुनिक/फिल्मी अरेंजमेंट","व्यवस्था","इंट्रो, मुखड़ा, अंतरा, ब्रिज, आउट्रो; स्ट्रिंग, पैड, बेस, ड्रम।","16-बार अरेंजमेंट का सेक्शन मैप बनाएँ।",MusicLanguage::Hindi,MusicLevel::Practical);
 a("ODI-001","ओड़िशी संगीत परिचय","परंपरा","ओड़िशी संगीत की स्वतंत्र ऐतिहासिक पहचान, राग, ताल और गायकी।","ओड़िशी गायन सुनकर स्वर-सज्जा और ताल नोट करें।",MusicLanguage::Odia,MusicLevel::Foundation);
 a("ODI-002","ओड़िया भक्ति और कीर्तन","भक्ति संगीत","जगन्नाथ भजन, जनाना, कीर्तन, सामूहिक गायन और संगति।","भजन में मुख्य गायन, प्रत्युत्तर और ताल-वाद्य पहचानें।",MusicLanguage::Odia,MusicLevel::Intermediate);
 a("ODI-003","ओड़िया काव्य-गीत रूप","रचना-विधा","गीतगोविन्द परंपरा, चम्पू, चौपदी, चउतीशा और छन्द।","रचना का पाठ-विभाजन और गेय पंक्तियों का उच्चारण मानचित्र बनाएँ।",MusicLanguage::Odia,MusicLevel::Advanced);
 a("ODI-004","ओड़िया उच्चारण और आधुनिक गीत","भाषा-गायन","मानक ओड़िया/क्षेत्रीय शब्द, स्वर-प्रवाह और आधुनिक अरेंजमेंट।","ओड़िया बोलों को भाषा बदले बिना गाने योग्य रखें।",MusicLanguage::Odia,MusicLevel::Practical);
 a("SAM-001","सम्बलपुरी/कोसली भाषा और गीत-भाव","भाषा-संरक्षण","पश्चिमी ओड़िशा की बोली, उच्चारण, मुहावरे और सांस्कृतिक संदर्भ।","स्थानीय वक्ता से बोल सत्यापित करें; अनावश्यक मानकीकरण न करें।",MusicLanguage::Sambalpuri,MusicLevel::Foundation);
 a("SAM-002","डालखाई और रसारकेली","लोक-शैली","नृत्य-संगीत, सामूहिक गायन, उत्सवी प्रसंग और लय।","दो प्रदर्शन सुनकर ताल, प्रवेश और नृत्य संकेतों की तुलना करें।",MusicLanguage::Sambalpuri,MusicLevel::Intermediate);
 a("SAM-003","कर्मा, हुमो-बाउली, कोइसाबाड़ी","लोक-परंपरा","कर्मा, हुमो-बाउली, कोइसाबाड़ी, झुमर और क्षेत्रीय रूप।","हर शैली का क्षेत्र, अवसर, स्रोत और वाद्य दर्ज करें।",MusicLanguage::Sambalpuri,MusicLevel::Intermediate);
 a("SAM-004","सम्बलपुरी ढोल और मादल","ताल-वाद्य","ढोल/मादल स्ट्रोक, बोल, आवर्तन और नृत्य-संबंध।","स्थानीय वादक से बोल सत्यापित करें; अनुमान को verified न कहें।",MusicLanguage::Sambalpuri,MusicLevel::Practical);
 a("SAM-005","निशान और ताशा","ताल-वाद्य","गहरी ध्वनि, तेज संगति और समूह वादन।","वाद्य ट्रैक सुनकर onset और आवर्तन चिह्नित करें।",MusicLanguage::Sambalpuri,MusicLevel::Practical);
 a("SAM-006","मुहुरी और लोक-धुन","सुषिर वाद्य","मुहुरी की मुख्य धुन, phrase, सांस और अलंकरण।","solo recording से phrase boundaries और स्वर-गति नोट करें।",MusicLanguage::Sambalpuri,MusicLevel::Advanced);
 a("SAM-007","लोकधुन से आधुनिक अरेंजमेंट","आधुनिक रूपांतरण","परंपरागत धुन/ताल को आधुनिक बेस, कीबोर्ड और ड्रम से जोड़ना।","एक motif पर acoustic और hybrid अरेंजमेंट बनाएँ।",MusicLanguage::Sambalpuri,MusicLevel::Practical);
 a("DAW-001","BPM, मीटर और MIDI समय","डिजिटल संगीत","BPM, time signature, PPQ, bar/beat/tick और quantization।","100–110 BPM पर 4/4 और 6/8 के अलग प्रोजेक्ट बनाएँ।",MusicLanguage::Common,MusicLevel::Practical);
 a("DAW-002","मेलोडी, कॉर्ड, बेस और पर्कशन","अरेंजमेंट","स्वतंत्र ट्रैक, रेंज, voice-leading और वाद्य भूमिका।","मुख्य धुन, बेस, हार्मनी और पर्कशन अलग MIDI ट्रैक में रखें।",MusicLanguage::Common,MusicLevel::Practical);
 a("DAW-003","ऑडियो से संगीत विश्लेषण","सुनना/विश्लेषण","टेम्पो, onset, pitch contour और instrument hypotheses; confidence।","हर BPM/scale/instrument के साथ confidence और verification रखें।",MusicLanguage::Common,MusicLevel::Advanced);
 a("DAW-004","मिक्सिंग, निर्यात और जाँच","उत्पादन","gain staging, EQ, pan, dynamics, loudness और MIDI checks।","FL Studio 20.7.2 में SwarPlug 3 के साथ प्रत्येक ट्रैक जाँचें।",MusicLanguage::Common,MusicLevel::Practical);
 a("ETH-001","स्रोत, अनुमति और कॉपीराइट","डेटा नैतिकता","YouTube उपलब्धता का अर्थ डाउनलोड/प्रशिक्षण/पुनर्वितरण की अनुमति नहीं।","हर रिकॉर्डिंग के मालिक, लाइसेंस, अनुमति और उपयोग-सीमा दर्ज करें।",MusicLanguage::Common,MusicLevel::Foundation);
}
void Boss2MusicKnowledgeBase::buildReferences(){
 const char* rights="Reference link only. Verify terms and obtain permission before downloading, training on, sampling or redistributing audio.";
 auto a=[this,rights](const char*i,const char*t,const char*u,const char*p,MusicLanguage l,MusicSourceKind k){referenceCatalog.push_back({i,t,u,p,rights,l,k});};
 a("YT-OLD-FOLK","INRECO Odia Sambalpuri Folk Songs","https://www.youtube.com/watch?v=1Cm_4GEhLAY","Historic/folk listening reference; verify credits per track.",MusicLanguage::Sambalpuri,MusicSourceKind::ReferenceRecording);
 a("YT-SAMB-ONLINE","Sambalpuri Online","https://www.youtube.com/@sambalpurionline","Modern and archival release references.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeChannel);
 a("YT-HOTMALEJEET","Hotmalejeet","https://www.youtube.com/@hotmalejeet","Kosli/Sambalpuri language and older song references.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeChannel);
 a("YT-SIDHARTH","Sidharth Sambalpuri","https://www.youtube.com/@sidharthsambalpuri","Modern repertoire references.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeChannel);
 a("YT-SIDHYA","Sidhya Music Sambalpuri","https://www.youtube.com/@sidhyamusicsambalpuri","Modern folk-influenced releases.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeChannel);
 a("YT-SUNDRANI","Sundrani Odia","https://www.youtube.com/@SundraniOdia","Odia/Sambalpuri catalogue references.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeChannel);
 a("YT-DHOL","Sambalpuri Dhol search","https://www.youtube.com/results?search_query=Sambalpuri+Dhol+traditional+playing+bols","Find isolated demos; validate strokes with local players.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeSearch);
 a("YT-NISHAN","Western Odisha Nishan search","https://www.youtube.com/results?search_query=Western+Odisha+Nishan+traditional+instrument+playing","Nishan demonstrations and ensemble context.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeSearch);
 a("YT-TASHA","Dalkhai Tasha search","https://www.youtube.com/results?search_query=Sambalpuri+Dalkhai+Tasha+playing","Tasha role in Dalkhai performances.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeSearch);
 a("YT-MUHURI","Odisha Muhuri solo search","https://www.youtube.com/results?search_query=Odisha+Muhuri+folk+instrument+solo","Clear melodic instrument references.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeSearch);
 a("YT-MADAL","Western Odisha Madal search","https://www.youtube.com/results?search_query=Western+Odisha+Madal+traditional+playing","Madal patterns; confirm instrument identity.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeSearch);
 a("YT-DALKHAI","Dalkhai and Karma performances","https://www.youtube.com/results?search_query=Sambalpuri+Dalkhai+Karma+traditional+live+performance","Compare dance cues, ensemble and vocal delivery.",MusicLanguage::Sambalpuri,MusicSourceKind::YouTubeSearch);
 a("PDF-SAMB","Sambalpuri dance and music research lead","https://www.google.com/search?q=%22An+Exploratory+Study+on+Sambalpuri+Dance+and+Music%22+PDF","Research lead; verify publisher, full text and licence.",MusicLanguage::Sambalpuri,MusicSourceKind::BookOrPaper);
 a("PDF-ODISSI","An Ode to Odissi Music","https://www.google.com/search?q=%22An+Ode+to+Odissi+Music%22+PDF","Odissi history and theory research lead.",MusicLanguage::Odia,MusicSourceKind::BookOrPaper);
 a("PDF-UUC","Utkal University Odissi Vocal syllabus","https://www.google.com/search?q=Utkal+University+of+Culture+Odissi+Vocal+syllabus+PDF","Curriculum lead for Odissi vocal and practical study.",MusicLanguage::Odia,MusicSourceKind::BookOrPaper);
 a("PDF-NIOS","NIOS Hindustani Music material","https://www.google.com/search?q=NIOS+Hindustani+Music+PDF","Foundation reference; prefer official hosted material.",MusicLanguage::Hindi,MusicSourceKind::BookOrPaper);
 a("PDF-IGNOU","IGNOU Hindustani Music material","https://www.google.com/search?q=IGNOU+Hindustani+Music+PDF","Foundation reference; prefer official hosted material.",MusicLanguage::Hindi,MusicSourceKind::BookOrPaper);
}
void Boss2MusicKnowledgeBase::buildInstruments(){
 auto a=[this](const char*i,const char*n,const char*f,const char*r,const char*s,MusicLanguage l){instrumentCatalog.push_back({i,n,f,r,s,l});};
 a("SAM-DHOL","ढोल","Percussion","मुख्य लोक-ताल और नृत्य pulse","स्थानीय stroke names/bol सत्यापित करें; generic drum mapping को पारंपरिक बोल न कहें।",MusicLanguage::Sambalpuri);
 a("SAM-MADAL","मादल","Percussion","लय-संगति","वाद्य-रूप और tuning क्षेत्र के अनुसार बदल सकते हैं।",MusicLanguage::Sambalpuri);
 a("SAM-NISHAN","निशान","Percussion","गहरी समूह-ताल","low-frequency attacks, resonance और ensemble placement का अध्ययन।",MusicLanguage::Sambalpuri);
 a("SAM-TASHA","ताशा","Percussion","तेज rhythmic decoration","rolls, accents और ensemble interaction अलग दर्ज करें।",MusicLanguage::Sambalpuri);
 a("SAM-MUHURI","मुहुरी","Wind","मुख्य melodic line","solo phrase, pitch contour और ornamentation पहचानें।",MusicLanguage::Sambalpuri);
 a("SAM-FLUTE","बाँसुरी","Wind","melodic response/fills","phrase length, breath gaps और pitch range नोट करें।",MusicLanguage::Sambalpuri);
 a("SAM-GINI","गिनी/झांझ","Metal percussion","ताल की झंकार","स्थानीय नाम और वास्तविक instrument type की पुष्टि करें।",MusicLanguage::Sambalpuri);
 a("ODI-MARDALA","मर्दल","Percussion","ओड़िशी ताल-संगति","ओड़िशी ताल-परंपरा को अलग अध्ययन में रखें।",MusicLanguage::Odia);
 a("IND-TABLA","तबला","Percussion","हिन्दुस्तानी ताल-संगति","बोल, कायदा, ठेका और लयकारी का अभ्यास।",MusicLanguage::Hindi);
 a("IND-DHOLAK","ढोलक","Percussion","लोकगीत/भजन ताल","क्षेत्रीय ठेकों और हाथ की तकनीक में अंतर रखें।",MusicLanguage::Hindi);
 a("IND-HARMONIUM","हारमोनियम","Keyboard/wind","स्वर-आधार और संगति","स्वर-शुद्धि और chordal use अलग समझें।",MusicLanguage::Common);
 a("IND-TANPURA","तानपुरा","Drone","स्वर-आधार","सुर पकड़ने के अभ्यास में उपयोग।",MusicLanguage::Common);
 a("IND-KEYS","कीबोर्ड/सिंथ","Electronic keyboard","आधुनिक harmonic layer","लोक-धुन को ढकने के बजाय support layer रखें।",MusicLanguage::Common);
 a("IND-BASS","बेस","Bass","harmonic foundation","root movement और rhythm pocket के अनुरूप रखें।",MusicLanguage::Common);
}
std::vector<MusicLesson> Boss2MusicKnowledgeBase::findLessons(const juce::String&q,MusicLanguage l)const{
 std::vector<MusicLesson> out;for(const auto&x:lessonCatalog){if(l!=MusicLanguage::Common&&x.language!=l&&x.language!=MusicLanguage::Common)continue;
 auto h=x.id+" "+x.title+" "+x.topic+" "+x.summary;if(q.trim().isEmpty()||h.containsIgnoreCase(q.trim()))out.push_back(x);}return out;}
const MusicLesson* Boss2MusicKnowledgeBase::findLesson(const juce::String&id)const noexcept{for(const auto&x:lessonCatalog)if(x.id==id)return &x;return nullptr;}
const MusicReference* Boss2MusicKnowledgeBase::findReference(const juce::String&id)const noexcept{for(const auto&x:referenceCatalog)if(x.id==id)return &x;return nullptr;}
bool Boss2MusicKnowledgeBase::recordAssessment(const juce::String&id,int score,const juce::String&notes){if(!findLesson(id)||score<0||score>100)return false;assessmentLog.push_back({id,juce::Time::getCurrentTime().toISO8601(true),notes,score,score>=70});return true;}
double Boss2MusicKnowledgeBase::completionPercent()const noexcept{if(lessonCatalog.empty())return 0;int n=0;for(const auto&x:lessonCatalog)if(std::any_of(assessmentLog.begin(),assessmentLog.end(),[&x](const MusicAssessment&a){return a.lessonId==x.id&&a.passed;}))++n;return 100.0*n/lessonCatalog.size();}
double Boss2MusicKnowledgeBase::averageScore()const noexcept{if(assessmentLog.empty())return 0;int n=0;for(const auto&x:assessmentLog)n+=x.score;return static_cast<double>(n)/assessmentLog.size();}
juce::String Boss2MusicKnowledgeBase::buildReport()const{return "BOSS-2 MUSIC VIDYA\nLessons: "+juce::String((int)lessonCatalog.size())+"\nReferences: "+juce::String((int)referenceCatalog.size())+"\nInstrument profiles: "+juce::String((int)instrumentCatalog.size())+"\nAssessments: "+juce::String((int)assessmentLog.size())+"\nCompletion: "+juce::String(completionPercent(),1)+"%\nAverage score: "+juce::String(averageScore(),1)+"\nPass threshold: 70/100\nUnverified musical analysis must remain marked unverified.";}
juce::var Boss2MusicKnowledgeBase::exportCatalog()const{auto*o=new juce::DynamicObject();juce::Array<juce::var>l,r,i;for(const auto&x:lessonCatalog)l.add(lessonVar(x));for(const auto&x:referenceCatalog)r.add(refVar(x));for(const auto&x:instrumentCatalog)i.add(instrumentVar(x));o->setProperty("schemaVersion",1);o->setProperty("module","BOSS-2 Music Vidya");o->setProperty("lessons",l);o->setProperty("references",r);o->setProperty("instruments",i);return juce::var(o);}
bool Boss2MusicKnowledgeBase::saveProgress(const juce::File&f,juce::String*e)const{if(f==juce::File()){if(e)*e="Invalid progress file.";return false;}auto*o=new juce::DynamicObject();juce::Array<juce::var>a;for(const auto&x:assessmentLog){auto*v=new juce::DynamicObject();v->setProperty("lessonId",x.lessonId);v->setProperty("assessedAt",x.assessedAt);v->setProperty("notes",x.notes);v->setProperty("score",x.score);v->setProperty("passed",x.passed);a.add(juce::var(v));}o->setProperty("schemaVersion",1);o->setProperty("assessments",a);auto parent=f.getParentDirectory();if(!parent.exists()&&!parent.createDirectory().wasOk()){if(e)*e="Cannot create progress folder.";return false;}bool ok=f.replaceWithText(juce::JSON::toString(juce::var(o),true));if(e)*e=ok?juce::String():juce::String("Could not write progress file.");return ok;}
bool Boss2MusicKnowledgeBase::loadProgress(const juce::File&f,juce::String*e){if(!f.existsAsFile()){if(e)*e="Progress file does not exist.";return false;}auto v=juce::JSON::parse(f.loadFileAsString());auto*o=v.getDynamicObject();if(!o||!o->hasProperty("assessments")||!o->getProperty("assessments").isArray()){if(e)*e="Invalid music progress JSON.";return false;}std::vector<MusicAssessment> loaded;for(const auto&row:*o->getProperty("assessments").getArray()){auto*x=row.getDynamicObject();if(!x)continue;auto id=x->getProperty("lessonId").toString();int score=(int)x->getProperty("score");if(findLesson(id)&&score>=0&&score<=100)loaded.push_back({id,x->getProperty("assessedAt").toString(),x->getProperty("notes").toString(),score,(bool)x->getProperty("passed")});}assessmentLog=std::move(loaded);if(e)e->clear();return true;}
}
