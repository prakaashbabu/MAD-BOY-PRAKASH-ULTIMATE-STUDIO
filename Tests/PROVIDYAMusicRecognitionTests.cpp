#include <JuceHeader.h>
#include "../Source/Office/Future/Boss2MusicRuleEngine.h"
#include <vector>
#include <limits>

class PROVIDYAMusicRecognitionTests final : public juce::UnitTest
{
public:
    PROVIDYAMusicRecognitionTests():UnitTest("PRO VIDYA melodic and rhythmic recognition","PRO-VIDYA"){}
    void runTest() override
    {
        using namespace mbp::office;
        Boss2MusicRuleEngine engine;
        beginTest("Sequence grammar distinguishes Bhoop directional movement and pakad from a scale-only match");
        std::vector<MusicNoteEvent> bhoop;
        const int phrase[]={0,2,4,7,9,12,9,7,4,2,0};
        double beat=0.0;
        for(int cycle=0;cycle<3;++cycle)
            for(const auto interval:phrase)
                bhoop.push_back({60+interval,beat++,0.5,100});
        const auto raga=engine.recognizeRagaGrammar(bhoop,0);
        expect(raga.candidateAvailable,raga.limitation);
        expectEquals(raga.candidateName,juce::String("Bhoop / Bhupali"));
        expect(raga.arohaCoverage>0.75);
        expect(raga.avarohaCoverage>0.75);
        expect(raga.pakadMatch>0.75);
        expect(raga.confidence>0.75);

        beginTest("Layakari detects dugun from half-beat MIDI onsets");
        std::vector<MusicNoteEvent> dugun;
        for(int i=0;i<32;++i)dugun.push_back({60+(i%5),i*0.5,0.25,90});
        const auto doubleTime=engine.recognizeLayakari(dugun);
        expect(doubleTime.recognized);
        expectEquals(doubleTime.subdivisionRatio,2);
        expect(doubleTime.kind==LayakariKind::Dugun);
        expectWithinAbsoluteError(doubleTime.confidence,1.0,0.001);

        beginTest("Layakari detects tigun from triplet-grid MIDI onsets");
        std::vector<MusicNoteEvent> tigun;
        for(int i=0;i<36;++i)tigun.push_back({60+(i%7),i/3.0,1.0/3.0,88});
        const auto tripleTime=engine.recognizeLayakari(tigun);
        expect(tripleTime.recognized);
        expectEquals(tripleTime.subdivisionRatio,3);
        expect(tripleTime.kind==LayakariKind::Tigun);

        beginTest("Layakari detects barabar and chaugun grids");
        std::vector<MusicNoteEvent> barabar, chaugun;
        for(int i=0;i<16;++i)barabar.push_back({60+(i%5),static_cast<double>(i),0.5,90});
        for(int i=0;i<32;++i)chaugun.push_back({60+(i%7),i*0.25,0.125,88});
        const auto evenTime=engine.recognizeLayakari(barabar);
        const auto quadrupleTime=engine.recognizeLayakari(chaugun);
        expect(evenTime.recognized);
        expect(evenTime.kind==LayakariKind::Barabar);
        expectEquals(quadrupleTime.subdivisionRatio,4);
        expect(quadrupleTime.kind==LayakariKind::Chaugun);

        beginTest("Recognition abstains on insufficient or invalid MIDI evidence");
        expect(!engine.recognizeRagaGrammar({},0).candidateAvailable);
        expect(!engine.recognizeLayakari(std::vector<MusicNoteEvent>(4),0.0).recognized);
        auto invalid=dugun;invalid.front().beat=std::numeric_limits<double>::quiet_NaN();
        expect(!engine.recognizeLayakari(invalid).recognized);
    }
};
static PROVIDIDYAMusicRecognitionTests proVidyaMusicRecognitionTests;
