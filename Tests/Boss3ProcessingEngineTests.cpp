#include <JuceHeader.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <stdexcept>
#include "../Source/Office/Future/Boss3ProcessingEngine.h"

class Boss3ProcessingEngineTests final : public juce::UnitTest
{
public:
    Boss3ProcessingEngineTests()
        : UnitTest("BOSS-3 Bounded Processing Engine", "Office-BOSS3")
    {
    }

    void runTest() override
    {
        using namespace mbp::office;
        beginTest("Memory-heavy jobs respect the reduced per-job concurrency cap");

        Boss3HardwareProfile hardware;
        hardware.logicalCpuCores = 4;
        hardware.recommendedCpuWorkers = 3;
        Boss3SpeedController speed;
        speed.configure(hardware, 4);

        const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("MBP_Boss3Processing_" + juce::Uuid().toString().removeCharacters("{}-"));
        expect(root.createDirectory().wasOk());

        Boss3ProcessingEngine engine(speed);
        beginTest("Checkpoint loader rejects oversized input before JSON parsing");
        const auto oversizedCheckpoint = root.getChildFile("oversized-checkpoint.json");
        juce::MemoryBlock oversizedBytes(2 * 1024 * 1024 + 1);
        expect(oversizedCheckpoint.replaceWithData(oversizedBytes.getData(), oversizedBytes.getSize()));
        Boss3ProcessingJob oversizedJob;
        oversizedJob.jobId = "oversized-checkpoint";
        oversizedJob.segmentCount = 1;
        oversizedJob.checkpointFile = oversizedCheckpoint;
        oversizedJob.processSegment = [](int, juce::String&) { return true; };
        juce::String checkpointError;
        expect(!engine.resume(oversizedJob, checkpointError));
        expect(checkpointError.contains("2 MiB"));

        beginTest("Fresh submission cannot overwrite an existing resume checkpoint");
        const auto existingCheckpoint = root.getChildFile("existing-checkpoint.json");
        expect(existingCheckpoint.replaceWithText(
            R"({"schemaVersion":1,"jobId":"existing","segmentCount":1,"completedCount":0,"failedCount":0,"completedSegments":[]})"));
        Boss3ProcessingJob duplicateJob;
        duplicateJob.jobId = "existing";
        duplicateJob.segmentCount = 1;
        duplicateJob.checkpointFile = existingCheckpoint;
        duplicateJob.processSegment = [](int, juce::String&) { return true; };
        juce::String duplicateError;
        expect(!engine.submit(duplicateJob, duplicateError));
        expect(duplicateError.contains("resume()"));
        expect(existingCheckpoint.loadFileAsString().contains("existing"));

        beginTest("Checkpoint loader rejects duplicate and inconsistent segment indices");
        const auto malformedCheckpoint = root.getChildFile("malformed-checkpoint.json");
        expect(malformedCheckpoint.replaceWithText(
            R"({"schemaVersion":1,"jobId":"malformed","segmentCount":2,"completedCount":1,"failedCount":0,"completedSegments":[0,0]})"));
        Boss3ProcessingJob malformedJob;
        malformedJob.jobId = "malformed";
        malformedJob.segmentCount = 2;
        malformedJob.checkpointFile = malformedCheckpoint;
        malformedJob.processSegment = [](int, juce::String&) { return true; };
        juce::String malformedError;
        expect(!engine.resume(malformedJob, malformedError));
        expect(malformedError.contains("duplicate"));

        std::atomic<int> active { 0 };
        std::atomic<int> maximumActive { 0 };
        Boss3ProcessingJob job;
        job.jobId = "memory-heavy-cap-check";
        job.segmentCount = 12;
        job.memoryHeavy = true;
        job.checkpointFile = root.getChildFile("checkpoint.json");
        job.processSegment = [&active, &maximumActive](int, juce::String&)
        {
            const int now = ++active;
            int observed = maximumActive.load();
            while (now > observed && !maximumActive.compare_exchange_weak(observed, now)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            --active;
            return true;
        };

        juce::String error;
        expect(engine.submit(job, error), error);
        Boss3ProcessingStatus state;
        for (int attempt = 0; attempt < 500; ++attempt)
        {
            state = engine.status(job.jobId);
            if (state.complete || state.failedSegments > 0)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        expect(state.complete, "All submitted segments should finish.");
        expectEquals(state.completedSegments, job.segmentCount);
        expectEquals(state.failedSegments, 0);
        expect(maximumActive.load() <= 2,
               "A memory-heavy job should use at most half of the four configured workers.");
        expect(job.checkpointFile.existsAsFile(), "Completed work must leave a durable checkpoint.");

        beginTest("A completed checkpoint restores as complete without reprocessing segments");
        Boss3ProcessingEngine resumedEngine(speed);
        std::atomic<int> resumedCalls { 0 };
        auto resumedJob = job;
        resumedJob.processSegment = [&resumedCalls](int, juce::String&)
        {
            ++resumedCalls;
            return true;
        };
        expect(resumedEngine.resume(resumedJob, error), error);
        const auto resumedState = resumedEngine.status(resumedJob.jobId);
        expect(resumedState.complete);
        expectEquals(resumedState.completedSegments, resumedJob.segmentCount);
        expectEquals(resumedCalls.load(), 0);
        resumedEngine.stop();

        beginTest("A throwing segment callback becomes a failed job instead of terminating a worker");
        Boss3ProcessingJob throwingJob;
        throwingJob.jobId = "throwing-callback";
        throwingJob.segmentCount = 1;
        throwingJob.checkpointFile = root.getChildFile("throwing-checkpoint.json");
        throwingJob.processSegment = [](int, juce::String&) -> bool
        {
            throw std::runtime_error("simulated adapter failure");
        };
        expect(engine.submit(throwingJob, error), error);
        Boss3ProcessingStatus failedState;
        for (int attempt = 0; attempt < 200; ++attempt)
        {
            failedState = engine.status(throwingJob.jobId);
            if (failedState.failedSegments > 0)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expectEquals(failedState.failedSegments, 1);
        expect(failedState.lastError.contains("simulated adapter failure"));

        engine.stop();
        expect(root.deleteRecursively());
    }
};

static Boss3ProcessingEngineTests boss3ProcessingEngineTests;
