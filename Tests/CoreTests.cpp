#include <JuceHeader.h>
#include "../Source/Core/ModuleRegistry.h"
#include "../Source/Core/ConfigService.h"
#include "../Source/Modules/FoundationModule.h"
#include "../Source/Modules/StepMidiGenerator.h"
#include "../Source/Modules/MultiTrackArrangement.h"
#include "../Source/Office/OfficeCore.h"
#include "../Source/Office/Boss2IntelligentCore.h"
#include "../Source/FI/FITrackOffice.h"
#include "../Source/FI/FIRealtimeEngine.h"
#include <iostream>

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

        beginTest("Default step generator uses a root pulse instead of assuming Major");
        mbp::StepMidiGenerator neutralGenerator;
        auto neutralParameters = neutralGenerator.getParameters();
        expectEquals(neutralParameters.scale, 2);
        neutralParameters.tempoBpm = 120.0f;
        neutralParameters.rootNote = 57;
        neutralParameters.scale = 2;
        neutralParameters.stepMask = 0x0005;
        neutralParameters.gate = 0.5f;
        neutralGenerator.setParameters(neutralParameters);
        neutralGenerator.prepare(48000.0);
        juce::MidiBuffer neutralEvents;
        neutralGenerator.generateMidi(neutralEvents, 13000);
        juce::MidiBuffer::Iterator neutralIterator(neutralEvents);
        int neutralNoteOns = 0;
        while (neutralIterator.getNextEvent(message, samplePosition))
            if (message.isNoteOn())
            {
                expectEquals(message.getNoteNumber(), 57);
                ++neutralNoteOns;
            }
        expectEquals(neutralNoteOns, 2);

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
        const auto lockedResult = arrangement.regenerateTrack(0,1234u);
        const auto unlockedResult = arrangement.regenerateTrack(1,1234u);
        std::cout << "[DIAG TrackLock] lockedResult=" << lockedResult
                  << " unlockedResult=" << unlockedResult
                  << " lockedMask=" << arrangement.getTrack(0).generator.stepMask
                  << " regeneratedMask=" << arrangement.getTrack(1).generator.stepMask << std::endl;
        expect(!lockedResult, "locked track must reject regeneration");
        expect(unlockedResult, "unlocked track must accept regeneration");
        expect(static_cast<int>(arrangement.getTrack(0).generator.stepMask) == 1, "locked track pattern must remain unchanged");
        expect(static_cast<int>(arrangement.getTrack(1).generator.stepMask) != 4, "unlocked track pattern must change");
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

        beginTest("FI sections keep independent notes and survive save/restore");
        mbp::office::OfficeCore fiOfficeCore;
        mbp::office::Boss2IntelligentCore fiBoss2(fiOfficeCore);
        mbp::fi::FITrackOffice fiOffice(fiBoss2);
        const int fiLead = fiOffice.createTrack("FI Lead", 1);
        expect(fiLead >= 0);
        std::vector<mbp::fi::FITrackOffice::NoteEvent> introNotes {
            { 60, 90, 0.0, 1.0 }, { 62, 92, 1.0, 1.0 }
        };
        std::vector<mbp::fi::FITrackOffice::NoteEvent> chorusNotes {
            { 67, 104, 0.0, 2.0 }, { 69, 106, 2.0, 2.0 }
        };
        expect(fiOffice.setTrackNotes(fiLead, introNotes));
        expect(fiOffice.setActiveSection(3));
        expect(fiOffice.setTrackNotes(fiLead, chorusNotes));
        expect(!fiOffice.setActiveSection(-1));
        expect(!fiOffice.setActiveSection(mbp::fi::FITrackOffice::sectionCount));
        expectEquals(fiOffice.getActiveSection(), 3);
        expect(fiOffice.setActiveSection(0));
        expectEquals(static_cast<int>(fiOffice.getTrack(fiLead).notes.size()), 2);
        expectEquals(fiOffice.getTrack(fiLead).notes[0].note, 60);
        mbp::ConfigService fiConfig;
        fiOffice.saveToConfig(fiConfig);
        mbp::fi::FITrackOffice fiRestored(fiBoss2);
        expect(fiRestored.loadFromConfig(fiConfig));
        expectEquals(fiRestored.getActiveSection(), 0);
        expect(fiRestored.setActiveSection(3));
        expectEquals(static_cast<int>(fiRestored.getTrack(fiLead).notes.size()), 2);
        expectEquals(fiRestored.getTrack(fiLead).notes[0].note, 67);
        expectEquals(fiRestored.getTrack(fiLead).notes[1].velocity, 106);

        beginTest("FI enforces the 20-slot composition limit independently of its 40 percussion pads");
        mbp::office::OfficeCore capacityOfficeCore;
        mbp::office::Boss2IntelligentCore capacityBoss2(capacityOfficeCore);
        mbp::fi::FITrackOffice capacityOffice(capacityBoss2);
        for (int slot = 0; slot < mbp::fi::FITrackOffice::maximumTracks; ++slot)
            expectEquals(capacityOffice.createTrack("Composition " + juce::String(slot + 1), (slot % 16) + 1), slot);
        expectEquals(capacityOffice.activeTrackCount(), mbp::fi::FITrackOffice::maximumTracks);
        expectEquals(capacityOffice.totalUsedSlots(), mbp::fi::FITrackOffice::maximumTracks);
        expectEquals(capacityOffice.createTrack("Overflow"), -1);
        expectEquals(capacityOffice.percussionTrackId(), -1);

        beginTest("FI locked tracks reject routing and mix edits but retain playback controls");
        expect(capacityOffice.setTrackRouting(0, 3, "FLEX - Warm Strings"));
        expect(capacityOffice.setTrackVolumePan(0, 0.65f, -0.25f));
        expect(capacityOffice.setTrackLock(0, true));
        expect(!capacityOffice.setTrackRouting(0, 7, "FLEX - Locked Edit"));
        expect(!capacityOffice.setTrackVolumePan(0, 0.95f, 0.75f));
        expectEquals(capacityOffice.getTrack(0).midiChannel, 3);
        expectEquals(capacityOffice.getTrack(0).instrumentLabel, juce::String("FLEX - Warm Strings"));
        expectEquals(static_cast<int>(capacityOffice.getTrack(0).volume * 1000.0f), 650);
        expectEquals(static_cast<int>(capacityOffice.getTrack(0).pan * 1000.0f), -250);
        const std::vector<mbp::fi::FITrackOffice::NoteEvent> lockedEditNotes { { 60, 90, 0.0, 1.0 } };
        expect(!capacityOffice.setTrackNotes(0, lockedEditNotes));
        expect(capacityOffice.getTrack(0).notes.empty());
        expect(capacityOffice.setTrackMute(0, true));
        expect(capacityOffice.setTrackSolo(0, true));
        expect(capacityOffice.getTrack(0).muted);
        expect(capacityOffice.getTrack(0).solo);
        expect(capacityOffice.setTrackLock(0, false));
        expect(capacityOffice.setTrackNotes(0, lockedEditNotes));
        expectEquals(static_cast<int>(capacityOffice.getTrack(0).notes.size()), 1);
        expect(capacityOffice.setTrackRouting(0, 7, "FLEX - Unlocked Edit"));
        expect(capacityOffice.setTrackVolumePan(0, 0.95f, 0.75f));
        expectEquals(capacityOffice.getTrack(0).midiChannel, 7);
        expectEquals(static_cast<int>(capacityOffice.getTrack(0).volume * 1000.0f), 950);
        expectEquals(static_cast<int>(capacityOffice.getTrack(0).pan * 1000.0f), 750);
        for (int padIndex = 0; padIndex < mbp::fi::FITrackOffice::percussionPadCount; ++padIndex)
        {
            const auto expectedLayer = padIndex < 10 ? mbp::fi::FITrackOffice::PadLayer::Low
                : (padIndex < 20 ? mbp::fi::FITrackOffice::PadLayer::Mid
                : (padIndex < 30 ? mbp::fi::FITrackOffice::PadLayer::High
                                 : mbp::fi::FITrackOffice::PadLayer::FX));
            expect(!capacityOffice.getPercussionPad(padIndex).enabled);
            expect(capacityOffice.getPercussionPad(padIndex).layer == expectedLayer);
        }
        auto kickPad = capacityOffice.getPercussionPad(0);
        kickPad.enabled = true;
        kickPad.velocity = 112;
        kickPad.stepMask = 0x8421;
        expect(capacityOffice.setPercussionPad(0, kickPad));
        expect(capacityOffice.setPercussionPadLock(0, true));
        auto attemptedPadEdit = kickPad;
        attemptedPadEdit.velocity = 40;
        expect(!capacityOffice.setPercussionPad(0, attemptedPadEdit));
        expectEquals(capacityOffice.getPercussionPad(0).velocity, 112);
        mbp::ConfigService padConfig;
        capacityOffice.saveToConfig(padConfig);
        mbp::fi::FITrackOffice restoredPads(capacityBoss2);
        expect(restoredPads.loadFromConfig(padConfig));
        expect(restoredPads.getPercussionPad(0).enabled);
        expect(restoredPads.getPercussionPad(0).locked);
        expectEquals(restoredPads.getPercussionPad(0).velocity, 112);
        expectEquals(static_cast<int>(restoredPads.getPercussionPad(0).stepMask), 0x8421);
        expectEquals(restoredPads.totalUsedSlots(), mbp::fi::FITrackOffice::maximumTracks);

        beginTest("FI realtime percussion lock rejects edits until explicitly unlocked");
        mbp::fi::FIRealtimeEngine lockedPadEngine;
        lockedPadEngine.setPad(0, true, false, true, 112, 0x8421);
        lockedPadEngine.setPad(0, false, false, true, 40, 0x0001);
        auto lockedParameters = lockedPadEngine.getPadParameters(0);
        expectEquals(lockedParameters.velocity, 112);
        expectEquals(static_cast<int>(lockedParameters.stepMask), 0x8421);
        lockedPadEngine.setPad(0, true, false, false, 40, 0x0001);
        auto unlockedParameters = lockedPadEngine.getPadParameters(0);
        expectEquals(unlockedParameters.velocity, 40);
        expectEquals(static_cast<int>(unlockedParameters.stepMask), 0x0001);

        beginTest("FI realtime percussion lock and pad settings survive config restoration");
        mbp::fi::FIRealtimeEngine padPersistenceSource;
        padPersistenceSource.setPad(7, true, false, true, 101, 0xA55A);
        mbp::ConfigService realtimePadConfig;
        padPersistenceSource.saveToConfig(realtimePadConfig);
        mbp::fi::FIRealtimeEngine padPersistenceRestored;
        padPersistenceRestored.loadFromConfig(realtimePadConfig);
        padPersistenceRestored.setPad(7, false, false, true, 35, 0x0001);
        const auto restoredLockedPad = padPersistenceRestored.getPadParameters(7);
        expectEquals(restoredLockedPad.velocity, 101);
        expectEquals(static_cast<int>(restoredLockedPad.stepMask), 0xA55A);
        padPersistenceRestored.setPad(7, true, false, false, 35, 0x0001);
        const auto restoredUnlockedPad = padPersistenceRestored.getPadParameters(7);
        expectEquals(restoredUnlockedPad.velocity, 35);
        expectEquals(static_cast<int>(restoredUnlockedPad.stepMask), 0x0001);

        beginTest("FI realtime section patterns and bar lengths survive save and restore");
        mbp::fi::FIRealtimeEngine realtimeSections;
        auto introPattern = realtimeSections.getParameters(0);
        introPattern.stepMask = 0x0001;
        introPattern.scale = 2;
        realtimeSections.setTrack(0, introPattern, true, false, false, 1.0f, 0.0f);
        realtimeSections.setActiveSection(1);
        auto chorusPattern = realtimeSections.getParameters(0);
        chorusPattern.stepMask = 0x00f0;
        realtimeSections.setTrack(0, chorusPattern, true, false, false, 1.0f, 0.0f);
        realtimeSections.setSectionBars(0, 4);
        realtimeSections.setSectionBars(1, 12);
        realtimeSections.setActiveSection(0);
        expectEquals(static_cast<int>(realtimeSections.getParameters(0).stepMask), 0x0001);
        realtimeSections.setActiveSection(1);
        expectEquals(static_cast<int>(realtimeSections.getParameters(0).stepMask), 0x00f0);
        mbp::ConfigService realtimeConfig;
        realtimeSections.saveToConfig(realtimeConfig);
        mbp::fi::FIRealtimeEngine restoredRealtimeSections;
        restoredRealtimeSections.loadFromConfig(realtimeConfig);
        expectEquals(restoredRealtimeSections.getActiveSection(), 1);
        expectEquals(restoredRealtimeSections.getSectionBars(0), 4);
        expectEquals(restoredRealtimeSections.getSectionBars(1), 12);
        expectEquals(static_cast<int>(restoredRealtimeSections.getParameters(0).stepMask), 0x00f0);
        expectEquals(restoredRealtimeSections.getParameters(0).scale, 2);
        restoredRealtimeSections.setActiveSection(0);
        expectEquals(static_cast<int>(restoredRealtimeSections.getParameters(0).stepMask), 0x0001);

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
        while(ev.getNextEvent(message,samplePosition)){if(message.isNoteOn()||message.isNoteOff()){std::cout << "[DIAG Solo] type=" << (message.isNoteOn() ? "on" : "off") << " channel=" << message.getChannel() << " sample=" << samplePosition << std::endl;expect(message.getChannel() == 2, "solo routing emitted a note event on a non-solo MIDI channel");++count;}}
        std::cout << "[DIAG Solo] noteEventCount=" << count << std::endl;
        expect(count == 1, "solo routing must emit exactly one note event");
        beginTest("Per-track volume and pan emit MIDI CC 7 and CC 10");
        mbp::MultiTrackArrangement controls; controls.setVolumePan(2,0.5f,-1.0f); juce::MidiBuffer controlEvents; controls.generateMidi(controlEvents,64);
        bool sawVolume=false,sawPan=false; juce::MidiBuffer::Iterator controlIt(controlEvents);
        while(controlIt.getNextEvent(message,samplePosition)){if(message.isController()&&message.getChannel()==3&&message.getControllerNumber()==7){sawVolume=true;std::cout << "[DIAG CC] channel=3 CC7 value=" << message.getControllerValue() << std::endl;expect(message.getControllerValue() == 64, "track 3 volume CC7 must be 64 for 0.5 gain");}if(message.isController()&&message.getChannel()==3&&message.getControllerNumber()==10){sawPan=true;std::cout << "[DIAG CC] channel=3 CC10 value=" << message.getControllerValue() << std::endl;expect(message.getControllerValue() == 0, "track 3 hard-left pan CC10 must be 0");}}
        std::cout << "[DIAG CC] sawVolume=" << sawVolume << " sawPan=" << sawPan << std::endl;
        expect(sawVolume, "track 3 must emit volume CC7");
        expect(sawPan, "track 3 must emit pan CC10");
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
        ppqParameters.scale = 0; // this test verifies the explicit Major interval mapping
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
        seekParameters.scale = 0; // preserve the explicit Major pitch expectation below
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
        for (int trackIndex = 0; trackIndex < mbp::MultiTrackArrangement::trackCount; ++trackIndex)
        {
            auto track = muteMix.getTrack(trackIndex);
            track.generator.enabled = trackIndex < 2;
            track.generator.stepMask = trackIndex < 2 ? 1 : 0;
            muteMix.setTrack(trackIndex, track);
        }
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
    // This is a headless console test runner. Initialising JUCE's GUI subsystem
    // here is unnecessary and can crash on Windows CI agents without an
    // interactive desktop. UnitTestRunner and the tested modules only require
    // JUCE core/events/audio primitives.
    juce::UnitTestRunner runner;
    // Run categories separately so the last printed category identifies a
    // crashing test group on headless Windows CI agents.
    const juce::String categories[] { "Foundation", "FI-MidiVoice", "FI-NoteSnapshot", "FI-RealtimeEngine", "FI-TrackOffice", "Office-BOSS2", "Office-BOSS3", "Office-Music", "Office-Runtime" };
    for (const auto& category : categories)
    {
        std::cout << "MBP_CoreTests: starting category [" << category << "]..." << std::endl;
        runner.runTestsInCategory(category);
        std::cout << "MBP_CoreTests: finished category [" << category << "]." << std::endl;
    }

    // A test executable must fail CI when any JUCE assertion fails.
    int failureCount = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        if (const auto* result = runner.getResult(i))
        {
            failureCount += result->failures;
            for (const auto& message : result->messages)
                std::cerr << message << std::endl;
        }

    if (failureCount > 0)
        std::cerr << "MBP_CoreTests: " << failureCount << " assertion(s) failed." << std::endl;

    return failureCount == 0 ? 0 : 1;
}
