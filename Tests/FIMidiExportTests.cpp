#include <JuceHeader.h>
#include "../Source/FI/FITrackOffice.h"

class FIMidiExportTests final : public juce::UnitTest
{
public:
    FIMidiExportTests() : UnitTest("FI independent MIDI track export", "FI") {}

    void runTest() override
    {
        beginTest("Exports each active FI slot as its own MIDI track");
        mbp::office::OfficeCore officeCore;
        mbp::office::Boss2IntelligentCore boss2(officeCore);
        mbp::fi::FITrackOffice office(boss2);
        expectEquals(office.createTrack("Bass", 1), 0);
        expectEquals(office.createTrack("Lead", 2), 1);

        const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("mbp-fi-midi-export-test");
        folder.deleteRecursively();
        expect(folder.createDirectory());
        const auto output = folder.getChildFile("arrangement.mid");
        juce::String report;
        expect(office.exportMidiFile(output, 110.0, 960, &report));
        expect(output.existsAsFile());
        expect(output.getSize() > 0);
        expect(report.contains("2 independent FI track(s)"));

        auto input = output.createInputStream();
        juce::MidiFile parsed;
        expect(input != nullptr);
        if (input != nullptr)
        {
            expect(parsed.readFrom(*input));
            expectEquals(parsed.getNumTracks(), 3); // tempo + two independent FI slots
            expectEquals(parsed.getTimeFormat(), 960);
        }

        beginTest("Rejects invalid tempo, PPQ and destination extension");
        expect(!office.exportMidiFile(folder.getChildFile("bad.mid"), 0.0, 960, &report));
        expect(!office.exportMidiFile(folder.getChildFile("bad.mid"), 110.0, 8, &report));
        expect(!office.exportMidiFile(folder.getChildFile("bad.txt"), 110.0, 960, &report));
        folder.deleteRecursively();
    }
};

static FIMidiExportTests fiMidiExportTests;
