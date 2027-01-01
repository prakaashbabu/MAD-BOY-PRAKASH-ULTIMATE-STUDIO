#include "Boss3IndianClassicalIntelligence.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <vector>

namespace mbp::office {
namespace {
constexpr int fftOrder = 12;
constexpr int fftSize = 1 << fftOrder;
constexpr int hop = fftSize / 4;
const char* swaras[12] = {"S","r","R","g","G","m","M","P","d","D","n","N"};
const char* notes[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

struct Frame { double rms=0.0; int midi=-1; std::array<double,12> chroma{}; };
bool hasReviewedProvenance(const juce::String& title, const juce::String& creator,
    const juce::String& location, const juce::String& status)
{
    return title.trim().isNotEmpty() && creator.trim().isNotEmpty()
        && location.trim().isNotEmpty()
        && (status == "reviewed" || status == "source-backed" || status == "candidate");
}
juce::String provenanceLabel(const juce::String& title, const juce::String& creator,
    const juce::String& location)
{
    return title.trim() + " — " + creator.trim() + " (" + location.trim() + ")";
}
bool isValidRagaStructure(const IndianRagaProfile& profile)
{
    if (profile.name.trim().isEmpty() || profile.allowedSwaraSemitones.isEmpty()
        || profile.allowedSwaraSemitones.size() > 12)
        return false;

    std::set<int> allowed;
    for (int swara : profile.allowedSwaraSemitones)
        if (swara < 0 || swara >= 12 || !allowed.insert(swara).second)
            return false;

    const auto validPhrase = [&allowed](const juce::Array<int>& phrase)
    {
        if (!phrase.isEmpty() && phrase.size() < 2)
            return false;
        for (int swara : phrase)
            if (allowed.count(swara) == 0)
                return false;
        return true;
    };
    return validPhrase(profile.aroha) && validPhrase(profile.avaroha);
}
bool isValidTalaStructure(const IndianTalaProfile& profile)
{
    const int matras = profile.matraAccentWeights.size();
    if (matras < 3 || matras > 32 || profile.samMatraIndex < 0
        || profile.samMatraIndex >= matras
        || (!profile.bols.isEmpty() && profile.bols.size() != matras))
        return false;

    for (double weight : profile.matraAccentWeights)
        if (!std::isfinite(weight) || weight < 0.0 || weight > 1.0)
            return false;

    int previous = -1;
    for (int start : profile.vibhagStarts)
    {
        if (start < 0 || start >= matras || start <= previous)
            return false;
        previous = start;
    }
    return profile.vibhagStarts.isEmpty() || profile.vibhagStarts[0] == 0;
}
std::vector<float> monoOf(const juce::AudioBuffer<float>& audio) {
    std::vector<float> mono((size_t)audio.getNumSamples(),0.0f);
    if(audio.getNumChannels()<1)return mono;
    const float scale=1.0f/(float)audio.getNumChannels();
    for(int ch=0;ch<audio.getNumChannels();++ch) {
        const auto* p=audio.getReadPointer(ch);
        for(int i=0;i<audio.getNumSamples();++i) if(std::isfinite(p[i]))mono[(size_t)i]+=p[i]*scale;
    }
    return mono;
}
std::vector<Frame> extract(const std::vector<float>& mono,double sr) {
    std::vector<Frame> out;
    if(sr<=0.0||mono.size()<(size_t)fftSize)return out;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> data((size_t)fftSize*2,0.0f);
    for(int offset=0;offset+fftSize<=(int)mono.size();offset+=hop) {
        std::fill(data.begin(),data.end(),0.0f);
        double energy=0.0;
        for(int i=0;i<fftSize;++i) {
            const float x=mono[(size_t)(offset+i)]; energy+=(double)x*x;
            data[(size_t)i]=(float)(x*(0.5-0.5*std::cos(juce::MathConstants<double>::twoPi*i/(fftSize-1))));
        }
        fft.performFrequencyOnlyForwardTransform(data.data());
        Frame f; f.rms=std::sqrt(energy/fftSize);
        float maxMag=0.0f;int maxBin=-1;
        for(int bin=2;bin<fftSize/2-1;++bin) {
            const double hz=(double)bin*sr/fftSize;
            const float mag=data[(size_t)bin];
            if(hz<65.0||hz>1400.0)continue;
            if(mag>maxMag){maxMag=mag;maxBin=bin;}
            if(mag>=data[(size_t)bin-1]&&mag>data[(size_t)bin+1]) {
                const int midi=(int)std::lround(69.0+12.0*std::log2(hz/440.0));
                const int pc=(midi%12+12)%12;
                f.chroma[(size_t)pc]+=mag;
            }
        }
        if(maxBin>0) {
            const double hz=(double)maxBin*sr/fftSize;
            const int midi=(int)std::lround(69.0+12.0*std::log2(hz/440.0));
            if(midi>=36&&midi<=96)f.midi=midi;
        }
        out.push_back(f);
    }
    return out;
}
double cosineSimilarity(const std::array<double,12>& a,const std::array<double,12>& b) {
    double dot=0.0,aa=0.0,bb=0.0;
    for(int i=0;i<12;++i){dot+=a[(size_t)i]*b[(size_t)i];aa+=a[(size_t)i]*a[(size_t)i];bb+=b[(size_t)i]*b[(size_t)i];}
    return dot/std::sqrt(juce::jmax(1.0e-18,aa*bb));
}
}

juce::String IndianClassicalResult::summary() const {
    juce::String s="Tonic: ";
    s<<(tonicMidi>=0?juce::String(notes[(tonicMidi%12+12)%12])+" (MIDI "+juce::String(tonicMidi)+")":"undetermined");
    s<<" confidence "<<juce::String(tonicConfidence,2)<<"; observed swaras: "<<observedSwaraSet;
    s<<"; raga candidate: "<<(ragaCandidate.isNotEmpty()?ragaCandidate:"not assigned")
     <<" ("<<juce::String(ragaConfidence,2)<<"); tala candidate: "
     <<(talaCandidate.isNotEmpty()?talaCandidate:"not assigned")
     <<" ("<<juce::String(talaConfidence,2)<<")";
    if(ragaSource.isNotEmpty())s<<"; raga profile source: "<<ragaSource;
    if(talaSource.isNotEmpty())s<<"; tala profile source: "<<talaSource;
    if(estimatedBeatBpm>0.0)s<<"; pulse estimate "<<juce::String(estimatedBeatBpm,1)<<" BPM";
    if(ragaPhraseConfidence>0.0)s<<"; phrase grammar "<<juce::String(ragaPhraseConfidence,2);
    if(cycleMatras>0)s<<"; cycle "<<juce::String(cycleMatras)<<" matras, sam estimate "<<juce::String(samMatraIndex+1);
    if(!vibhagStarts.isEmpty()){s<<"; vibhag accent positions ";for(int i=0;i<vibhagStarts.size();++i){if(i>0)s<<",";s<<juce::String(vibhagStarts[i]+1);}}
    if(layakariRatio>0)s<<"; layakari proxy "<<layakariLabel;
    s<<". Acoustic estimates only; named traditions remain candidate matches.";
    return s;
}

IndianClassicalResult Boss3IndianClassicalIntelligence::analyse(const juce::AudioBuffer<float>& audio,double sr,
    int tonicMidiHint,const juce::Array<IndianRagaProfile>& ragas,const juce::Array<IndianTalaProfile>& talas) {
    IndianClassicalResult result;
    if(audio.getNumChannels()<1||audio.getNumSamples()<fftSize||!std::isfinite(sr)||sr<=0.0)return result;
    const auto frames=extract(monoOf(audio),sr);
    if(frames.empty())return result;
    std::array<double,12> chroma{};double total=0.0;
    for(const auto& f:frames)for(int pc=0;pc<12;++pc){chroma[(size_t)pc]+=f.chroma[(size_t)pc];total+=f.chroma[(size_t)pc];}
    // Silence (or audio with no usable pitched energy) must not be labelled as C by the tie-breaker.
    if (!std::isfinite(total) || total <= 1.0e-12)
        return result;
    int tonicPc=-1;
    if(tonicMidiHint>=0&&tonicMidiHint<=127)tonicPc=tonicMidiHint%12;
    else {
        double best=-1.0,second=-1.0;int bestPc=-1;
        for(int pc=0;pc<12;++pc) {
            const double score=chroma[(size_t)pc];
            if(score>best){second=best;best=score;bestPc=pc;}else if(score>second)second=score;
        }
        tonicPc=bestPc;
        result.tonicConfidence=best>0.0?juce::jlimit(0.0,1.0,(best-second)/best):0.0;
    }
    if(tonicPc>=0) {
        int octave=4;
        if(tonicMidiHint>=0&&tonicMidiHint<=127)octave=tonicMidiHint/12-1;
        result.tonicMidi=(octave+1)*12+tonicPc;result.tonicPitchClass=tonicPc;
        if(tonicMidiHint>=0)result.tonicConfidence=1.0;
    }
    std::array<double,12> relative{};
    std::set<int> observed;
    std::vector<int> melodySwara, melodyMidi;
    int lastSwara=-1, lastMidi=-1;
    for(const auto& f:frames) {
        if(tonicPc<0)break;
        for(int pc=0;pc<12;++pc)relative[(size_t)((pc-tonicPc+12)%12)]+=f.chroma[(size_t)pc];
        if(f.midi>=0) {
            const int swara=((f.midi%12)-tonicPc+12)%12;observed.insert(swara);
            if(f.midi!=lastMidi){result.swaraSequence.add(swaras[swara]);melodySwara.push_back(swara);melodyMidi.push_back(f.midi);lastSwara=swara;lastMidi=f.midi;}
        }
    }
    juce::StringArray swaraNames;
    for(int i:observed)swaraNames.add(swaras[i]);
    result.observedSwaraSet=swaraNames.joinIntoString(" ");
    if(!ragas.isEmpty()&&!observed.empty()) {
        double best=-1.0,second=-1.0;int bestIndex=-1;double bestPhrase=0.0;
        for(int i=0;i<ragas.size();++i) {
            const auto& profile=ragas.getReference(i);
            if(!hasReviewedProvenance(profile.sourceTitle,profile.sourceCreator,profile.sourceLocation,profile.reviewStatus)
                || !isValidRagaStructure(profile))continue;
            std::set<int> allowed;
            for(int n:profile.allowedSwaraSemitones)allowed.insert(n);
            int hits=0,unexpected=0;
            for(int n:observed){if(allowed.count(n))++hits;else ++unexpected;}
            const double scaleScore=(double)hits/juce::jmax(1,(int)observed.size())
                *(1.0-(double)unexpected/juce::jmax(1,(int)observed.size()));
            double phraseScore=0.0;int phraseCount=0;
            for(size_t k=1;k<melodySwara.size();++k) {
                const bool up=melodyMidi[k]>melodyMidi[k-1],down=melodyMidi[k]<melodyMidi[k-1];
                const auto& grammar=up?profile.aroha:profile.avaroha;
                if((!up&&!down)||grammar.size()<2)continue;
                const int a=grammar.indexOf(melodySwara[k-1]),b=grammar.indexOf(melodySwara[k]);
                if(a<0||b<0||a==b)continue;
                ++phraseCount;if(b>a)phraseScore+=1.0;
            }
            const double grammarScore=phraseCount>0?phraseScore/phraseCount:0.0;
            const double score=phraseCount>0?scaleScore*0.65+grammarScore*0.35:scaleScore;
            if(score>best){second=best;best=score;bestIndex=i;bestPhrase=grammarScore;}
            else if(score>second)second=score;
        }
        if(bestIndex>=0) {
            result.ragaCandidate=ragas.getReference(bestIndex).name;
            const auto& sourceProfile = ragas.getReference(bestIndex);
            result.ragaSource = provenanceLabel(sourceProfile.sourceTitle,sourceProfile.sourceCreator,sourceProfile.sourceLocation);
            result.ragaConfidence=juce::jlimit(0.0,1.0,best*0.75+(best-second)*0.25);
            result.ragaPhraseConfidence=bestPhrase;
        }
    }

    // Detect a coarse pulse from positive RMS changes. It is not a validated beat tracker.
    const double frameSeconds=(double)hop/sr;
    std::vector<double> onset(frames.size(),0.0);
    for(size_t i=1;i<frames.size();++i)onset[i]=juce::jmax(0.0,frames[i].rms-frames[i-1].rms);
    const int minLag=juce::jmax(1,(int)std::floor((60.0/200.0)/frameSeconds));
    const int maxLag=juce::jmin((int)frames.size()/2,(int)std::ceil((60.0/45.0)/frameSeconds));
    double bestCorr=0.0;int bestLag=0;
    for(int lag=minLag;lag<=maxLag;++lag) {
        // Mean-centred normalized autocorrelation avoids treating arbitrary
        // positive RMS fluctuations as a periodic musical pulse.
        const int count=(int)onset.size()-lag;
        if(count<8)continue;
        double meanA=0.0,meanB=0.0;
        for(int i=lag;i<(int)onset.size();++i) {
            meanA+=onset[(size_t)i];
            meanB+=onset[(size_t)(i-lag)];
        }
        meanA/=count;meanB/=count;
        double covariance=0.0,energyA=0.0,energyB=0.0;
        for(int i=lag;i<(int)onset.size();++i) {
            const double a=onset[(size_t)i]-meanA;
            const double b=onset[(size_t)(i-lag)]-meanB;
            covariance+=a*b;energyA+=a*a;energyB+=b*b;
        }
        const double denominator=std::sqrt(energyA*energyB);
        const double corr=denominator>1.0e-12?covariance/denominator:0.0;
        if(corr>bestCorr){bestCorr=corr;bestLag=lag;}
    }
    // Weak periodicity is not enough to publish a BPM estimate.
    constexpr double minimumPulseCorrelation=0.25;
    if(bestLag>0&&bestCorr>=minimumPulseCorrelation) {
        result.estimatedBeatBpm=60.0/(bestLag*frameSeconds);
        result.rhythmConfidence=juce::jlimit(0.0,1.0,bestCorr);
    } else {
        bestLag=0;
    }
    if(bestLag>0) {
        const int beatCount=(int)onset.size()/bestLag;
        std::vector<double> beatStrength((size_t)beatCount,0.0);
        for(int beat=0;beat<beatCount;++beat)for(int delta=-1;delta<=1;++delta) {
            const int at=beat*bestLag+delta;
            if(at>=0&&at<(int)onset.size())beatStrength[(size_t)beat]=juce::jmax(beatStrength[(size_t)beat],onset[(size_t)at]);
        }
        double beatMean=0.0,beatVariance=0.0;
        for(double value:beatStrength)beatMean+=value;
        if(!beatStrength.empty())beatMean/=beatStrength.size();
        for(double value:beatStrength)beatVariance+=(value-beatMean)*(value-beatMean);
        if(!beatStrength.empty())beatVariance=std::sqrt(beatVariance/beatStrength.size());
        double bestCycleScore=0.0;int bestCycle=0;
        if(beatVariance>1.0e-8)for(int cycle=3;cycle<=16;++cycle) {
            if(beatCount<cycle*3)continue;
            double cross=0.0,left=0.0,right=0.0;
            for(int beat=cycle;beat<beatCount;++beat) {
                const double a=beatStrength[(size_t)beat]-beatMean,b=beatStrength[(size_t)(beat-cycle)]-beatMean;
                cross+=a*b;left+=a*a;right+=b*b;
            }
            const double score=cross/std::sqrt(juce::jmax(1.0e-18,left*right));
            if(score>bestCycleScore){bestCycleScore=score;bestCycle=cycle;}
        }
        std::vector<double> phaseEnergy;
        if(bestCycle>0&&bestCycleScore>0.10) {
            result.cycleMatras=bestCycle;phaseEnergy.assign((size_t)bestCycle,0.0);
            for(int beat=0;beat<beatCount;++beat)phaseEnergy[(size_t)(beat%bestCycle)]+=beatStrength[(size_t)beat];
            result.samMatraIndex=(int)std::distance(phaseEnergy.begin(),std::max_element(phaseEnergy.begin(),phaseEnergy.end()));
            result.rhythmConfidence=juce::jlimit(0.0,1.0,bestCycleScore);
            double meanPhase=0.0,varPhase=0.0;for(double v:phaseEnergy)meanPhase+=v;meanPhase/=phaseEnergy.size();
            for(double v:phaseEnergy)varPhase+=(v-meanPhase)*(v-meanPhase);varPhase=std::sqrt(varPhase/phaseEnergy.size());
            result.vibhagStarts.add(0);
            for(int i=1;i<bestCycle;++i)if(phaseEnergy[(size_t)i]>meanPhase+0.55*varPhase)result.vibhagStarts.add(i);
        }
        std::vector<int> subdivisionCounts;
        for(int beat=0;beat<beatCount;++beat) {
            const int begin=beat*bestLag,end=juce::jmin((int)onset.size(),begin+bestLag);int peaks=0;
            for(int i=juce::jmax(1,begin);i<end-1;++i)
                if(onset[(size_t)i]>onset[(size_t)(i-1)]&&onset[(size_t)i]>=onset[(size_t)(i+1)]&&onset[(size_t)i]>1.0e-5)++peaks;
            if(peaks>0)subdivisionCounts.push_back(peaks);
        }
        if(!subdivisionCounts.empty()) {
            double sum=0.0;for(int n:subdivisionCounts)sum+=n;
            result.layakariRatio=juce::jlimit(1,4,(int)std::lround(sum/subdivisionCounts.size()));
            static const char* labels[]={"","Ekgun","Dugun","Tigun","Chaugun"};
            result.layakariLabel=labels[result.layakariRatio];
        }
        if(!talas.isEmpty()&&!phaseEnergy.empty()) {
            double best=-1.0,second=-1.0;int bestIndex=-1,bestShift=0;
            for(int t=0;t<talas.size();++t) {
                const auto& profile=talas.getReference(t);const int matras=profile.matraAccentWeights.size();
                if(profile.name.isEmpty()||matras!=result.cycleMatras
                    || !hasReviewedProvenance(profile.sourceTitle,profile.sourceCreator,profile.sourceLocation,profile.reviewStatus)
                    || !isValidTalaStructure(profile))continue;
                for(int shift=0;shift<matras;++shift) {
                    double dot=0.0,aa=0.0,bb=0.0;
                    for(int m=0;m<matras;++m) {
                        const double observed=phaseEnergy[(size_t)((m+shift)%matras)];
                        const double expected=juce::jlimit(0.0,1.0,profile.matraAccentWeights[m]);
                        dot+=observed*expected;aa+=observed*observed;bb+=expected*expected;
                    }
                    const double score=dot/std::sqrt(juce::jmax(1.0e-18,aa*bb));
                    if(score>best){second=best;best=score;bestIndex=t;bestShift=shift;}else if(score>second)second=score;
                }
            }
            if(bestIndex>=0&&best>0.45) {
                const auto& profile=talas.getReference(bestIndex);
                result.talaCandidate=profile.name;
                result.talaSource = provenanceLabel(profile.sourceTitle,profile.sourceCreator,profile.sourceLocation);
                result.talaConfidence=juce::jlimit(0.0,1.0,best*0.65+(best-second)*0.35);
                result.samMatraIndex=(profile.samMatraIndex+bestShift)%result.cycleMatras;
                result.vibhagStarts=profile.vibhagStarts;
                for(int i=0;i<profile.bols.size();++i)if(profile.bols[i].isNotEmpty())result.bolHints.add(profile.bols[i]);
            }
        }
    }
    return result;
}

bool Boss3IndianClassicalIntelligence::loadProfiles(const juce::File& file,
    juce::Array<IndianRagaProfile>& ragas, juce::Array<IndianTalaProfile>& talas, juce::String& report)
{
    ragas.clear(); talas.clear();
    if(!file.existsAsFile()||file.getSize()<=0||file.getSize()>4*1024*1024) {
        report="Indian classical profile JSON must exist and be between 1 byte and 4 MiB."; return false;
    }
    juce::var root;const auto parsed=juce::JSON::parse(file.loadFileAsString(),root);
    if(parsed.failed()||!root.isObject()){report="Invalid Indian classical profile JSON object.";return false;}
    const auto isNumber=[](const juce::var& value)
    {
        return value.isInt() || value.isInt64() || value.isDouble();
    };
    auto readInts=[&](const juce::var& object,const juce::Identifier& key,juce::Array<int>& out,
        bool required=false)
    {
        const auto value=object.getProperty(key,{});
        if(value.isVoid())return !required;
        const auto* array=value.getArray();
        if(array==nullptr || (required && array->isEmpty()))return false;
        for(const auto& item:*array)
        {
            if(!isNumber(item))return false;
            const double number=item.toDouble();
            if(!std::isfinite(number) || number<std::numeric_limits<int>::min()
                || number>std::numeric_limits<int>::max() || std::floor(number)!=number)
                return false;
            out.add((int)number);
        }
        return true;
    };
    int rejected=0;
    const auto ragaValue=root.getProperty("ragas",{});
    if(const auto* array=ragaValue.getArray())for(const auto& item:*array) {
        if(!item.isObject()){++rejected;continue;}
        IndianRagaProfile p;p.name=item.getProperty("name",{}).toString().trim();
        p.sourceTitle=item.getProperty("sourceTitle",{}).toString().trim();
        p.sourceCreator=item.getProperty("sourceCreator",{}).toString().trim();
        p.sourceLocation=item.getProperty("sourceLocation",{}).toString().trim();
        p.reviewStatus=item.getProperty("reviewStatus",{}).toString().trim();
        readInts(item,"allowedSwaraSemitones",p.allowedSwaraSemitones);
        readInts(item,"aroha",p.aroha);readInts(item,"avaroha",p.avaroha);
        const bool valid=hasReviewedProvenance(p.sourceTitle,p.sourceCreator,p.sourceLocation,p.reviewStatus)
            &&isValidRagaStructure(p);
        if(valid)ragas.add(p);else ++rejected;
    }
    const auto talaValue=root.getProperty("talas",{});
    if(const auto* array=talaValue.getArray())for(const auto& item:*array) {
        if(!item.isObject()){++rejected;continue;}
        IndianTalaProfile p;p.name=item.getProperty("name",{}).toString().trim();
        p.samMatraIndex=(int)item.getProperty("samMatraIndex",0);
        p.sourceTitle=item.getProperty("sourceTitle",{}).toString().trim();
        p.sourceCreator=item.getProperty("sourceCreator",{}).toString().trim();
        p.sourceLocation=item.getProperty("sourceLocation",{}).toString().trim();
        p.reviewStatus=item.getProperty("reviewStatus",{}).toString().trim();
        const auto weights=item.getProperty("matraAccentWeights",{});
        if(const auto* values=weights.getArray())for(const auto& value:*values)p.matraAccentWeights.add((double)value);
        readInts(item,"vibhagStarts",p.vibhagStarts);
        const auto bols=item.getProperty("bols",{});
        if(const auto* values=bols.getArray())for(const auto& value:*values)p.bols.add(value.toString());
        const bool valid=p.name.isNotEmpty()
            &&hasReviewedProvenance(p.sourceTitle,p.sourceCreator,p.sourceLocation,p.reviewStatus)
            &&isValidTalaStructure(p);
        if(valid){if(p.vibhagStarts.isEmpty())p.vibhagStarts.add(0);talas.add(p);}else ++rejected;
    }
    report="Loaded "+juce::String(ragas.size())+" raga and "+juce::String(talas.size())
        +" tala candidate profiles; rejected "+juce::String(rejected)+".";
    return !ragas.isEmpty()||!talas.isEmpty();
}

}
