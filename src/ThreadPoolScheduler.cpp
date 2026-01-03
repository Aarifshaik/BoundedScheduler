#include "ThreadPoolScheduler.h"
#include <iostream>
#include <algorithm>

ThreadPoolScheduler::ThreadPoolScheduler(size_t numThreads, size_t maxQueueSize)
    : maxQueueSize_(maxQueueSize == 0 ? SIZE_MAX : maxQueueSize),
      numThreads_(numThreads),
      state_(State::Initialized),
      shutdownMode_(ShutdownMode::Graceful),
      tasksSubmitted(0),
      tasksCompleted(0),
      peakQueueDepth_(0),
      rejectedSubmissions_(0),
      startTime_(std::chrono::steady_clock::now()),
      totalWaitTimeMs_(0.0),
      waitTimeSampleCount_(0) {
    workers.reserve(numThreads);
    
    // Initialize worker statuses
    workerStatuses_.resize(numThreads);
    for (size_t i = 0; i < numThreads; ++i) {
        workerStatuses_[i].workerId = i;
        workerStatuses_[i].status = "initialized";
        workerStatuses_[i].currentTaskName = "";
        workerStatuses_[i].taskCategory = "";
        workerStatuses_[i].taskStartTime = std::chrono::milliseconds(0);
        workerStatuses_[i].tasksCompleted = 0;
    }
    
    // INVARIANT: Scheduler starts in Initialized state
    logActivity("Scheduler created with " + std::to_string(numThreads) + " threads, max queue: " + std::to_string(maxQueueSize_));
}

ThreadPoolScheduler::~ThreadPoolScheduler() {
    // INVARIANT: All threads must be joined before destruction
    if (state_.load() != State::Stopped) {
        shutdown(ShutdownMode::Graceful);
    }
}

void ThreadPoolScheduler::start() {
    std::lock_guard<std::mutex> lock(mtx);
    
    // State transition: Initialized → Running
    State current = state_.load();
    if (current != State::Initialized) {
        return;  // Illegal transition
    }
    
    setState(State::Running);
    startTime_ = std::chrono::steady_clock::now();
    
    for (size_t i = 0; i < numThreads_; ++i) {
        // Update worker status
        {
            std::lock_guard<std::mutex> lock(workerStatusMtx);
            workerStatuses_[i].status = "idle";
        }
        workers.emplace_back([this, i]() { this->workerLoop(i); });
    }
    logActivity("Scheduler started - " + std::to_string(numThreads_) + " worker threads activated");
}

bool ThreadPoolScheduler::submit(const Task& task) {
    std::unique_lock<std::mutex> lock(mtx);
    
    // INVARIANT: Tasks can only be submitted in Running state
    State current = state_.load();
    if (current != State::Running) {
        rejectedSubmissions_.fetch_add(1);
        logActivity("Task '" + task.name + "' rejected - scheduler not in Running state");
        return false;
    }
    
    // Bounded queue: Check if queue is full (backpressure)
    while (taskQueue.size() >= maxQueueSize_) {
        // Queue is full - apply backpressure
        // In blocking mode, wait for space (optional: could return false immediately)
        queueNotFullCv.wait(lock);
        
        // Re-check state after wakeup (may have been shutdown)
        if (state_.load() != State::Running) {
            rejectedSubmissions_.fetch_add(1);
            logActivity("Task '" + task.name + "' rejected - scheduler shutdown during backpressure wait");
            return false;
        }
    }
    
    // INVARIANT: queueSize ≤ maxQueueSize (enforced above)
    taskQueue.push(task);
    updatePeakQueueDepth(taskQueue.size());
    tasksSubmitted.fetch_add(1);
    
    logActivity("Task '" + task.name + "' (" + task.category + ") submitted - queue size: " + std::to_string(taskQueue.size()));
    
    cv.notify_one();  // Wake one worker
    return true;
}

void ThreadPoolScheduler::shutdown(ShutdownMode mode) {
    {
        std::lock_guard<std::mutex> lock(mtx);
        
        State current = state_.load();
        if (current == State::ShuttingDown || current == State::Stopped) {
            return;  // Already shutting down
        }
        
        shutdownMode_ = mode;
        
        if (mode == ShutdownMode::Graceful) {
            // State transition: Running → Draining
            setState(State::Draining);
            logActivity("Graceful shutdown initiated - finishing queued tasks");
            // Continue processing queued tasks
        } else {
            // State transition: Running → ShuttingDown (Immediate)
            setState(State::ShuttingDown);
            logActivity("Immediate shutdown initiated - discarding " + std::to_string(taskQueue.size()) + " queued tasks");
            // Discard queue
            while (!taskQueue.empty()) {
                taskQueue.pop();
            }
        }
    }
    
    // Wake all workers and waiters
    cv.notify_all();
    queueNotFullCv.notify_all();
    
    // Wait for all workers to finish
    for (auto& t : workers) {
        if (t.joinable()) {
            t.join();
        }
    }
    
    // State transition: Draining/ShuttingDown → Stopped
    setState(State::Stopped);
    
    // INVARIANT: All threads are joined, zero active workers
}

void ThreadPoolScheduler::workerLoop(size_t workerId) {
    while (true) {
        Task task = {"", []{}, ""};
        bool hasTask = false;
        
        {
            std::unique_lock<std::mutex> lock(mtx);
            
            // Update worker status to idle
            {
                std::lock_guard<std::mutex> statusLock(workerStatusMtx);
                if (workerId < workerStatuses_.size()) {
                    workerStatuses_[workerId].status = "idle";
                    workerStatuses_[workerId].currentTaskName = "";
                    workerStatuses_[workerId].taskCategory = "";
                }
            }
            
            // Wait for tasks or shutdown signal
            cv.wait(lock, [this] {
                State s = state_.load();
                return !taskQueue.empty() || 
                       s == State::ShuttingDown ||
                       (s == State::Draining && taskQueue.empty());
            });
            
            State current = state_.load();
            
            // Check shutdown conditions
            if (current == State::ShuttingDown) {
                // Immediate shutdown: exit immediately
                {
                    std::lock_guard<std::mutex> statusLock(workerStatusMtx);
                    if (workerId < workerStatuses_.size()) {
                        workerStatuses_[workerId].status = "shutting_down";
                    }
                }
                break;
            }
            
            if (current == State::Draining && taskQueue.empty()) {
                // Graceful shutdown: queue is empty, exit
                {
                    std::lock_guard<std::mutex> statusLock(workerStatusMtx);
                    if (workerId < workerStatuses_.size()) {
                        workerStatuses_[workerId].status = "shutting_down";
                    }
                }
                break;
            }
            
            // INVARIANT: No worker executes tasks after shutdown begins (except Draining mode)
            if (!taskQueue.empty() && 
                (current == State::Running || current == State::Draining)) {
                task = taskQueue.front();
                taskQueue.pop();
                hasTask = true;
                
                // Update metrics and notify queue space available
                updatePeakQueueDepth(taskQueue.size());
                queueNotFullCv.notify_one();
            }
        }
        
        if (hasTask) {
            // Update worker status to executing
            auto taskStartTime = std::chrono::steady_clock::now();
            {
                std::lock_guard<std::mutex> statusLock(workerStatusMtx);
                if (workerId < workerStatuses_.size()) {
                    workerStatuses_[workerId].status = "executing";
                    workerStatuses_[workerId].currentTaskName = task.name;
                    workerStatuses_[workerId].taskCategory = task.category;
                    workerStatuses_[workerId].taskStartTime = std::chrono::duration_cast<std::chrono::milliseconds>(
                        taskStartTime.time_since_epoch());
                }
            }
            
            logActivity("Worker " + std::to_string(workerId) + " started executing '" + task.name + "'");
            
            // Record wait time
            recordTaskWaitTime(task.created_at);
            
            // Execute task
            try {
                task.func();
            } catch (const std::exception& e) {
                std::cerr << "Task exception: " << e.what() << std::endl;
                logActivity("Worker " + std::to_string(workerId) + " task '" + task.name + "' threw exception: " + e.what());
            } catch (...) {
                std::cerr << "Unknown task exception" << std::endl;
                logActivity("Worker " + std::to_string(workerId) + " task '" + task.name + "' threw unknown exception");
            }
            
            // Update worker status
            {
                std::lock_guard<std::mutex> statusLock(workerStatusMtx);
                if (workerId < workerStatuses_.size()) {
                    workerStatuses_[workerId].tasksCompleted++;
                }
            }
            
            logActivity("Worker " + std::to_string(workerId) + " completed '" + task.name + "'");
            
            // INVARIANT: tasksCompleted ≤ tasksSubmitted (always true)
            tasksCompleted.fetch_add(1);
        }
    }
}

void ThreadPoolScheduler::setState(State s) {
    state_.store(s);
}

void ThreadPoolScheduler::updatePeakQueueDepth(size_t currentSize) {
    size_t currentPeak = peakQueueDepth_.load();
    while (currentSize > currentPeak) {
        if (peakQueueDepth_.compare_exchange_weak(currentPeak, currentSize)) {
            break;
        }
        currentPeak = peakQueueDepth_.load();
    }
}

void ThreadPoolScheduler::recordTaskWaitTime(std::chrono::steady_clock::time_point created) {
    auto now = std::chrono::steady_clock::now();
    auto waitTime = std::chrono::duration_cast<std::chrono::microseconds>(now - created);
    double waitTimeMs = waitTime.count() / 1000.0;
    
    std::lock_guard<std::mutex> lock(metricsMtx);
    totalWaitTimeMs_ += waitTimeMs;
    waitTimeSampleCount_++;
}

// Basic metrics
size_t ThreadPoolScheduler::totalTasksSubmitted() const {
    return tasksSubmitted.load();
}

size_t ThreadPoolScheduler::totalTasksCompleted() const {
    return tasksCompleted.load();
}

size_t ThreadPoolScheduler::queueSize() const {
    std::lock_guard<std::mutex> lock(mtx);
    return taskQueue.size();
}

size_t ThreadPoolScheduler::activeWorkerCount() const {
    return workers.size();
}

ThreadPoolScheduler::State ThreadPoolScheduler::getState() const {
    return state_.load();
}

size_t ThreadPoolScheduler::getMaxQueueSize() const {
    return maxQueueSize_;
}

// Advanced metrics
size_t ThreadPoolScheduler::peakQueueDepth() const {
    return peakQueueDepth_.load();
}

size_t ThreadPoolScheduler::rejectedSubmissions() const {
    return rejectedSubmissions_.load();
}

std::chrono::milliseconds ThreadPoolScheduler::getUptime() const {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime_);
}

double ThreadPoolScheduler::getAverageWaitTimeMs() const {
    std::lock_guard<std::mutex> lock(metricsMtx);
    if (waitTimeSampleCount_ == 0) return 0.0;
    return totalWaitTimeMs_ / waitTimeSampleCount_;
}

ThreadPoolScheduler::Metrics ThreadPoolScheduler::getMetrics() const {
    Metrics m;
    m.tasksSubmitted = tasksSubmitted.load();
    m.tasksCompleted = tasksCompleted.load();
    m.queueSize = queueSize();
    m.peakQueueDepth = peakQueueDepth_.load();
    m.rejectedSubmissions = rejectedSubmissions_.load();
    m.activeWorkers = activeWorkerCount();
    m.maxQueueSize = maxQueueSize_;
    m.state = state_.load();
    m.uptime = getUptime();
    m.averageWaitTimeMs = getAverageWaitTimeMs();
    return m;
}

void ThreadPoolScheduler::logActivity(const std::string& message) {
    auto now = std::chrono::steady_clock::now();
    auto uptime = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime_);
    
    ActivityLogEntry entry;
    entry.timestamp = uptime;
    entry.message = message;
    
    std::lock_guard<std::mutex> lock(activityLogMtx);
    activityLog_.push_back(entry);
    
    // Keep log size bounded
    if (activityLog_.size() > MAX_ACTIVITY_LOG_SIZE) {
        activityLog_.pop_front();
    }
}

std::vector<ThreadPoolScheduler::WorkerStatus> ThreadPoolScheduler::getWorkerStatuses() const {
    std::lock_guard<std::mutex> lock(workerStatusMtx);
    return workerStatuses_;
}

std::vector<ThreadPoolScheduler::QueueItem> ThreadPoolScheduler::getQueueContents() const {
    std::lock_guard<std::mutex> lock(mtx);
    
    std::vector<QueueItem> items;
    items.reserve(taskQueue.size());
    
    auto now = std::chrono::steady_clock::now();
    
    // std::queue doesn't support iteration, so we need to copy and pop
    // Create a copy of the queue to iterate through
    std::queue<Task> queueCopy = taskQueue;
    
    while (!queueCopy.empty()) {
        const Task& task = queueCopy.front();
        QueueItem item;
        item.taskName = task.name;
        item.category = task.category;
        auto queuedDuration = std::chrono::duration_cast<std::chrono::milliseconds>(now - task.created_at);
        item.queuedAt = std::chrono::duration_cast<std::chrono::milliseconds>(queuedDuration);
        items.push_back(item);
        queueCopy.pop();
    }
    
    return items;
}

std::vector<ThreadPoolScheduler::ActivityLogEntry> ThreadPoolScheduler::getActivityLog(size_t maxEntries) const {
    std::lock_guard<std::mutex> lock(activityLogMtx);
    
    std::vector<ActivityLogEntry> result;
    size_t startIdx = activityLog_.size() > maxEntries ? activityLog_.size() - maxEntries : 0;
    
    for (size_t i = startIdx; i < activityLog_.size(); ++i) {
        result.push_back(activityLog_[i]);
    }
    
    return result;
}
