#include "Boss3ProcessingEngine.h"
#include <algorithm>
#include <exception>

namespace mbp::office
{
struct Boss3ProcessingEngine::JobState
{
    Boss3ProcessingJob job;
    mutable std::mutex stateMutex;
    std::vector<bool> completed;
    int completedCount = 0;
    int failedCount = 0;
    int activeWorkers = 0;
    int maximumConcurrentWorkers = 1;
    juce::String lastError;
    bool complete = false;
    bool failed = false;
    bool checkpointPersistenceFailed = false;
};

Boss3ProcessingEngine::Boss3ProcessingEngine(Boss3SpeedController& controller)
    : speed(controller)
{
}

Boss3ProcessingEngine::~Boss3ProcessingEngine()
{
    stop();
}

int Boss3ProcessingEngine::workerCount() const noexcept
{
    std::lock_guard<std::mutex> lock(lifecycleMutex);
    return static_cast<int>(workers.size());
}

bool Boss3ProcessingEngine::start(juce::String& error)
{
    std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex);
    std::unique_lock<std::mutex> lock(mutex);
    if (!workers.empty())
        return !stopping;

    stopping = false;
    const int count = juce::jlimit(1, 64, speed.maximumWorkers());
    try
    {
        for (int i = 0; i < count; ++i)
            workers.emplace_back([this] { workerLoop(); });
    }
    catch (...)
    {
        stopping = true;
        lock.unlock();
        wake.notify_all();
        for (auto& worker : workers)
            if (worker.joinable())
                worker.join();
        workers.clear();
        error = "Could not create the requested BOSS-3 worker pool; partial workers were stopped safely.";
        return false;
    }
    return true;
}

void Boss3ProcessingEngine::stop()
{
    std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex);
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
    }
    wake.notify_all();

    for (auto& worker : workers)
        if (worker.joinable())
            worker.join();
    workers.clear();

    std::lock_guard<std::mutex> lock(mutex);
    queue.clear();
}

bool Boss3ProcessingEngine::loadCheckpoint(const Boss3ProcessingJob& job,
                                            std::vector<bool>& completed,
                                            juce::String& error) const
{
    completed.assign(static_cast<size_t>(job.segmentCount), false);
    if (!job.checkpointFile.existsAsFile())
        return true;

    if (job.checkpointFile.getSize() <= 0 || job.checkpointFile.getSize() > 2 * 1024 * 1024)
    {
        error = "Checkpoint is empty or exceeds the 2 MiB safety limit.";
        return false;
    }
    const auto parsed = juce::JSON::parse(job.checkpointFile.loadFileAsString());
    auto* root = parsed.getDynamicObject();
    if (root == nullptr || static_cast<int>(root->getProperty("schemaVersion")) != 1
        || root->getProperty("jobId").toString() != job.jobId
        || static_cast<int>(root->getProperty("segmentCount")) != job.segmentCount)
    {
        error = "Checkpoint does not match this job ID or segment layout.";
        return false;
    }

    const auto* values = root->getProperty("completedSegments").getArray();
    const int declaredCompleted = static_cast<int>(root->getProperty("completedCount"));
    const int declaredFailed = static_cast<int>(root->getProperty("failedCount"));
    const auto completeValue = root->getProperty("complete");
    if (values == nullptr || values->size() > job.segmentCount
        || declaredCompleted < 0 || declaredCompleted > job.segmentCount
        || declaredFailed < 0 || declaredFailed > job.segmentCount
        || declaredCompleted + declaredFailed > job.segmentCount
        || !completeValue.isBool()
        || static_cast<bool>(completeValue) != (declaredCompleted == job.segmentCount && declaredFailed == 0))
    {
        error = "Checkpoint counters or completed segment list are invalid.";
        return false;
    }

    int uniqueCompleted = 0;
    for (const auto& value : *values)
    {
        if (!value.isInt() && !value.isInt64())
        {
            error = "Checkpoint contains a non-integer segment index.";
            return false;
        }
        const int index = static_cast<int>(value);
        if (index < 0 || index >= job.segmentCount
            || completed[static_cast<size_t>(index)])
        {
            error = "Checkpoint contains a duplicate or out-of-range segment index.";
            return false;
        }
        completed[static_cast<size_t>(index)] = true;
        ++uniqueCompleted;
    }
    if (uniqueCompleted != declaredCompleted)
    {
        error = "Checkpoint completedCount does not match its completed segment list.";
        return false;
    }
    return true;
}

bool Boss3ProcessingEngine::saveCheckpoint(const JobState& state, juce::String& error) const
{
    juce::var rootValue(new juce::DynamicObject());
    auto* root = rootValue.getDynamicObject();
    root->setProperty("schemaVersion", 1);
    root->setProperty("jobId", state.job.jobId);
    root->setProperty("segmentCount", state.job.segmentCount);
    root->setProperty("completedCount", state.completedCount);
    root->setProperty("failedCount", state.failedCount);
    root->setProperty("complete", state.complete);
    root->setProperty("updatedAt", juce::Time::getCurrentTime().toISO8601(true));

    juce::Array<juce::var> completed;
    for (int i = 0; i < static_cast<int>(state.completed.size()); ++i)
        if (state.completed[static_cast<size_t>(i)])
            completed.add(i);
    root->setProperty("completedSegments", completed);

    const auto parent = state.job.checkpointFile.getParentDirectory();
    if (!parent.createDirectory().wasOk() && !parent.isDirectory())
    {
        error = "Could not create checkpoint directory.";
        return false;
    }
    // Write a complete sidecar first, then replace the previous checkpoint.
    // A failed write must never truncate the last durable resume point.
    const auto temporary = state.job.checkpointFile.getSiblingFile(
        state.job.checkpointFile.getFileName() + ".tmp-"
        + juce::Uuid().toString().removeCharacters("{}-"));
    if (!temporary.replaceWithText(juce::JSON::toString(rootValue, true)))
    {
        error = "Could not write temporary processing checkpoint.";
        return false;
    }
    if (!temporary.replaceFileIn(state.job.checkpointFile))
    {
        temporary.deleteFile();
        error = "Could not atomically replace the previous processing checkpoint.";
        return false;
    }
    return true;
}

bool Boss3ProcessingEngine::submit(const Boss3ProcessingJob& job, juce::String& error)
{
    if (job.jobId.trim().isEmpty() || job.segmentCount <= 0 || job.segmentCount > 100000
        || job.checkpointFile == juce::File() || !job.processSegment)
    {
        error = "A processing job needs an ID, 1–100000 segments, a checkpoint path and a segment processor.";
        return false;
    }
    if (job.checkpointFile.exists())
    {
        error = "A checkpoint already exists for this job. Use resume() to continue it safely.";
        return false;
    }
    if (!start(error))
        return false;

    auto state = std::make_shared<JobState>();
    state->job = job;
    state->completed.assign(static_cast<size_t>(job.segmentCount), false);
    state->maximumConcurrentWorkers = speed.workerCountForTask(speed.maximumWorkers(), job.memoryHeavy);

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (stopping || jobs.contains(job.jobId))
        {
            error = "Worker pool is stopping or this job ID is already registered.";
            return false;
        }
        jobs.set(job.jobId, state);
        for (int i = 0; i < job.segmentCount; ++i)
            queue.push_back({ state, i });
    }
    wake.notify_all();
    return true;
}

bool Boss3ProcessingEngine::resume(const Boss3ProcessingJob& job, juce::String& error)
{
    if (job.jobId.trim().isEmpty() || job.segmentCount <= 0 || job.segmentCount > 100000
        || job.checkpointFile == juce::File() || !job.processSegment)
    {
        error = "A resumable job needs an ID, segment count, checkpoint path and segment processor.";
        return false;
    }

    std::vector<bool> completed;
    if (!loadCheckpoint(job, completed, error))
        return false;
    // start() owns lifecycleMutex and is idempotent while the pool is running.
    // Do not inspect workers here: stop() mutates that vector under lifecycleMutex.
    if (!start(error))
        return false;

    auto state = std::make_shared<JobState>();
    state->job = job;
    state->completed = completed;
    state->maximumConcurrentWorkers = speed.workerCountForTask(speed.maximumWorkers(), job.memoryHeavy);
    for (bool done : completed)
        if (done)
            ++state->completedCount;
    state->complete = state->completedCount == job.segmentCount;

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (stopping || jobs.contains(job.jobId))
        {
            error = "Worker pool is stopping or this job ID is already registered.";
            return false;
        }
        jobs.set(job.jobId, state);
        if (!state->complete)
            for (int i = 0; i < job.segmentCount; ++i)
                if (!completed[static_cast<size_t>(i)])
                    queue.push_back({ state, i });
    }
    wake.notify_all();
    return true;
}

bool Boss3ProcessingEngine::retryFailed(const Boss3ProcessingJob& job, juce::String& error)
{
    if (job.jobId.trim().isEmpty() || job.segmentCount <= 0 || job.segmentCount > 100000
        || job.checkpointFile == juce::File() || !job.processSegment)
    {
        error = "A retry needs an ID, segment count, checkpoint path and segment processor.";
        return false;
    }
    std::vector<bool> checkpointedSegments;
    if (!loadCheckpoint(job, checkpointedSegments, error))
        return false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!jobs.contains(job.jobId))
        {
            error = "Cannot retry an unknown in-memory job; use resume() after process restart.";
            return false;
        }
        const auto state = jobs.getReference(job.jobId);
        std::lock_guard<std::mutex> stateLock(state->stateMutex);
        if (!state->failed || state->activeWorkers != 0
            || state->job.segmentCount != job.segmentCount
            || state->job.checkpointFile.getFullPathName() != job.checkpointFile.getFullPathName())
        {
            error = "Only an idle failed job with the same checkpoint and segment layout can be retried.";
            return false;
        }
        queue.erase(std::remove_if(queue.begin(), queue.end(),
            [&state](const SegmentTask& task) { return task.state == state; }), queue.end());
        jobs.remove(job.jobId);
    }
    return resume(job, error);
}

Boss3ProcessingStatus Boss3ProcessingEngine::status(const juce::String& jobId) const
{
    std::shared_ptr<JobState> state;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!jobs.contains(jobId))
        {
            Boss3ProcessingStatus missing;
            missing.jobId = jobId;
            missing.lastError = "Unknown job ID.";
            return missing;
        }
        state = jobs.getReference(jobId);
    }

    std::lock_guard<std::mutex> lock(state->stateMutex);
    Boss3ProcessingStatus result;
    result.jobId = jobId;
    result.totalSegments = state->job.segmentCount;
    result.completedSegments = state->completedCount;
    result.failedSegments = state->failedCount;
    result.complete = state->complete;
    result.lastError = state->lastError;
    return result;
}

void Boss3ProcessingEngine::workerLoop()
{
    for (;;)
    {
        SegmentTask task;
        {
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait(lock, [this]
            {
                if (stopping && queue.empty())
                    return true;
                return std::any_of(queue.begin(), queue.end(), [](const SegmentTask& candidate)
                {
                    std::lock_guard<std::mutex> stateLock(candidate.state->stateMutex);
                    return candidate.state->failed
                        || candidate.state->completed[static_cast<size_t>(candidate.index)]
                        || candidate.state->activeWorkers < candidate.state->maximumConcurrentWorkers;
                });
            });

            if (stopping && queue.empty())
                return;

            const auto eligible = std::find_if(queue.begin(), queue.end(), [](const SegmentTask& candidate)
            {
                std::lock_guard<std::mutex> stateLock(candidate.state->stateMutex);
                return candidate.state->failed
                    || candidate.state->completed[static_cast<size_t>(candidate.index)]
                    || candidate.state->activeWorkers < candidate.state->maximumConcurrentWorkers;
            });
            if (eligible == queue.end())
                continue;

            task = *eligible;
            queue.erase(eligible);
        }

        auto& state = *task.state;
        {
            std::lock_guard<std::mutex> lock(state.stateMutex);
            if (state.failed || state.completed[static_cast<size_t>(task.index)])
                continue;
            ++state.activeWorkers;
        }

        juce::String error;
        bool ok = false;
        try
        {
            ok = state.job.processSegment(task.index, error);
        }
        catch (const std::exception& exception)
        {
            error = "Segment processor threw an exception: " + juce::String(exception.what());
        }
        catch (...)
        {
            error = "Segment processor threw an unknown exception.";
        }

        {
            std::lock_guard<std::mutex> lock(state.stateMutex);
            --state.activeWorkers;
            if (ok)
            {
                state.completed[static_cast<size_t>(task.index)] = true;
                ++state.completedCount;
                state.complete = state.completedCount == state.job.segmentCount
                    && !state.failed && !state.checkpointPersistenceFailed;
            }
            else
            {
                ++state.failedCount;
                state.failed = true;
                state.lastError = error.isNotEmpty() ? error
                    : "Segment processor failed without a diagnostic.";
            }

            // Once checkpoint persistence fails, a later worker must not
            // recreate the directory and accidentally turn an undurable job
            // into a reported success. The last known durable checkpoint is
            // the only safe resume point.
            if (!state.checkpointPersistenceFailed)
            {
                juce::String checkpointError;
                if (!saveCheckpoint(state, checkpointError))
                {
                    state.complete = false;
                    state.failed = true;
                    state.checkpointPersistenceFailed = true;
                    state.lastError = checkpointError;
                }
            }
        }
        wake.notify_all();
    }
}
}
