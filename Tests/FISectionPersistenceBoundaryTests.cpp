#include <JuceHeader.h>
#include "../Source/Core/ConfigService.h"
#include "../Source/FI/FITrackOffice.h"
#include "../Source/Office/Future/OfficeRuntime.h"

namespace
{
bool writeReferenceMidi(const juce::File& file)
{
    juce::MidiMessageSequence sequence;
    auto on = juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(96));
    auto off = juce::MidiMessage::noteOff(1, 60);
    on.setTimeStamp(0.0);
    off.setTimeStamp(480.0);
    sequence.addEvent(on);
    sequence.addEvent(off);
    sequence.updateMatchedPairs();

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(960);
    midi.addTrack(sequence);
    auto output = file.createOutputStream();
    if (output == nullptr || !midi.writeTo(*output, 1))
        return false;
    output->flush();
    return output->getStatus().wasOk();
}
}

class FISectionPersistenceBoundaryTests final : public juce::UnitTest
{
public:
    FISectionPersistenceBoundaryTests()
        : UnitTest("FI section persistence and slot-20 boundaries", "FI-Persistence")
    {
    }

    void runTest() override
    {
        using namespace mbp;
        using namespace mbp::fi;

        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-FI-Section-Persistence-Boundary-Test");
        root.deleteRecursively();
        root.createDirectory();

        office::OfficeRuntime runtime(root, root.getChildFile("events.jsonl"));
        FITrackOffice fi(runtime.boss2());

        beginTest("All eight independent arrangements round-trip on the twentieth slot");
        for (int slot = 0; slot < FITrackOffice::maximumTracks; ++slot)
            expectEquals(fi.createTrack("Boundary Track " + juce::String(slot + 1)), slot);
        expectEquals(fi.activeTrackCount(), FITrackOffice::maximumTracks);

        constexpr int lastSlot = FITrackOffice::maximumTracks - 1;
        for (int section = 0; section < FITrackOffice::sectionCount; ++section)
        {
            expect(fi.setActiveSection(section));
            const int pitch = 48 + section;
            expect(fi.setTrackNotes(lastSlot,
                { { pitch, 80 + section, static_cast<double>(section), 0.25 + section * 0.05 } }));
        }

        ConfigService saved;
        fi.saveToConfig(saved);
        FITrackOffice restored(runtime.boss2());
        expect(restored.loadFromConfig(saved));
        expectEquals(restored.activeTrackCount(), FITrackOffice::maximumTracks);
        expectEquals(restored.getActiveSection(), FITrackOffice::sectionCount - 1);

        for (int section = 0; section < FITrackOffice::sectionCount; ++section)
        {
            expect(restored.setActiveSection(section));
            const auto& track = restored.getTrack(lastSlot);
            expectEquals(static_cast<int>(track.notes.size()), 1);
            if (track.notes.size() == 1)
            {
                expectEquals(track.notes.front().note, 48 + section);
                expectEquals(track.notes.front().velocity, 80 + section);
                expectWithinAbsoluteError(track.notes.front().startBeat,
                    static_cast<double>(section), 0.000001);
                expectWithinAbsoluteError(track.notes.front().lengthBeats,
                    0.25 + section * 0.05, 0.000001);
            }
        }
        expectEquals(restored.createTrack("Must not exceed slot twenty"), -1);

        beginTest("External MIDI reference reservation survives save and restore");
        FITrackOffice referenced(runtime.boss2());
        for (int slot = 0; slot < FITrackOffice::maximumTracks - 1; ++slot)
            expectEquals(referenced.createTrack("Reference Boundary " + juce::String(slot + 1)), slot);

        const auto referenceFile = root.getChildFile("persisted-reference.mid");
        expect(writeReferenceMidi(referenceFile));
        expect(referenced.setExternalMidiReference(referenceFile));
        expectEquals(referenced.totalUsedSlots(), FITrackOffice::maximumTracks);

        ConfigService referenceState;
        referenced.saveToConfig(referenceState);
        FITrackOffice restoredReference(runtime.boss2());
        expect(restoredReference.loadFromConfig(referenceState));
        expectEquals(restoredReference.compositionTrackCount(), FITrackOffice::maximumTracks - 1);
        expectEquals(restoredReference.externalReferenceSlotCount(), 1);
        expectEquals(restoredReference.totalUsedSlots(), FITrackOffice::maximumTracks);
        expectEquals(restoredReference.availableCompositionTrackCapacity(),
            FITrackOffice::maximumTracks - 1);
        expectEquals(restoredReference.createTrack("Reference overflow"), -1);

        root.deleteRecursively();
    }
};

static FISectionPersistenceBoundaryTests fiSectionPersistenceBoundaryTests;
