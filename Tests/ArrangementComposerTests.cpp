#include <JuceHeader.h>
#include "../Source/Office/Future/ArrangementComposer.h"

class ArrangementComposerTests final : public juce::UnitTest
{
public:
    ArrangementComposerTests() : UnitTest("Arrangement Composer", "Office-BOSS1") {}
    void runTest() override
    {
        using Composer = mbp::office::ArrangementComposer;
        beginTest("Builds four real MIDI roles across eight continuous sections");
        Composer::Settings settings;
        settings.style = Composer::Style::OdiaSambalpuriFolk;
        settings.bpm = 108;
        settings.rootNote = 62;
        settings.sectionCount = 8;
        settings.barsPerSection = 4;
        const auto arrangement = Composer::compose(settings);
        expect(arrangement.valid);
        expectEquals(static_cast<int>(arrangement.tracks.size()), 4);
        expectEquals(static_cast<int>(arrangement.sections.size()), 8);
        expect(arrangement.tracks[0].notes.size() > 100);
        expect(arrangement.tracks[1].notes.size() > 0);
        expect(arrangement.tracks[2].notes.size() > 0);
        expect(arrangement.tracks[3].notes.size() > 0);
        expectEquals(arrangement.tracks[0].midiChannel, 1);
        expectEquals(arrangement.tracks[3].midiChannel, 10);
        for (size_t i = 1; i < arrangement.sections.size(); ++i)
            expectWithinAbsoluteError(arrangement.sections[i].startBeat,
                arrangement.sections[i - 1].startBeat + arrangement.sections[i - 1].lengthBeats, 0.0001);

        beginTest("Styles create distinct musical note proposals");
        settings.style = Composer::Style::Rock;
        const auto rock = Composer::compose(settings);
        settings.style = Composer::Style::Electronic;
        const auto electronic = Composer::compose(settings);
        expect(rock.valid && electronic.valid);
        expect(rock.tracks[0].notes.size() == electronic.tracks[0].notes.size());
        bool distinct = false;
        for (size_t i = 0; i < rock.tracks[0].notes.size(); ++i)
            if (rock.tracks[0].notes[i].pitch != electronic.tracks[0].notes[i].pitch
                || rock.tracks[0].notes[i].lengthBeats != electronic.tracks[0].notes[i].lengthBeats)
                distinct = true;
        expect(distinct);

        beginTest("Bounds and invalid note data are rejected safely");
        settings.sectionCount = 99;
        settings.barsPerSection = 0;
        settings.bpm = 999;
        const auto bounded = Composer::compose(settings);
        expect(bounded.valid);
        expectEquals(bounded.settings.sectionCount, 8);
        expectEquals(bounded.settings.barsPerSection, 1);
        expectEquals(bounded.settings.bpm, 300);
        auto invalid = bounded;
        invalid.tracks[0].notes[0].pitch = 200;
        expect(!Composer::validate(invalid));
    }
};
static ArrangementComposerTests arrangementComposerTests;
