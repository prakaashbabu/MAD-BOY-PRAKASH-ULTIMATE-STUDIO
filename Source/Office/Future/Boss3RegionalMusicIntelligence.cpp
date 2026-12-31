#include "Boss3RegionalMusicIntelligence.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace mbp::office {
namespace {
constexpr int fftOrder=11, fftSize=1<<fftOrder, hop=fftSize/2;
bool finiteRange(double v,double lo,double hi){return std::isfinite(v)&&v>=lo&&v<=hi;}
double bandSimilarity(double value,double mean,double tolerance) {
    if(tolerance<=0.0||!std::isfinite(value)||!std::isfinite(mean))return -1.0;
    return std::exp(-0.5*std::pow((value-mean)/tolerance,2.0));
}
juce::String jsonString(const juce::var& v,const juce::Identifier& key) { return v.getProperty(key,{}).toString().trim(); }
bool isHttpSourceUrl(const juce::String& value) {
    const auto url=value.trim();
    if(url.containsAnyOf(" \t\r\n")) return false;
    if(!url.startsWithIgnoreCase("https://")&&!url.startsWithIgnoreCase("http://")) return false;
    auto authority=url.fromFirstOccurrenceOf("://",false,false);
    const int boundary=authority.indexOfAnyOf("/?#");
    if(boundary>=0) authority=authority.substring(0,boundary);
    if(authority.isEmpty()||authority.startsWith(".")||authority.endsWith(".")
       ||authority.contains("@")||!authority.contains(".")
       ||!authority.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:[]"))
        return false;
    return true;
}
void readStringArray(const juce::var& object,const juce::Identifier& key,juce::StringArray& out) {
    const auto value=object.getProperty(key,{});
    if(const auto* array=value.getArray())for(const auto& item:*array){const auto s=item.toString().trim();if(s.isNotEmpty())out.add(s);}
}

bool safeRelativeAudioPath(const juce::String& input,juce::String& normalised) {
    normalised=input.trim().replaceCharacter('\\','/');
    if(normalised.isEmpty()||normalised.startsWith("/")||normalised.contains(":")||normalised.contains("//")) return false;
    juce::StringArray segments;segments.addTokens(normalised,"/","");
    if(segments.isEmpty()) return false;
    for(const auto& segment:segments) if(segment.isEmpty()||segment=="."||segment=="..") return false;
    return true;
}
bool readFiniteNumber(const juce::var& object,const juce::Identifier& key,double& result) {
    const auto value=object.getProperty(key,{});
    if(!value.isInt()&&!value.isInt64()&&!value.isDouble()) return false;
    result=(double)value;
    return std::isfinite(result);
}
}

bool Boss3RegionalMusicIntelligence::validateSampleAnnotation(const RegionalSampleAnnotation& a,juce::String& reason) {
    juce::String normalisedPath;
    const bool safeRelativePath=safeRelativeAudioPath(a.audioRelativePath,normalisedPath);
    if(a.sampleId.trim().isEmpty()||a.tradition.trim().isEmpty()||a.formName.trim().isEmpty()
       ||a.talaName.trim().isEmpty()||!safeRelativePath) {
        reason="Sample ID, tradition, form, tala and a safe relative audio path are required.";return false;
    }
    if(a.audioSha256.length()!=64||!a.audioSha256.containsOnly("0123456789abcdefABCDEF")) {
        reason="Audio asset SHA-256 must contain exactly 64 hexadecimal characters.";return false;
    }
    if(!std::isfinite(a.durationSeconds)||a.durationSeconds<=0.0||a.durationSeconds>86400.0) {
        reason="Sample duration must be finite and between 0 and 86400 seconds.";return false;
    }
    if(a.sourceTitle.trim().isEmpty()||a.sourceCreator.trim().isEmpty()||a.sourceLocation.trim().isEmpty()
       ||!isHttpSourceUrl(a.sourceUrl)) {
        reason="Sample source title, creator, location and canonical HTTP(S) URL are required.";return false;
    }
    if(a.rightsStatus!="granted"&&a.rightsStatus!="public_domain"&&a.rightsStatus!="licensed") {
        reason="Explicit granted, public_domain or licensed audio rights status is required.";return false;
    }
    if(a.reviewStatus!="reviewed"||a.reviewer.trim().isEmpty()) {
        reason="A named reviewer and reviewed status are required before annotation use.";return false;
    }
    if(a.events.size()<2) { reason="At least two timestamped rhythm events are required.";return false; }
    double previous=-1.0;
    for(const auto& event:a.events) {
        if(!std::isfinite(event.timeSeconds)||event.timeSeconds<0.0||event.timeSeconds>=a.durationSeconds
           ||event.timeSeconds<=previous||event.beatIndex<1||event.vibhagIndex<1||event.bol.trim().isEmpty()) {
            reason="Rhythm events need increasing in-range timestamps, positive beat/vibhag indices and a non-empty bol.";return false;
        }
        previous=event.timeSeconds;
    }
    reason="Reviewed sample annotation metadata and rhythm-event sequence are valid.";
    return true;
}


bool Boss3RegionalMusicIntelligence::loadSampleAnnotations(const juce::File& file,
    juce::Array<RegionalSampleAnnotation>& annotations,juce::String& report) {
    annotations.clear();
    if(!file.existsAsFile()||file.getSize()<=0||file.getSize()>8*1024*1024) {
        report="Annotation JSON must exist and be between 1 byte and 8 MiB.";return false;
    }
    juce::var root;
    const auto parseResult=juce::JSON::parse(file.loadFileAsString(),root);
    if(parseResult.failed()||!root.isObject()) { report="Invalid annotation JSON object.";return false; }
    const auto arrayValue=root.getProperty("annotations",{});
    const auto* array=arrayValue.getArray();
    if(array==nullptr||array->isEmpty()||array->size()>10000) {
        report="JSON must contain 1 to 10000 annotations.";return false;
    }
    juce::Array<RegionalSampleAnnotation> accepted;
    juce::StringArray ids;
    int rejected=0;
    for(const auto& item:*array) {
        if(!item.isObject()) { ++rejected;continue; }
        RegionalSampleAnnotation a;
        a.sampleId=jsonString(item,"sampleId");a.tradition=jsonString(item,"tradition");
        a.formName=jsonString(item,"formName");a.talaName=jsonString(item,"talaName");
        a.audioRelativePath=jsonString(item,"audioRelativePath");a.audioSha256=jsonString(item,"audioSha256");
        a.sourceTitle=jsonString(item,"sourceTitle");a.sourceCreator=jsonString(item,"sourceCreator");
        a.sourceLocation=jsonString(item,"sourceLocation");a.sourceUrl=jsonString(item,"sourceUrl");
        a.rightsStatus=jsonString(item,"rightsStatus");a.reviewer=jsonString(item,"reviewer");
        a.reviewStatus=jsonString(item,"reviewStatus");
        if(!readFiniteNumber(item,"durationSeconds",a.durationSeconds)) { ++rejected;continue; }
        const auto eventsValue=item.getProperty("events",{});
        const auto* events=eventsValue.getArray();
        if(events==nullptr||events->size()>100000) { ++rejected;continue; }
        bool malformed=false;
        for(const auto& eventValue:*events) {
            if(!eventValue.isObject()) { malformed=true;break; }
            RegionalRhythmEvent event;
            if(!readFiniteNumber(eventValue,"timeSeconds",event.timeSeconds)) { malformed=true;break; }
            const auto beat=eventValue.getProperty("beatIndex",{});
            const auto vibhag=eventValue.getProperty("vibhagIndex",{});
            if((!beat.isInt()&&!beat.isInt64())||(!vibhag.isInt()&&!vibhag.isInt64())) { malformed=true;break; }
            event.beatIndex=(int)beat;event.vibhagIndex=(int)vibhag;
            event.bol=jsonString(eventValue,"bol");
            const auto sam=eventValue.getProperty("isSam",false);
            if(!sam.isBool()) { malformed=true;break; }
            event.isSam=(bool)sam;
            a.events.add(event);
        }
        juce::String reason;
        if(malformed||!validateSampleAnnotation(a,reason)||ids.contains(a.sampleId)) { ++rejected;continue; }
        ids.add(a.sampleId);accepted.add(a);
    }
    if(rejected!=0||accepted.size()!=array->size()) {
        report="Annotation set rejected atomically: "+juce::String(rejected)+" invalid or duplicate record(s).";
        return false;
    }
    annotations=accepted;
    report="Loaded "+juce::String(annotations.size())+" reviewed annotation(s). Metadata passed; audio assets still require SHA-256 verification.";
    return !annotations.isEmpty();
}

bool Boss3RegionalMusicIntelligence::resolveAndVerifySampleAsset(const juce::File& corpusRoot,
    const RegionalSampleAnnotation& annotation,juce::File& resolvedAudioFile,juce::String& report) {
    resolvedAudioFile=juce::File();
    juce::String reason,relative;
    if(!validateSampleAnnotation(annotation,reason)) { report="Annotation rejected: "+reason;return false; }
    if(!corpusRoot.isDirectory()) { report="Corpus root must be an existing directory.";return false; }
    if(!safeRelativeAudioPath(annotation.audioRelativePath,relative)) { report="Unsafe relative audio path.";return false; }
    const auto candidate=corpusRoot.getChildFile(relative);
    if(!candidate.existsAsFile()||candidate.getSize()<=0||candidate.getSize()>1024LL*1024LL*1024LL
       ||!candidate.isAChildOf(corpusRoot)) {
        report="Audio asset is missing, oversized or outside the corpus root.";return false;
    }
    const juce::SHA256 digest(candidate);
    if(!digest.toHexString().equalsIgnoreCase(annotation.audioSha256)) {
        report="Audio asset SHA-256 does not match the reviewed annotation.";return false;
    }
    resolvedAudioFile=candidate;
    report="Audio asset path and SHA-256 verified.";
    return true;
}

bool Boss3RegionalMusicIntelligence::validateProfile(const RegionalMusicProfile& p,juce::String& reason) {
    if(p.profileId.trim().isEmpty()||p.tradition.trim().isEmpty()||p.styleName.trim().isEmpty()){reason="Profile ID, tradition and style name are required.";return false;}
    if(p.reviewStatus!="reviewed"){reason="Only source-reviewed profiles may participate in style matching.";return false;}
    if(p.sourceTitle.trim().isEmpty()||p.sourceCreator.trim().isEmpty()||p.sourceLocation.trim().isEmpty()){
        reason="Source title, creator and source location are required for provenance.";return false;
    }
    if(!isHttpSourceUrl(p.sourceUrl)){
        reason="A canonical HTTP(S) source URL is required for independent provenance verification.";return false;
    }
    if(!p.sourceSha256.isEmpty()&&(p.sourceSha256.length()!=64||!p.sourceSha256.containsOnly("0123456789abcdefABCDEF"))){
        reason="Source SHA-256 must contain exactly 64 hexadecimal characters.";return false;
    }
    if(p.tempoMinBpm!=0.0||p.tempoMaxBpm!=0.0){
        if(!finiteRange(p.tempoMinBpm,1.0,400.0)||!finiteRange(p.tempoMaxBpm,p.tempoMinBpm,400.0)){
            reason="Tempo range must be a valid 1–400 BPM interval.";return false;
        }
    }
    if(!std::isfinite(p.spectralCentroidMeanHz)||p.spectralCentroidMeanHz<0.0
       ||!std::isfinite(p.onsetRateMean)||p.onsetRateMean<0.0
       ||!std::isfinite(p.spectralCentroidToleranceHz)||p.spectralCentroidToleranceHz<0.0
       ||!std::isfinite(p.onsetRateTolerance)||p.onsetRateTolerance<0.0){
        reason="Audio descriptor means must be finite and non-negative; tolerances must be finite and non-negative.";return false;
    }
    reason="Profile provenance and descriptor fields are valid.";return true;
}

RegionalMusicResult Boss3RegionalMusicIntelligence::analyseAudio(const juce::AudioBuffer<float>& audio,double sr,
    const juce::Array<RegionalMusicProfile>& profiles) {
    RegionalMusicResult result;
    if(audio.getNumChannels()<1||audio.getNumSamples()<fftSize||!finiteRange(sr,8000.0,384000.0))return result;
    const int n=audio.getNumSamples(),channels=audio.getNumChannels();
    std::vector<float> mono((size_t)n,0.0f);
    for(int ch=0;ch<channels;++ch){const auto* p=audio.getReadPointer(ch);for(int i=0;i<n;++i)if(std::isfinite(p[i]))mono[(size_t)i]+=p[i]/(float)channels;}
    double energy=0.0;for(float x:mono)energy+=(double)x*x;
    result.audio.durationSeconds=(double)n/sr;result.audio.rms=std::sqrt(energy/juce::jmax(1,n));
    juce::dsp::FFT fft(fftOrder);std::vector<float> data((size_t)fftSize*2,0.0f);
    double totalMagnitude=0.0,weightedHz=0.0,low=0.0,mid=0.0,high=0.0;
    std::vector<double> frameRms;
    for(int offset=0;offset+fftSize<=n;offset+=hop){
        std::fill(data.begin(),data.end(),0.0f);double frameEnergy=0.0;
        for(int i=0;i<fftSize;++i){const float x=mono[(size_t)(offset+i)];frameEnergy+=(double)x*x;data[(size_t)i]=(float)(x*(0.5-0.5*std::cos(juce::MathConstants<double>::twoPi*i/(fftSize-1))));}
        frameRms.push_back(std::sqrt(frameEnergy/fftSize));fft.performFrequencyOnlyForwardTransform(data.data());
        for(int bin=1;bin<fftSize/2;++bin){const double hz=(double)bin*sr/fftSize;const double mag=data[(size_t)bin];if(hz<30.0||hz>16000.0)continue;
            totalMagnitude+=mag;weightedHz+=hz*mag;
            if(hz<250.0)low+=mag;else if(hz<2500.0)mid+=mag;else high+=mag;
        }
    }
    result.audio.spectralCentroidHz=totalMagnitude>0.0?weightedHz/totalMagnitude:0.0;
    const double bandTotal=low+mid+high;
    if(bandTotal>0.0){result.audio.lowBandEnergy=low/bandTotal;result.audio.midBandEnergy=mid/bandTotal;result.audio.highBandEnergy=high/bandTotal;}
    int onsetCount=0;double mean=0.0,variance=0.0;
    for(double v:frameRms)mean+=v;
    if(!frameRms.empty())mean/=frameRms.size();
    for(double v:frameRms)variance+=(v-mean)*(v-mean);
    if(!frameRms.empty())variance=std::sqrt(variance/frameRms.size());
    for(size_t i=1;i<frameRms.size();++i)if(frameRms[i]-frameRms[i-1]>variance*0.65&&frameRms[i]-frameRms[i-1]>1.0e-5)++onsetCount;
    const double frameSeconds=(double)hop/sr;
    result.audio.onsetRatePerSecond=result.audio.durationSeconds>0.0?onsetCount/result.audio.durationSeconds:0.0;
    // This rough pulse proxy is intentionally not used to name a regional style.
    if(frameRms.size()>12){
        double best=0.0;int bestLag=0;
        const int minLag=juce::jmax(1,(int)(0.30/frameSeconds)),maxLag=juce::jmin((int)frameRms.size()/2,(int)(1.33/frameSeconds));
        for(int lag=minLag;lag<=maxLag;++lag){double corr=0.0,norm=0.0;for(int i=lag;i<(int)frameRms.size();++i){const double a=frameRms[(size_t)i]-mean,b=frameRms[(size_t)(i-lag)]-mean;corr+=a*b;norm+=a*a;}if(norm>0.0)corr/=norm;if(corr>best){best=corr;bestLag=lag;}}
        if(bestLag>0)result.audio.estimatedTempoBpm=60.0/(bestLag*frameSeconds);
    }
    for(const auto& profile:profiles){
        juce::String reason;if(!validateProfile(profile,reason))continue;
        double sum=0.0;int count=0;juce::String evidence;
        if(profile.tempoMinBpm>0.0&&profile.tempoMaxBpm>=profile.tempoMinBpm&&result.audio.estimatedTempoBpm>0.0){
            const double center=(profile.tempoMinBpm+profile.tempoMaxBpm)*0.5;
            const double half=juce::jmax(1.0,(profile.tempoMaxBpm-profile.tempoMinBpm)*0.5);
            const double score=result.audio.estimatedTempoBpm>=profile.tempoMinBpm&&result.audio.estimatedTempoBpm<=profile.tempoMaxBpm?1.0:std::exp(-0.5*std::pow((result.audio.estimatedTempoBpm-center)/half,2.0));
            sum+=score;++count;evidence<<"tempo proxy "<<juce::String(score,2)<<"; ";
        }
        const double centroid=bandSimilarity(result.audio.spectralCentroidHz,profile.spectralCentroidMeanHz,profile.spectralCentroidToleranceHz);
        if(centroid>=0.0){sum+=centroid;++count;evidence<<"spectral centroid "<<juce::String(centroid,2)<<"; ";}
        const double onset=bandSimilarity(result.audio.onsetRatePerSecond,profile.onsetRateMean,profile.onsetRateTolerance);
        if(onset>=0.0){sum+=onset;++count;evidence<<"onset-rate proxy "<<juce::String(onset,2)<<"; ";}
        if(count==0)continue;
        RegionalProfileMatch match;match.profileId=profile.profileId;match.tradition=profile.tradition;
        match.styleName=profile.styleName;match.confidence=juce::jlimit(0.0,1.0,sum/count);match.evidence=evidence;
        result.matches.add(match);
    }
    std::sort(result.matches.begin(),result.matches.end(),[](const RegionalProfileMatch& a,const RegionalProfileMatch& b){return a.confidence>b.confidence;});
    return result;
}

RegionalTextReview Boss3RegionalMusicIntelligence::reviewText(const juce::String& text) {
    RegionalTextReview r;r.utf8Bytes=text.getNumBytesAsUTF8();
    for(int i=0;i<text.length();++i){const juce_wchar c=text[i];++r.codePointCount;
        if(c>=0x0B00&&c<=0x0B7F)++r.odiaScriptCount;
        else if(c>=0x0900&&c<=0x097F)++r.devanagariScriptCount;
        else if((c>='A'&&c<='Z')||(c>='a'&&c<='z'))++r.latinLetterCount;
    }
    return r;
}
juce::String RegionalTextReview::summary() const {
    return "UTF-8 bytes: "+juce::String(utf8Bytes)+"; code points: "+juce::String(codePointCount)
        +"; Odia-script characters: "+juce::String(odiaScriptCount)
        +"; Devanagari-script characters: "+juce::String(devanagariScriptCount)
        +"; Latin letters: "+juce::String(latinLetterCount)
        +". Script counts are not proof of language, dialect, authorship or musical tradition.";
}

bool Boss3RegionalMusicIntelligence::loadProfiles(const juce::File& file,juce::Array<RegionalMusicProfile>& profiles,juce::String& report) {
    profiles.clear();
    if(!file.existsAsFile()||file.getSize()<=0||file.getSize()>4*1024*1024){report="Profile JSON must exist and be between 1 byte and 4 MiB.";return false;}
    juce::var root;const auto parsed=juce::JSON::parse(file.loadFileAsString(),root);
    if(parsed.failed()||!root.isObject()){report="Invalid regional profile JSON object.";return false;}
    const auto profilesValue=root.getProperty("profiles",{});
    const auto* array=profilesValue.getArray();
    if(array==nullptr){report="JSON must contain a profiles array.";return false;}
    int rejected=0;
    for(const auto& item:*array){
        if(!item.isObject()){++rejected;continue;}
        RegionalMusicProfile p;
        p.profileId=jsonString(item,"id");p.tradition=jsonString(item,"tradition");p.styleName=jsonString(item,"style");
        p.eraLabel=jsonString(item,"era");p.sourceTitle=jsonString(item,"sourceTitle");p.sourceCreator=jsonString(item,"sourceCreator");
        p.sourceLocation=jsonString(item,"sourceLocation");p.sourceUrl=jsonString(item,"sourceUrl");p.sourceDate=jsonString(item,"sourceDate");p.sourceSha256=jsonString(item,"sourceSha256");
        p.reviewStatus=jsonString(item,"reviewStatus");
        readStringArray(item,"languageTags",p.languageTags);readStringArray(item,"formTags",p.formTags);
        readStringArray(item,"instrumentTags",p.instrumentTags);readStringArray(item,"referenceTerms",p.referenceTerms);
        p.tempoMinBpm=(double)item.getProperty("tempoMinBpm",0.0);p.tempoMaxBpm=(double)item.getProperty("tempoMaxBpm",0.0);
        p.spectralCentroidMeanHz=(double)item.getProperty("spectralCentroidMeanHz",0.0);
        p.spectralCentroidToleranceHz=(double)item.getProperty("spectralCentroidToleranceHz",0.0);
        p.onsetRateMean=(double)item.getProperty("onsetRateMean",0.0);p.onsetRateTolerance=(double)item.getProperty("onsetRateTolerance",0.0);
        juce::String reason;if(validateProfile(p,reason))profiles.add(p);else ++rejected;
    }
    report="Loaded "+juce::String(profiles.size())+" reviewed regional profiles; rejected "+juce::String(rejected)+".";
    return profiles.size()>0;
}
}
