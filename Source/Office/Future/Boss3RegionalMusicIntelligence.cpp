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
void readStringArray(const juce::var& object,const juce::Identifier& key,juce::StringArray& out) {
    const auto value=object.getProperty(key,{});
    if(const auto* array=value.getArray())for(const auto& item:*array){const auto s=item.toString().trim();if(s.isNotEmpty())out.add(s);}
}
}

bool Boss3RegionalMusicIntelligence::validateProfile(const RegionalMusicProfile& p,juce::String& reason) {
    if(p.profileId.trim().isEmpty()||p.tradition.trim().isEmpty()||p.styleName.trim().isEmpty()){reason="Profile ID, tradition and style name are required.";return false;}
    if(p.reviewStatus!="reviewed"&&p.reviewStatus!="source-backed"&&p.reviewStatus!="candidate"){reason="Profile status must be reviewed, source-backed or candidate.";return false;}
    if(p.sourceTitle.trim().isEmpty()||p.sourceCreator.trim().isEmpty()||p.sourceLocation.trim().isEmpty()){
        reason="Source title, creator and source location are required for provenance.";return false;
    }
    if(!p.sourceSha256.isEmpty()&&(p.sourceSha256.length()!=64||!p.sourceSha256.containsOnly("0123456789abcdefABCDEF"))){
        reason="Source SHA-256 must contain exactly 64 hexadecimal characters.";return false;
    }
    if((p.tempoMinBpm>0.0||p.tempoMaxBpm>0.0)&&
       (!finiteRange(p.tempoMinBpm,1.0,400.0)||!finiteRange(p.tempoMaxBpm,p.tempoMinBpm,400.0))){
        reason="Tempo range must be a valid 1–400 BPM interval.";return false;
    }
    if(!finiteRange(p.spectralCentroidMeanHz,0.0,20000.0)
       || !finiteRange(p.spectralCentroidToleranceHz,0.0,20000.0)
       || !finiteRange(p.onsetRateMean,0.0,100.0)
       || !finiteRange(p.onsetRateTolerance,0.0,100.0)){
        reason="Audio descriptor means and tolerances must be finite and within supported ranges.";return false;
    }
    const bool hasTempo = p.tempoMinBpm > 0.0 && p.tempoMaxBpm >= p.tempoMinBpm;
    const bool hasCentroid = p.spectralCentroidMeanHz > 0.0 && p.spectralCentroidToleranceHz > 0.0;
    const bool hasOnset = p.onsetRateTolerance > 0.0;
    if (!hasTempo && !hasCentroid && !hasOnset){
        reason="At least one usable acoustic descriptor (tempo, spectral centroid or onset rate) is required.";return false;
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
        match.confidenceLabel=profile.reviewStatus=="reviewed"?"reviewed reference":(profile.reviewStatus=="source-backed"?"source-backed candidate":"unverified candidate");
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
juce::String RegionalMusicResult::summary() const {
    juce::String report = "Duration: " + juce::String(audio.durationSeconds, 2)
        + "s; RMS: " + juce::String(audio.rms, 4)
        + "; spectral centroid: " + juce::String(audio.spectralCentroidHz, 1)
        + " Hz; onset-rate proxy: " + juce::String(audio.onsetRatePerSecond, 2)
        + "/s; low/mid/high spectral ratios: "
        + juce::String(audio.lowBandEnergy, 2) + "/"
        + juce::String(audio.midBandEnergy, 2) + "/"
        + juce::String(audio.highBandEnergy, 2)
        + "; rough pulse: " + juce::String(audio.estimatedTempoBpm, 1)
        + " BPM; candidate profile matches: " + juce::String(matches.size());
    for (int i = 0; i < juce::jmin(3, matches.size()); ++i) {
        const auto& match = matches.getReference(i);
        report << "; " << match.tradition << " / " << match.styleName
               << " confidence " << juce::String(match.confidence, 2)
               << " [" << match.confidenceLabel << "]";
    }
    report << ". Acoustic profile matches are candidates, not authoritative regional identifications.";
    return report;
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
    juce::StringArray acceptedIds;
    for(const auto& item:*array){
        if(!item.isObject()){++rejected;continue;}
        RegionalMusicProfile p;
        p.profileId=jsonString(item,"id");p.tradition=jsonString(item,"tradition");p.styleName=jsonString(item,"style");
        p.eraLabel=jsonString(item,"era");p.sourceTitle=jsonString(item,"sourceTitle");p.sourceCreator=jsonString(item,"sourceCreator");
        p.sourceLocation=jsonString(item,"sourceLocation");p.sourceDate=jsonString(item,"sourceDate");p.sourceSha256=jsonString(item,"sourceSha256");
        p.reviewStatus=jsonString(item,"reviewStatus");
        readStringArray(item,"languageTags",p.languageTags);readStringArray(item,"formTags",p.formTags);
        readStringArray(item,"instrumentTags",p.instrumentTags);readStringArray(item,"referenceTerms",p.referenceTerms);
        p.tempoMinBpm=(double)item.getProperty("tempoMinBpm",0.0);p.tempoMaxBpm=(double)item.getProperty("tempoMaxBpm",0.0);
        p.spectralCentroidMeanHz=(double)item.getProperty("spectralCentroidMeanHz",0.0);
        p.spectralCentroidToleranceHz=(double)item.getProperty("spectralCentroidToleranceHz",0.0);
        p.onsetRateMean=(double)item.getProperty("onsetRateMean",0.0);p.onsetRateTolerance=(double)item.getProperty("onsetRateTolerance",0.0);
        juce::String reason;
        if(validateProfile(p,reason) && !acceptedIds.contains(p.profileId)){
            acceptedIds.add(p.profileId);
            profiles.add(p);
        }else ++rejected;
    }
    report="Loaded "+juce::String(profiles.size())+" source-backed/candidate regional profiles; rejected "+juce::String(rejected)+".";
    return profiles.size()>0;
}
}