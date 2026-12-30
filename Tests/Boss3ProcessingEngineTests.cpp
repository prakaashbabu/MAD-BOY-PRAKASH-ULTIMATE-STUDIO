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
        juce::String error;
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
            R"({"schemaVersion":1,"jobId":"existing","segmentCount":1,"completedCount":0,"failedCount":0,"complete":false,"completedSegments":[]})"));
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
            R"({"schemaVersion":1,"jobId":"malformed","segmentCount":2,"completedCount":1,"failedCount":0,"complete":false,"completedSegments":[0,0]})"));
        Boss3ProcessingJob malformedJob;
        malformedJob.jobId = "malformed";
        malformedJob.segmentCount = 2;
        malformedJob.checkpointFile = malformedCheckpoint;
        malformedJob.processSegment = [](int, juce::String&) { return true; };
        juce::String malformedError;
        expect(!engine.resume(malformedJob, malformedError));
        expect(malformedError.contains("duplicate"));

        beginTest("Checkpoint loader rejects overlapping completed and failed segment counters");
        const auto inconsistentCounters = root.getChildFile("inconsistent-counters.json");
        expect(inconsistentCounters.replaceWithText(
            R"({"schemaVersion":1,"jobId":"inconsistent-counters","segmentCount":2,"completedCount":1,"failedCount":2,"complete":false,"completedSegments":[0]})"));
        Boss3ProcessingJob inconsistentJob;
        inconsistentJob.jobId = "inconsistent-counters";
        inconsistentJob.segmentCount = 2;
        inconsistentJob.checkpointFile = inconsistentCounters;
        inconsistentJob.processSegment = [](int, juce::String&) { return true; };
        juce::String inconsistentError;
        expect(!engine.resume(inconsistentJob, inconsistentError));
        expect(inconsistentError.contains("counters"));

        beginTest("Checkpoint loader rejects a completion flag that disagrees with its counters");
        const auto inconsistentComplete = root.getChildFile("inconsistent-complete.json");
        expect(inconsistentComplete.replaceWithText(
            R"({"schemaVersion":1,"jobId":"inconsistent-complete","segmentCount":2,"completedCount":1,"failedCount":0,"complete":true,"completedSegments":[0]})"));
        Boss3ProcessingJob inconsistentCompleteJob;
        inconsistentCompleteJob.jobId = "inconsistent-complete";
        inconsistentCompleteJob.segmentCount = 2;
        inconsistentCompleteJob.checkpointFile = inconsistentComplete;
        inconsistentCompleteJob.processSegment = [](int, juce::String&) { return true; };
        juce::String inconsistentCompleteError;
        expect(!engine.resume(inconsistentCompleteJob, inconsistentCompleteError));
        expect(inconsistentCompleteError.contains("counters"));

        beginTest("Checkpoint loader rejects a missing completion flag");
        const auto missingComplete = root.getChildFile("missing-complete.json");
        expect(missingComplete.replaceWithText(
            R"({"schemaVersion":1,"jobId":"missing-complete","segmentCount":1,"completedCount":0,"failedCount":0,"completedSegments":[]})"));
        Boss3ProcessingJob missingCompleteJob;
        missingCompleteJob.jobId = "missing-complete";
        missingCompleteJob.segmentCount = 1;
        missingCompleteJob.checkpointFile = missingComplete;
        missingCompleteJob.processSegment = [](int, juce::String&) { return true; };
        juce::String missingCompleteError;
        expect(!engine.resume(missingCompleteJob, missingCompleteError));
        expect(missingCompleteError.contains("counters"));

        beginTest("Checkpoint persistence failure cannot report a completed job");
        const auto checkpointParentBlocker = root.getChildFile("checkpoint-parent-is-file");
        expect(checkpointParentBlocker.replaceWithText("not a directory"));
        Boss3ProcessingJob persistenceFailureJob;
        persistenceFailureJob.jobId = "checkpoint-write-failure";
        persistenceFailureJob.segmentCount = 1;
        persistenceFailureJob.checkpointFile = checkpointParentBlocker.getChildFile("checkpoint.json");
        persistenceFailureJob.processSegment = [](int, juce::String&) { return true; };
        expect(engine.submit(persistenceFailureJob, error), error);
        Boss3ProcessingStatus persistenceFailureState;
        for (int attempt = 0; attempt < 300; ++attempt)
        {
            persistenceFailureState = engine.status(persistenceFailureJob.jobId);
            if (persistenceFailureState.lastError.isNotEmpty())
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expect(!persistenceFailureState.complete,
               "A successful callback is not durable completion when checkpoint persistence fails.");
        expectEquals(persistenceFailureState.completedSegments, 1);
        expectEquals(persistenceFailureState.failedSegments, 0);
        expect(persistenceFailureState.lastError.contains("checkpoint directory"));

        beginTest("A checkpoint persistence failure can be retried after storage is repaired");
        expect(checkpointParentBlocker.deleteFile());
        std::atomic<int> persistenceRetryCalls { 0 };
        auto persistenceRetryJob = persistenceFailureJob;
        persistenceRetryJob.processSegment = [&persistenceRetryCalls](int, juce::String&)
        {
            ++persistenceRetryCalls;
            return true;
        };
        expect(engine.retryFailed(persistenceRetryJob, error), error);
        Boss3ProcessingStatus persistenceRetryState;
        for (int attempt = 0; attempt < 300; ++attempt)
        {
            persistenceRetryState = engine.status(persistenceRetryJob.jobId);
            if (persistenceRetryState.complete || persistenceRetryState.lastError.isNotEmpty())
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expect(persistenceRetryState.complete,
               "Retry must reprocess work that was never committed to a durable checkpoint.");
        expectEquals(persistenceRetryState.completedSegments, 1);
        expectEquals(persistenceRetryState.failedSegments, 0);
        expectEquals(persistenceRetryCalls.load(), 1);

        beginTest("A later worker cannot overwrite an earlier checkpoint persistence failure");
        const auto recoverableParentBlocker = root.getChildFile("recoverable-checkpoint-parent");
        expect(recoverableParentBlocker.replaceWithText("temporary blocker"));
        Boss3ProcessingJob concurrentPersistenceFailureJob;
        concurrentPersistenceFailureJob.jobId = "concurrent-checkpoint-write-failure";
        concurrentPersistenceFailureJob.segmentCount = 2;
        concurrentPersistenceFailureJob.checkpointFile = recoverableParentBlocker.getChildFile("checkpoint.json");
        concurrentPersistenceFailureJob.processSegment = [&engine, recoverableParentBlocker,
            jobId = concurrentPersistenceFailureJob.jobId](int index, juce::String&)
        {
            if (index == 1)
            {
                for (int attempt = 0; attempt < 300; ++attempt)
                {
                    if (engine.status(jobId).lastError.isNotEmpty())
                        break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                // Make subsequent writes possible. They must not erase the
                // earlier failure of the durable checkpoint transaction.
                recoverableParentBlocker.deleteFile();
                recoverableParentBlocker.createDirectory();
            }
            return true;
        };
        expect(engine.submit(concurrentPersistenceFailureJob, error), error);
        Boss3ProcessingStatus concurrentPersistenceState;
        for (int attempt = 0; attempt < 400; ++attempt)
        {
            concurrentPersistenceState = engine.status(concurrentPersistenceFailureJob.jobId);
            if (concurrentPersistenceState.completedSegments == 2)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expectEquals(concurrentPersistenceState.completedSegments, 2);
        expect(!concurrentPersistenceState.complete,
               "A later successful checkpoint write must not erase an earlier persistence failure.");
        expect(concurrentPersistenceState.lastError.contains("checkpoint directory"));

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

        beginTest("A failed job retries only unfinished segments from its durable checkpoint");
        std::atomic<int> retriedCalls { 0 };
        auto retryJob = throwingJob;
        retryJob.processSegment = [&retriedCalls](int, juce::String&)
        {
            ++retriedCalls;
            return true;
        };
        expect(engine.retryFailed(retryJob, error), error);
        Boss3ProcessingStatus retriedState;
        for (int attempt = 0; attempt < 200; ++attempt)
        {
            retriedState = engine.status(retryJob.jobId);
            if (retriedState.complete || retriedState.failedSegments > 0)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expect(retriedState.complete);
        expectEquals(retriedState.completedSegments, 1);
        expectEquals(retriedState.failedSegments, 0);
        expectEquals(retriedCalls.load(), 1);

        beginTest("Retry resumes only segments missing from the last durable checkpoint");
        Boss3HardwareProfile serialHardware;
        serialHardware.logicalCpuCores = 1;
        serialHardware.recommendedCpuWorkers = 1;
        Boss3SpeedController serialSpeed;
        serialSpeed.configure(serialHardware, 1);
        Boss3ProcessingEngine serialEngine(serialSpeed);
        Boss3ProcessingJob partialJob;
        partialJob.jobId = "partial-checkpoint-retry";
        partialJob.segmentCount = 3;
        partialJob.checkpointFile = root.getChildFile("partial-checkpoint.json");
        partialJob.processSegment = [](int index, juce::String& segmentError)
        {
            if (index == 1)
            {
                segmentError = "intentional middle-segment failure";
                return false;
            }
            return true;
        };
        expect(serialEngine.submit(partialJob, error), error);
        Boss3ProcessingStatus partialState;
        for (int attempt = 0; attempt < 300; ++attempt)
        {
            partialState = serialEngine.status(partialJob.jobId);
            if (partialState.failedSegments > 0)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expectEquals(partialState.completedSegments, 1);
        expectEquals(partialState.failedSegments, 1);

        std::atomic<int> retriedSegmentZero { 0 }, retriedSegmentOne { 0 }, retriedSegmentTwo { 0 };
        auto partialRetry = partialJob;
        partialRetry.processSegment = [&retriedSegmentZero, &retriedSegmentOne, &retriedSegmentTwo]
            (int index, juce::String&)
        {
            if (index == 0) ++retriedSegmentZero;
            if (index == 1) ++retriedSegmentOne;
            if (index == 2) ++retriedSegmentTwo;
            return true;
        };
        expect(serialEngine.retryFailed(partialRetry, error), error);
        Boss3ProcessingStatus partialRetryState;
        for (int attempt = 0; attempt < 300; ++attempt)
        {
            partialRetryState = serialEngine.status(partialJob.jobId);
            if (partialRetryState.complete || partialRetryState.failedSegments > 0)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        expect(partialRetryState.complete);
        expectEquals(retriedSegmentZero.load(), 0);
        expectEquals(retriedSegmentOne.load(), 1);
        expectEquals(retriedSegmentTwo.load(), 1);
        serialEngine.stop();

        engine.stop();
        expect(root.deleteRecursively());
    }
};

static Boss3ProcessingEngineTests boss3ProcessingEngineTests;
