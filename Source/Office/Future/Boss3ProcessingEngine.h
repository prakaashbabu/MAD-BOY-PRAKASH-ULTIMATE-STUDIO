#pragma once
#include "Boss3Core.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace mbp::office {
struct Boss3ProcessingJob {
    juce::String jobId;
    int segmentCount = 0;
    bool memoryHeavy = false;
    juce::File checkpointFile;
    // Called on a worker thread. The callback must be safe for concurrent calls.
    std::function<bool(int segmentIndex, juce::String& error)> processSegment;
};
struct Boss3ProcessingStatus {
    juce::String jobId;
    int totalSegments = 0;
    int completedSegments = 0;
    int failedSegments = 0;
    bool complete = false;
    juce::String lastError;
};

/** Bounded BOSS-3 worker pool with durable per-segment checkpoints. */
class Boss3ProcessingEngine {
public:
    explicit Boss3ProcessingEngine(Boss3SpeedController& speed);
    ~Boss3ProcessingEngine();
    Boss3ProcessingEngine(const Boss3ProcessingEngine&) = delete;
    Boss3ProcessingEngine& operator=(const Boss3ProcessingEngine&) = delete;

    bool start(juce::String& error);
    void stop();
    bool submit(const Boss3ProcessingJob& job, juce::String& error);
    bool resume(const Boss3ProcessingJob& job, juce::String& error);
    // Re-queues only unfinished segments of an idle failed job from its durable checkpoint.
    bool retryFailed(const Boss3ProcessingJob& job, juce::String& error);
    Boss3ProcessingStatus status(const juce::String& jobId) const;
    int workerCount() const noexcept;

private:
    struct JobState;
    struct SegmentTask { std::shared_ptr<JobState> state; int index = 0; };
    bool loadCheckpoint(const Boss3ProcessingJob& job, std::vector<bool>& completed,
                        juce::String& error) const;
    bool saveCheckpoint(const JobState& state, juce::String& error) const;
    void workerLoop();

    Boss3SpeedController& speed;
    mutable std::mutex lifecycleMutex;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::deque<SegmentTask> queue;
    std::vector<std::thread> workers;
    mutable juce::HashMap<juce::String, std::shared_ptr<JobState>> jobs;
    bool stopping = false;
};
}
