#include "Boss3AdvancedMusicIntelligence.h"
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
constexpr int hopSize = fftSize / 2;
const char* noteNames[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
struct FrameFeatures { std::array<double,12> chroma{}; std::array<bool,128> notes{}; double rms=0.0; double onsetStrength=0.0; int melody=-1; };

std::vector<float> makeMono(const juce::AudioBuffer<float>& audio) {
    std::vector<float> mono((size_t)audio.getNumSamples(), 0.0f);
    if (audio.getNumChannels() <= 0 || audio.getNumSamples() <= 0)
        return mono;

    // A simple arithmetic stereo average can erase perfectly valid material
    // when the channels are polarity-inverted. Select the channel with the
    // strongest finite-sample energy so analysis never silently sees digital
    // silence solely because of stereo phase cancellation.
    int selectedChannel = 0;
    double strongestEnergy = -1.0;
    for (int channel = 0; channel < audio.getNumChannels(); ++channel) {
        const auto* samples = audio.getReadPointer(channel);
        double energy = 0.0;
        for (int i = 0; i < audio.getNumSamples(); ++i) {
            const double value = std::isfinite(samples[i]) ? samples[i] : 0.0;
            energy += value * value;
        }
        if (energy > strongestEnergy) {
            strongestEnergy = energy;
            selectedChannel = channel;
        }
    }

    const auto* selected = audio.getReadPointer(selectedChannel);
    for (int i = 0; i < audio.getNumSamples(); ++i)
        mono[(size_t)i] = std::isfinite(selected[i]) ? selected[i] : 0.0f;
    return mono;
}
std::vector<FrameFeatures> extractFrames(const std::vector<float>& mono,double sampleRate,int maxNotes=5) {
    std::vector<FrameFeatures> frames;
    if(mono.size()<(size_t)fftSize||sampleRate<=0.0)return frames;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> data((size_t)fftSize*2,0.0f);
    std::array<float, fftSize / 2> previousSpectrum {};
    for(int offset=0;offset+fftSize<=(int)mono.size();offset+=hopSize) {
        std::fill(data.begin(),data.end(),0.0f);
        double energy=0.0;
        for(int i=0;i<fftSize;++i) {
            const float x=mono[(size_t)(offset+i)];
            energy+=(double)x*x;
            const double w=0.5-0.5*std::cos(juce::MathConstants<double>::twoPi*i/(fftSize-1));
            data[(size_t)i]=(float)(x*w);
        }
        FrameFeatures f; f.rms=std::sqrt(energy/fftSize);
        fft.performFrequencyOnlyForwardTransform(data.data());
        float maximum=0.0f;
        double spectralFlux=0.0, spectralEnergy=0.0;
        for(int bin=2;bin<fftSize/2-1;++bin) {
            const float magnitude=data[(size_t)bin];
            maximum=juce::jmax(maximum,magnitude);
            const float previous=previousSpectrum[(size_t)bin];
            spectralFlux+=juce::jmax(0.0f,magnitude-previous);
            spectralEnergy+=magnitude;
            previousSpectrum[(size_t)bin]=magnitude;
        }
        f.onsetStrength=spectralEnergy>1.0e-9?spectralFlux/spectralEnergy:0.0;
        std::vector<std::pair<float,int>> peaks;
        for(int bin=2;bin<fftSize/2-1;++bin) {
            const float mag=data[(size_t)bin];
            const double hz=(double)bin*sampleRate/fftSize;
            if(hz<55.0||hz>1800.0||mag<maximum*0.10f)continue;
            if(mag>=data[(size_t)bin-1]&&mag>data[(size_t)bin+1])peaks.emplace_back(mag,bin);
        }
        std::sort(peaks.begin(),peaks.end(),[](auto a,auto b){return a.first>b.first;});
        std::set<int> selected;
        for(const auto& peak:peaks) {
            const double hz=(double)peak.second*sampleRate/fftSize;
            const int midi=(int)std::lround(69.0+12.0*std::log2(hz/440.0));
            if(midi<36||midi>96)continue;
            const int pc=(midi%12+12)%12;
            f.chroma[(size_t)pc]+=peak.first;
            if(f.melody<0)f.melody=midi;
            selected.insert(midi);
            if((int)selected.size()>=maxNotes)break;
        }
        for(int note:selected) if(note>=0&&note<128) f.notes[(size_t)note]=true;
        frames.push_back(f);
    }
    return frames;
}
RhythmAnalysis estimateRhythm(const std::vector<FrameFeatures>& frames, double sampleRate) {
    RhythmAnalysis result;
    if (frames.size() < 3 || !std::isfinite(sampleRate) || sampleRate <= 0.0) return result;
    const double frameSeconds = static_cast<double>(hopSize) / sampleRate;
    std::vector<double> envelope;
    envelope.reserve(frames.size());
    double mean = 0.0;
    for (const auto& frame : frames) { envelope.push_back(frame.onsetStrength); mean += frame.onsetStrength; }
    mean /= static_cast<double>(envelope.size());
    double variance = 0.0;
    for (double value : envelope) variance += (value - mean) * (value - mean);
    const double deviation = std::sqrt(variance / static_cast<double>(envelope.size()));
    const double threshold = mean + 0.5 * deviation;
    for (size_t i = 1; i + 1 < envelope.size(); ++i)
        if (envelope[i] > threshold && envelope[i] >= envelope[i - 1] && envelope[i] > envelope[i + 1])
            ++result.onsetCount;
    const int minLag = juce::jmax(1, static_cast<int>(std::round((60.0 / 200.0) / frameSeconds)));
    const int maxLag = juce::jmin(static_cast<int>(envelope.size() / 2),
        static_cast<int>(std::round((60.0 / 60.0) / frameSeconds)));
    double best = 0.0;
    int bestLag = 0;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        double cross = 0.0, left = 0.0, right = 0.0;
        for (size_t i = static_cast<size_t>(lag); i < envelope.size(); ++i) {
            const double a = envelope[i] - mean;
            const double b = envelope[i - static_cast<size_t>(lag)] - mean;
            cross += a * b; left += a * a; right += b * b;
        }
        const double norm = std::sqrt(left * right);
        const double correlation = norm > 1.0e-12 ? cross / norm : 0.0;
        if (correlation > best) { best = correlation; bestLag = lag; }
    }
    if (bestLag > 0 && best >= 0.15) {
        result.beatPeriodSeconds = bestLag * frameSeconds;
        result.tempoBpm = 60.0 / result.beatPeriodSeconds;
        result.pulseConfidence = juce::jlimit(0.0, 1.0, best);
    }
    return result;
}

struct ChordGuess { int root=-1; bool minor=false; double confidence=0.0; };
ChordGuess classifyChord(const std::array<double,12>& chroma) {
    double total=0.0;for(double v:chroma)total+=v;
    ChordGuess best;double bestScore=0.0,second=0.0;
    if(total<=1.0e-12)return best;
    for(int root=0;root<12;++root)for(int mode=0;mode<2;++mode) {
        const int third=(root+(mode?3:4))%12,fifth=(root+7)%12;
        const double score=(chroma[(size_t)root]+chroma[(size_t)third]+chroma[(size_t)fifth])/total;
        if(score>bestScore){second=bestScore;bestScore=score;best.root=root;best.minor=mode==1;}
        else if(score>second)second=score;
    }
    best.confidence=juce::jlimit(0.0,1.0,(bestScore-second)*2.0);
    return best;
}
}

juce::String AdvancedMusicAnalysis::summary() const {
    return "Harmony candidates: "+juce::String(harmony.size())
        +"; repeated motif occurrences: "+juce::String(repeatedMotifs.size())
        +"; arrangement regions: "+juce::String(arrangement.size())
        +"; tempo candidate: "+(rhythm.tempoBpm>0.0?juce::String(rhythm.tempoBpm,1)+" BPM":"unavailable")
        +"; pulse confidence: "+juce::String(rhythm.pulseConfidence,2)
        +". All labels are heuristic and require review.";
}

AdvancedMusicAnalysis Boss3AdvancedMusicIntelligence::analyse(const juce::AudioBuffer<float>& audio,
                                                               double sampleRate,double regionSeconds) {
    AdvancedMusicAnalysis result;
    if(audio.getNumSamples()<fftSize||audio.getNumChannels()<1||!std::isfinite(sampleRate)
       ||sampleRate<=0.0||!std::isfinite(regionSeconds)||regionSeconds<1.0)return result;
    const auto mono=makeMono(audio);
    const auto frames=extractFrames(mono,sampleRate);
    if(frames.empty())return result;
    const double frameSeconds=(double)hopSize/sampleRate;
    result.rhythm = estimateRhythm(frames, sampleRate);

    // Chord labels are grouped across adjacent frames; low-confidence windows are omitted.
    int activeRoot=-1;bool activeMinor=false;double chordStart=0.0;double confidenceSum=0.0;int chordFrames=0;
    auto flushChord=[&](double end) {
        if(activeRoot>=0&&chordFrames>0) {
            HarmonyEvent e;e.startSeconds=chordStart;e.durationSeconds=juce::jmax(0.0,end-chordStart);
            e.rootPitchClass=activeRoot;e.chordName=juce::String(noteNames[activeRoot])+(activeMinor?"m":"");
            e.confidence=confidenceSum/chordFrames;result.harmony.add(e);
        }
    };
    for(size_t i=0;i<frames.size();++i) {
        const auto guess=classifyChord(frames[i].chroma);
        const bool usable=guess.root>=0&&guess.confidence>=0.08;
        if(!usable||guess.root!=activeRoot||guess.minor!=activeMinor) {
            flushChord((double)i*frameSeconds);
            activeRoot=usable?guess.root:-1;activeMinor=usable&&guess.minor;
            chordStart=(double)i*frameSeconds;confidenceSum=0.0;chordFrames=0;
        }
        if(usable){confidenceSum+=guess.confidence;++chordFrames;}
    }
    flushChord((double)frames.size()*frameSeconds);

    // Four-note interval fingerprints; report later occurrences of the same phrase.
    std::map<juce::String,double> firstSeen;
    for(size_t i=0;i+3<frames.size();++i) {
        int notes[4]={frames[i].melody,frames[i+1].melody,frames[i+2].melody,frames[i+3].melody};
        if(notes[0]<0||notes[1]<0||notes[2]<0||notes[3]<0)continue;
        juce::String fingerprint;
        for(int n=1;n<4;++n){const int interval=juce::jlimit(-24,24,notes[n]-notes[n-1]);fingerprint<<(n==1?"":",")<<interval;}
        const double time=(double)i*frameSeconds;
        auto found=firstSeen.find(fingerprint);
        if(found==firstSeen.end())firstSeen.emplace(fingerprint,time);
        else if(time-found->second>0.75) {
            MotifOccurrence occurrence;occurrence.startSeconds=time;occurrence.intervalFingerprint=fingerprint;
            result.repeatedMotifs.add(occurrence);
        }
    }

    const int framesPerRegion=juce::jmax(1,(int)std::round(regionSeconds/frameSeconds));
    double previousEnergy=-1.0;std::array<double,12> previousChroma{};
    for(int start=0;start<(int)frames.size();start+=framesPerRegion) {
        const int end=juce::jmin((int)frames.size(),start+framesPerRegion);
        double energy=0.0;std::array<double,12> chroma{};
        for(int i=start;i<end;++i){energy+=frames[(size_t)i].rms*frames[(size_t)i].rms;for(int n=0;n<12;++n)chroma[(size_t)n]+=frames[(size_t)i].chroma[(size_t)n];}
        energy=std::sqrt(energy/juce::jmax(1,end-start));
        double novelty=0.0,norm=0.0;
        if(start>0)for(int n=0;n<12;++n){novelty+=std::abs(chroma[(size_t)n]-previousChroma[(size_t)n]);norm+=std::abs(chroma[(size_t)n])+std::abs(previousChroma[(size_t)n]);}
        novelty=norm>0.0?novelty/norm:0.0;
        ArrangementRegion region;region.startSeconds=start*frameSeconds;region.endSeconds=end*frameSeconds;
        region.rms=energy;region.novelty=novelty;
        region.interpretation=(start==0?"opening candidate":(novelty>0.45?"transition candidate":(previousEnergy>=0.0&&energy<previousEnergy*0.65?"lower-energy section":"continuing section")));
        result.arrangement.add(region);previousEnergy=energy;previousChroma=chroma;
    }
    return result;
}

bool Boss3AdvancedMusicIntelligence::exportAudioToMidi(const juce::AudioBuffer<float>& audio,double sampleRate,
                                                        const juce::File& destination,juce::String& report,
                                                        int maximumSimultaneousNotes) {
    if(audio.getNumSamples()<fftSize||audio.getNumChannels()<1||!std::isfinite(sampleRate)||sampleRate<=0.0
       ||destination==juce::File()||maximumSimultaneousNotes<1||maximumSimultaneousNotes>10) {
        report="Audio-to-MIDI needs valid audio, sample rate, destination and 1–10 simultaneous notes.";return false;
    }
    const auto frames=extractFrames(makeMono(audio),sampleRate,maximumSimultaneousNotes);
    if(frames.empty()){report="No analyzable spectral frames were found.";return false;}
    juce::MidiMessageSequence sequence;
    std::array<bool,128> active{};std::array<double,128> starts{};
    const double hopSeconds=(double)hopSize/sampleRate;
    const auto rhythm = estimateRhythm(frames, sampleRate);
    const double exportTempo = rhythm.tempoBpm > 0.0 ? rhythm.tempoBpm : 120.0;
    const double ticksPerSecond = 960.0 * exportTempo / 60.0;
    for(size_t frame=0;frame<frames.size();++frame) {
        std::array<bool,128> present{};
        // Reconstruct the selected frame peaks with a bounded harmonic note set.
        present=frames[frame].notes;
        for(int midi=36;midi<=96;++midi) {
            if(present[(size_t)midi]&&!active[(size_t)midi]){active[(size_t)midi]=true;starts[(size_t)midi]=frame*hopSeconds;sequence.addEvent(juce::MidiMessage::noteOn(1,midi,(juce::uint8)88),starts[(size_t)midi]*ticksPerSecond);}
            else if(!present[(size_t)midi]&&active[(size_t)midi]){active[(size_t)midi]=false;sequence.addEvent(juce::MidiMessage::noteOff(1,midi),frame*hopSeconds*ticksPerSecond);}
        }
    }
    const double endTime=frames.size()*hopSeconds;
    for(int midi=36;midi<=96;++midi)if(active[(size_t)midi])sequence.addEvent(juce::MidiMessage::noteOff(1,midi),endTime*ticksPerSecond);
    sequence.addEvent(juce::MidiMessage::endOfTrack(),endTime*ticksPerSecond);
    juce::MidiFile midi;midi.setTicksPerQuarterNote(960);sequence.addEvent(juce::MidiMessage::tempoMetaEvent(static_cast<int>(std::lround(60000000.0/exportTempo))),0.0);midi.addTrack(sequence);
    if(!destination.getParentDirectory().createDirectory().wasOk()&&!destination.getParentDirectory().isDirectory()){report="Could not create MIDI destination folder.";return false;}
    std::unique_ptr<juce::FileOutputStream> stream(destination.createOutputStream());
    if(stream==nullptr||!stream->openedOk()||!midi.writeTo(*stream)){report="Could not write MIDI output.";return false;}
    stream->flush();report="Exported a heuristic polyphonic MIDI draft at "+juce::String(exportTempo,1)+" BPM ("+(rhythm.tempoBpm>0.0?"audio-estimated":"120 BPM fallback")+"). Chords, rhythm and note boundaries require review.";return true;
}

bool Boss3AdvancedMusicIntelligence::runLocalSourceSeparation(const juce::File& executable,
                                                               const juce::StringArray& arguments,
                                                               const juce::Array<juce::File>& expectedOutputs,
                                                               int timeoutMs,juce::String& report) {
    if(!executable.existsAsFile()||arguments.isEmpty()||expectedOutputs.isEmpty()
       ||timeoutMs<1000||timeoutMs>3600000){report="Source separation requires an existing executable, explicit arguments, expected output files and a 1s–1h timeout.";return false;}
    juce::ChildProcess process;
    juce::StringArray command; command.add(executable.getFullPathName()); command.addArray(arguments);
    if(!process.start(command)){report="Could not launch the configured local source-separation executable.";return false;}
    if(!process.waitForProcessToFinish(timeoutMs)){process.kill();process.waitForProcessToFinish(2000);report="Local source-separation process timed out and was terminated.";return false;}
    const auto output=process.readAllProcessOutput();
    if(process.getExitCode()!=0){report="Local source-separation process failed: "+output;return false;}
    for(const auto& file:expectedOutputs)if(!file.existsAsFile()||file.getSize()<=0){report="Process exited successfully but an expected stem is missing or empty: "+file.getFullPathName();return false;}
    report="Local source separation completed; all expected output stems exist. Executable and model were user-supplied.";
    return true;
}
}
