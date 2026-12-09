#include <JuceHeader.h>
#include "../Source/FI/FIRealtimeEngine.h"

class FIRealtimeEngineTests final : public juce::UnitTest
{
public:
    FIRealtimeEngineTests() : UnitTest("FI Realtime Engine", "FI") {}
    void runTest() override
    {
        using namespace mbp;
        using namespace mbp::fi;
        beginTest("FI supports twenty independently addressed live MIDI tracks");
        FIRealtimeEngine engine;
        engine.prepare(48000.0);
        StepMidiGenerator::Parameters p;
        p.enabled = true; p.stepMask = 1; p.rootNote = 48; p.velocity = 91;
        p.tempoBpm = 120.0f; p.gate = 0.5f; p.midiChannel = 16;
        engine.setTrack(19, p, true, false, false, 0.8f, 0.0f);
        juce::MidiBuffer events;
        engine.generateMidi(events, 6000);
        bool noteOn = false, noteOff = false, volumeCC = false, panCC = false;
        juce::MidiBuffer::Iterator it(events);
        juce::MidiMessage message; int position = 0;
        while (it.getNextEvent(message, position))
        {
            if (message.isNoteOn()) { noteOn = true; expectEquals(message.getChannel(), 16); expectEquals(message.getNoteNumber(), 48); }
            if (message.isNoteOff()) { noteOff = true; expectEquals(message.getChannel(), 16); }
            if (message.isController() && message.getControllerNumber() == 7) volumeCC = true;
            if (message.isController() && message.getControllerNumber() == 10) panCC = true;
        }
        expect(noteOn); expect(noteOff); expect(volumeCC); expect(panCC);

        beginTest("Inactive and muted FI slots do not generate note events");
        engine.setTrack(19, p, false, false, false, 0.8f, 0.0f);
        events.clear(); engine.generateMidi(events, 6000);
        bool anyNote = false; juce::MidiBuffer::Iterator inactiveIt(events);
        while (inactiveIt.getNextEvent(message, position)) anyNote = anyNote || message.isNoteOn() || message.isNoteOff();
        expect(!anyNote);
        engine.setTrack(19, p, true, true, false, 0.8f, 0.0f);
        events.clear(); engine.generateMidi(events, 6000);
        bool mutedNote = false; juce::MidiBuffer::Iterator mutedIt(events);
        while (mutedIt.getNextEvent(message, position)) mutedNote = mutedNote || message.isNoteOn() || message.isNoteOff();
        expect(!mutedNote);

        beginTest("FI generator settings persist independently of FI track storage");
        ConfigService config;
        p.stepMask = 0x8421; p.rootNote = 55; p.scale = 1; p.velocity = 77; p.tempoBpm = 97.0f;
        engine.setTrack(3, p, true, false, false, 0.6f, -0.25f);
        engine.saveToConfig(config);
        FIRealtimeEngine restored;
        restored.loadFromConfig(config);
        const auto saved = restored.getParameters(3);
        expectEquals(static_cast<int>(saved.stepMask), 0x8421);
        expectEquals(saved.rootNote, 55);
        expectEquals(saved.scale, 1);
        expectEquals(saved.velocity, 77);
        expectEquals(static_cast<int>(saved.tempoBpm), 97);
    }
};
static FIRealtimeEngineTests fiRealtimeEngineTests;
