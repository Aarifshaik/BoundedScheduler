#pragma once
#include "Task.h"
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <string>
#include <deque>

/**
 * Observable, Bounded, Multithreaded Task Scheduler (C++)
 * 
 * SYSTEM CONSTRAINTS:
 * 1. Bounded task queue (backpressure)
 * 2. Explicit lifecycle state machine
 * 3. Deterministic shutdown guarantees
 * 4. Scheduler-level invariants
 * 
 * SCHEDULER INVARIANTS (always maintained):
 * - tasksCompleted ≤ tasksSubmitted
 * - queueSize ≤ maxQueueSize
 * - No worker executes tasks after shutdown begins (except Draining mode)
 * - All threads are joined before destruction
 * - State transitions follow: Initialized → Running → Draining → ShuttingDown → Stopped
 */
class ThreadPoolScheduler {
public:
    enum class State { 
        Initialized,    // Scheduler created, not started
        Running,        // Accepting tasks, executing normally
        Draining,       // No new tasks accepted, finishing queued tasks
        ShuttingDown,   // Workers exiting, queue may be discarded
        Stopped         // All threads joined, zero active workers
    };

    enum class ShutdownMode {
        Graceful,       // Finish all queued tasks before shutdown
        Immediate       // Stop accepting tasks, discard queue
    };

    /**
     * Construct scheduler with bounded queue
     * @param numThreads Number of worker threads
     * @param maxQueueSize Maximum queue capacity (0 = unbounded, NOT recommended)
     */
    ThreadPoolScheduler(size_t numThreads, size_t maxQueueSize = 100);

    ~ThreadPoolScheduler();

    // Lifecycle management
    void start();
    bool submit(const Task& task);  // Returns false if queue is full or not Running
    void shutdown(ShutdownMode mode = ShutdownMode::Graceful);

    // Basic metrics
    size_t totalTasksSubmitted() const;
    size_t totalTasksCompleted() const;
    size_t queueSize() const;
    size_t activeWorkerCount() const;
    State getState() const;
    size_t getMaxQueueSize() const;

    // Advanced observability metrics
    size_t peakQueueDepth() const;
    size_t rejectedSubmissions() const;
    std::chrono::milliseconds getUptime() const;
    double getAverageWaitTimeMs() const;  // Average time tasks wait in queue

    // Metrics structure for UI/API
    struct Metrics {
        size_t tasksSubmitted;
        size_t tasksCompleted;
        size_t queueSize;
        size_t peakQueueDepth;
        size_t rejectedSubmissions;
        size_t activeWorkers;
        size_t maxQueueSize;
        State state;
        std::chrono::milliseconds uptime;
        double averageWaitTimeMs;
    };
    Metrics getMetrics() const;

    // Worker status for visualization
    struct WorkerStatus {
        size_t workerId;
        std::string status;  // "idle", "executing", "shutting_down"
        std::string currentTaskName;
        std::string taskCategory;
        std::chrono::milliseconds taskStartTime;
        size_t tasksCompleted;
    };
    std::vector<WorkerStatus> getWorkerStatuses() const;

    // Queue contents for visualization
    struct QueueItem {
        std::string taskName;
        std::string category;
        std::chrono::milliseconds queuedAt;
    };
    std::vector<QueueItem> getQueueContents() const;

    // Activity log for visualization
    struct ActivityLogEntry {
        std::chrono::milliseconds timestamp;
        std::string message;
    };
    std::vector<ActivityLogEntry> getActivityLog(size_t maxEntries = 100) const;

private:
    void workerLoop(size_t workerId);
    void setState(State s);
    void updatePeakQueueDepth(size_t currentSize);
    void recordTaskWaitTime(std::chrono::steady_clock::time_point created);
    void logActivity(const std::string& message);

    // Configuration
    size_t maxQueueSize_;
    size_t numThreads_;

    // Thread management
    std::vector<std::thread> workers;
    std::queue<Task> taskQueue;
    
    // Worker status tracking
    mutable std::mutex workerStatusMtx;
    std::vector<WorkerStatus> workerStatuses_;  // Indexed by worker ID
    
    // Activity logging
    mutable std::mutex activityLogMtx;
    std::deque<ActivityLogEntry> activityLog_;  // Circular buffer for recent activities
    static constexpr size_t MAX_ACTIVITY_LOG_SIZE = 500;
    
    // Synchronization
    mutable std::mutex mtx;
    std::condition_variable cv;
    std::condition_variable queueNotFullCv;  // For bounded queue backpressure
    
    // State management
    std::atomic<State> state_;
    ShutdownMode shutdownMode_;
    
    // Metrics (atomic for lock-free reads)
    std::atomic<size_t> tasksSubmitted;
    std::atomic<size_t> tasksCompleted;
    std::atomic<size_t> peakQueueDepth_;
    std::atomic<size_t> rejectedSubmissions_;
    
    // Timing metrics
    std::chrono::steady_clock::time_point startTime_;
    mutable std::mutex metricsMtx;  // For average wait time calculation
    double totalWaitTimeMs_;
    size_t waitTimeSampleCount_;
};
