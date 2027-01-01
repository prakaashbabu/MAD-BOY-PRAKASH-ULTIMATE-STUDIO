#include <JuceHeader.h>
#include <memory>
#include "../Source/FI/FITrackOffice.h"
#include "../Source/FI/FIRealtimeEngine.h"
#include "../Source/Office/Future/OfficeRuntime.h"

namespace
{
bool writeValidReferenceMidi(const juce::File& file)
{
    juce::MidiMessageSequence sequence;
    auto on = juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(96));
    auto off = juce::MidiMessage::noteOff(1, 60);
    on.setTimeStamp(0.0); off.setTimeStamp(480.0);
    sequence.addEvent(on); sequence.addEvent(off); sequence.updateMatchedPairs();
    juce::MidiFile midi; midi.setTicksPerQuarterNote(960); midi.addTrack(sequence);
    auto output = file.createOutputStream();
    if (output == nullptr || !midi.writeTo(*output, 1)) return false;
    output->flush(); return output->getStatus().wasOk();
}
}

class FITrackOfficeTests final : public juce::UnitTest
{
public:
    FITrackOfficeTests() : UnitTest("FI Office - Track and Percussion Management", "FI-TrackOffice") {}
    void runTest() override
    {
        using namespace mbp;
        using namespace mbp::fi;
        juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-FI-Office-Test");
        root.deleteRecursively();
        root.createDirectory();
        office::OfficeRuntime runtime(root, root.getChildFile("events.jsonl"));
        runtime.boss2().setReviewerIdentityProvider([] { return juce::String("fi-test-reviewer"); });
        auto fi = std::make_unique<FITrackOffice>(runtime.boss2());

        beginTest("Composition tracks and external reference share a twenty-slot ceiling");
        expectEquals(fi->activeTrackCount(), 0);
        expectEquals(fi->compositionTrackCount(), 0);
        expectEquals(fi->percussionTrackId(), -1);
        expectEquals(fi->availableCompositionTrackCapacity(), 20);
        int last = -1;
        for (int i = 0; i < 19; ++i)
            last = fi->createTrack("Track " + juce::String(i + 1), (i % 16) + 1);
        expectEquals(fi->activeTrackCount(), 19);
        expectEquals(last, 18);
        const auto capacityMidi = root.getChildFile("capacity.mid");
        expect(writeValidReferenceMidi(capacityMidi));
        expect(fi->setExternalMidiReference(capacityMidi));
        expectEquals(fi->externalReferenceSlotCount(), 1);
        expectEquals(fi->totalUsedSlots(), 20);
        expectEquals(fi->availableCompositionTrackCapacity(), 19);
        expectEquals(fi->createTrack("Overflow with reference"), -1);
        fi->useVocalMainMelodyReference();
        expectEquals(fi->availableCompositionTrackCapacity(), 20);
        expectEquals(fi->createTrack("Track 20"), 19);
        expectEquals(fi->compositionTrackCount(), 20);
        expectEquals(fi->createTrack("Overflow"), -1);

        beginTest("Selected and all-track MIDI exports preserve FI track names");
        {
            office::OfficeRuntime namedRuntime(root, root.getChildFile("named-midi-events.jsonl"));
            FITrackOffice namedFi(namedRuntime.boss2());
            const int lead = namedFi.createTrack("Lead Synth", 1);
            const int bass = namedFi.createTrack("Electric Bass", 2);
            const int empty = namedFi.createTrack("Muted Future Layer", 3);
            expect(lead >= 0 && bass >= 0 && empty >= 0);
            expect(namedFi.setTrackRouting(empty, 3, "Future Instrument"));
            expect(namedFi.setTrackNotes(lead, {{72, 104, 0.0, 0.5}}));
            expect(namedFi.setTrackNotes(bass, {{36, 96, 0.0, 1.0}}));

            const auto selectedPath = root.getChildFile("named-selected.mid");
            expect(namedFi.exportTrackMidiFile(lead, selectedPath));
            juce::MidiFile selectedMidi;
            juce::FileInputStream selectedInput(selectedPath);
            expect(selectedInput.openedOk() && selectedMidi.readFrom(selectedInput));
            expectEquals(selectedMidi.getNumTracks(), 1);
            if (selectedMidi.getNumTracks() == 1)
            {
                bool foundLeadName = false;
                const auto* sequence = selectedMidi.getTrack(0);
                for (int i = 0; sequence != nullptr && i < sequence->getNumEvents(); ++i)
                {
                    const auto& message = sequence->getEventPointer(i)->message;
                    if (message.isMetaEvent() && message.getMetaEventType() == 0x03)
                        foundLeadName = message.getTextFromTextMetaEvent() == "Lead Synth";
                }
                expect(foundLeadName);
            }

            const auto allPath = root.getChildFile("named-all.mid");
            expect(namedFi.exportAllTracksMidiFile(allPath));
            juce::MidiFile allMidi;
            juce::FileInputStream allInput(allPath);
            expect(allInput.openedOk() && allMidi.readFrom(allInput));
            expectEquals(allMidi.getNumTracks(), 3);
            bool foundLead = false, foundBass = false, foundEmpty = false;
            for (int trackIndex = 0; trackIndex < allMidi.getNumTracks(); ++trackIndex)
            {
                const auto* sequence = allMidi.getTrack(trackIndex);
                for (int i = 0; sequence != nullptr && i < sequence->getNumEvents(); ++i)
                {
                    const auto& message = sequence->getEventPointer(i)->message;
                    if (message.isMetaEvent() && message.getMetaEventType() == 0x03)
                    {
                        foundLead = foundLead || (trackIndex == 0 && message.getTextFromTextMetaEvent() == "Lead Synth");
                        foundBass = foundBass || (trackIndex == 1 && message.getTextFromTextMetaEvent() == "Electric Bass");
                        foundEmpty = foundEmpty || (trackIndex == 2 && message.getTextFromTextMetaEvent() == "Muted Future Layer");
                    }
                    if (message.isMetaEvent() && message.getMetaEventType() == 0x04 && trackIndex == 2)
                        expectEquals(message.getTextFromTextMetaEvent(), juce::String("Future Instrument"));
                }
            }
            expect(foundLead && foundBass && foundEmpty);

            const auto separatedDirectory = root.getChildFile("separated-fi-midi");
            expect(namedFi.exportAllTracksAsMidiFiles(separatedDirectory));
            expect(separatedDirectory.getChildFile("01_Lead_Synth.mid").existsAsFile());
            expect(separatedDirectory.getChildFile("02_Electric_Bass.mid").existsAsFile());
            expect(separatedDirectory.getChildFile("03_Muted_Future_Layer.mid").existsAsFile());
            expect(!namedFi.exportAllTracksAsMidiFiles(separatedDirectory)); // Never overwrite a previous export.
            juce::MidiFile emptyTrackMidi;
            juce::FileInputStream emptyTrackInput(separatedDirectory.getChildFile("03_Muted_Future_Layer.mid"));
            expect(emptyTrackInput.openedOk() && emptyTrackMidi.readFrom(emptyTrackInput));
            expectEquals(emptyTrackMidi.getNumTracks(), 1);
            bool preservedInstrument = false;
            const auto* emptySequence = emptyTrackMidi.getTrack(0);
            for (int i = 0; emptySequence != nullptr && i < emptySequence->getNumEvents(); ++i)
            {
                const auto& message = emptySequence->getEventPointer(i)->message;
                if (message.isMetaEvent() && message.getMetaEventType() == 0x04)
                    preservedInstrument = message.getTextFromTextMetaEvent() == "Future Instrument";
            }
            expect(preservedInstrument);
        }

        beginTest("External MIDI imports note events into FI as beat-aligned notes");
        {
            office::OfficeRuntime importRuntime(root, root.getChildFile("import-events.jsonl"));
            FITrackOffice importFi(importRuntime.boss2());
            const int target = importFi.createTrack("Imported melody", 3);
            expectEquals(target, 0);
            expect(importFi.setExternalMidiReference(capacityMidi));
            expectEquals(importFi.externalMidiTrackCount(), 1);
            expect(!importFi.importExternalMidiToTrack(target, 1, true));
            expect(importFi.getTrack(target).notes.empty());
            expect(importFi.importExternalMidiToTrack(target, 0, true));
            expectEquals(static_cast<int>(importFi.getTrack(target).notes.size()), 1);
            expectEquals(importFi.getTrack(target).notes[0].note, 60);
            expectWithinAbsoluteError(importFi.getTrack(target).notes[0].startBeat, 0.0, 0.0001);
            expectWithinAbsoluteError(importFi.getTrack(target).notes[0].lengthBeats, 0.5, 0.001);
            expect(importFi.undoTrack(target));
            expect(importFi.getTrack(target).notes.empty());
        }

        beginTest("Batch MIDI import maps every note-bearing source track to its own FI slot atomically");
        {
            office::OfficeRuntime batchRuntime(root, root.getChildFile("batch-import-events.jsonl"));
            FITrackOffice batchFi(batchRuntime.boss2());
            juce::MidiMessageSequence leadSequence, bassSequence, conductorSequence;
            auto leadOn = juce::MidiMessage::noteOn(2, 72, static_cast<juce::uint8>(108));
            auto leadOff = juce::MidiMessage::noteOff(2, 72);
            leadOn.setTimeStamp(0.0); leadOff.setTimeStamp(960.0);
            leadSequence.addEvent(leadOn); leadSequence.addEvent(leadOff); leadSequence.updateMatchedPairs();
            auto bassOn = juce::MidiMessage::noteOn(4, 36, static_cast<juce::uint8>(88));
            auto bassOff = juce::MidiMessage::noteOff(4, 36);
            bassOn.setTimeStamp(480.0); bassOff.setTimeStamp(1440.0);
            bassSequence.addEvent(bassOn); bassSequence.addEvent(bassOff); bassSequence.updateMatchedPairs();
            leadSequence.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Lead"));
            bassSequence.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Bass"));
            juce::MidiFile multiTrackMidi;
            multiTrackMidi.setTicksPerQuarterNote(960);
            multiTrackMidi.addTrack(conductorSequence);
            multiTrackMidi.addTrack(leadSequence);
            multiTrackMidi.addTrack(bassSequence);
            const auto multiPath = root.getChildFile("multi-track-import.mid");
            auto output = multiPath.createOutputStream();
            expect(output != nullptr);
            if (output != nullptr) { expect(multiTrackMidi.writeTo(*output, 1)); output->flush(); }
            expect(batchFi.setExternalMidiReference(multiPath));
            std::vector<int> imported;
            juce::String importReport;
            expect(batchFi.importExternalMidiTracks(imported, importReport));
            expectEquals(static_cast<int>(imported.size()), 2);
            expectEquals(batchFi.compositionTrackCount(), 2);
            if (imported.size() == 2)
            {
                expectEquals(batchFi.getTrack(imported[0]).name, juce::String("Lead"));
                expectEquals(batchFi.getTrack(imported[1]).name, juce::String("Bass"));
                expectEquals(batchFi.getTrack(imported[0]).midiChannel, 2);
                expectEquals(batchFi.getTrack(imported[1]).midiChannel, 4);
                expectEquals(batchFi.getTrack(imported[0]).notes[0].note, 72);
                expectEquals(batchFi.getTrack(imported[1]).notes[0].note, 36);
                expectWithinAbsoluteError(batchFi.getTrack(imported[1]).notes[0].startBeat, 0.5, 0.001);
            }
        }

        beginTest("Batch MIDI import splits mixed-channel source tracks into separate FI slots");
        {
            office::OfficeRuntime splitRuntime(root, root.getChildFile("split-channel-events.jsonl"));
            FITrackOffice splitFi(splitRuntime.boss2());
            juce::MidiMessageSequence combined;
            auto channelTwoOn = juce::MidiMessage::noteOn(2, 74, static_cast<juce::uint8>(100));
            auto channelTwoOff = juce::MidiMessage::noteOff(2, 74);
            channelTwoOn.setTimeStamp(0.0); channelTwoOff.setTimeStamp(960.0);
            combined.addEvent(channelTwoOn); combined.addEvent(channelTwoOff);
            auto channelFiveOn = juce::MidiMessage::noteOn(5, 41, static_cast<juce::uint8>(90));
            auto channelFiveOff = juce::MidiMessage::noteOff(5, 41);
            channelFiveOn.setTimeStamp(480.0); channelFiveOff.setTimeStamp(1440.0);
            combined.addEvent(channelFiveOn); combined.addEvent(channelFiveOff);
            combined.addEvent(juce::MidiMessage::textMetaEvent(0x03, "Combined Parts"));
            juce::MidiFile mixedMidi;
            mixedMidi.setTicksPerQuarterNote(960);
            mixedMidi.addTrack(combined);
            const auto mixedPath = root.getChildFile("mixed-channel-track.mid");
            auto output = mixedPath.createOutputStream();
            expect(output != nullptr);
            if (output != nullptr) { expect(mixedMidi.writeTo(*output, 1)); output->flush(); }
            expect(splitFi.setExternalMidiReference(mixedPath));
            std::vector<int> imported;
            juce::String report;
            expect(splitFi.importExternalMidiTracks(imported, report));
            expectEquals(static_cast<int>(imported.size()), 2);
            if (imported.size() == 2)
            {
                expect(splitFi.getTrack(imported[0]).name.contains("Ch 2"));
                expect(splitFi.getTrack(imported[1]).name.contains("Ch 5"));
                expectEquals(splitFi.getTrack(imported[0]).midiChannel, 2);
                expectEquals(splitFi.getTrack(imported[1]).midiChannel, 5);
                expectEquals(splitFi.getTrack(imported[0]).notes[0].note, 74);
                expectEquals(splitFi.getTrack(imported[1]).notes[0].note, 41);
                expectWithinAbsoluteError(splitFi.getTrack(imported[1]).notes[0].startBeat, 0.5, 0.001);
            }
        }

        beginTest("Composition plan requires BOSS-2 approval and applies atomically");
        const auto planTask = runtime.boss2().delegateTask(office::MemberId::Boss1Composer,
            "Approve FI composition layout", "Prepare a three-track composition plan.");
        expect(planTask.isNotEmpty());
        expect(!fi->applyApprovedCompositionPlan(planTask, { "Lead", "Bass", "Drums" }));
        expectEquals(fi->compositionTrackCount(), 20);
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "Three-track plan", "Proposed roles: Lead, Bass, Drums.", planTask));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(planTask, true, "BOSS-2 approves the three-role layout."));
        expect(!fi->applyApprovedCompositionPlan(planTask, { "Lead", "", "Drums" }));
        expectEquals(fi->compositionTrackCount(), 20);
        expect(!fi->applyApprovedCompositionPlan(planTask, { "Lead", "Bass", "Lead" }));
        expectEquals(fi->compositionTrackCount(), 20);
        expect(!fi->applyApprovedCompositionPlan(planTask, { "Lead", "Bass", "Strings" }));
        expectEquals(fi->compositionTrackCount(), 20);
        expect(fi->applyApprovedCompositionPlan(planTask, { "Lead", "Bass", "Drums" }));
        expectEquals(fi->compositionTrackCount(), 3);
        expectEquals(fi->getTrack(0).name, juce::String("Lead"));
        expectEquals(fi->getTrack(1).name, juce::String("Bass"));
        expectEquals(fi->getTrack(2).name, juce::String("Drums"));
        expectEquals(fi->totalUsedSlots(), 3);
        expect(!fi->applyApprovedCompositionPlan(planTask, { "Lead", "Bass", "Drums" }));

        beginTest("Instrument Rack destination labels and MIDI channels persist with FI project state");
        expect(fi->setTrackRouting(0, 5, "Kontakt - Strings"));
        expectEquals(fi->getTrack(0).midiChannel, 5);
        expectEquals(fi->getTrack(0).instrumentLabel, juce::String("Kontakt - Strings"));
        ConfigService routeConfig;
        fi->saveToConfig(routeConfig);
        FITrackOffice routeRestored(runtime.boss2());
        expect(routeRestored.loadFromConfig(routeConfig));
        expectEquals(routeRestored.getTrack(0).midiChannel, 5);
        expectEquals(routeRestored.getTrack(0).instrumentLabel, juce::String("Kontakt - Strings"));
        expect(!fi->setTrackRouting(0, 0, ""));
        expectEquals(fi->getTrack(0).midiChannel, 5);

        beginTest("Composition-plan report parser rejects empty role tokens and malformed prefix");
        const auto rejectsMalformedPlan = [&](const juce::String& report,
                                               const std::vector<juce::String>& proposedRoles)
        {
            const auto malformedTask = runtime.boss2().delegateTask(office::MemberId::Boss1Composer,
                "Approve malformed FI layout", "Validate strict role declaration parsing.");
            expect(malformedTask.isNotEmpty());
            expect(runtime.transport().send(office::MemberId::Boss1Composer,
                office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
                "Malformed composition plan", report, malformedTask));
            expectEquals(runtime.boss2().collectReports(), 1);
            expect(runtime.boss2().reviewTask(malformedTask, true, "Review test fixture."));
            FITrackOffice isolatedFi(runtime.boss2());
            expect(!isolatedFi.applyApprovedCompositionPlan(malformedTask, proposedRoles));
            expectEquals(isolatedFi.compositionTrackCount(), 0);
        };
        rejectsMalformedPlan("Proposed roles: Lead,,Drums", { "Lead", "Drums" });
        rejectsMalformedPlan("Proposed roles: Lead, ,Drums", { "Lead", "Drums" });
        rejectsMalformedPlan("Proposed roles:bad", { "bad" });

        ConfigService consumedApprovalConfig;
        fi->saveToConfig(consumedApprovalConfig);
        FITrackOffice approvalRestoredFi(runtime.boss2());
        expect(approvalRestoredFi.loadFromConfig(consumedApprovalConfig));
        expect(!approvalRestoredFi.applyApprovedCompositionPlan(planTask, { "Lead", "Bass", "Drums" }));

        beginTest("Composition-plan slot reuse clears every old section arrangement");
        FITrackOffice slotReuseFi(runtime.boss2());
        expectEquals(slotReuseFi.createTrack("Keep"), 0);
        expectEquals(slotReuseFi.createTrack("Old Track"), 1);
        expect(slotReuseFi.setTrackNotes(1, {{62, 100, 0.0, 1.0}}));
        expect(slotReuseFi.setActiveSection(4));
        expect(slotReuseFi.setTrackNotes(1, {{74, 110, 2.0, 1.0}}));
        const auto shrinkTask = runtime.boss2().delegateTask(office::MemberId::Boss1Composer,
            "Approve FI track reduction", "Reduce the composition to one track.");
        expect(shrinkTask.isNotEmpty());
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "One-track plan", "Proposed roles: Keep.", shrinkTask));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(shrinkTask, true, "BOSS-2 approves the reduction."));
        expect(slotReuseFi.applyApprovedCompositionPlan(shrinkTask, { "Keep" }));
        expectEquals(slotReuseFi.createTrack("Fresh Track"), 1);
        expect(slotReuseFi.getTrack(1).notes.empty());
        expect(slotReuseFi.setActiveSection(4));
        expect(slotReuseFi.getTrack(1).notes.empty());
        expect(slotReuseFi.setActiveSection(0));
        expect(slotReuseFi.getTrack(1).notes.empty());

        beginTest("Duplicating a Track copies its independent notes across initialized sections");
        FITrackOffice duplicateFi(runtime.boss2());
        const int duplicateSource = duplicateFi.createTrack("Source", 1);
        expectEquals(duplicateSource, 0);
        expect(duplicateFi.setTrackNotes(duplicateSource, {{60, 100, 0.0, 0.5}}));
        expect(duplicateFi.setActiveSection(3));
        expect(duplicateFi.setTrackNotes(duplicateSource, {{67, 112, 2.0, 1.0}}));
        expect(duplicateFi.setActiveSection(0));
        const int duplicateTarget = duplicateFi.duplicateTrack(duplicateSource);
        expectEquals(duplicateTarget, 1);
        expectEquals(static_cast<int>(duplicateFi.getTrack(duplicateTarget).notes.size()), 1);
        expectEquals(duplicateFi.getTrack(duplicateTarget).notes[0].note, 60);
        expect(duplicateFi.setActiveSection(3));
        expectEquals(static_cast<int>(duplicateFi.getTrack(duplicateTarget).notes.size()), 1);
        expectEquals(duplicateFi.getTrack(duplicateTarget).notes[0].note, 67);

        beginTest("Replacing a Track updates every song section and keeps section-specific undo");
        FITrackOffice replaceFi(runtime.boss2());
        const int replaceTarget = replaceFi.createTrack("Target Role", 1);
        const int replaceSource = replaceFi.createTrack("Source Role", 2);
        expectEquals(replaceTarget, 0);
        expectEquals(replaceSource, 1);
        expect(replaceFi.setTrackNotes(replaceTarget, {{48, 80, 0.0, 0.5}}));
        expect(replaceFi.setTrackNotes(replaceSource, {{60, 100, 0.0, 0.5}}));
        expect(replaceFi.setActiveSection(3));
        expect(replaceFi.setTrackNotes(replaceTarget, {{50, 82, 1.0, 0.5}}));
        expect(replaceFi.setTrackNotes(replaceSource, {{67, 112, 2.0, 1.0}}));
        expect(replaceFi.setActiveSection(0));
        expect(replaceFi.replaceTrack(replaceTarget, replaceSource));
        expectEquals(replaceFi.getTrack(replaceTarget).name, juce::String("Target Role"));
        expectEquals(replaceFi.getTrack(replaceTarget).notes[0].note, 60);
        expect(replaceFi.setActiveSection(3));
        expectEquals(replaceFi.getTrack(replaceTarget).notes[0].note, 67);
        expect(replaceFi.undoTrack(replaceTarget));
        expectEquals(replaceFi.getTrack(replaceTarget).notes[0].note, 50);
        expect(replaceFi.setActiveSection(0));
        expect(replaceFi.undoTrack(replaceTarget));
        expectEquals(replaceFi.getTrack(replaceTarget).notes[0].note, 48);

        beginTest("Legacy reserved percussion slot migrates to composition-only FI slots");
        auto* legacyRoot = new juce::DynamicObject();
        juce::Array<juce::var> legacyTracks;
        for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
        {
            auto* item = new juce::DynamicObject();
            item->setProperty("id", i);
            item->setProperty("name", i == 0 ? juce::String("Legacy Percussion") : juce::String("Legacy Instrument ") + juce::String(i));
            item->setProperty("instrument", "Legacy label");
            item->setProperty("channel", (i % 16) + 1);
            item->setProperty("active", i > 0 && i <= 8);
            item->setProperty("percussion", i == 0);
            juce::Array<juce::var> emptyNotes;
            item->setProperty("notes", juce::var(emptyNotes));
            legacyTracks.add(juce::var(item));
        }
        juce::Array<juce::var> legacyPads;
        for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
        {
            auto* pad = new juce::DynamicObject();
            pad->setProperty("enabled", false); pad->setProperty("locked", false);
            pad->setProperty("velocity", 96); pad->setProperty("mask", 0x1111);
            pad->setProperty("layer", i / 10);
            legacyPads.add(juce::var(pad));
        }
        legacyRoot->setProperty("schemaVersion", 1);
        legacyRoot->setProperty("referenceMode", 2);
        legacyRoot->setProperty("tracks", legacyTracks);
        legacyRoot->setProperty("pads", legacyPads);
        ConfigService legacyConfig;
        legacyConfig.setString("fi.office.state", juce::JSON::toString(juce::var(legacyRoot), false));
        FITrackOffice legacyFi(runtime.boss2());
        expect(legacyFi.loadFromConfig(legacyConfig));
        expectEquals(legacyFi.compositionTrackCount(), 8);
        expectEquals(legacyFi.getTrack(0).name, juce::String("Legacy Instrument 1"));
        expect(!legacyFi.getTrack(0).percussion);

        beginTest("Configure every pad's layer, velocity, step mask and lock state");
        for (int i = 0; i < FITrackOffice::percussionPadCount; ++i)
        {
            auto editablePad = fi->getPercussionPad(i);
            editablePad.enabled = (i % 2) == 0;
            editablePad.velocity = 40 + i * 2;
            editablePad.stepMask = static_cast<std::uint16_t>((0x1111u << (i % 4)) & 0xffffu);
            editablePad.layer = static_cast<FITrackOffice::PadLayer>(i / 10);
            editablePad.locked = (i % 7) == 0;
            expect(fi->setPercussionPad(i, editablePad));
        }

        beginTest("All-track MIDI export includes enabled percussion pads on MIDI channel 10");
        {
            const auto padMidiFile = root.getChildFile("pads-and-tracks.mid");
            expect(fi->exportAllTracksMidiFile(padMidiFile));
            juce::FileInputStream input(padMidiFile);
            juce::MidiFile exportedMidi;
            expect(input.openedOk());
            expect(exportedMidi.readFrom(input));
            expectEquals(exportedMidi.getNumTracks(), 1);
            if (exportedMidi.getNumTracks() == 1)
            {
                const auto* sequence = exportedMidi.getTrack(0);
                expect(sequence != nullptr);
                if (sequence != nullptr)
                {
                    int percussionNoteEvents = 0;
                    for (int event = 0; event < sequence->getNumEvents(); ++event)
                        if (sequence->getEventPointer(event)->message.isNoteOnOrOff())
                            ++percussionNoteEvents;
                    expectEquals(percussionNoteEvents, 160);
                }
                if (sequence != nullptr)
                {
                    bool foundPadZero = false;
                    bool foundPercussionName = false;
                    for (int event = 0; event < sequence->getNumEvents(); ++event)
                    {
                        const auto& message = sequence->getEventPointer(event)->message;
                        if (message.isNoteOn() && message.getChannel() == 10
                            && message.getNoteNumber() == 36 && message.getVelocity() == 40)
                            foundPadZero = true;
                        if (message.isMetaEvent() && message.getMetaEventType() == 0x03)
                            foundPercussionName = message.getTextFromTextMetaEvent()
                                == "FI Percussion (GM Channel 10)";
                    }
                    expect(foundPadZero);
                    expect(foundPercussionName);
                }
            }
        }

        beginTest("Schema 3 round-trip preserves stable slot IDs, all 40 pads and consumed approvals");
        ConfigService savedConfig;
        fi->saveToConfig(savedConfig);
        FITrackOffice restoredFi(runtime.boss2());
        expect(restoredFi.loadFromConfig(savedConfig));
        expectEquals(restoredFi.compositionTrackCount(), fi->compositionTrackCount());
        // Verify persisted stable slot IDs from the serialized schema. getTrack()
        // intentionally returns an invalid sentinel for inactive slots.
        const auto roundTripState = juce::JSON::parse(savedConfig.getString("fi.office.state"));
        const auto roundTripTracks = roundTripState.getProperty("tracks", {});
        expect(roundTripTracks.isArray() && roundTripTracks.getArray() != nullptr);
        if (roundTripTracks.isArray() && roundTripTracks.getArray() != nullptr)
            for (int slot = 0; slot < FITrackOffice::maximumTracks; ++slot)
                expectEquals(static_cast<int>((*roundTripTracks.getArray())[slot].getProperty("id", -1)), slot);
        for (int slot = 0; slot < FITrackOffice::maximumTracks; ++slot)
            expectEquals(restoredFi.getTrack(slot).name, fi->getTrack(slot).name);
        for (int padIndex = 0; padIndex < FITrackOffice::percussionPadCount; ++padIndex)
        {
            const auto& restoredPad = restoredFi.getPercussionPad(padIndex);
            const auto& sourcePad = fi->getPercussionPad(padIndex);
            expectEquals(static_cast<int>(restoredPad.layer), static_cast<int>(sourcePad.layer));
            expectEquals(restoredPad.velocity, sourcePad.velocity);
            expectEquals(static_cast<int>(restoredPad.stepMask), static_cast<int>(sourcePad.stepMask));
            expect(restoredPad.enabled == sourcePad.enabled);
            expect(restoredPad.locked == sourcePad.locked);
        }

        beginTest("Unknown schema and mismatched/duplicate slot IDs are rejected without replacing live state");
        ConfigService invalidConfig;
        auto* invalidRoot = new juce::DynamicObject();
        invalidRoot->setProperty("schemaVersion", 999);
        invalidConfig.setString("fi.office.state", juce::JSON::toString(juce::var(invalidRoot), false));
        expect(!restoredFi.loadFromConfig(invalidConfig));
        expectEquals(restoredFi.compositionTrackCount(), fi->compositionTrackCount());
        auto* duplicateRoot = new juce::DynamicObject();
        auto parsedState = juce::JSON::parse(savedConfig.getString("fi.office.state"));
        auto copiedTracks = parsedState.getProperty("tracks", {});
        auto copiedPads = parsedState.getProperty("pads", {});
        auto firstTrack = (*copiedTracks.getArray())[0];
        auto secondTrack = (*copiedTracks.getArray())[1];
        secondTrack.getDynamicObject()->setProperty("id", 0);
        (*copiedTracks.getArray())[1] = secondTrack;
        duplicateRoot->setProperty("schemaVersion", 2);
        duplicateRoot->setProperty("tracks", copiedTracks);
        duplicateRoot->setProperty("pads", copiedPads);
        duplicateRoot->setProperty("referenceMode", parsedState.getProperty("referenceMode", 2));
        duplicateRoot->setProperty("externalMidiPath", parsedState.getProperty("externalMidiPath", {}));
        invalidConfig.setString("fi.office.state", juce::JSON::toString(juce::var(duplicateRoot), false));
        expect(!restoredFi.loadFromConfig(invalidConfig));
        expectEquals(restoredFi.compositionTrackCount(), fi->compositionTrackCount());

        beginTest("Reference fallback and explicit external MIDI validation");
        auto referenceFi = std::make_unique<FITrackOffice>(runtime.boss2());
        referenceFi->useVocalMainMelodyReference();
        expect(referenceFi->referenceDescription().contains("Vocal/Main Melody"));
        const auto fakeMidi = root.getChildFile("reference.mid");
        expect(writeValidReferenceMidi(fakeMidi));
        expect(referenceFi->setExternalMidiReference(fakeMidi));
        expect(referenceFi->referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi);
        expectEquals(referenceFi->totalUsedSlots(), 1);
        expect(!referenceFi->setExternalMidiReference(root.getChildFile("missing.mid")));
        expect(referenceFi->referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);

        expect(referenceFi->setExternalMidiReference(fakeMidi));
        ConfigService referenceProject;
        referenceFi->saveToConfig(referenceProject);
        FITrackOffice referenceRestored(runtime.boss2());
        expect(referenceRestored.loadFromConfig(referenceProject));
        expect(referenceRestored.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi);
        expect(referenceRestored.referenceDescription().contains(fakeMidi.getFullPathName()));

        const auto staleReference = root.getChildFile("stale-reference.mid");
        expect(writeValidReferenceMidi(staleReference));
        FITrackOffice staleReferenceSource(runtime.boss2());
        expect(staleReferenceSource.setExternalMidiReference(staleReference));
        ConfigService staleReferenceProject;
        staleReferenceSource.saveToConfig(staleReferenceProject);
        expect(staleReference.deleteFile());
        FITrackOffice staleReferenceTarget(runtime.boss2());
        expect(!staleReferenceTarget.loadFromConfig(staleReferenceProject));
        expect(staleReferenceTarget.referenceMode() == FITrackOffice::ReferenceMode::VocalMainMelody);
        expectEquals(staleReferenceTarget.compositionTrackCount(), 0);

        FITrackOffice fullReferenceFi(runtime.boss2());
        for (int i = 0; i < FITrackOffice::maximumTracks; ++i)
            expectEquals(fullReferenceFi.createTrack("Full slot " + juce::String(i + 1)), i);
        expect(!fullReferenceFi.setExternalMidiReference(fakeMidi)); // All twenty slots are occupied.

        beginTest("Piano Roll note edits are saved, published and lock protected");
        expect(fi->setTrackNotes(0, {{60, 100, 0.0, 0.5}, {64, 92, 0.5, 0.5}}));
        const auto exportedMidi = root.getChildFile("selected-track.mid");
        expect(fi->exportTrackMidiFile(0, exportedMidi));
        expect(exportedMidi.existsAsFile() && exportedMidi.getSize() > 32);
        expect(fi->setTrackNotes(1, {{48, 88, 0.0, 1.0}}));
        const auto allMidi = root.getChildFile("all-tracks.mid");
        expect(fi->exportAllTracksMidiFile(allMidi));
        expect(allMidi.existsAsFile() && allMidi.getSize() > exportedMidi.getSize());
        expect(fi->setTrackNotes(1, {}));
        expectEquals(static_cast<int>(fi->getTrack(0).notes.size()), 2);
        expect(fi->setTrackLock(0, true));
        expect(!fi->setTrackNotes(0, {{67, 100, 1.0, 0.5}}));
        expect(fi->setTrackLock(0, false));
        expect(fi->setTrackNotes(0, {}));
        expect(fi->getTrack(0).notes.empty());

        beginTest("Saving before visiting other sections preserves their inherited starting arrangement");
        FITrackOffice inheritedSectionFi(runtime.boss2());
        const int inheritedTrack = inheritedSectionFi.createTrack("Inherited Lead", 1);
        expectEquals(inheritedTrack, 0);
        expect(inheritedSectionFi.setTrackNotes(inheritedTrack, {{65, 102, 1.0, 0.75}}));
        ConfigService inheritedSectionProject;
        inheritedSectionFi.saveToConfig(inheritedSectionProject);
        FITrackOffice inheritedSectionRestored(runtime.boss2());
        expect(inheritedSectionRestored.loadFromConfig(inheritedSectionProject));
        expect(inheritedSectionRestored.setActiveSection(5));
        expectEquals(static_cast<int>(inheritedSectionRestored.getTrack(inheritedTrack).notes.size()), 1);
        expectEquals(inheritedSectionRestored.getTrack(inheritedTrack).notes[0].note, 65);
        expect(inheritedSectionRestored.setTrackNotes(inheritedTrack, {{72, 110, 3.0, 0.5}}));
        expect(inheritedSectionRestored.setActiveSection(0));
        expectEquals(inheritedSectionRestored.getTrack(inheritedTrack).notes[0].note, 65);
        expect(inheritedSectionRestored.setActiveSection(5));
        expectEquals(inheritedSectionRestored.getTrack(inheritedTrack).notes[0].note, 72);

        beginTest("Eight song sections preserve independent note arrangements and round-trip");
        FITrackOffice sectionFi(runtime.boss2());
        const int sectionTrack = sectionFi.createTrack("Section Lead", 1);
        expectEquals(sectionTrack, 0);
        expect(sectionFi.setTrackNotes(sectionTrack, {{60, 100, 0.0, 0.5}}));
        expect(sectionFi.setActiveSection(3));
        expectEquals(sectionFi.getTrack(sectionTrack).notes[0].note, 60);
        expect(sectionFi.setTrackNotes(sectionTrack, {{67, 112, 2.0, 1.0}, {71, 96, 3.0, 0.5}}));
        expect(sectionFi.setActiveSection(0));
        expectEquals(sectionFi.getTrack(sectionTrack).notes[0].note, 60);
        expect(sectionFi.setActiveSection(3));
        expectEquals(static_cast<int>(sectionFi.getTrack(sectionTrack).notes.size()), 2);
        const auto verseMidiPath = root.getChildFile("section-verse.mid");
        expect(sectionFi.exportTrackMidiFile(sectionTrack, verseMidiPath));
        juce::MidiFile verseMidi;
        juce::FileInputStream verseInput(verseMidiPath);
        expect(verseMidi.readFrom(verseInput));
        expect(verseMidi.getNumTracks() > 0);
        bool foundVerseNote = false;
        if (verseMidi.getNumTracks() > 0)
            for (int event = 0; event < verseMidi.getTrack(0)->getNumEvents(); ++event)
            {
                const auto& message = verseMidi.getTrack(0)->getEventPointer(event)->message;
                if (message.isNoteOn() && message.getNoteNumber() == 67) foundVerseNote = true;
            }
        expect(foundVerseNote);
        expect(sectionFi.setActiveSection(0));
        const auto introMidiPath = root.getChildFile("section-intro.mid");
        expect(sectionFi.exportTrackMidiFile(sectionTrack, introMidiPath));
        juce::MidiFile introMidi;
        juce::FileInputStream introInput(introMidiPath);
        expect(introMidi.readFrom(introInput));
        expect(introMidi.getNumTracks() > 0);
        bool foundIntroNote = false;
        if (introMidi.getNumTracks() > 0)
            for (int event = 0; event < introMidi.getTrack(0)->getNumEvents(); ++event)
            {
                const auto& message = introMidi.getTrack(0)->getEventPointer(event)->message;
                if (message.isNoteOn() && message.getNoteNumber() == 60) foundIntroNote = true;
            }
        expect(foundIntroNote);
        expect(sectionFi.setActiveSection(3));
        expect(sectionFi.undoTrack(sectionTrack));
        expectEquals(sectionFi.getTrack(sectionTrack).notes[0].note, 60);
        expect(sectionFi.setTrackNotes(sectionTrack, {{69, 104, 4.0, 0.5}}));
        ConfigService sectionProject;
        sectionFi.saveToConfig(sectionProject);
        FITrackOffice sectionRestored(runtime.boss2());
        expect(sectionRestored.loadFromConfig(sectionProject));
        expectEquals(sectionRestored.getActiveSection(), 3);
        expectEquals(sectionRestored.getTrack(sectionTrack).notes[0].note, 69);
        expect(sectionRestored.setActiveSection(0));
        expectEquals(sectionRestored.getTrack(sectionTrack).notes[0].note, 60);
        expect(sectionRestored.setActiveSection(3));
        expectEquals(sectionRestored.getTrack(sectionTrack).notes[0].note, 69);

        ConfigService invalidSectionProject;
        invalidSectionProject.fromValueTree(sectionProject.toValueTree());
        auto* invalidSections = new juce::DynamicObject();
        invalidSections->setProperty("schemaVersion", 99);
        invalidSectionProject.setString("fi.office.sections", juce::JSON::toString(juce::var(invalidSections), false));
        expect(!sectionRestored.loadFromConfig(invalidSectionProject));
        expectEquals(sectionRestored.getActiveSection(), 3);
        expectEquals(sectionRestored.getTrack(sectionTrack).notes[0].note, 69);

        beginTest("FI section changes publish the matching Piano Roll notes to realtime MIDI");
        FITrackOffice playbackFi(runtime.boss2());
        const int playbackTrack = playbackFi.createTrack("Playback Lead", 1);
        expectEquals(playbackTrack, 0);
        expect(playbackFi.setTrackNotes(playbackTrack, {{60, 104, 0.0, 0.25}}));
        FIRealtimeEngine playbackEngine;
        playbackEngine.prepare(48000.0);
        playbackEngine.setNoteSnapshot(&playbackFi.noteSnapshot());
        auto silentPlaybackTrack = playbackEngine.getParameters(playbackTrack);
        silentPlaybackTrack.enabled = true;
        silentPlaybackTrack.stepMask = 0;
        playbackEngine.setTrack(playbackTrack, silentPlaybackTrack, true, false, false, 0.8f, 0.0f);
        playbackEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer introPlayback;
        playbackEngine.generateMidi(introPlayback, 6000);
        bool introNoteOn = false;
        juce::MidiMessage playbackMessage; int playbackPosition = 0;
        juce::MidiBuffer::Iterator introIt(introPlayback);
        while (introIt.getNextEvent(playbackMessage, playbackPosition))
            introNoteOn = introNoteOn || (playbackMessage.isNoteOn() && playbackMessage.getNoteNumber() == 60);
        expect(introNoteOn);

        expect(playbackFi.setActiveSection(1));
        expect(playbackFi.setTrackNotes(playbackTrack, {{67, 112, 0.0, 0.25}}));
        playbackEngine.setActiveSection(1);
        playbackEngine.setHostTransport(true, true, 120.0, 0.0, true); // Simulate a host loop back to the section start.
        juce::MidiBuffer versePlayback;
        playbackEngine.generateMidi(versePlayback, 6000);
        bool verseNoteOn = false;
        juce::MidiBuffer::Iterator verseIt(versePlayback);
        while (verseIt.getNextEvent(playbackMessage, playbackPosition))
            verseNoteOn = verseNoteOn || (playbackMessage.isNoteOn() && playbackMessage.getNoteNumber() == 67);
        expect(verseNoteOn);

        expect(playbackFi.setActiveSection(0));
        playbackEngine.setActiveSection(0);
        playbackEngine.setHostTransport(true, true, 120.0, 0.0, true);
        juce::MidiBuffer returnedIntro;
        playbackEngine.generateMidi(returnedIntro, 6000);
        bool returnedIntroNoteOn = false;
        juce::MidiBuffer::Iterator returnedIntroIt(returnedIntro);
        while (returnedIntroIt.getNextEvent(playbackMessage, playbackPosition))
            returnedIntroNoteOn = returnedIntroNoteOn
                || (playbackMessage.isNoteOn() && playbackMessage.getNoteNumber() == 60);
        expect(returnedIntroNoteOn);

        beginTest("Production FI MIDI destinations isolate all 20 composition slots and percussion");
        {
            office::OfficeRuntime destinationRuntime(root, root.getChildFile("destination-routing-events.jsonl"));
            FITrackOffice destinationFi(destinationRuntime.boss2());
            FIRealtimeEngine destinationEngine;
            destinationEngine.prepare(48000.0);
            destinationEngine.setNoteSnapshot(&destinationFi.noteSnapshot());

            std::array<int, FITrackOffice::maximumTracks> expectedPitches {};
            for (int slot = 0; slot < FITrackOffice::maximumTracks; ++slot)
            {
                const int channel = (slot % 16) + 1;
                const int pitch = 48 + slot;
                expectedPitches[static_cast<size_t>(slot)] = pitch;
                const int track = destinationFi.createTrack("Destination " + juce::String(slot + 1), channel);
                expectEquals(track, slot);
                expect(destinationFi.setTrackNotes(track, {{pitch, 100, 0.0, 0.25}}));

                auto parameters = destinationEngine.getParameters(slot);
                parameters.enabled = true;
                parameters.stepMask = 0; // Isolate snapshot notes for this routing assertion.
                destinationEngine.setTrack(slot, parameters, true, false, false, 0.8f, 0.0f);
            }

            // Percussion is a separate output destination, not a 21st composition slot.
            destinationEngine.setPad(0, true, false, false, 108, 0x0001);
            destinationEngine.setHostTransport(true, true, 120.0, 0.0, true);

            std::array<juce::MidiBuffer, FIRealtimeEngine::maximumTracks> outputs;
            juce::MidiBuffer percussion;
            destinationEngine.generateMidiByDestination(outputs, percussion, 6000);

            const auto containsNoteOn = [](const juce::MidiBuffer& buffer, int pitch, int channel)
            {
                juce::MidiMessage message;
                int samplePosition = 0;
                juce::MidiBuffer::Iterator iterator(buffer);
                while (iterator.getNextEvent(message, samplePosition))
                    if (message.isNoteOn() && message.getNoteNumber() == pitch
                        && message.getChannel() == channel)
                        return true;
                return false;
            };

            for (int slot = 0; slot < FITrackOffice::maximumTracks; ++slot)
            {
                const int pitch = expectedPitches[static_cast<size_t>(slot)];
                const int channel = (slot % 16) + 1;
                expect(containsNoteOn(outputs[static_cast<size_t>(slot)], pitch, channel),
                    "Expected note must appear on its matching FI destination bus.");
                for (int other = 0; other < FITrackOffice::maximumTracks; ++other)
                    if (other != slot)
                        expect(!containsNoteOn(outputs[static_cast<size_t>(other)], pitch, channel),
                            "A composition note must never leak into another FI destination bus.");
            }

            expect(containsNoteOn(percussion, 36, 10),
                "Enabled percussion pad must emit on the dedicated percussion destination.");
            for (const auto& output : outputs)
                expect(!containsNoteOn(output, 36, 10),
                    "Percussion must not be merged into a composition destination.");
        }

        beginTest("Forty pads are individually configurable and lock protected");
        expect(!fi->setPercussionPad(40, {}));
        expect(fi->setPercussionPadLock(0, false)); // Unlock the round-trip fixture before testing a new lock transition.
        auto pad = fi->getPercussionPad(0);
        pad.enabled = false; pad.velocity = 111; pad.locked = true;
        expect(fi->setPercussionPad(0, pad));
        pad.enabled = true;
        expect(!fi->setPercussionPad(0, pad));
        expect(!fi->getPercussionPad(0).enabled);
        expect(fi->setPercussionPadLock(0, false));
        pad.enabled = true;
        expect(fi->setPercussionPad(0, pad));
        expect(fi->getPercussionPad(0).enabled);

        beginTest("Track creation rolls back if the realtime snapshot cannot be published");
        {
            office::OfficeRuntime snapshotRuntime(root, root.getChildFile("snapshot-create-events.jsonl"));
            FITrackOffice snapshotFi(snapshotRuntime.boss2());
            int readers[3] { -1, -1, -1 };
            expect(snapshotFi.noteSnapshot().acquireRead(readers[0]) != nullptr);
            expect(snapshotFi.noteSnapshot().publishTrack(0, nullptr, 0, 1, false, false, false));
            expect(snapshotFi.noteSnapshot().acquireRead(readers[1]) != nullptr);
            expect(snapshotFi.noteSnapshot().publishTrack(1, nullptr, 0, 1, false, false, false));
            expect(snapshotFi.noteSnapshot().acquireRead(readers[2]) != nullptr);
            expect(readers[0] != readers[1] && readers[1] != readers[2] && readers[0] != readers[2]);
            expectEquals(snapshotFi.createTrack("Must roll back"), -1);
            expectEquals(snapshotFi.activeTrackCount(), 0);
            for (const int token : readers) snapshotFi.noteSnapshot().releaseRead(token);
            expectEquals(snapshotFi.createTrack("Retry after release"), 0);
            expectEquals(snapshotFi.activeTrackCount(), 1);
        }

        beginTest("FI requests are delegated through BOSS-2 to BOSS-1");
        const auto task = fi->requestTrackWork(1, FITrackOffice::Operation::Regenerate, "Preserve melody contour.");
        expect(task.isNotEmpty());
        const auto* work = runtime.boss2().findTask(task);
        expect(work != nullptr);
        if (work != nullptr)
        {
            expect(work->assignee == office::MemberId::Boss1Composer);
            expect(work->instructions.contains("FI TRACK REQUEST"));
            expect(work->instructions.contains("BOSS-2 MUSIC RULES"));
        }
        expect(fi->setTrackLock(1, true));
        expect(fi->requestTrackWork(1, FITrackOffice::Operation::Recreate).isEmpty());
        expect(fi->setTrackLock(1, false));

        beginTest("BOSS-1 generates FI MIDI events, BOSS-2 reviews them, and FI applies the approved result");
        {
            const auto flowRoot = root.getChildFile("boss1-midi-flow");
            flowRoot.createDirectory();
            office::OfficeRuntime flowRuntime(flowRoot, flowRoot.getChildFile("events.jsonl"));
            flowRuntime.boss2().setReviewerIdentityProvider([] { return juce::String("fi-flow-test-reviewer"); });
            FITrackOffice flowFi(flowRuntime.boss2());
            const int bassTrack = flowFi.createTrack("Bass", 2);
            expectEquals(bassTrack, 0);
            const auto flowTask = flowFi.requestTrackWork(bassTrack, FITrackOffice::Operation::Regenerate,
                "Tempo BPM: 110\nMeter: 4/4\nRoot MIDI note: 60\n"
                "Scale: MAJOR\nStyle: ODIA / SAMBALPURI FOLK");
            expect(flowTask.isNotEmpty());
            expect(flowRuntime.tick() > 0);
            const auto* generatedTask = flowRuntime.boss2().findTask(flowTask);
            expect(generatedTask != nullptr);
            if (generatedTask != nullptr)
            {
                expect(generatedTask->status == office::TaskStatus::AwaitingReview);
                expect(generatedTask->latestReport.contains("MIDI_NOTE_DATA_V1"));
            }
            expect(flowFi.approveAndApplyComposerResult(flowTask, "BOSS-2 reviewed the generated FI MIDI proposal."));
            expectEquals(static_cast<int>(flowFi.getTrack(bassTrack).notes.size()), 32);
            if (!flowFi.getTrack(bassTrack).notes.empty())
            {
                expectEquals(flowFi.getTrack(bassTrack).notes[0].note, 36);
                expectEquals(flowFi.getTrack(bassTrack).notes[0].velocity, 96);
            }
            flowRoot.deleteRecursively();
        }

        beginTest("Approved BOSS-1 MIDI report rejects malformed numeric fields without changing FI");
        {
            const auto strictRoot = root.getChildFile("boss1-midi-strict-parser");
            strictRoot.createDirectory();
            office::OfficeRuntime strictRuntime(strictRoot, strictRoot.getChildFile("events.jsonl"));
            strictRuntime.boss2().setReviewerIdentityProvider([] { return juce::String("strict-parser-reviewer"); });
            FITrackOffice strictFi(strictRuntime.boss2());
            const int track = strictFi.createTrack("Parser guard");
            expect(strictFi.setTrackNotes(track, {{48, 90, 0.0, 1.0}}));
            const auto malformedTask = strictFi.requestTrackWork(track, FITrackOffice::Operation::Regenerate,
                "Strict parser regression fixture.");
            expect(malformedTask.isNotEmpty());
            expect(strictRuntime.transport().send(office::MemberId::Boss1Composer,
                office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
                "Malformed MIDI report",
                "MIDI_NOTE_DATA_V1\n60junk,96,0.0,1.0\nMIDI_NOTE_DATA_END", malformedTask));
            expectEquals(strictRuntime.boss2().collectReports(), 1);
            expect(strictRuntime.boss2().reviewTask(malformedTask, true, "Approved only to exercise the FI parser."));
            expect(!strictFi.applyApprovedComposerReport(malformedTask));
            expectEquals(static_cast<int>(strictFi.getTrack(track).notes.size()), 1);
            expectEquals(strictFi.getTrack(track).notes[0].note, 48);
            strictRoot.deleteRecursively();
        }

        beginTest("Approved result application preserves versions and supports undo");
        // BOSS-2 can only review a delivered report, not a task that is still dispatched.
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "Initial FI proposal", "Initial proposal needs revision.", task));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(task, false, "Await actual composition plan first."));
        const auto* taskAfterReview = runtime.boss2().findTask(task);
        expect(taskAfterReview != nullptr);
        if (taskAfterReview != nullptr)
            expect(taskAfterReview->status == office::TaskStatus::NeedsRevision);
        expect(!fi->applyApprovedResult(task, {{60, 90, 0.0, 1.0}}));
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "FI revised composition", "Proposed MIDI notes are ready.", task));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(task, true, "Approved by BOSS-2."));
        expect(fi->applyApprovedResult(task, {{60, 90, 0.0, 1.0}, {64, 88, 1.0, 1.0}}));
        expectEquals(static_cast<int>(fi->getTrack(1).notes.size()), 2);
        expect(fi->undoTrack(1));
        expect(fi->getTrack(1).notes.empty());
        beginTest("Approved arrangement report updates only the active section and clears removed slots everywhere");
        FITrackOffice arrangementFi(runtime.boss2());
        for (int i = 0; i < 5; ++i)
            expectEquals(arrangementFi.createTrack("Existing " + juce::String(i + 1)), i);
        expect(arrangementFi.setTrackNotes(0, {{50, 90, 0.0, 1.0}}));
        expect(arrangementFi.setTrackNotes(4, {{90, 100, 0.0, 1.0}}));
        expect(arrangementFi.setActiveSection(3));
        expect(arrangementFi.setTrackNotes(0, {{70, 95, 2.0, 1.0}}));
        expect(arrangementFi.setTrackNotes(4, {{96, 105, 2.0, 1.0}}));
        expect(arrangementFi.setActiveSection(0));
        const auto arrangementTask = runtime.boss2().delegateTask(office::MemberId::Boss1Composer,
            "Prepare four-role arrangement", "Create four roles for the selected song section.");
        expect(arrangementTask.isNotEmpty());
        const juce::String arrangementReport =
            "ARRANGEMENT_ROLE_DATA_V1\n"
            "ROLE,0,1,Lead\nNOTE,60,100,0.0,1.0\nROLE_END\n"
            "ROLE,1,2,Bass\nNOTE,36,96,0.0,1.0\nROLE_END\n"
            "ROLE,2,3,Drums\nNOTE,48,110,0.0,0.5\nROLE_END\n"
            "ROLE,3,4,Keys\nNOTE,64,88,1.0,1.0\nROLE_END\n"
            "ARRANGEMENT_ROLE_DATA_END";
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "Four-role arrangement", arrangementReport, arrangementTask));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(arrangementTask, true, "Approved four-role arrangement."));
        expect(arrangementFi.applyApprovedArrangementReport(arrangementTask));
        expect(!arrangementFi.applyApprovedArrangementReport(arrangementTask));
        expectEquals(arrangementFi.getTrack(0).notes[0].note, 60);
        expect(arrangementFi.getTrack(4).notes.empty());
        expect(arrangementFi.setActiveSection(3));
        expectEquals(arrangementFi.getTrack(0).notes[0].note, 70);
        expect(arrangementFi.getTrack(4).notes.empty());
        expect(arrangementFi.setActiveSection(0));
        expect(arrangementFi.undoTrack(0));
        expectEquals(arrangementFi.getTrack(0).notes[0].note, 50);
        expect(arrangementFi.setActiveSection(3));
        expectEquals(arrangementFi.getTrack(0).notes[0].note, 70);

        beginTest("Approved arrangement parser rejects malformed numeric tokens and unknown records atomically");
        const auto malformedTask = runtime.boss2().delegateTask(office::MemberId::Boss1Composer,
            "Malformed arrangement", "Reject numeric suffixes instead of accepting a truncated value.");
        const juce::String malformedReport =
            "ARRANGEMENT_ROLE_DATA_V1\n"
            "ROLE,0junk,1,Lead\nROLE_END\n"
            "ROLE,1,2,Bass\nROLE_END\nROLE,2,3,Drums\nROLE_END\n"
            "ROLE,3,4,Keys\nROLE_END\nARRANGEMENT_ROLE_DATA_END";
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "Malformed arrangement", malformedReport, malformedTask));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(malformedTask, true, "Approved for parser validation."));
        expect(!arrangementFi.applyApprovedArrangementReport(malformedTask));
        expectEquals(arrangementFi.getTrack(0).notes[0].note, 70);

        const auto unknownRecordTask = runtime.boss2().delegateTask(office::MemberId::Boss1Composer,
            "Unknown arrangement record", "Reject unrecognized records inside the versioned block.");
        const juce::String unknownRecordReport =
            "ARRANGEMENT_ROLE_DATA_V1\nUNEXPECTED,FIELD\n"
            "ROLE,0,1,Lead\nROLE_END\nROLE,1,2,Bass\nROLE_END\n"
            "ROLE,2,3,Drums\nROLE_END\nROLE,3,4,Keys\nROLE_END\n"
            "ARRANGEMENT_ROLE_DATA_END";
        expect(runtime.transport().send(office::MemberId::Boss1Composer,
            office::MemberId::Boss2IntelligentCore, office::MessageKind::Report,
            "Unknown arrangement record", unknownRecordReport, unknownRecordTask));
        expectEquals(runtime.boss2().collectReports(), 1);
        expect(runtime.boss2().reviewTask(unknownRecordTask, true, "Approved for parser validation."));
        expect(!arrangementFi.applyApprovedArrangementReport(unknownRecordTask));
        expectEquals(arrangementFi.getTrack(0).notes[0].note, 70);

        root.deleteRecursively();
    }
};
static FITrackOfficeTests fiTrackOfficeTests;
