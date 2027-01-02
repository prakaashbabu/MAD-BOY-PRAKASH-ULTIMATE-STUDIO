#include <JuceHeader.h>
#include "../Source/Resources/Sf2Preset.h"
#include <cstdint>
#include <vector>

namespace
{
void u16(std::vector<std::uint8_t>& b,std::uint16_t v){b.push_back((std::uint8_t)v);b.push_back((std::uint8_t)(v>>8));}
void u32(std::vector<std::uint8_t>& b,std::uint32_t v){for(int i=0;i<4;++i)b.push_back((std::uint8_t)(v>>(i*8)));}
void id(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back((std::uint8_t)s[i]);}
void chunk(std::vector<std::uint8_t>& out,const char* name,const std::vector<std::uint8_t>& data)
{
    id(out,name);u32(out,(std::uint32_t)data.size());out.insert(out.end(),data.begin(),data.end());
    if(data.size()&1u)out.push_back(0);
}
std::vector<std::uint8_t> fixedName(const char* name,std::size_t length)
{
    std::vector<std::uint8_t> b(length,0);for(std::size_t i=0;name[i]&&i<length;++i)b[i]=(std::uint8_t)name[i];return b;
}
std::vector<std::uint8_t> makeSoundFont()
{
    std::vector<std::uint8_t> smpl;
    for(int i=0;i<110;++i)u16(smpl,(std::uint16_t)(i*173-9000));
    std::vector<std::uint8_t> sdta;id(sdta,"sdta");chunk(sdta,"smpl",smpl);
    std::vector<std::uint8_t> phdr;
    auto preset=fixedName("Test Piano",20);phdr.insert(phdr.end(),preset.begin(),preset.end());
    u16(phdr,0);u16(phdr,0);u16(phdr,0);u32(phdr,0);u32(phdr,0);u32(phdr,0);
    auto terminal=fixedName("EOP",20);phdr.insert(phdr.end(),terminal.begin(),terminal.end());
    u16(phdr,0);u16(phdr,0);u16(phdr,1);u32(phdr,0);u32(phdr,0);u32(phdr,0);
    std::vector<std::uint8_t> pbag;u16(pbag,0);u16(pbag,0);u16(pbag,1);u16(pbag,0);
    std::vector<std::uint8_t> pgen;u16(pgen,41);u16(pgen,0);
    std::vector<std::uint8_t> inst;
    auto iname=fixedName("Piano",20);inst.insert(inst.end(),iname.begin(),iname.end());u16(inst,0);
    auto iend=fixedName("EOI",20);inst.insert(inst.end(),iend.begin(),iend.end());u16(inst,1);
    std::vector<std::uint8_t> ibag;u16(ibag,0);u16(ibag,0);u16(ibag,1);u16(ibag,0);
    std::vector<std::uint8_t> igen;u16(igen,53);u16(igen,0);
    std::vector<std::uint8_t> shdr;
    auto sname=fixedName("Piano C4",20);shdr.insert(shdr.end(),sname.begin(),sname.end());
    u32(shdr,0);u32(shdr,64);u32(shdr,8);u32(shdr,56);u32(shdr,44100);
    shdr.push_back(60);shdr.push_back(0);u16(shdr,0);u16(shdr,1);
    auto send=fixedName("EOS",20);shdr.insert(shdr.end(),send.begin(),send.end());
    u32(shdr,64);u32(shdr,64);u32(shdr,64);u32(shdr,64);u32(shdr,44100);
    shdr.push_back(60);shdr.push_back(0);u16(shdr,0);u16(shdr,1);
    std::vector<std::uint8_t> pdta;id(pdta,"pdta");
    chunk(pdta,"phdr",phdr);chunk(pdta,"pbag",pbag);chunk(pdta,"pmod",std::vector<std::uint8_t>(10));
    chunk(pdta,"pgen",pgen);chunk(pdta,"inst",inst);chunk(pdta,"ibag",ibag);
    chunk(pdta,"imod",std::vector<std::uint8_t>(10));chunk(pdta,"igen",igen);chunk(pdta,"shdr",shdr);
    std::vector<std::uint8_t> root;id(root,"sfbk");chunk(root,"LIST",std::vector<std::uint8_t>(sdta.begin(),sdta.end()));
    chunk(root,"LIST",std::vector<std::uint8_t>(pdta.begin(),pdta.end()));
    std::vector<std::uint8_t> riff;id(riff,"RIFF");u32(riff,(std::uint32_t)root.size());riff.insert(riff.end(),root.begin(),root.end());
    return riff;
}
}

class SoundFont2PresetTests final : public juce::UnitTest
{
public:
    SoundFont2PresetTests():UnitTest("SoundFont 2 preset integration","Sound-Library"){}
    void runTest() override
    {
        using namespace mbp::resources;
        std::cout << "[SOUND TEST] SF2 first preset is converted to a playable sampler zone" << std::endl;

        beginTest("SF2 first preset is converted to a playable sampler zone");
        const auto file=juce::File::createTempFile(".sf2");
        const auto bytes=makeSoundFont();
        expect(file.replaceWithData(bytes.data(),bytes.size()));
        SfzPreset preset;juce::String name,report;
        expect(parseSf2Preset(file,preset,name,report),report);
        expectEquals(name,juce::String("Test Piano"));
        expectEquals((int)preset.regions.size(),1);
        if(preset.regions.size()==1)
        {
            const auto& region=preset.regions.front();
            expect(region.sampleFile.existsAsFile());
            expectEquals(region.rootKey,60);
            expectEquals(region.sampleEnd,64);
            expectEquals(region.loopStart,8);
            expectEquals(region.loopEnd,56);
        }
        file.deleteFile();
        std::cout << "[SOUND TEST] SF2 parser rejects a non-RIFF bank" << std::endl;

        beginTest("SF2 parser rejects a non-RIFF bank");
        const auto invalid=juce::File::createTempFile(".sf2");
        expect(invalid.replaceWithText("not a soundfont"));
        SfzPreset rejected;juce::String rejectedName,rejectedReport;
        expect(!parseSf2Preset(invalid,rejected,rejectedName,rejectedReport));
        expect(rejectedReport.contains("RIFF/sfbk") || rejectedReport.contains("truncated"));
        invalid.deleteFile();
    }
};
static SoundFont2PresetTests soundFont2PresetTests;
