#include <JuceHeader.h>
#include "../Source/Core/ModuleRegistry.h"
#include "../Source/Core/ConfigService.h"
#include "../Source/Modules/FoundationModule.h"
#include "../Source/Modules/StepMidiGenerator.h"
#include "../Source/FI/FIRealtimeEngine.h"
#include "../Source/Modules/MultiTrackArrangement.h"
#include "../Source/Office/OfficeCore.h"
#include <iostream>
#include <limits>

class CoreTests final : public juce::UnitTest
{
public:
    CoreTests() : UnitTest("MBP Core", "Foundation") {}
    void runTest() override
    {
        beginTest("Office directory defines the four approved members and BOSS-2 as head");
        mbp::office::OfficeCore office;
        const auto& members = office.directory().members();
        expectEquals(static_cast<int>(members.size()), 4);
        expect(office.directory().contains(mbp::office::MemberId::Boss1Composer));
        expect(office.directory().contains(mbp::office::MemberId::Boss2IntelligentCore));
        expect(office.directory().contains(mbp::office::MemberId::Boss3Research));
        expect(office.directory().contains(mbp::office::MemberId::ChamberAssistant));
        expect(members[1].isOfficeHead);
        expect(!members[0].isOfficeHead);
        expect(!members[2].isOfficeHead);
        expect(!members[3].isOfficeHead);
        expect(office.directory().findByStableId("chamber.assistant") != nullptr);
        expect(office.directory().findByStableId("boss2.intelligent-core") == &members[1]);
        expect(office.directory().findByStableId("unknown.member") == nullptr);

        beginTest("Only BOSS-2 can issue Office commands; members report through BOSS-2");
        expect(office.send(mbp::office::MemberId::Boss2IntelligentCore,
                           mbp::office::MemberId::Boss1Composer,
                           mbp::office::MessageKind::Command,
                           "Compose task", "Prepare a musical sketch.", "office-task-001"));
        expect(!office.send(mbp::office::MemberId::Boss1Composer,
                            mbp::office::MemberId::Boss3Research,
                            mbp::office::MessageKind::Command,
                            "Independent order", "This route must be rejected."));
        expect(!office.send(mbp::office::MemberId::Boss3Research,
                            mbp::office::MemberId::Boss1Composer,
                            mbp::office::MessageKind::Command,
                            "R&D order", "BOSS-3 cannot issue another member an Office command."));
        expect(!office.send(mbp::office::MemberId::ChamberAssistant,
                            mbp::office::MemberId::Boss1Composer,
                            mbp::office::MessageKind::Report,
                            "Wrong route", "Reports go to BOSS-2."));
        expect(office.send(mbp::office::MemberId::Boss3Research,
                           mbp::office::MemberId::Boss2IntelligentCore,
                           mbp::office::MessageKind::Report,
                           "Research report", "Initial findings are ready."));
        expectEquals(static_cast<int>(office.pendingMessageCount()), 2);

        beginTest("Office messages are delivered to the intended member and retain correlation");
        mbp::office::OfficeMessage officeMessage;
        expect(office.tryReceive(mbp::office::MemberId::Boss1Composer, officeMessage));
        expectEquals(officeMessage.subject, juce::String("Compose task"));
        expectEquals(officeMessage.payload, juce::String("Prepare a musical sketch."));
        expect(officeMessage.messageId.isNotEmpty());
        expectEquals(officeMessage.correlationId, juce::String("office-task-001"));
        expect(!office.tryReceive(mbp::office::MemberId::Boss1Composer, officeMessage));
        expect(office.tryReceive(mbp::office::MemberId::Boss2IntelligentCore, officeMessage));
        expectEquals(officeMessage.subject, juce::String("Research report"));
        expect(officeMessage.sender == mbp::office::MemberId::Boss3Research);

        beginTest("Office rejects incomplete messages and unknown recipients");
        expect(!office.send(mbp::office::MemberId::Boss2IntelligentCore,
                            mbp::office::MemberId::ChamberAssistant,
                            mbp::office::MessageKind::Command, {}, "Missing subject"));
        expect(!office.tryReceive(static_cast<mbp::office::MemberId>(99), officeMessage));
        expect(!office.send(mbp::office::MemberId::Boss2IntelligentCore,
                            mbp::office::MemberId::ChamberAssistant,
                            mbp::office::MessageKind::Command, "Missing payload", {}));

        beginTest("Registry accepts unique module and finds it");
        mbp::ModuleRegistry registry;
        expect(registry.registerModule(std::make_unique<mbp::FoundationModule>()));
        expectEquals(registry.size(), 1);
        expect(registry.findById("foundation") != nullptr);
        expect(!registry.registerModule(std::make_unique<mbp::FoundationModule>()));

        beginTest("Config stores and restores values");
        mbp::ConfigService config;
        config.setString("theme", "dark-gold");
        config.setInt("buffer", 512);
        config.setInt("ui.page.1.control.2", 64);
        expectEquals(config.getString("theme"), juce::String("dark-gold"));
        expectEquals(config.getInt("buffer"), 512);
        mbp::ConfigService restored;
        restored.fromValueTree(config.toValueTree());
        expectEquals(restored.getInt("buffer"), 512);
        config.setFloat("automation.masterOutputGain", 1.35f);
        restored.fromValueTree(config.toValueTree());
        expectWithinAbsoluteError(restored.getFloat("automation.masterOutputGain"), 1.35f, 0.0001f);
        config.setFloat("automation.invalid", std::numeric_limits<float>::infinity());
        expectEquals(restored.getFloat("automation.invalid", 0.75f), 0.75f);
        expectEquals(restored.getInt("ui.page.1.control.2"), 64);

        beginTest("Step MIDI generator emits sample-accurate note events");
        mbp::StepMidiGenerator generator;
        mbp::StepMidiGenerator::Parameters parameters;
        parameters.tempoBpm = 120.0f;
        parameters.rootNote = 60;
        parameters.scale = 0;
        parameters.stepMask = 0x0001;
        parameters.gate = 0.5f;
        parameters.velocity = 96;
        parameters.midiChannel = 5;
        parameters.enabled = true;
        generator.setParameters(parameters);
        generator.prepare(48000.0);
        juce::MidiBuffer generated;
        generator.generateMidi(generated, 6000);
        juce::MidiBuffer::Iterator iterator(generated);
        juce::MidiMessage message;
        int samplePosition = -1;
        expect(iterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(message.getChannel(), 5);
        expectEquals(message.getNoteNumber(), 60);
        expectEquals(message.getVelocity(), static_cast<juce::uint8>(96));
        expectEquals(samplePosition, 0);
        expect(iterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(message.getChannel(), 5);
        expectEquals(samplePosition, 3000);
        expect(!iterator.getNextEvent(message, samplePosition));

        beginTest("Step MIDI generator can be disabled without producing notes");
        parameters.enabled = false;
        generator.setParameters(parameters);
        generator.reset();
        generated.clear();
        generator.generateMidi(generated, 6000);
        expect(generated.isEmpty());

        beginTest("Independent instrument tracks and lock protection");
        mbp::MultiTrackArrangement arrangement;
        auto bass=arrangement.getTrack(0), pluck=arrangement.getTrack(1);
        bass.generator.stepMask=1; pluck.generator.stepMask=4;
        arrangement.setTrack(0,bass); arrangement.setTrack(1,pluck);
        arrangement.setLock(0,true);
        expect(!arrangement.regenerateTrack(0,1234u));
        expect(arrangement.regenerateTrack(1,1234u));
        expect(static_cast<int>(arrangement.getTrack(0).generator.stepMask) == 1);
        expect(static_cast<int>(arrangement.getTrack(1).generator.stepMask) != 4);
        beginTest("Track instrument labels, controls and patterns survive state save/restore");
        mbp::MultiTrackArrangement assignmentSource;
        assignmentSource.setInstrumentName(0, "FLEX - Warm Strings");
        auto assignedTrack = assignmentSource.getTrack(0);
        assignedTrack.generator.stepMask = 0x1357;
        assignedTrack.generator.rootNote = 48;
        assignedTrack.volume = 0.625f;
        assignedTrack.pan = -0.25f;
        assignedTrack.muted = true;
        assignedTrack.locked = true;
        assignmentSource.setTrack(0, assignedTrack);
        mbp::ConfigService assignmentConfig;
        assignmentSource.saveToConfig(assignmentConfig);
        mbp::MultiTrackArrangement assignmentRestored;
        assignmentRestored.loadFromConfig(assignmentConfig);
        const auto restoredTrack = assignmentRestored.getTrack(0);
        expectEquals(restoredTrack.instrument, juce::String("FLEX - Warm Strings"));
        expectEquals(static_cast<int>(restoredTrack.generator.stepMask), 0x1357);
        expectEquals(restoredTrack.generator.rootNote, 48);
        expectEquals(static_cast<int>(restoredTrack.volume * 1000.0f), 625);
        expectEquals(static_cast<int>(restoredTrack.pan * 1000.0f), -250);
        expect(restoredTrack.muted);
        expect(restoredTrack.locked);

        beginTest("All eight tracks keep independent step patterns and musical controls");
        mbp::MultiTrackArrangement independent;
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            auto track = independent.getTrack(i);
            track.generator.stepMask = static_cast<std::uint16_t>(1u << i);
            track.generator.rootNote = 40 + i;
            track.generator.velocity = 70 + i;
            track.generator.scale = i % 2;
            track.generator.tempoBpm = 90.0f + static_cast<float>(i * 5);
            track.generator.gate = 0.25f + static_cast<float>(i) * 0.05f;
            independent.setTrack(i, track);
        }
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            const auto track = independent.getTrack(i);
            expectEquals(static_cast<int>(track.generator.stepMask), 1 << i);
            expectEquals(track.generator.rootNote, 40 + i);
            expectEquals(track.generator.velocity, 70 + i);
            expectEquals(track.generator.scale, i % 2);
            expectEquals(static_cast<int>(track.generator.tempoBpm), 90 + i * 5);
            expectEquals(track.midiChannel, i + 1);
        }
        mbp::ConfigService independentConfig;
        independent.saveToConfig(independentConfig);
        mbp::MultiTrackArrangement independentRestored;
        independentRestored.loadFromConfig(independentConfig);
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            const auto track = independentRestored.getTrack(i);
            expectEquals(static_cast<int>(track.generator.stepMask), 1 << i);
            expectEquals(track.generator.rootNote, 40 + i);
            expectEquals(track.generator.velocity, 70 + i);
        }

        beginTest("Song sections keep independent per-track patterns and bar lengths");
        mbp::MultiTrackArrangement song;
        auto introBass = song.getTrack(0);
        introBass.generator.stepMask = 0x0003;
        song.setTrack(0, introBass);
        song.setSectionBars(0, 4);
        song.setActiveSection(3);
        auto chorusBass = song.getTrack(0);
        chorusBass.generator.stepMask = 0x00f0;
        song.setTrack(0, chorusBass);
        song.setSectionBars(3, 8);
        song.setActiveSection(0);
        expectEquals(static_cast<int>(song.getTrack(0).generator.stepMask), 0x0003);
        song.setActiveSection(3);
        expectEquals(static_cast<int>(song.getTrack(0).generator.stepMask), 0x00f0);
        expectEquals(song.getSectionBars(3), 8);
        mbp::ConfigService songConfig;
        song.saveToConfig(songConfig);
        mbp::MultiTrackArrangement songRestored;
        songRestored.loadFromConfig(songConfig);
        expectEquals(songRestored.getActiveSection(), 3);
        expectEquals(songRestored.getSectionBars(0), 4);
        expectEquals(songRestored.getSectionBars(3), 8);
        expectEquals(static_cast<int>(songRestored.getTrack(0).generator.stepMask), 0x00f0);
        songRestored.setActiveSection(0);
        expectEquals(static_cast<int>(songRestored.getTrack(0).generator.stepMask), 0x0003);

        beginTest("Song section names and bar lengths are safely bounded");
        expectEquals(mbp::MultiTrackArrangement::getSectionName(0), juce::String("Intro"));
        expectEquals(mbp::MultiTrackArrangement::getSectionName(7), juce::String("Outro"));
        expect(mbp::MultiTrackArrangement::getSectionName(8).isEmpty());
        songRestored.setSectionBars(2, 100);
        expectEquals(songRestored.getSectionBars(2), 64);
        songRestored.setSectionBars(2, 0);
        expectEquals(songRestored.getSectionBars(2), 1);

        beginTest("Solo routing keeps separate instrument MIDI channels");
        mbp::MultiTrackArrangement mix; auto a=mix.getTrack(0),b=mix.getTrack(1);
        a.generator.stepMask=1;b.generator.stepMask=1;mix.setTrack(0,a);mix.setTrack(1,b);
        mix.prepare(48000.0);mix.setSolo(1,true);juce::MidiBuffer events;mix.generateMidi(events,128);
        juce::MidiBuffer::Iterator ev(events);int count=0;
        while(ev.getNextEvent(message,samplePosition)){if(message.isNoteOn()||message.isNoteOff()){expectEquals(message.getChannel(),2);++count;}}
        expectEquals(count,1);
        beginTest("Per-track volume and pan emit MIDI CC 7 and CC 10");
        mbp::MultiTrackArrangement controls; controls.setVolumePan(2,0.5f,-1.0f); juce::MidiBuffer controlEvents; controls.generateMidi(controlEvents,64);
        bool sawVolume=false,sawPan=false; juce::MidiBuffer::Iterator controlIt(controlEvents);
        while(controlIt.getNextEvent(message,samplePosition)){if(message.isController()&&message.getChannel()==3&&message.getControllerNumber()==7){sawVolume=true;expectEquals(message.getControllerValue(),64);}if(message.isController()&&message.getChannel()==3&&message.getControllerNumber()==10){sawPan=true;expectEquals(message.getControllerValue(),0);}}
        expect(sawVolume);expect(sawPan);
        beginTest("Host transport stop releases notes and host tempo controls step timing");
        mbp::StepMidiGenerator transportGenerator;
        mbp::StepMidiGenerator::Parameters transportParameters;
        transportParameters.tempoBpm = 80.0f;
        transportParameters.stepMask = 0x0001;
        transportParameters.gate = 0.5f;
        transportParameters.enabled = true;
        transportGenerator.setParameters(transportParameters);
        transportGenerator.prepare(48000.0);
        transportGenerator.setHostTransport(true, true, 120.0, 0.0, false);
        juce::MidiBuffer transportBlock;
        transportGenerator.generateMidi(transportBlock, 128);
        juce::MidiBuffer::Iterator transportIterator(transportBlock);
        expect(transportIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        transportGenerator.setHostTransport(true, false, 120.0, 0.0, false);
        juce::MidiBuffer stoppedBlock;
        transportGenerator.generateMidi(stoppedBlock, 128);
        juce::MidiBuffer::Iterator stoppedIterator(stoppedBlock);
        expect(stoppedIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(samplePosition, 0);
        expect(!stoppedIterator.getNextEvent(message, samplePosition));
        transportGenerator.setHostTransport(true, true, 120.0, 0.0, false);
        juce::MidiBuffer restartedBlock;
        transportGenerator.generateMidi(restartedBlock, 128);
        juce::MidiBuffer::Iterator restartedIterator(restartedBlock);
        expect(restartedIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(samplePosition, 0);

        beginTest("Step division changes quarter, eighth and sixteenth timing");
        mbp::StepMidiGenerator divisionGenerator;
        mbp::StepMidiGenerator::Parameters divisionParameters;
        divisionParameters.tempoBpm = 120.0f;
        divisionParameters.stepMask = 0x0001;
        divisionParameters.gate = 0.5f;
        divisionParameters.stepDivision = 2;
        divisionParameters.enabled = true;
        divisionGenerator.setParameters(divisionParameters);
        divisionGenerator.prepare(48000.0);
        juce::MidiBuffer divisionEvents;
        divisionGenerator.generateMidi(divisionEvents, 7000);
        juce::MidiBuffer::Iterator divisionIterator(divisionEvents);
        expect(divisionIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(samplePosition, 0);
        expect(divisionIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(samplePosition, 6000);
        expectEquals(divisionGenerator.getParameters().stepDivision, 2);

        beginTest("Host PPQ aligns the pattern to the current beat");
        mbp::StepMidiGenerator ppqGenerator;
        mbp::StepMidiGenerator::Parameters ppqParameters;
        ppqParameters.tempoBpm = 120.0f;
        ppqParameters.rootNote = 60;
        ppqParameters.stepMask = static_cast<std::uint16_t>(1u << 2);
        ppqParameters.stepDivision = 1;
        ppqParameters.enabled = true;
        ppqGenerator.setParameters(ppqParameters);
        ppqGenerator.prepare(48000.0);
        ppqGenerator.setHostTransport(true, true, 120.0, 2.0, true);
        juce::MidiBuffer ppqEvents;
        ppqGenerator.generateMidi(ppqEvents, 128);
        juce::MidiBuffer::Iterator ppqIterator(ppqEvents);
        expect(ppqIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(message.getNoteNumber(), 62);
        expectEquals(samplePosition, 0);

        beginTest("Host seek re-anchors step and releases the previous note");
        mbp::StepMidiGenerator seekGenerator;
        mbp::StepMidiGenerator::Parameters seekParameters;
        seekParameters.tempoBpm = 120.0f;
        seekParameters.rootNote = 60;
        seekParameters.stepMask = static_cast<std::uint16_t>((1u << 0) | (1u << 4));
        seekParameters.stepDivision = 1;
        seekParameters.enabled = true;
        seekGenerator.setParameters(seekParameters);
        seekGenerator.prepare(48000.0);
        seekGenerator.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer beforeSeek;
        seekGenerator.generateMidi(beforeSeek, 128);
        seekGenerator.setHostTransport(true, true, 120.0, 4.0, true);
        juce::MidiBuffer afterSeek;
        seekGenerator.generateMidi(afterSeek, 128);
        juce::MidiBuffer::Iterator seekIterator(afterSeek);
        expect(seekIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(samplePosition, 0);
        expect(seekIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(message.getNoteNumber(), 64);
        expectEquals(samplePosition, 0);

        beginTest("Muted tracks do not emit note events while other tracks continue");
        mbp::MultiTrackArrangement muteMix;
        // Isolate the two tracks under test from the arrangement's other defaults.
        for (int i = 0; i < mbp::MultiTrackArrangement::trackCount; ++i)
        {
            auto track = muteMix.getTrack(i);
            track.generator.enabled = false;
            track.generator.stepMask = 0;
            muteMix.setTrack(i, track);
        }
        auto audible = muteMix.getTrack(0);
        auto muted = muteMix.getTrack(1);
        audible.generator.stepMask = 1;
        audible.generator.enabled = true;
        muted.generator.stepMask = 1;
        muted.generator.enabled = true;
        muteMix.setTrack(0, audible);
        muteMix.setTrack(1, muted);
        muteMix.prepare(48000.0);
        muteMix.setMute(1, true);
        juce::MidiBuffer muteEvents;
        muteMix.generateMidi(muteEvents, 128);
        juce::MidiBuffer::Iterator muteIterator(muteEvents);
        int audibleNotes = 0;
        while (muteIterator.getNextEvent(message, samplePosition))
            if (message.isNoteOn() || message.isNoteOff())
            {
                expectEquals(message.getChannel(), 1);
                ++audibleNotes;
            }
        expectEquals(audibleNotes, 1);

        beginTest("FI runtime mute gate releases notes without erasing the user's generator enable setting");
        mbp::StepMidiGenerator gatedGenerator;
        mbp::StepMidiGenerator::Parameters gatedParameters;
        gatedParameters.tempoBpm = 120.0f;
        gatedParameters.stepMask = 0x0001;
        gatedParameters.gate = 1.0f;
        gatedParameters.enabled = true;
        gatedGenerator.setParameters(gatedParameters);
        gatedGenerator.prepare(48000.0);
        juce::MidiBuffer gatedStart;
        gatedGenerator.generateMidi(gatedStart, 128);
        juce::MidiBuffer::Iterator gatedStartIt(gatedStart);
        expect(gatedStartIt.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        gatedGenerator.setRuntimeEnabled(false);
        juce::MidiBuffer gatedStop;
        gatedGenerator.generateMidi(gatedStop, 128);
        juce::MidiBuffer::Iterator gatedStopIt(gatedStop);
        expect(gatedStopIt.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expect(gatedGenerator.getParameters().enabled);
        gatedGenerator.reset();
        gatedGenerator.setRuntimeEnabled(true);
        juce::MidiBuffer gatedResume;
        gatedGenerator.generateMidi(gatedResume, 128);
        juce::MidiBuffer::Iterator gatedResumeIt(gatedResume);
        expect(gatedResumeIt.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());

        beginTest("FI percussion pads merge into the single host MIDI stream");
        mbp::fi::FIRealtimeEngine fiEngine;
        juce::MidiBuffer fiOutput;
        fiEngine.prepare(48000.0);
        fiEngine.setPercussionPad(0, true, 112, 0x0001, 36);
        fiEngine.generateMidi(fiOutput, 128);
        juce::MidiBuffer::Iterator fiIt(fiOutput);
        expect(fiIt.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(message.getChannel(), 10);
        expectEquals(message.getNoteNumber(), 36);
        expectEquals(static_cast<int>(message.getVelocity()), 112);
        fiEngine.setPercussionPad(0, false, 112, 0x0001, 36);
        fiEngine.generateMidi(fiOutput, 128);
        juce::MidiBuffer::Iterator fiOffIt(fiOutput);
        expect(fiOffIt.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(message.getChannel(), 10);
        expect(!fiOffIt.getNextEvent(message, samplePosition));

        beginTest("FI track volume and pan emit change-only MIDI controllers on the merged stream");
        mbp::fi::FIRealtimeEngine mixControllerEngine;
        mixControllerEngine.prepare(48000.0);
        mbp::StepMidiGenerator::Parameters mixControllerParameters;
        mixControllerParameters.enabled = false;
        mixControllerParameters.midiChannel = 6;
        mixControllerEngine.setTrack(3, mixControllerParameters, true, false, false, 0.5f, -0.5f);
        juce::MidiBuffer mixControllerOutput;
        mixControllerEngine.generateMidi(mixControllerOutput, 128);
        juce::MidiBuffer::Iterator mixControllerIterator(mixControllerOutput);
        int mixControllerCount = 0;
        bool fiSawVolume = false, fiSawPan = false;
        while (mixControllerIterator.getNextEvent(message, samplePosition))
        {
            ++mixControllerCount;
            expectEquals(samplePosition, 0);
            expect(message.isController());
            expectEquals(message.getChannel(), 6);
            if (message.getControllerNumber() == 7)
            { fiSawVolume = true; expectEquals(message.getControllerValue(), 64); }
            else if (message.getControllerNumber() == 10)
            { fiSawPan = true; expectEquals(message.getControllerValue(), 32); }
            else expect(false);
        }
        expectEquals(mixControllerCount, 2);
        expect(fiSawVolume && fiSawPan);

        mixControllerOutput.clear();
        mixControllerEngine.generateMidi(mixControllerOutput, 128);
        expect(mixControllerOutput.isEmpty());
        mixControllerEngine.setTrack(3, mixControllerParameters, true, false, false, 1.0f, 1.0f);
        mixControllerEngine.generateMidi(mixControllerOutput, 128);
        juce::MidiBuffer::Iterator changedMixIterator(mixControllerOutput);
        mixControllerCount = 0;
        fiSawVolume = false; fiSawPan = false;
        while (changedMixIterator.getNextEvent(message, samplePosition))
        {
            ++mixControllerCount;
            if (message.isController() && message.getControllerNumber() == 7)
            { fiSawVolume = true; expectEquals(message.getControllerValue(), 127); }
            if (message.isController() && message.getControllerNumber() == 10)
            { fiSawPan = true; expectEquals(message.getControllerValue(), 127); }
        }
        expectEquals(mixControllerCount, 2);
        expect(fiSawVolume && fiSawPan);

        beginTest("FI section reset releases active notes on the audio thread");
        mbp::StepMidiGenerator resetRequestGenerator;
        mbp::StepMidiGenerator::Parameters resetRequestParameters;
        resetRequestParameters.tempoBpm = 120.0f;
        resetRequestParameters.stepMask = 0x0001;
        resetRequestParameters.gate = 1.0f;
        resetRequestParameters.enabled = true;
        resetRequestGenerator.setParameters(resetRequestParameters);
        resetRequestGenerator.prepare(48000.0);
        juce::MidiBuffer resetStart;
        resetRequestGenerator.generateMidi(resetStart, 128);
        juce::MidiBuffer::Iterator resetStartIterator(resetStart);
        expect(resetStartIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        resetRequestGenerator.requestReset();
        juce::MidiBuffer resetRelease;
        resetRequestGenerator.generateMidi(resetRelease, 128);
        juce::MidiBuffer::Iterator resetReleaseIterator(resetRelease);
        expect(resetReleaseIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(samplePosition, 0);

        beginTest("FI song sections keep independent generator patterns and restore them from project state");
        mbp::fi::FIRealtimeEngine sectionEngine;
        mbp::StepMidiGenerator::Parameters sectionPattern;
        sectionPattern.stepMask = 0x0003;
        sectionPattern.rootNote = 48;
        sectionPattern.tempoBpm = 96.0f;
        sectionEngine.setTrack(0, sectionPattern, true, false, false, 0.8f, 0.0f);
        sectionEngine.setActiveSection(2);
        sectionPattern.stepMask = 0x00f0;
        sectionPattern.rootNote = 60;
        sectionPattern.tempoBpm = 128.0f;
        sectionEngine.setTrack(0, sectionPattern, true, false, false, 0.8f, 0.0f);
        sectionEngine.setActiveSection(0);
        expectEquals(static_cast<int>(sectionEngine.getParameters(0).stepMask), 0x0003);
        expectEquals(sectionEngine.getParameters(0).rootNote, 48);
        sectionEngine.setActiveSection(2);
        expectEquals(static_cast<int>(sectionEngine.getParameters(0).stepMask), 0x00f0);
        expectEquals(sectionEngine.getParameters(0).rootNote, 60);
        mbp::ConfigService sectionConfig;
        sectionEngine.saveToConfig(sectionConfig);
        mbp::fi::FIRealtimeEngine sectionRestored;
        sectionRestored.loadFromConfig(sectionConfig);
        expectEquals(sectionRestored.getActiveSection(), 2);
        expectEquals(static_cast<int>(sectionRestored.getParameters(0).stepMask), 0x00f0);
        sectionRestored.setActiveSection(0);
        expectEquals(static_cast<int>(sectionRestored.getParameters(0).stepMask), 0x0003);
        expectEquals(sectionRestored.getParameters(0).rootNote, 48);

        beginTest("Fresh FI percussion banks stay silent until pads are enabled");
        mbp::fi::FIRealtimeEngine silentPadBank;
        silentPadBank.prepare(48000.0);
        juce::MidiBuffer silentMergedOutput;
        silentPadBank.setActiveSection(1);
        silentPadBank.generateMidi(silentMergedOutput, 256);
        expect(silentMergedOutput.isEmpty());
        for (int section = 0; section < mbp::fi::FIRealtimeEngine::sectionCount; ++section)
        {
            silentPadBank.setActiveSection(section);
            for (int pad = 0; pad < mbp::fi::FIRealtimeEngine::percussionPadCount; ++pad)
                expect(!silentPadBank.getPercussionPadPattern(pad).enabled);
        }
        mbp::ConfigService emptyPadConfig;
        mbp::fi::FIRealtimeEngine restoredEmptyPadBank;
        restoredEmptyPadBank.loadFromConfig(emptyPadConfig);
        restoredEmptyPadBank.prepare(48000.0);
        restoredEmptyPadBank.generateMidi(silentMergedOutput, 256);
        expect(silentMergedOutput.isEmpty());

        beginTest("FI section defaults preserve the four percussion pad layers");
        mbp::fi::FIRealtimeEngine defaultPadLayers;
        defaultPadLayers.setActiveSection(1);
        const int expectedLayerNotes[] = { 36, 48, 60, 72 };
        for (int layer = 0; layer < 4; ++layer)
        {
            const auto defaultPad = defaultPadLayers.getPercussionPadPattern(layer * 10);
            expectEquals(defaultPad.midiNote, expectedLayerNotes[layer]);
        }

        beginTest("FI percussion pad patterns are independent across all song sections");
        mbp::fi::FIRealtimeEngine padSections;
        padSections.setPercussionPad(7, true, 111, 0x0021, 55);
        padSections.setActiveSection(3);
        padSections.setPercussionPad(7, false, 72, 0x0408, 63);
        padSections.setActiveSection(0);
        auto padA = padSections.getPercussionPadPattern(7);
        expect(padA.enabled);
        expectEquals(padA.velocity, 111);
        expectEquals(static_cast<int>(padA.stepMask), 0x0021);
        expectEquals(padA.midiNote, 55);
        padSections.setActiveSection(3);
        auto padB = padSections.getPercussionPadPattern(7);
        expect(!padB.enabled);
        expectEquals(padB.velocity, 72);
        expectEquals(static_cast<int>(padB.stepMask), 0x0408);
        expectEquals(padB.midiNote, 63);
        mbp::ConfigService padConfig;
        padSections.saveToConfig(padConfig);
        mbp::fi::FIRealtimeEngine padRestored;
        padRestored.loadFromConfig(padConfig);
        auto restoredPad = padRestored.getPercussionPadPattern(7);
        expect(!restoredPad.enabled);
        expectEquals(restoredPad.velocity, 72);
        expectEquals(static_cast<int>(restoredPad.stepMask), 0x0408);
        expectEquals(restoredPad.midiNote, 63);
        padRestored.setActiveSection(0);
        restoredPad = padRestored.getPercussionPadPattern(7);
        expect(restoredPad.enabled);
        expectEquals(restoredPad.velocity, 111);
        expectEquals(static_cast<int>(restoredPad.stepMask), 0x0021);

        beginTest("FI section track patterns and bar lengths survive save and restore");
        mbp::fi::FIRealtimeEngine sectionTracks;
        mbp::StepMidiGenerator::Parameters sectionZero;
        sectionZero.tempoBpm = 96.0f;
        sectionZero.rootNote = 48;
        sectionZero.stepMask = 0x0249;
        sectionZero.velocity = 83;
        sectionZero.enabled = true;
        sectionTracks.setTrack(19, sectionZero, true, false, false, 0.65f, -0.2f);
        sectionTracks.setSectionBars(0, 12);

        sectionTracks.setActiveSection(2);
        auto sectionTwo = sectionZero;
        sectionTwo.tempoBpm = 132.0f;
        sectionTwo.rootNote = 67;
        sectionTwo.stepMask = 0x8421;
        sectionTwo.velocity = 117;
        sectionTracks.setTrack(19, sectionTwo, true, false, false, 0.9f, 0.35f);
        sectionTracks.setSectionBars(2, 7);

        mbp::ConfigService sectionTrackConfig;
        sectionTracks.saveToConfig(sectionTrackConfig);
        mbp::fi::FIRealtimeEngine sectionTrackRestored;
        sectionTrackRestored.loadFromConfig(sectionTrackConfig);
        auto restoredSectionTwo = sectionTrackRestored.getParameters(19);
        expectWithinAbsoluteError(restoredSectionTwo.tempoBpm, 132.0f, 0.01f);
        expectEquals(restoredSectionTwo.rootNote, 67);
        expectEquals(static_cast<int>(restoredSectionTwo.stepMask), 0x8421);
        expectEquals(restoredSectionTwo.velocity, 117);
        expectEquals(sectionTrackRestored.getSectionBars(2), 7);

        sectionTrackRestored.setActiveSection(0);
        auto restoredSectionZero = sectionTrackRestored.getParameters(19);
        expectWithinAbsoluteError(restoredSectionZero.tempoBpm, 96.0f, 0.01f);
        expectEquals(restoredSectionZero.rootNote, 48);
        expectEquals(static_cast<int>(restoredSectionZero.stepMask), 0x0249);
        expectEquals(restoredSectionZero.velocity, 83);
        expectEquals(sectionTrackRestored.getSectionBars(0), 12);

        beginTest("All 20 FI tracks retain independent patterns in all 8 sections");
        mbp::fi::FIRealtimeEngine fullSectionBank;
        for (int section = 0; section < mbp::fi::FIRealtimeEngine::sectionCount; ++section)
        {
            fullSectionBank.setActiveSection(section);
            fullSectionBank.setSectionBars(section, section + 1);
            for (int track = 0; track < mbp::fi::FIRealtimeEngine::trackCount; ++track)
            {
                mbp::StepMidiGenerator::Parameters pattern;
                pattern.tempoBpm = 70.0f + static_cast<float>(section * 10 + track);
                pattern.rootNote = (36 + section * 7 + track) % 128;
                pattern.scale = (section + track) % 2;
                pattern.stepMask = static_cast<std::uint16_t>((1u << ((section + track) % 16))
                    | (1u << ((section * 3 + track + 5) % 16)));
                pattern.gate = 0.25f + static_cast<float>((section + track) % 60) / 100.0f;
                pattern.velocity = 40 + ((section * 20 + track) % 88);
                pattern.midiChannel = (track % 16) + 1;
                pattern.stepDivision = (section % 4) + 1;
                pattern.enabled = ((section + track) % 3) != 0;
                fullSectionBank.setTrack(track, pattern, true, false, false, 0.8f, 0.0f);
            }
            for (int pad = 0; pad < mbp::fi::FIRealtimeEngine::percussionPadCount; ++pad)
            {
                const int note = (24 + section * 5 + pad) % 128;
                const int velocity = 32 + ((section * 40 + pad) % 96);
                const auto mask = static_cast<std::uint16_t>(
                    (1u << ((section + pad) % 16)) | (1u << ((section + pad + 7) % 16)));
                fullSectionBank.setPercussionPad(pad, ((section + pad) % 4) != 0,
                                                  velocity, mask, note);
            }
        }

        mbp::ConfigService fullSectionConfig;
        fullSectionBank.saveToConfig(fullSectionConfig);
        mbp::fi::FIRealtimeEngine fullSectionRestored;
        fullSectionRestored.loadFromConfig(fullSectionConfig);
        for (int section = 0; section < mbp::fi::FIRealtimeEngine::sectionCount; ++section)
        {
            fullSectionRestored.setActiveSection(section);
            expectEquals(fullSectionRestored.getSectionBars(section), section + 1);
            for (int track = 0; track < mbp::fi::FIRealtimeEngine::trackCount; ++track)
            {
                const auto restored = fullSectionRestored.getParameters(track);
                const int expectedRoot = (36 + section * 7 + track) % 128;
                const auto expectedMask = static_cast<std::uint16_t>(
                    (1u << ((section + track) % 16))
                    | (1u << ((section * 3 + track + 5) % 16)));
                expectWithinAbsoluteError(restored.tempoBpm,
                    70.0f + static_cast<float>(section * 10 + track), 0.01f);
                expectEquals(restored.rootNote, expectedRoot);
                expectEquals(static_cast<int>(restored.stepMask), static_cast<int>(expectedMask));
                expectEquals(restored.velocity, 40 + ((section * 20 + track) % 88));
                expectEquals(restored.midiChannel, (track % 16) + 1);
                expectEquals(restored.stepDivision, (section % 4) + 1);
                expect(restored.enabled == (((section + track) % 3) != 0));
            }
            for (int pad = 0; pad < mbp::fi::FIRealtimeEngine::percussionPadCount; ++pad)
            {
                const auto restored = fullSectionRestored.getPercussionPadPattern(pad);
                const int expectedNote = (24 + section * 5 + pad) % 128;
                const int expectedVelocity = 32 + ((section * 40 + pad) % 96);
                const auto expectedMask = static_cast<std::uint16_t>(
                    (1u << ((section + pad) % 16)) | (1u << ((section + pad + 7) % 16)));
                expectEquals(restored.midiNote, expectedNote);
                expectEquals(restored.velocity, expectedVelocity);
                expectEquals(static_cast<int>(restored.stepMask), static_cast<int>(expectedMask));
                expect(restored.enabled == (((section + pad) % 4) != 0));
            }
        }

        beginTest("Disabling generator releases an already active note");
        mbp::StepMidiGenerator releaseGenerator;
        mbp::StepMidiGenerator::Parameters releaseParameters;
        releaseParameters.tempoBpm = 120.0f;
        releaseParameters.stepMask = 0x0001;
        releaseParameters.midiChannel = 7;
        releaseParameters.gate = 1.0f;
        releaseParameters.enabled = true;
        releaseGenerator.setParameters(releaseParameters);
        releaseGenerator.prepare(48000.0);
        juce::MidiBuffer firstBlock;
        releaseGenerator.generateMidi(firstBlock, 128);
        juce::MidiBuffer::Iterator firstIterator(firstBlock);
        expect(firstIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOn());
        expectEquals(samplePosition, 0);

        releaseParameters.enabled = false;
        releaseGenerator.setParameters(releaseParameters);
        juce::MidiBuffer releaseBlock;
        releaseGenerator.generateMidi(releaseBlock, 128);
        juce::MidiBuffer::Iterator releaseIterator(releaseBlock);
        expect(releaseIterator.getNextEvent(message, samplePosition));
        expect(message.isNoteOff());
        expectEquals(message.getChannel(), 7);
        expectEquals(samplePosition, 0);
        expect(!releaseIterator.getNextEvent(message, samplePosition));
    }
};
static CoreTests coreTests;

int main()
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    juce::UnitTestRunner runner;
    int failureCount = 0;

    // Run one suite at a time: a native crash is now attributed to the exact
    // suite instead of hiding every test in the category that happened to crash.
    const auto categories = juce::UnitTest::getAllCategories();
    const auto& allTests = juce::UnitTest::getAllTests();
    for (const auto& category : categories)
    {
        std::cout << "[TEST CATEGORY START] " << category << std::endl;
        for (auto* test : allTests)
        {
            if (test == nullptr || test->getCategory() != category)
                continue;

            std::cout << "[TEST SUITE START] " << test->getName() << std::endl;
            juce::Array<juce::UnitTest*> oneSuite;
            oneSuite.add(test);
            runner.runTests(oneSuite);
            for (int i = 0; i < runner.getNumResults(); ++i)
            {
                if (const auto* result = runner.getResult(i))
                {
                    failureCount += result->failures;
                    if (result->failures > 0)
                        std::cerr << "[FAILED SUITE] " << result->unitTestName << " / "
                                  << result->subcategoryName << " (" << result->failures
                                  << " failure(s))" << std::endl;
                    for (const auto& message : result->messages)
                        std::cerr << "[" << result->subcategoryName << "] " << message << std::endl;
                }
            }
            std::cout << "[TEST SUITE END] " << test->getName() << std::endl;
        }
        std::cout << "[TEST CATEGORY END] " << category << std::endl;
    }

    if (failureCount > 0)
        std::cerr << "MBP_CoreTests: " << failureCount << " assertion(s) failed." << std::endl;
    else
        std::cout << "MBP_CoreTests: all registered categories passed." << std::endl;

    return failureCount == 0 ? 0 : 1;
}
