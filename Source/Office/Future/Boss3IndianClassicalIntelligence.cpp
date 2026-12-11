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
    if(estimatedBeatBpm>0.0)s<<"; pulse estimate "<<juce::String(estimatedBeatBpm,1)<<" BPM";
    s<<". All labels are heuristic; verify against a trained listener and source profile.";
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
    int lastSwara=-1;
    for(const auto& f:frames) {
        if(tonicPc<0)break;
        for(int pc=0;pc<12;++pc)relative[(size_t)((pc-tonicPc+12)%12)]+=f.chroma[(size_t)pc];
        if(f.midi>=0) {
            const int swara=((f.midi%12)-tonicPc+12)%12;observed.insert(swara);
            if(swara!=lastSwara){result.swaraSequence.add(swaras[swara]);lastSwara=swara;}
        }
    }
    juce::StringArray swaraNames;
    for(int i:observed)swaraNames.add(swaras[i]);
    result.observedSwaraSet=swaraNames.joinIntoString(" ");
    if(!ragas.isEmpty()&&!observed.empty()) {
        double best=-1.0,second=-1.0;int bestIndex=-1;
        for(int i=0;i<ragas.size();++i) {
            const auto& profile=ragas.getReference(i);
            if(profile.name.isEmpty()||profile.allowedSwaraSemitones.isEmpty())continue;
            std::set<int> allowed;
            for(int n:profile.allowedSwaraSemitones)if(n>=0&&n<12)allowed.insert(n);
            if(allowed.empty())continue;
            int hits=0,unexpected=0;
            for(int n:observed){if(allowed.count(n))++hits;else ++unexpected;}
            const double score=(double)hits/(double)juce::jmax(1,(int)observed.size())*(1.0-(double)unexpected/juce::jmax(1,(int)observed.size()));
            if(score>best){second=best;best=score;bestIndex=i;}else if(score>second)second=score;
        }
        if(bestIndex>=0){result.ragaCandidate=ragas.getReference(bestIndex).name;result.ragaConfidence=juce::jlimit(0.0,1.0,(best-second)*0.75+best*0.25);}
    }

    // Detect a coarse pulse from positive RMS changes. It is not a validated beat tracker.
    const double frameSeconds=(double)hop/sr;
    std::vector<double> onset(frames.size(),0.0);
    for(size_t i=1;i<frames.size();++i)onset[i]=juce::jmax(0.0,frames[i].rms-frames[i-1].rms);
    const int minLag=juce::jmax(1,(int)std::floor((60.0/200.0)/frameSeconds));
    const int maxLag=juce::jmin((int)frames.size()/2,(int)std::ceil((60.0/45.0)/frameSeconds));
    double bestCorr=0.0;int bestLag=0;
    for(int lag=minLag;lag<=maxLag;++lag) {
        double corr=0.0,norm=0.0;
        for(int i=lag;i<(int)onset.size();++i){corr+=onset[(size_t)i]*onset[(size_t)(i-lag)];norm+=onset[(size_t)i]*onset[(size_t)i];}
        if(norm>0.0)corr/=norm;
        if(corr>bestCorr){bestCorr=corr;bestLag=lag;}
    }
    if(bestLag>0){result.estimatedBeatBpm=60.0/(bestLag*frameSeconds);}
    if(!talas.isEmpty()&&bestLag>0) {
        double best=-1.0,second=-1.0;int bestIndex=-1;
        for(int t=0;t<talas.size();++t) {
            const auto& profile=talas.getReference(t);
            if(profile.name.isEmpty()||profile.matraAccentWeights.isEmpty())continue;
            const int matras=profile.matraAccentWeights.size();
            double score=0.0,weight=0.0;
            for(size_t i=0;i<onset.size();++i) {
                const int beat=(int)std::llround((double)i/bestLag);
                const int matra=beat%matras;
                const double accent=juce::jlimit(0.0,1.0,profile.matraAccentWeights[matra]);
                score+=onset[i]*accent;weight+=onset[i];
            }
            score=weight>0.0?score/weight:0.0;
            if(score>best){second=best;best=score;bestIndex=t;}else if(score>second)second=score;
        }
        if(bestIndex>=0){result.talaCandidate=talas.getReference(bestIndex).name;result.talaConfidence=juce::jlimit(0.0,1.0,(best-second)*2.0);}
        if(bestIndex>=0) {
            const auto& bols=talas.getReference(bestIndex).bols;
            for(int i=0;i<bols.size();++i)if(bols[i].isNotEmpty())result.bolHints.add(bols[i]);
        }
    }
    return result;
}
}
