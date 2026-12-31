#include <JuceHeader.h>
#include <memory>
#include "../Source/FI/FIRealtimeEngine.h"

class FIRealtimeEngineTests final : public juce::UnitTest
{
public:
    FIRealtimeEngineTests() : UnitTest("FI Realtime Engine", "FI-RealtimeEngine") {}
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

        beginTest("Per-destination MIDI keeps composition slots and percussion on independent outputs");
        FIRealtimeEngine destinationEngine;
        destinationEngine.prepare(48000.0);
        StepMidiGenerator::Parameters destinationParameters;
        destinationParameters.enabled = true;
        destinationParameters.stepMask = 0x0001;
        destinationParameters.rootNote = 36;
        destinationParameters.velocity = 100;
        destinationParameters.tempoBpm = 120.0f;
        destinationParameters.gate = 0.5f;
        destinationParameters.midiChannel = 10;
        destinationEngine.setTrack(0, destinationParameters, true, false, false, 0.8f, 0.0f);
        destinationEngine.setTrack(1, destinationParameters, true, false, false, 0.8f, 0.0f);
        destinationEngine.setPad(0, true, false, false, 100, 0x0001);

        std::array<juce::MidiBuffer, FIRealtimeEngine::maximumTracks> destinationTracks;
        juce::MidiBuffer destinationPercussion;
        destinationEngine.generateMidiByDestination(destinationTracks, destinationPercussion, 6000);
        const auto countMatching = [](const juce::MidiBuffer& buffer, bool noteOn)
        {
            int count = 0;
            juce::MidiBuffer::Iterator iterator(buffer);
            juce::MidiMessage item;
            int offset = 0;
            while (iterator.getNextEvent(item, offset))
                if (noteOn ? item.isNoteOn() : item.isNoteOff())
                    if (item.getChannel() == 10 && item.getNoteNumber() == 36)
                        ++count;
            return count;
        };
        expectEquals(countMatching(destinationTracks[0], true), 1,
                     "Composition slot 1 must receive its own note-on.");
        expectEquals(countMatching(destinationTracks[1], true), 1,
                     "Composition slot 2 must receive the same pitch independently.");
        expectEquals(countMatching(destinationTracks[0], false), 1);
        expectEquals(countMatching(destinationTracks[1], false), 1);
        expectEquals(countMatching(destinationPercussion, true), 1,
                     "Percussion must use its dedicated destination stream.");
        expectEquals(countMatching(destinationPercussion, false), 1);
        expectEquals(countMatching(destinationTracks[2], true), 0,
                     "Unused composition slots must not receive another slot's notes.");

        beginTest("Per-destination path emits volume and pan controllers on the owning slot stream");
        bool slotZeroVolume = false, slotOneVolume = false, slotZeroPan = false;
        juce::MidiBuffer::Iterator slotZeroIt(destinationTracks[0]);
        while (slotZeroIt.getNextEvent(message, position))
        {
            slotZeroVolume = slotZeroVolume
                || (message.isController() && message.getControllerNumber() == 7);
            slotZeroPan = slotZeroPan
                || (message.isController() && message.getControllerNumber() == 10);
        }
        juce::MidiBuffer::Iterator slotOneIt(destinationTracks[1]);
        while (slotOneIt.getNextEvent(message, position))
            slotOneVolume = slotOneVolume
                || (message.isController() && message.getControllerNumber() == 7);
        expect(slotZeroVolume);
        expect(slotOneVolume);
        expect(slotZeroPan);

        beginTest("Switching from merged MIDI to destination streams sends an all-notes-off safety reset");
        FIRealtimeEngine modeSwitchEngine;
        modeSwitchEngine.prepare(48000.0);
        modeSwitchEngine.setTrack(0, destinationParameters, true, false, false, 0.8f, 0.0f);
        juce::MidiBuffer mergedBeforeSwitch;
        modeSwitchEngine.generateMidi(mergedBeforeSwitch, 6000);
        std::array<juce::MidiBuffer, FIRealtimeEngine::maximumTracks> switchedTracks;
        juce::MidiBuffer switchedPercussion;
        modeSwitchEngine.generateMidiByDestination(switchedTracks, switchedPercussion, 6000);
        bool resetSeen = false, switchedVolumeCC = false, switchedPanCC = false;
        juce::MidiBuffer::Iterator switchIt(switchedTracks[0]);
        while (switchIt.getNextEvent(message, position))
        {
            resetSeen = resetSeen || message.isAllNotesOff();
            switchedVolumeCC = switchedVolumeCC
                || (message.isController() && message.getControllerNumber() == 7);
            switchedPanCC = switchedPanCC
                || (message.isController() && message.getControllerNumber() == 10);
        }
        expect(resetSeen, "The new output topology must release voices from the previous merged stream.");
        expect(switchedVolumeCC, "The destination bus must receive a fresh volume CC after topology changes.");
        expect(switchedPanCC, "The destination bus must receive a fresh pan CC after topology changes.");

        beginTest("Changing a live track's MIDI channel resends its volume and pan controllers");
        FIRealtimeEngine channelEngine;
        channelEngine.prepare(48000.0);
        auto channelParameters = p;
        channelParameters.enabled = false;
        channelParameters.midiChannel = 2;
        channelEngine.setTrack(0, channelParameters, true, false, false, 0.55f, 0.25f);
        juce::MidiBuffer channelInitial;
        channelEngine.generateMidi(channelInitial, 128);
        channelParameters.midiChannel = 7;
        channelEngine.setTrack(0, channelParameters, true, false, false, 0.55f, 0.25f);
        juce::MidiBuffer channelChanged;
        channelEngine.generateMidi(channelChanged, 128);
        bool channelVolume = false, channelPan = false;
        juce::MidiBuffer::Iterator channelIt(channelChanged);
        while (channelIt.getNextEvent(message, position))
        {
            if (message.isController() && message.getChannel() == 7
                && message.getControllerNumber() == 7) channelVolume = true;
            if (message.isController() && message.getChannel() == 7
                && message.getControllerNumber() == 10) channelPan = true;
        }
        expect(channelVolume, "Volume must be sent on the newly selected MIDI channel.");
        expect(channelPan, "Pan must be sent on the newly selected MIDI channel.");

        beginTest("Reactivating a track resends its cached MIDI controllers");
        channelEngine.setTrack(0, channelParameters, false, false, false, 0.55f, 0.25f);
        juce::MidiBuffer deactivated;
        channelEngine.generateMidi(deactivated, 128);
        channelEngine.setTrack(0, channelParameters, true, false, false, 0.55f, 0.25f);
        juce::MidiBuffer reactivated;
        channelEngine.generateMidi(reactivated, 128);
        bool reactivatedVolume = false, reactivatedPan = false;
        juce::MidiBuffer::Iterator reactivatedIt(reactivated);
        while (reactivatedIt.getNextEvent(message, position))
        {
            if (message.isController() && message.getChannel() == 7
                && message.getControllerNumber() == 7) reactivatedVolume = true;
            if (message.isController() && message.getChannel() == 7
                && message.getControllerNumber() == 10) reactivatedPan = true;
        }
        expect(reactivatedVolume);
        expect(reactivatedPan);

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

        beginTest("Realtime restore applies section-zero masks even when legacy track masks differ");
        ConfigService sectionZeroConfig;
        sectionZeroConfig.setInt("fi.realtime.activeSection", 0);
        sectionZeroConfig.setInt("fi.realtime.track.3.mask", 0x0000);
        sectionZeroConfig.setInt("fi.realtime.section.0.track.3.mask", 0x0004);
        FIRealtimeEngine sectionZeroRestored;
        sectionZeroRestored.loadFromConfig(sectionZeroConfig);
        expectEquals(static_cast<int>(sectionZeroRestored.getParameters(3).stepMask), 0x0004);
        expectEquals(sectionZeroRestored.getActiveSection(), 0);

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
        expect(drums.getPadParameters(39).enabled); // Runtime suppression must not overwrite the pad's stored enabled setting.

        beginTest("Muting one FI producer preserves a shared note until the final producer releases it");
        FIRealtimeEngine sharedVoiceEngine;
        sharedVoiceEngine.prepare(48000.0);
        StepMidiGenerator::Parameters sharedTrack;
        sharedTrack.enabled = true;
        sharedTrack.stepMask = 0x0001;
        sharedTrack.rootNote = 36;
        sharedTrack.velocity = 100;
        sharedTrack.tempoBpm = 120.0f;
        sharedTrack.gate = 1.0f;
        sharedTrack.midiChannel = 10;
        sharedVoiceEngine.setTrack(0, sharedTrack, true, false, false, 0.8f, 0.0f);
        sharedVoiceEngine.setPad(0, true, false, false, 100, 0x0001);
        juce::MidiBuffer sharedStarted;
        sharedVoiceEngine.generateMidi(sharedStarted, 1000);
        int sharedNoteOns = 0;
        juce::MidiBuffer::Iterator sharedStartedIt(sharedStarted);
        while (sharedStartedIt.getNextEvent(message, position))
            if (message.isNoteOn() && message.getChannel() == 10 && message.getNoteNumber() == 36)
                ++sharedNoteOns;
        expectEquals(sharedNoteOns, 1,
                     "Two FI producers sharing a MIDI key must emit only one Note-On.");

        sharedVoiceEngine.setPad(0, true, true, false, 100, 0x0001);
        juce::MidiBuffer sharedPadMuted;
        sharedVoiceEngine.generateMidi(sharedPadMuted, 1000);
        bool prematureSharedNoteOff = false;
        juce::MidiBuffer::Iterator sharedPadMutedIt(sharedPadMuted);
        while (sharedPadMutedIt.getNextEvent(message, position))
            prematureSharedNoteOff = prematureSharedNoteOff
                || (message.isNoteOff() && message.getChannel() == 10 && message.getNoteNumber() == 36);
        expect(!prematureSharedNoteOff,
               "Muting the pad must not silence the still-active composition track.");

        sharedVoiceEngine.setTrack(0, sharedTrack, true, true, false, 0.8f, 0.0f);
        juce::MidiBuffer sharedTrackMuted;
        sharedVoiceEngine.generateMidi(sharedTrackMuted, 1000);
        int finalSharedNoteOffs = 0;
        juce::MidiBuffer::Iterator sharedTrackMutedIt(sharedTrackMuted);
        while (sharedTrackMutedIt.getNextEvent(message, position))
            if (message.isNoteOff() && message.getChannel() == 10 && message.getNoteNumber() == 36)
                ++finalSharedNoteOffs;
        expectEquals(finalSharedNoteOffs, 1,
                     "The final producer release must emit exactly one Note-Off.");

        beginTest("FI percussion pad mute releases an active note without changing its enabled setting");
        FIRealtimeEngine padMuteEngine;
        padMuteEngine.prepare(48000.0);
        padMuteEngine.setPad(0, true, false, false, 100, 0x0001);
        juce::MidiBuffer padStarted;
        padMuteEngine.generateMidi(padStarted, 1000);
        bool padNoteStarted = false;
        juce::MidiBuffer::Iterator padStartedIt(padStarted);
        while (padStartedIt.getNextEvent(message, position))
            padNoteStarted = padNoteStarted || message.isNoteOn();
        expect(padNoteStarted);
        padMuteEngine.setPad(0, true, true, false, 100, 0x0001);
        juce::MidiBuffer padMuted;
        padMuteEngine.generateMidi(padMuted, 1000);
        bool padNoteReleased = false;
        juce::MidiBuffer::Iterator padMutedIt(padMuted);
        while (padMutedIt.getNextEvent(message, position))
            padNoteReleased = padNoteReleased
                || (message.isNoteOff() && message.getChannel() == 10
                    && message.getNoteNumber() == 36 && position == 0);
        expect(padNoteReleased);
        expect(padMuteEngine.getPadParameters(0).enabled);

        beginTest("FI percussion pad releases its active note when host transport stops");
        FIRealtimeEngine padStopEngine;
        padStopEngine.prepare(48000.0);
        padStopEngine.setPad(0, true, false, false, 100, 0x0001);
        padStopEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer padPlaying;
        padStopEngine.generateMidi(padPlaying, 1000);
        bool padStopNoteOn = false;
        juce::MidiBuffer::Iterator padPlayingIt(padPlaying);
        while (padPlayingIt.getNextEvent(message, position))
            padStopNoteOn = padStopNoteOn || (message.isNoteOn()
                && message.getChannel() == 10 && message.getNoteNumber() == 36);
        expect(padStopNoteOn);
        padStopEngine.setHostTransport(true, false, 120.0, 0.02, true);
        juce::MidiBuffer padStopped;
        padStopEngine.generateMidi(padStopped, 1000);
        bool padStopNoteOff = false;
        juce::MidiBuffer::Iterator padStoppedIt(padStopped);
        while (padStoppedIt.getNextEvent(message, position))
            padStopNoteOff = padStopNoteOff || (message.isNoteOff()
                && message.getChannel() == 10 && message.getNoteNumber() == 36);
        expect(padStopNoteOff);

        beginTest("FI composition track mute releases its active owned MIDI voice at block start");
        FIRealtimeEngine trackMuteEngine;
        trackMuteEngine.prepare(48000.0);
        StepMidiGenerator::Parameters lifecycleTrack;
        lifecycleTrack.enabled = true;
        lifecycleTrack.stepMask = 0x0001;
        lifecycleTrack.rootNote = 52;
        lifecycleTrack.velocity = 100;
        lifecycleTrack.tempoBpm = 120.0f;
        lifecycleTrack.gate = 1.0f;
        lifecycleTrack.midiChannel = 5;
        trackMuteEngine.setTrack(0, lifecycleTrack, true, false, false, 0.8f, 0.0f);
        juce::MidiBuffer trackMuteStart;
        trackMuteEngine.generateMidi(trackMuteStart, 1000);
        bool trackMuteStarted = false;
        juce::MidiBuffer::Iterator trackMuteStartIt(trackMuteStart);
        while (trackMuteStartIt.getNextEvent(message, position))
            trackMuteStarted = trackMuteStarted || (message.isNoteOn()
                && message.getChannel() == 5 && message.getNoteNumber() == 52);
        expect(trackMuteStarted);
        trackMuteEngine.setTrack(0, lifecycleTrack, true, true, false, 0.8f, 0.0f);
        juce::MidiBuffer trackMuteEnd;
        trackMuteEngine.generateMidi(trackMuteEnd, 1000);
        bool trackMuteReleased = false;
        juce::MidiBuffer::Iterator trackMuteEndIt(trackMuteEnd);
        while (trackMuteEndIt.getNextEvent(message, position))
            trackMuteReleased = trackMuteReleased || (message.isNoteOff()
                && message.getChannel() == 5 && message.getNoteNumber() == 52 && position == 0);
        expect(trackMuteReleased);

        beginTest("FI composition track losing solo eligibility releases its owned MIDI voice");
        FIRealtimeEngine trackSoloEngine;
        trackSoloEngine.prepare(48000.0);
        trackSoloEngine.setTrack(0, lifecycleTrack, true, false, false, 0.8f, 0.0f);
        juce::MidiBuffer trackSoloStart;
        trackSoloEngine.generateMidi(trackSoloStart, 1000);
        bool trackSoloStarted = false;
        juce::MidiBuffer::Iterator trackSoloStartIt(trackSoloStart);
        while (trackSoloStartIt.getNextEvent(message, position))
            trackSoloStarted = trackSoloStarted || message.isNoteOn();
        expect(trackSoloStarted);
        auto silentSoloTrack = lifecycleTrack;
        silentSoloTrack.enabled = false;
        silentSoloTrack.stepMask = 0;
        trackSoloEngine.setTrack(1, silentSoloTrack, true, false, true, 0.8f, 0.0f);
        juce::MidiBuffer trackSoloEnd;
        trackSoloEngine.generateMidi(trackSoloEnd, 1000);
        bool trackSoloReleased = false;
        juce::MidiBuffer::Iterator trackSoloEndIt(trackSoloEnd);
        while (trackSoloEndIt.getNextEvent(message, position))
            trackSoloReleased = trackSoloReleased || (message.isNoteOff()
                && message.getChannel() == 5 && message.getNoteNumber() == 52 && position == 0);
        expect(trackSoloReleased);

        beginTest("FI composition track host stop and seek release active owned voices");
        FIRealtimeEngine trackTransportEngine;
        trackTransportEngine.prepare(48000.0);
        trackTransportEngine.setTrack(0, lifecycleTrack, true, false, false, 0.8f, 0.0f);
        trackTransportEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer transportStart;
        trackTransportEngine.generateMidi(transportStart, 1000);
        bool transportStarted = false;
        juce::MidiBuffer::Iterator transportStartIt(transportStart);
        while (transportStartIt.getNextEvent(message, position))
            transportStarted = transportStarted || message.isNoteOn();
        expect(transportStarted);
        trackTransportEngine.setHostTransport(true, false, 120.0, 0.02, true);
        juce::MidiBuffer transportStop;
        trackTransportEngine.generateMidi(transportStop, 1000);
        bool transportStopped = false;
        juce::MidiBuffer::Iterator transportStopIt(transportStop);
        while (transportStopIt.getNextEvent(message, position))
            transportStopped = transportStopped || (message.isNoteOff()
                && message.getChannel() == 5 && message.getNoteNumber() == 52);
        expect(transportStopped);

        FIRealtimeEngine trackSeekEngine;
        trackSeekEngine.prepare(48000.0);
        trackSeekEngine.setTrack(0, lifecycleTrack, true, false, false, 0.8f, 0.0f);
        trackSeekEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer seekStart;
        trackSeekEngine.generateMidi(seekStart, 1000);
        trackSeekEngine.setHostTransport(true, true, 120.0, 2.0, true);
        juce::MidiBuffer seekEnd;
        trackSeekEngine.generateMidi(seekEnd, 1000);
        bool seekReleased = false;
        juce::MidiBuffer::Iterator seekEndIt(seekEnd);
        while (seekEndIt.getNextEvent(message, position))
            seekReleased = seekReleased || (message.isNoteOff()
                && message.getChannel() == 5 && message.getNoteNumber() == 52 && position == 0);
        expect(seekReleased);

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

        beginTest("FI office note snapshots schedule sample-accurate note on and off events");
        FIRealtimeEngine noteEngine;
        noteEngine.prepare(48000.0);
        auto notePublisher = std::make_unique<FINoteSnapshot>();
        const FINoteSnapshot::Note phrase[] { { 72, 105, 0.5, 0.25 } };
        expect(notePublisher->publishTrack(0, phrase, 1, 3, true, false, false));
        noteEngine.setNoteSnapshot(notePublisher.get());
        auto silent = noteEngine.getParameters(0);
        silent.enabled = true;
        silent.midiChannel = 3;
        silent.rootNote = 72;
        silent.stepMask = 1;
        silent.tempoBpm = 120.0f;
        noteEngine.setTrack(0, silent, true, false, false, 0.8f, 0.0f);
        noteEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer phraseEvents;
        noteEngine.generateMidi(phraseEvents, 24000);
        int noteOnPosition = -1, noteOffPosition = -1, snapshotNoteOnCount = 0;
        juce::MidiBuffer::Iterator phraseIt(phraseEvents);
        while (phraseIt.getNextEvent(message, position))
            if (message.getChannel() == 3 && message.getNoteNumber() == 72)
            {
                if (message.isNoteOn()) { noteOnPosition = position; ++snapshotNoteOnCount; }
                if (message.isNoteOff()) noteOffPosition = position;
            }
        expectEquals(noteOnPosition, 12000);
        expectEquals(snapshotNoteOnCount, 1);
        expectEquals(noteOffPosition, 18000);
        expect(noteEngine.getParameters(0).enabled); // Snapshot takeover must not overwrite the user's enabled setting.

        beginTest("FI snapshot preserves explicitly shared MIDI channel routing across composition tracks");
        FIRealtimeEngine routingEngine;
        routingEngine.prepare(48000.0);
        auto routingPublisher = std::make_unique<FINoteSnapshot>();
        const FINoteSnapshot::Note sharedPitch[] { { 64, 100, 0.0, 1.0 } };
        expect(routingPublisher->publishTrack(0, sharedPitch, 1, 1, true, false, false));
        expect(routingPublisher->publishTrack(1, sharedPitch, 1, 10, true, false, false));
        expect(routingPublisher->publishTrack(2, sharedPitch, 1, 10, true, false, false));
        expect(routingPublisher->publishTrack(19, sharedPitch, 1, 16, true, false, false));
        routingEngine.setNoteSnapshot(routingPublisher.get());
        routingEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer routedEvents;
        routingEngine.generateMidi(routedEvents, 12000);
        std::array<int, 17> routedNoteOns {};
        juce::MidiBuffer::Iterator routedIt(routedEvents);
        while (routedIt.getNextEvent(message, position))
            if (message.isNoteOn() && message.getNoteNumber() == 64)
                ++routedNoteOns[static_cast<std::size_t>(message.getChannel())];
        expectEquals(routedNoteOns[1], 1);
        expectEquals(routedNoteOns[10], 1);
        expectEquals(routedNoteOns[16], 1);
        int routedTotal = 0;
        for (int channel = 1; channel <= 16; ++channel)
            routedTotal += routedNoteOns[static_cast<std::size_t>(channel)];
        expectEquals(routedTotal, 3);
        // The one-beat notes extend beyond the first half-beat block. Advance the host
        // to beat 1.0 so both track owners release and only one shared Note-Off is emitted.
        routingEngine.setHostTransport(true, true, 120.0, 1.0, true);
        juce::MidiBuffer routedRelease;
        routingEngine.generateMidi(routedRelease, 6000);
        int sharedChannelNoteOffs = 0;
        juce::MidiBuffer::Iterator sharedOffIt(routedRelease);
        while (sharedOffIt.getNextEvent(message, position))
            if (message.isNoteOff() && message.getChannel() == 10 && message.getNoteNumber() == 64)
                ++sharedChannelNoteOffs;
        expectEquals(sharedChannelNoteOffs, 1); // Shared channel/pitch receives one final Note-Off.

        beginTest("FI snapshot and percussion pad share channel 10 pitch 36 without premature Note-Off");
        FIRealtimeEngine crossProducerEngine;
        crossProducerEngine.prepare(48000.0);
        auto crossProducerPublisher = std::make_unique<FINoteSnapshot>();
        const FINoteSnapshot::Note longKick[] { { 36, 100, 0.0, 0.5 } };
        expect(crossProducerPublisher->publishTrack(0, longKick, 1, 10, true, false, false));
        crossProducerEngine.setNoteSnapshot(crossProducerPublisher.get());
        crossProducerEngine.setTrack(0, silent, true, false, false, 0.8f, 0.0f);
        crossProducerEngine.setPad(0, true, false, false, 96, 0x0001);
        crossProducerEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer crossProducerFirst;
        crossProducerEngine.generateMidi(crossProducerFirst, 12000);
        int crossFirstOns = 0, crossFirstOffs = 0;
        juce::MidiBuffer::Iterator crossFirstIt(crossProducerFirst);
        while (crossFirstIt.getNextEvent(message, position))
            if (message.getChannel() == 10 && message.getNoteNumber() == 36)
            {
                if (message.isNoteOn()) ++crossFirstOns;
                if (message.isNoteOff()) ++crossFirstOffs;
            }
        expectEquals(crossFirstOns, 1);
        expectEquals(crossFirstOffs, 0); // The pad's shorter voice cannot stop the longer snapshot note.
        crossProducerEngine.setHostTransport(true, true, 120.0, 0.5, true);
        juce::MidiBuffer crossProducerSecond;
        crossProducerEngine.generateMidi(crossProducerSecond, 1000);
        int crossSecondOffs = 0;
        juce::MidiBuffer::Iterator crossSecondIt(crossProducerSecond);
        while (crossSecondIt.getNextEvent(message, position))
            if (message.isNoteOff() && message.getChannel() == 10 && message.getNoteNumber() == 36)
                ++crossSecondOffs;
        expectEquals(crossSecondOffs, 1);

        beginTest("FI snapshot note offs are flushed when host transport stops");
        FIRealtimeEngine stopEngine;
        stopEngine.prepare(48000.0);
        stopEngine.setNoteSnapshot(notePublisher.get());
        stopEngine.setTrack(0, silent, true, false, false, 0.8f, 0.0f);
        stopEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer firstBlock;
        stopEngine.generateMidi(firstBlock, 18000);
        stopEngine.setHostTransport(true, false, 120.0, 0.375, true);
        juce::MidiBuffer stoppedBlock;
        stopEngine.generateMidi(stoppedBlock, 6000);
        bool flushed = false;
        juce::MidiBuffer::Iterator stoppedIt(stoppedBlock);
        while (stoppedIt.getNextEvent(message, position))
            flushed = flushed || (message.isNoteOff() && message.getChannel() == 3
                                  && message.getNoteNumber() == 72);
        expect(flushed);

        beginTest("FI snapshot immediately releases a held note when its track is muted");
        FIRealtimeEngine muteEngine;
        muteEngine.prepare(48000.0);
        auto mutePublisher = std::make_unique<FINoteSnapshot>();
        expect(mutePublisher->publishTrack(0, phrase, 1, 3, true, false, false));
        muteEngine.setNoteSnapshot(mutePublisher.get());
        muteEngine.setTrack(0, silent, true, false, false, 0.8f, 0.0f);
        muteEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer heldBlock;
        muteEngine.generateMidi(heldBlock, 18000);
        expect(mutePublisher->publishTrack(0, phrase, 1, 3, true, true, false));
        muteEngine.setHostTransport(true, true, 120.0, 0.75, true);
        juce::MidiBuffer mutedBlock;
        muteEngine.generateMidi(mutedBlock, 6000);
        bool muteReleasedAtBlockStart = false;
        juce::MidiBuffer::Iterator mutedBlockIt(mutedBlock);
        while (mutedBlockIt.getNextEvent(message, position))
            muteReleasedAtBlockStart = muteReleasedAtBlockStart
                || (message.isNoteOff() && message.getChannel() == 3
                    && message.getNoteNumber() == 72 && position == 0);
        expect(muteReleasedAtBlockStart);


        beginTest("FI snapshot immediately releases a held note when its track loses solo eligibility");
        FIRealtimeEngine soloEngine;
        soloEngine.prepare(48000.0);
        auto soloPublisher = std::make_unique<FINoteSnapshot>();
        expect(soloPublisher->publishTrack(0, phrase, 1, 3, true, false, false));
        expect(soloPublisher->publishTrack(1, nullptr, 0, 4, true, false, false));
        soloEngine.setNoteSnapshot(soloPublisher.get());
        soloEngine.setTrack(0, silent, true, false, false, 0.8f, 0.0f);
        auto silentSolo = silent;
        silentSolo.enabled = false;
        silentSolo.midiChannel = 4;
        soloEngine.setTrack(1, silentSolo, true, false, false, 0.8f, 0.0f);
        soloEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer soloHeldBlock;
        soloEngine.generateMidi(soloHeldBlock, 18000);
        expect(soloPublisher->publishTrack(1, nullptr, 0, 4, true, false, true));
        soloEngine.setTrack(1, silentSolo, true, false, true, 0.8f, 0.0f);
        soloEngine.setHostTransport(true, true, 120.0, 0.75, true);
        juce::MidiBuffer soloChangedBlock;
        soloEngine.generateMidi(soloChangedBlock, 6000);
        bool soloReleasedAtBlockStart = false;
        juce::MidiBuffer::Iterator soloChangedIt(soloChangedBlock);
        while (soloChangedIt.getNextEvent(message, position))
            soloReleasedAtBlockStart = soloReleasedAtBlockStart
                || (message.isNoteOff() && message.getChannel() == 3
                    && message.getNoteNumber() == 72 && position == 0);
        expect(soloReleasedAtBlockStart);


        beginTest("FI realtime engine caps pending note offs and skips excess note ons safely");
        FIRealtimeEngine overflowEngine;
        overflowEngine.prepare(48000.0);
        auto overflowPublisher = std::make_unique<FINoteSnapshot>();
        std::array<FINoteSnapshot::Note, FINoteSnapshot::maximumNotesPerTrack> denseNotes {};
        for (std::size_t i = 0; i < denseNotes.size(); ++i)
            denseNotes[i] = { static_cast<int>(i % 128), 90, 0.0, 8.0 };
        for (int track = 0; track < 5; ++track)
            expect(overflowPublisher->publishTrack(track, denseNotes.data(), denseNotes.size(),
                                                  (track % 16) + 1, true, false, false));
        overflowEngine.setNoteSnapshot(overflowPublisher.get());
        overflowEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer overflowEvents;
        overflowEngine.generateMidi(overflowEvents, 12000);
        int overflowNoteOns = 0;
        juce::MidiBuffer::Iterator overflowIt(overflowEvents);
        while (overflowIt.getNextEvent(message, position))
            if (message.isNoteOn()) ++overflowNoteOns;
        // Five tracks each publish 2048 note records, but pitches repeat 16 times
        // per channel. Voice ownership emits one Note-On per unique channel/pitch;
        // the 8192-entry pending-off ceiling admits the first four tracks.
        expectEquals(overflowNoteOns, 512);

        beginTest("FI snapshot playback recovers an overlapping note after a host seek");
        FIRealtimeEngine seekEngine;
        seekEngine.prepare(48000.0);
        seekEngine.setNoteSnapshot(notePublisher.get());
        seekEngine.setTrack(0, silent, true, false, false, 0.8f, 0.0f);
        seekEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer beforeSeek;
        seekEngine.generateMidi(beforeSeek, 6000);
        bool earlyNote = false;
        juce::MidiBuffer::Iterator beforeSeekIt(beforeSeek);
        while (beforeSeekIt.getNextEvent(message, position))
            earlyNote = earlyNote || message.isNoteOn();
        expect(!earlyNote);
        seekEngine.setHostTransport(true, true, 120.0, 0.625, true);
        juce::MidiBuffer afterSeek;
        seekEngine.generateMidi(afterSeek, 6000);
        int seekNoteOn = -1;
        juce::MidiBuffer::Iterator afterSeekIt(afterSeek);
        while (afterSeekIt.getNextEvent(message, position))
            if (message.isNoteOn() && message.getChannel() == 3
                && message.getNoteNumber() == 72)
                seekNoteOn = position;
        expectEquals(seekNoteOn, 0);

        beginTest("FI section snapshot replacement releases notes held from the previous section");
        FIRealtimeEngine sectionReleaseEngine;
        sectionReleaseEngine.prepare(48000.0);
        auto sectionReleasePublisher = std::make_unique<FINoteSnapshot>();
        const FINoteSnapshot::Note longIntroNote[] { { 72, 100, 0.0, 2.0 } };
        const FINoteSnapshot::Note laterVerseNote[] { { 67, 96, 4.0, 0.5 } };
        expect(sectionReleasePublisher->publishTrack(0, longIntroNote, 1, 3, true, false, false));
        sectionReleaseEngine.setNoteSnapshot(sectionReleasePublisher.get());
        sectionReleaseEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer introHeld;
        sectionReleaseEngine.generateMidi(introHeld, 1000);
        bool introStarted = false;
        juce::MidiBuffer::Iterator introHeldIt(introHeld);
        while (introHeldIt.getNextEvent(message, position))
            introStarted = introStarted || (message.isNoteOn() && message.getNoteNumber() == 72);
        expect(introStarted);
        expect(sectionReleasePublisher->publishTrack(0, laterVerseNote, 1, 3, true, false, false));
        sectionReleaseEngine.setHostTransport(true, true, 120.0, 0.05, true);
        juce::MidiBuffer verseChanged;
        sectionReleaseEngine.generateMidi(verseChanged, 1000);
        bool oldIntroReleased = false;
        juce::MidiBuffer::Iterator verseChangedIt(verseChanged);
        while (verseChangedIt.getNextEvent(message, position))
            oldIntroReleased = oldIntroReleased
                || (message.isNoteOff() && message.getNoteNumber() == 72 && position == 0);
        expect(oldIntroReleased);

        beginTest("FI section-local notes begin at the host PPQ where the section is selected");
        FIRealtimeEngine sectionTimelineEngine;
        sectionTimelineEngine.prepare(48000.0);
        auto sectionTimelinePublisher = std::make_unique<FINoteSnapshot>();
        const FINoteSnapshot::Note introLocal[] { { 60, 100, 0.0, 0.25 } };
        const FINoteSnapshot::Note chorusLocal[] { { 67, 110, 0.0, 0.5 } };
        expect(sectionTimelinePublisher->publishTrack(0, introLocal, 1, 3, true, false, false));
        sectionTimelineEngine.setNoteSnapshot(sectionTimelinePublisher.get());
        sectionTimelineEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer sectionIntroEvents;
        sectionTimelineEngine.generateMidi(sectionIntroEvents, 6000);
        bool introLocalStarted = false;
        juce::MidiBuffer::Iterator sectionIntroIt(sectionIntroEvents);
        while (sectionIntroIt.getNextEvent(message, position))
            introLocalStarted = introLocalStarted
                || (message.isNoteOn() && message.getNoteNumber() == 60);
        expect(introLocalStarted);

        expect(sectionTimelinePublisher->publishTrack(0, chorusLocal, 1, 3, true, false, false));
        sectionTimelineEngine.setActiveSection(3);
        sectionTimelineEngine.setHostTransport(true, true, 120.0, 8.0, true);
        juce::MidiBuffer sectionChorusEvents;
        sectionTimelineEngine.generateMidi(sectionChorusEvents, 6000);
        bool chorusLocalStartedAtSectionBoundary = false;
        bool introVoiceReleasedAtSectionBoundary = false;
        juce::MidiBuffer::Iterator sectionChorusIt(sectionChorusEvents);
        while (sectionChorusIt.getNextEvent(message, position))
        {
            chorusLocalStartedAtSectionBoundary = chorusLocalStartedAtSectionBoundary
                || (message.isNoteOn() && message.getNoteNumber() == 67 && position == 0);
            introVoiceReleasedAtSectionBoundary = introVoiceReleasedAtSectionBoundary
                || (message.isNoteOff() && message.getNoteNumber() == 60 && position == 0);
        }
        expect(chorusLocalStartedAtSectionBoundary);
        expect(introVoiceReleasedAtSectionBoundary);

        // Rewinding the host before the selected section's origin starts that
        // section from its local beginning again.
        sectionTimelineEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer rewoundSectionEvents;
        sectionTimelineEngine.generateMidi(rewoundSectionEvents, 1000);
        bool chorusRestartedAfterRewind = false;
        juce::MidiBuffer::Iterator rewoundSectionIt(rewoundSectionEvents);
        while (rewoundSectionIt.getNextEvent(message, position))
            chorusRestartedAfterRewind = chorusRestartedAfterRewind
                || (message.isNoteOn() && message.getNoteNumber() == 67 && position == 0);
        expect(chorusRestartedAfterRewind);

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
        beginTest("All twenty composition destinations and the separate percussion destination remain isolated");
        FIRealtimeEngine allDestinationsEngine;
        allDestinationsEngine.prepare(48000.0);
        StepMidiGenerator::Parameters allSlotsParameters;
        allSlotsParameters.enabled = true;
        allSlotsParameters.stepMask = 0x0001;
        allSlotsParameters.rootNote = 60;
        allSlotsParameters.velocity = 90;
        allSlotsParameters.tempoBpm = 120.0f;
        allSlotsParameters.gate = 0.5f;
        allSlotsParameters.midiChannel = 1;
        for (int slot = 0; slot < FIRealtimeEngine::maximumTracks; ++slot)
        {
            auto slotParameters = allSlotsParameters;
            slotParameters.rootNote = 60 + slot;
            allDestinationsEngine.setTrack(slot, slotParameters, true, false, false, 0.8f, 0.0f);
        }
        for (int pad = 0; pad < 40; ++pad)
            allDestinationsEngine.setPad(pad, true, false, false, 90,
                static_cast<std::uint16_t>(0x0001));
        std::array<juce::MidiBuffer, FIRealtimeEngine::maximumTracks> allSlotOutputs;
        juce::MidiBuffer allPadOutput;
        allDestinationsEngine.generateMidiByDestination(allSlotOutputs, allPadOutput, 6000);
        const auto hasNotePair = [](const juce::MidiBuffer& buffer, int channel, int pitch)
        {
            bool on = false;
            bool off = false;
            juce::MidiBuffer::Iterator iterator(buffer);
            juce::MidiMessage event;
            int sample = 0;
            while (iterator.getNextEvent(event, sample))
            {
                if (event.getChannel() != channel || event.getNoteNumber() != pitch)
                    continue;
                on = on || event.isNoteOn();
                off = off || event.isNoteOff();
            }
            return on && off;
        };
        for (int slot = 0; slot < FIRealtimeEngine::maximumTracks; ++slot)
        {
            expect(hasNotePair(allSlotOutputs[static_cast<std::size_t>(slot)], 1, 60 + slot),
                   "Each composition slot must receive only its own assigned note pair.");
            for (int other = 0; other < FIRealtimeEngine::maximumTracks; ++other)
                if (other != slot)
                    expect(!hasNotePair(allSlotOutputs[static_cast<std::size_t>(slot)], 1, 60 + other),
                           "A composition slot must not receive another slot's note pair.");
        }
        int percussionNoteOns = 0;
        int percussionNoteOffs = 0;
        juce::MidiBuffer::Iterator allPadIterator(allPadOutput);
        while (allPadIterator.getNextEvent(message, position))
        {
            if (message.isNoteOn()) ++percussionNoteOns;
            if (message.isNoteOff()) ++percussionNoteOffs;
            expectEquals(message.getChannel(), 10,
                         "All percussion pad events must remain on MIDI channel 10.");
        }
        expectEquals(percussionNoteOns, 40,
                     "All forty enabled pads should reach the separate percussion stream.");
        expectEquals(percussionNoteOffs, 40,
                     "All forty pad note-offs should remain on the percussion stream.");
        for (const auto& slotOutput : allSlotOutputs)
        {
            juce::MidiBuffer::Iterator slotIterator(slotOutput);
            while (slotIterator.getNextEvent(message, position))
                if (message.isNoteOn() || message.isNoteOff())
                    expectEquals(message.getChannel(), 1,
                                 "Composition events must not be mixed with percussion channel events.");
        }

        beginTest("Equal channel and pitch on two FI slots remain independent destination voices");
        FIRealtimeEngine duplicatePitchEngine;
        duplicatePitchEngine.prepare(48000.0);
        auto duplicatePitchParameters = allSlotsParameters;
        duplicatePitchParameters.rootNote = 48;
        duplicatePitchParameters.midiChannel = 7;
        duplicatePitchEngine.setTrack(2, duplicatePitchParameters, true, false, false, 0.8f, 0.0f);
        duplicatePitchEngine.setTrack(17, duplicatePitchParameters, true, false, false, 0.8f, 0.0f);
        std::array<juce::MidiBuffer, FIRealtimeEngine::maximumTracks> duplicatePitchOutputs;
        juce::MidiBuffer duplicatePitchPercussion;
        duplicatePitchEngine.generateMidiByDestination(duplicatePitchOutputs, duplicatePitchPercussion, 6000);
        const auto countNoteEvents = [](const juce::MidiBuffer& buffer, bool noteOn)
        {
            int count = 0;
            juce::MidiBuffer::Iterator iterator(buffer);
            juce::MidiMessage event;
            int sample = 0;
            while (iterator.getNextEvent(event, sample))
                if ((noteOn && event.isNoteOn()) || (!noteOn && event.isNoteOff()))
                    if (event.getChannel() == 7 && event.getNoteNumber() == 48)
                        ++count;
            return count;
        };
        expectEquals(countNoteEvents(duplicatePitchOutputs[2], true), 1,
                     "The first FI slot must emit its own same-pitch Note-On.");
        expectEquals(countNoteEvents(duplicatePitchOutputs[2], false), 1,
                     "The first FI slot must emit its own same-pitch Note-Off.");
        expectEquals(countNoteEvents(duplicatePitchOutputs[17], true), 1,
                     "The second FI slot must independently emit the same-pitch Note-On.");
        expectEquals(countNoteEvents(duplicatePitchOutputs[17], false), 1,
                     "The second FI slot must independently emit the same-pitch Note-Off.");
        for (int slot = 0; slot < FIRealtimeEngine::maximumTracks; ++slot)
            if (slot != 2 && slot != 17)
                expectEquals(countNoteEvents(duplicatePitchOutputs[static_cast<std::size_t>(slot)], true), 0,
                             "Unrelated FI destinations must not receive either slot's same-pitch Note-On.");

    }
};
static FIRealtimeEngineTests fiRealtimeEngineTests;
