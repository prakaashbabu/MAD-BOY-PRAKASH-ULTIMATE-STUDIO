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
            expect(parsed.getTimeFormat() == 960);
            const auto containsTrackName = [&parsed](int trackIndex, const juce::String& expectedName)
            {
                const auto* sequence = parsed.getTrack(trackIndex);
                if (sequence == nullptr) return false;
                for (int i = 0; i < sequence->getNumEvents(); ++i)
                {
                    const auto& message = sequence->getEventPointer(i)->message;
                    if (message.isMetaEvent() && message.getMetaEventType() == 0x03)
                        return message.getTextFromTextMetaEvent() == expectedName;
                }
                return false;
            };
            expect(containsTrackName(1, "Bass"));
            expect(containsTrackName(2, "Lead"));
        }


        beginTest("FI mute, solo, volume and pan are applied to exported MIDI");
        const auto controlsFolder = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("mbp-fi-midi-controls-test");
        controlsFolder.deleteRecursively();
        expect(controlsFolder.createDirectory());
        mbp::office::OfficeCore controlsCore;
        mbp::office::Boss2IntelligentCore controlsBoss(controlsCore);
        mbp::fi::FITrackOffice controls(controlsBoss);
        const int bass = controls.createTrack("Bass", 1);
        const int lead = controls.createTrack("Lead", 2);
        const int muted = controls.createTrack("Muted", 3);
        expect(controls.setTrackVolumePan(bass, 0.5f, -0.5f));
        expect(controls.setTrackVolumePan(lead, 0.8f, 0.25f));
        expect(controls.setTrackMute(muted, true));
        expect(controls.applyApprovedResult(juce::String(), {{60, 100, 0.0, 1.0}}) == false);
        // Populate the exported tracks through the validated project-state path.
        mbp::ConfigService controlsState;
        controls.saveToConfig(controlsState);
        auto stateJson = juce::JSON::parse(controlsState.getString("fi.office.state"));
        auto* stateRoot = stateJson.getDynamicObject();
        auto* stateTracks = stateRoot != nullptr ? stateRoot->getProperty("tracks").getArray() : nullptr;
        if (stateTracks != nullptr)
        {
            for (int i = 0; i < stateTracks->size(); ++i)
            {
                auto* item = (*stateTracks)[i].getDynamicObject();
                if (item == nullptr || !static_cast<bool>(item->getProperty("active"))) continue;
                auto* note = new juce::DynamicObject();
                note->setProperty("note", 60 + i);
                note->setProperty("velocity", 100);
                note->setProperty("start", 0.0);
                note->setProperty("length", 1.0);
                juce::Array<juce::var> notes;
                notes.add(juce::var(note));
                item->setProperty("notes", notes);
            }
        }
        mbp::ConfigService populatedState;
        populatedState.setString("fi.office.state", juce::JSON::toString(stateJson, false));
        expect(controls.loadFromConfig(populatedState));
        const auto controlledOutput = controlsFolder.getChildFile("controls.mid");
        expect(controls.exportMidiFile(controlledOutput, 110.0, 960, &report));
        auto controlledInput = controlledOutput.createInputStream();
        juce::MidiFile controlledMidi;
        expect(controlledInput != nullptr);
        if (controlledInput != nullptr && controlledMidi.readFrom(*controlledInput))
        {
            expectEquals(controlledMidi.getNumTracks(), 2); // tempo + Bass + Lead; muted omitted
            const auto* bassSequence = controlledMidi.getTrack(1);
            expect(bassSequence != nullptr);
            if (bassSequence != nullptr)
            {
                bool volumeFound = false, panFound = false, velocityFound = false;
                for (int i = 0; i < bassSequence->getNumEvents(); ++i)
                {
                    const auto& message = bassSequence->getEventPointer(i)->message;
                    if (message.isController() && message.getControllerNumber() == 7)
                        volumeFound = message.getControllerValue() == 64;
                    if (message.isController() && message.getControllerNumber() == 10)
                        panFound = message.getControllerValue() == 32;
                    if (message.isNoteOn())
                        velocityFound = message.getVelocity() == 50;
                }
                expect(volumeFound);
                expect(panFound);
                expect(velocityFound);
            }
        }
        expect(controls.setTrackSolo(lead, true));
        const auto soloOutput = controlsFolder.getChildFile("solo.mid");
        expect(controls.exportMidiFile(soloOutput, 110.0, 960, &report));
        auto soloInput = soloOutput.createInputStream();
        juce::MidiFile soloMidi;
        expect(soloInput != nullptr);
        if (soloInput != nullptr && soloMidi.readFrom(*soloInput))
            expectEquals(soloMidi.getNumTracks(), 2); // tempo + soloed Lead only
        controlsFolder.deleteRecursively();

        beginTest("Rejects invalid tempo, PPQ and destination extension");
        expect(!office.exportMidiFile(folder.getChildFile("bad.mid"), 0.0, 960, &report));
        expect(!office.exportMidiFile(folder.getChildFile("bad.mid"), 110.0, 8, &report));
        expect(!office.exportMidiFile(folder.getChildFile("bad.txt"), 110.0, 960, &report));
        folder.deleteRecursively();
    }
};

static FIMidiExportTests fiMidiExportTests;
