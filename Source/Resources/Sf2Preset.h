#pragma once
#include <JuceHeader.h>
#include "SfzPreset.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <limits>
#include <vector>

namespace mbp::resources
{
namespace sf2_detail
{
struct ChunkView { std::uint32_t id=0; std::size_t offset=0, size=0; };
inline std::uint32_t fourCC(const char* s) noexcept
{
    return static_cast<std::uint32_t>(static_cast<unsigned char>(s[0]))
        | (static_cast<std::uint32_t>(static_cast<unsigned char>(s[1]))<<8)
        | (static_cast<std::uint32_t>(static_cast<unsigned char>(s[2]))<<16)
        | (static_cast<std::uint32_t>(static_cast<unsigned char>(s[3]))<<24);
}
inline std::uint16_t u16(const std::uint8_t* p) noexcept
{ return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1])<<8)); }
inline std::int16_t i16(const std::uint8_t* p) noexcept { return static_cast<std::int16_t>(u16(p)); }
inline std::uint32_t u32(const std::uint8_t* p) noexcept
{ return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1])<<8)
    | (static_cast<std::uint32_t>(p[2])<<16) | (static_cast<std::uint32_t>(p[3])<<24); }
inline bool walk(const std::uint8_t* data,std::size_t begin,std::size_t end,
                 std::vector<ChunkView>& chunks,int depth=0)
{
    if(depth>8)return false;
    std::size_t at=begin;
    while(at<end)
    {
        if(end-at<8)return false;
        const auto id=u32(data+at);
        const auto size=static_cast<std::size_t>(u32(data+at+4));
        const auto payload=at+8;
        if(size>end-payload)return false;
        chunks.push_back({id,payload,size});
        if(id==fourCC("LIST"))
        {
            if(size<4 || !walk(data,payload+4,payload+size,chunks,depth+1))return false;
        }
        at=payload+size+(size&1u);
        if(at>end)return false;
    }
    return at==end;
}
inline const ChunkView* find(const std::vector<ChunkView>& c,const char* name)
{
    const auto id=fourCC(name);
    const auto it=std::find_if(c.begin(),c.end(),[&](const ChunkView& x){return x.id==id;});
    return it==c.end()?nullptr:&*it;
}
inline void append16(std::vector<std::uint8_t>& b,std::uint16_t v)
{ b.push_back(static_cast<std::uint8_t>(v));b.push_back(static_cast<std::uint8_t>(v>>8)); }
inline void append32(std::vector<std::uint8_t>& b,std::uint32_t v)
{ for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8))); }
inline std::vector<std::pair<std::uint16_t,std::uint16_t>> generators(
    const std::uint8_t* data,std::size_t count,std::uint16_t first,std::uint16_t last)
{
    std::vector<std::pair<std::uint16_t,std::uint16_t>> out;
    if(first>last || static_cast<std::size_t>(last)>count)return out;
    for(std::uint16_t i=first;i<last;++i)
    { const auto* p=data+static_cast<std::size_t>(i)*4;out.emplace_back(u16(p),u16(p+2)); }
    return out;
}
struct Params
{
    int lowKey=0,highKey=127,lowVelocity=0,highVelocity=127;
    int coarse=0,fine=0,attenuation=0,pan=0,root=-1,modes=0;
    int attack=-12000,decay=-12000,sustain=0,release=-12000;
    int sample=-1,instrument=-1;
};
inline void applyGenerators(Params& p,const std::vector<std::pair<std::uint16_t,std::uint16_t>>& gs)
{
    for(const auto& g:gs)
    {
        const int op=g.first;const auto amount=g.second;
        switch(op)
        {
            case 17:p.pan=static_cast<std::int16_t>(amount);break;
            case 34:p.attack=static_cast<std::int16_t>(amount);break;
            case 36:p.decay=static_cast<std::int16_t>(amount);break;
            case 37:p.sustain=static_cast<std::int16_t>(amount);break;
            case 38:p.release=static_cast<std::int16_t>(amount);break;
            case 41:p.instrument=amount;break;
            case 43:p.lowKey=amount&255;p.highKey=(amount>>8)&255;break;
            case 44:p.lowVelocity=amount&255;p.highVelocity=(amount>>8)&255;break;
            case 48:p.attenuation=static_cast<std::int16_t>(amount);break;
            case 51:p.coarse=static_cast<std::int16_t>(amount);break;
            case 52:p.fine=static_cast<std::int16_t>(amount);break;
            case 53:p.sample=amount;break;
            case 54:p.modes=amount;break;
            case 58:p.root=amount;break;
            default:break;
        }
    }
}
inline double timecentsSeconds(int value) noexcept
{
    if(value<=-12000)return 0.0;
    return juce::jlimit(0.0,120.0,std::pow(2.0,static_cast<double>(value)/1200.0));
}
inline bool writeWave(const juce::File& file,const std::uint8_t* pcm,std::size_t bytes,std::uint32_t rate)
{
    if(bytes==0 || bytes>std::numeric_limits<std::uint32_t>::max()-36u)return false;
    std::vector<std::uint8_t> wav;wav.reserve(44+bytes);
    wav.insert(wav.end(),{'R','I','F','F'});append32(wav,static_cast<std::uint32_t>(36+bytes));
    wav.insert(wav.end(),{'W','A','V','E','f','m','t',' '});append32(wav,16);
    append16(wav,1);append16(wav,1);append32(wav,rate);append32(wav,rate*2u);
    append16(wav,2);append16(wav,16);
    wav.insert(wav.end(),{'d','a','t','a'});append32(wav,static_cast<std::uint32_t>(bytes));
    wav.insert(wav.end(),pcm,pcm+bytes);
    return file.replaceWithData(wav.data(),wav.size());
}
} // namespace sf2_detail

// Reads the first melodic preset from an SF2 bank and converts its sample zones
// into cached PCM WAV regions consumed by the same real-time sampler as SFZ.
inline bool parseSf2Preset(const juce::File& sf2File,SfzPreset& result,
                           juce::String& presetName,juce::String& report)
{
    using namespace sf2_detail;
    constexpr juce::int64 maxBytes=256ll*1024ll*1024ll;
    constexpr std::size_t maxRegions=32;
    if(!sf2File.existsAsFile() || !isWithinByteLimit(sf2File.getSize(),maxBytes))
    { report="SF2 rejected: file must exist and be no larger than 256 MiB.";return false; }
    juce::MemoryBlock memory;
    if(!sf2File.loadFileAsData(memory) || memory.getSize()<12)
    { report="SF2 rejected: file is unreadable or truncated.";return false; }
    const auto* data=static_cast<const std::uint8_t*>(memory.getData());
    const auto size=memory.getSize();
    if(u32(data)!=fourCC("RIFF") || u32(data+8)!=fourCC("sfbk")
       || static_cast<std::uint64_t>(u32(data+4))+8u>size)
    { report="SF2 rejected: expected a RIFF/sfbk SoundFont 2 bank.";return false; }
    std::vector<ChunkView> chunks;
    if(!walk(data,12,static_cast<std::size_t>(u32(data+4))+8u,chunks))
    { report="SF2 rejected: malformed RIFF chunk boundaries.";return false; }
    const auto* smpl=find(chunks,"smpl");const auto* phdr=find(chunks,"phdr");
    const auto* pbag=find(chunks,"pbag");const auto* pgen=find(chunks,"pgen");
    const auto* inst=find(chunks,"inst");const auto* ibag=find(chunks,"ibag");
    const auto* igen=find(chunks,"igen");const auto* shdr=find(chunks,"shdr");
    if(!smpl||!phdr||!pbag||!pgen||!inst||!ibag||!igen||!shdr
       || phdr->size<76 || phdr->size%38 || pbag->size<8 || pbag->size%4
       || pgen->size<4 || pgen->size%4 || inst->size<44 || inst->size%22
       || ibag->size<8 || ibag->size%4 || igen->size<4 || igen->size%4
       || shdr->size<92 || shdr->size%46 || smpl->size<128 || smpl->size%2)
    { report="SF2 rejected: required preset/instrument/sample tables are missing or malformed.";return false; }
    const auto pbCount=pbag->size/4, pgCount=pgen->size/4;
    const auto inCount=inst->size/22, ibCount=ibag->size/4, igCount=igen->size/4, shCount=shdr->size/46;
    const auto* ph=data+phdr->offset;const auto* pb=data+pbag->offset;const auto* pg=data+pgen->offset;
    const auto* ins=data+inst->offset;const auto* ib=data+ibag->offset;const auto* ig=data+igen->offset;
    const auto* sh=data+shdr->offset;const auto* samples=data+smpl->offset;
    const auto presetBag=u16(ph+24);const auto nextPresetBag=u16(ph+38+24);
    if(nextPresetBag<=presetBag || nextPresetBag>=pbCount)
    { report="SF2 rejected: first preset has an invalid zone range.";return false; }
    presetName=juce::String::fromUTF8(reinterpret_cast<const char*>(ph),20).trim();
    if(presetName.isEmpty())presetName="SoundFont preset";
    Params presetGlobal;
    std::vector<Params> presetZones;
    for(std::uint16_t z=presetBag;z<nextPresetBag;++z)
    {
        const auto start=u16(pb+static_cast<std::size_t>(z)*4);
        const auto end=u16(pb+static_cast<std::size_t>(z+1)*4);
        if(end<start || end>pgCount){report="SF2 rejected: preset generator indices are invalid.";return false;}
        auto gs=generators(pg,pgCount,start,end);Params local;
        applyGenerators(local,gs);
        if(local.instrument<0)applyGenerators(presetGlobal,gs);
        else { Params merged=presetGlobal;applyGenerators(merged,gs);presetZones.push_back(merged); }
    }
    if(presetZones.empty()){report="SF2 rejected: the first preset contains no instrument zones.";return false;}
    SfzPreset parsed;
    std::int64_t totalSampleBytes=0;
    const auto cacheRoot=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("MAD BOY PRAKASH").getChildFile("Ultimate Studio").getChildFile("SoundFontCache")
        .getChildFile(juce::String(sf2File.getFullPathName().hashCode64())+"-"+juce::String(sf2File.getSize())
                      +"-"+juce::String(sf2File.getLastModificationTime().toMilliseconds()));
    if(!cacheRoot.createDirectory() && !cacheRoot.isDirectory())
    { report="SF2 rejected: cannot create the decoded sample cache.";return false; }
    for(const auto& pz:presetZones)
    {
        if(pz.instrument<0 || static_cast<std::size_t>(pz.instrument+1)>=inCount)
            continue;
        const auto bagStart=u16(ins+static_cast<std::size_t>(pz.instrument)*22+20);
        const auto bagEnd=u16(ins+static_cast<std::size_t>(pz.instrument+1)*22+20);
        if(bagEnd<=bagStart || bagEnd>=ibCount){report="SF2 rejected: instrument zone indices are invalid.";return false;}
        Params instrumentGlobal;
        for(std::uint16_t z=bagStart;z<bagEnd;++z)
        {
            const auto start=u16(ib+static_cast<std::size_t>(z)*4);
            const auto end=u16(ib+static_cast<std::size_t>(z+1)*4);
            if(end<start || end>igCount){report="SF2 rejected: instrument generator indices are invalid.";return false;}
            const auto gs=generators(ig,igCount,start,end);Params local;
            applyGenerators(local,gs);
            if(local.sample<0){applyGenerators(instrumentGlobal,gs);continue;}
            Params merged=pz; // preset global + local preset-zone overrides
            // Instrument global generators are inherited by each sample zone.
            merged.lowKey=juce::jmax(merged.lowKey,instrumentGlobal.lowKey);
            merged.highKey=juce::jmin(merged.highKey,instrumentGlobal.highKey);
            merged.lowVelocity=juce::jmax(merged.lowVelocity,instrumentGlobal.lowVelocity);
            merged.highVelocity=juce::jmin(merged.highVelocity,instrumentGlobal.highVelocity);
            merged.coarse+=instrumentGlobal.coarse;merged.fine+=instrumentGlobal.fine;
            merged.attenuation+=instrumentGlobal.attenuation;merged.pan+=instrumentGlobal.pan;
            merged.root=instrumentGlobal.root>=0?instrumentGlobal.root:merged.root;
            merged.modes=instrumentGlobal.modes;
            merged.attack=instrumentGlobal.attack;merged.decay=instrumentGlobal.decay;
            merged.sustain=instrumentGlobal.sustain;merged.release=instrumentGlobal.release;
            // Local instrument-zone generators take precedence over globals.
            merged.lowKey=juce::jmax(merged.lowKey,local.lowKey);
            merged.highKey=juce::jmin(merged.highKey,local.highKey);
            merged.lowVelocity=juce::jmax(merged.lowVelocity,local.lowVelocity);
            merged.highVelocity=juce::jmin(merged.highVelocity,local.highVelocity);
            merged.coarse+=local.coarse;merged.fine+=local.fine;
            merged.attenuation+=local.attenuation;merged.pan+=local.pan;
            merged.attack=local.attack;merged.decay=local.decay;merged.sustain=local.sustain;merged.release=local.release;
            const auto has=[&](int op){return std::any_of(gs.begin(),gs.end(),[&](const auto& g){return g.first==op;});};
            merged.modes=has(54)?local.modes:instrumentGlobal.modes;merged.root=local.root>=0?local.root:merged.root;merged.sample=local.sample;
            if(!has(34))merged.attack=instrumentGlobal.attack;
            if(!has(36))merged.decay=instrumentGlobal.decay;
            if(!has(37))merged.sustain=instrumentGlobal.sustain;
            if(!has(38))merged.release=instrumentGlobal.release;
            if(merged.lowKey>merged.highKey || merged.lowVelocity>merged.highVelocity)continue;
            if(parsed.regions.size()>=maxRegions)
            { report="SF2 rejected: the selected preset exceeds the 32-region sampler limit.";return false; }
            if(static_cast<std::size_t>(merged.sample+1)>=shCount)
            { report="SF2 rejected: sample ID is outside the sample-header table.";return false; }
            const auto* sampleHeader=sh+static_cast<std::size_t>(merged.sample)*46;
            const auto sampleStart=u32(sampleHeader+20),sampleEnd=u32(sampleHeader+24);
            const auto loopStart=u32(sampleHeader+28),loopEnd=u32(sampleHeader+32);
            const auto sampleRate=u32(sampleHeader+36);
            const int originalPitch=sampleHeader[40],pitchCorrection=static_cast<std::int8_t>(sampleHeader[41]);
            const auto sampleType=u16(sampleHeader+44);
            if((sampleType&0x8000u)!=0 || (sampleType&0x7fffu)!=1 || sampleEnd<=sampleStart || sampleEnd>smpl->size/2
               || sampleRate<8000 || sampleRate>384000)
            { report="SF2 rejected: ROM, stereo-linked, malformed or unsupported sample header.";return false; }
            const std::size_t frames=sampleEnd-sampleStart,bytes=frames*2;
            if(frames>static_cast<std::size_t>(std::numeric_limits<int>::max())
               || wouldExceedByteLimit(totalSampleBytes,static_cast<std::int64_t>(bytes),maximumSoundLibraryDecodedBytes))
            { report="SF2 rejected: decoded samples exceed the 512 MiB bank limit.";return false; }
            totalSampleBytes+=static_cast<std::int64_t>(bytes);
            const auto cacheFile=cacheRoot.getChildFile("sample-"+juce::String(merged.sample)+".wav");
            if(!cacheFile.existsAsFile() || cacheFile.getSize()!=static_cast<juce::int64>(44+bytes))
                if(!writeWave(cacheFile,samples+static_cast<std::size_t>(sampleStart)*2,bytes,sampleRate))
                { report="SF2 rejected: could not write a decoded sample cache file.";return false; }
            SfzRegion region;region.sampleFile=cacheFile;
            region.lowKey=juce::jlimit(0,127,merged.lowKey);region.highKey=juce::jlimit(0,127,merged.highKey);
            region.lowVelocity=juce::jlimit(0,127,merged.lowVelocity);region.highVelocity=juce::jlimit(0,127,merged.highVelocity);
            region.rootKey=merged.root>=0?juce::jlimit(0,127,merged.root):(originalPitch==255?60:originalPitch);
            region.tuneCents=static_cast<float>(merged.coarse*100+merged.fine-pitchCorrection);
            region.volumeDb=juce::jlimit(-96.0f,24.0f,-static_cast<float>(merged.attenuation)/10.0f);
            region.pan=juce::jlimit(-100.0f,100.0f,static_cast<float>(merged.pan)/5.0f);
            region.attackSeconds=static_cast<float>(timecentsSeconds(merged.attack));
            region.decaySeconds=static_cast<float>(timecentsSeconds(merged.decay));
            region.sustainPercent=static_cast<float>(100.0*std::pow(10.0,-static_cast<double>(merged.sustain)/200.0));
            region.releaseSeconds=static_cast<float>(timecentsSeconds(merged.release));
            region.sampleOffset=0;region.sampleEnd=static_cast<int>(frames);
            if(loopStart>=sampleStart && loopEnd<=sampleEnd && loopEnd>loopStart)
            {
                region.loopStart=static_cast<int>(loopStart-sampleStart);
                region.loopEnd=static_cast<int>(loopEnd-sampleStart);
                region.loopContinuous=(merged.modes&1)==1;
                region.loopSustain=(merged.modes&3)==3;
            }
            parsed.regions.push_back(std::move(region));
        }
    }
    if(parsed.regions.empty()){report="SF2 rejected: no playable sample zones found in the first preset.";return false;}
    result=std::move(parsed);
    report="Loaded SF2 preset '"+presetName+"' • "+juce::String(static_cast<int>(result.regions.size()))
        +" sample zones. First preset only; modulators and stereo-linked sample pairs are not yet rendered.";
    return true;
}
} // namespace mbp::resources
