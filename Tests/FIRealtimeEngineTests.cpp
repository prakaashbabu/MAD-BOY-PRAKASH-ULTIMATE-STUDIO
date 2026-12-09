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

        beginTest("Forty FI percussion pads have independent MIDI voices and opt-in playback");
        FIRealtimeEngine drums;
        drums.prepare(48000.0);
        drums.setPad(0, false, false, false, 96, 1);
        drums.setPad(39, true, false, true, 112, 0x0003); // A locked pad remains audible; lock only prevents editing.
        juce::MidiBuffer drumEvents;
        drums.generateMidi(drumEvents, 12000);
        int drumNotes = 0;
        juce::MidiBuffer::Iterator drumIt(drumEvents);
        while (drumIt.getNextEvent(message, position))
            if (message.isNoteOn()) {
                ++drumNotes;
                expectEquals(message.getChannel(), 10);
                expectEquals(message.getNoteNumber(), 75);
                expectEquals(message.getVelocity(), static_cast<juce::uint8>(112));
            }
        expectEquals(drumNotes, 2);

        beginTest("FI percussion pad patterns and enable states persist");
        ConfigService drumConfig;
        drums.saveToConfig(drumConfig);
        FIRealtimeEngine restoredDrums;
        restoredDrums.prepare(48000.0);
        restoredDrums.loadFromConfig(drumConfig);
        juce::MidiBuffer restoredDrumEvents;
        restoredDrums.generateMidi(restoredDrumEvents, 12000);
        int restoredDrumNotes = 0;
        juce::MidiBuffer::Iterator restoredDrumIt(restoredDrumEvents);
        while (restoredDrumIt.getNextEvent(message, position))
            if (message.isNoteOn()) {
                ++restoredDrumNotes;
                expectEquals(message.getNoteNumber(), 75);
                expectEquals(message.getVelocity(), static_cast<juce::uint8>(112));
            }
        expectEquals(restoredDrumNotes, 2);

        beginTest("FI song sections preserve independent patterns and bar lengths across twenty slots");
        FIRealtimeEngine sections;
        auto sectionTrack = sections.getParameters(19);
        sectionTrack.stepMask = 0x0003;
        sections.setTrack(19, sectionTrack, true, false, false, 0.8f, 0.0f);
        sections.setSectionBars(0, 4);
        sections.setActiveSection(3);
        sectionTrack.stepMask = 0x00f0;
        sections.setTrack(19, sectionTrack, true, false, false, 0.8f, 0.0f);
        sections.setSectionBars(3, 8);
        expectEquals(FIRealtimeEngine::getSectionName(0), juce::String("Intro"));
        expectEquals(FIRealtimeEngine::getSectionName(7), juce::String("Outro"));
        expect(FIRealtimeEngine::getSectionName(8).isEmpty());
        expectEquals(sections.getSectionBars(3), 8);
        sections.setActiveSection(0);
        expectEquals(static_cast<int>(sections.getParameters(19).stepMask), 0x0003);
        sections.setActiveSection(3);
        expectEquals(static_cast<int>(sections.getParameters(19).stepMask), 0x00f0);
        ConfigService sectionConfig;
        sections.saveToConfig(sectionConfig);
        FIRealtimeEngine restoredSections;
        restoredSections.loadFromConfig(sectionConfig);
        expectEquals(restoredSections.getActiveSection(), 3);
        expectEquals(restoredSections.getSectionBars(0), 4);
        expectEquals(restoredSections.getSectionBars(3), 8);
        expectEquals(static_cast<int>(restoredSections.getParameters(19).stepMask), 0x00f0);
        restoredSections.setActiveSection(0);
        expectEquals(static_cast<int>(restoredSections.getParameters(19).stepMask), 0x0003);
    }
};
static FIRealtimeEngineTests fiRealtimeEngineTests;
