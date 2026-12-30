#include <JuceHeader.h>
#include "../Source/FI/FITrackOffice.h"
#include "../Source/Office/Future/OfficeRuntime.h"

class OfficeCompositionEndToEndTests final : public juce::UnitTest
{
public:
    OfficeCompositionEndToEndTests() : UnitTest("BOSS-1 / BOSS-2 / FI composition end-to-end", "Office-Integration") {}

    void runTest() override
    {
        using namespace mbp;
        using namespace mbp::office;
        using namespace mbp::fi;

        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP-Office-Composition-E2E");
        root.deleteRecursively();
        expect(root.createDirectory().wasOk());

        OfficeRuntime runtime(root.getChildFile("Assistant"), root.getChildFile("office-events.jsonl"));
        FITrackOffice fi(runtime.boss2());

        beginTest("BOSS-1 creates actual multi-role note data; BOSS-2 approval gates FI application");
        const auto taskId = runtime.boss2().delegateTask(MemberId::Boss1Composer,
            "Compose Odia folk arrangement", "Create an Odia Sambalpuri folk arrangement at 108 BPM, "
            "4/4 meter, 4 bars per section, 4 sections, root 60.");
        expect(taskId.isNotEmpty());
        expect(runtime.tick() > 0);
        const auto* proposal = runtime.boss2().findTask(taskId);
        expect(proposal != nullptr);
        if (proposal != nullptr)
        {
            expect(proposal->status == TaskStatus::AwaitingReview);
            expect(proposal->latestReport.contains("ARRANGEMENT_ROLE_DATA_V1"));
            expect(proposal->latestReport.contains("MIDI_NOTE_DATA_V1"));
        }
        expect(!fi.applyApprovedArrangementReport(taskId));
        expect(runtime.boss2().reviewTask(taskId, true, "BOSS-2 approves the generated role arrangement."));
        expect(fi.applyApprovedArrangementReport(taskId));
        expectEquals(fi.compositionTrackCount(), 4);
        for (int slot = 0; slot < 4; ++slot)
        {
            expect(fi.getTrack(slot).active);
            expect(!fi.getTrack(slot).notes.empty());
        }
        const auto midi = root.getChildFile("approved-arrangement.mid");
        expect(fi.exportAllTracksMidiFile(midi));
        expect(midi.existsAsFile() && midi.getSize() > 64);

        beginTest("Rejected or unreviewed BOSS-1 proposals never mutate FI");
        const auto rejectedTask = runtime.boss2().delegateTask(MemberId::Boss1Composer,
            "Compose rejected arrangement", "Create a rock arrangement at 120 BPM, 4/4 meter.");
        expect(rejectedTask.isNotEmpty());
        expect(runtime.tick() > 0);
        expect(runtime.boss2().reviewTask(rejectedTask, false, "Rejected for regression test."));
        expect(!fi.applyApprovedArrangementReport(rejectedTask));
        expectEquals(fi.compositionTrackCount(), 4);

        root.deleteRecursively();
    }
};

static OfficeCompositionEndToEndTests officeCompositionEndToEndTests;
