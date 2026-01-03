# Observable, Bounded, Multithreaded Task Scheduler (C++)

A production-quality task scheduler demonstrating systems programming principles with real-time observability and visualization.

## 🎯 Project Highlights

- **Bounded Task Queue**: Prevents unbounded memory growth with explicit backpressure
- **Explicit State Machine**: Clear lifecycle management (Initialized → Running → Draining → ShuttingDown → Stopped)
- **Deterministic Shutdown**: Graceful and Immediate shutdown modes
- **Scheduler Invariants**: Documented and enforced correctness properties
- **Advanced Observability**: Real-time metrics including peak queue depth, average wait time, uptime
- **Interactive Web UI**: Real-time dashboard with worker visualization, queue monitoring, and activity logging
- **Worker Thread Visualization**: Live view of each worker thread's status and current task
- **Queue Visualization**: Diagrammatic representation of queued tasks
- **Activity Logging**: Real-time event logging with timestamps

## 🚀 Quick Start

### Build

```bash
make
```

### Run with Web UI (Recommended)

```bash
./scheduler ui
# or with custom options
./scheduler ui --threads 4 --queue 100 --port 8080
```

Then open http://localhost:8080 in your browser.

### Run Demo Mode

```bash
./scheduler demo
# or with custom options
./scheduler demo --threads 4 --queue 100
```

## 📋 Features

### Core Features

1. **Bounded Task Queue**
   - Configurable maximum queue size
   - Blocking backpressure when queue is full (prevents task loss)
   - Prevents unbounded memory growth
   - Thread-safe queue operations with mutex and condition variables

2. **Explicit State Machine**
   - `Initialized`: Scheduler created, not started
   - `Running`: Accepting tasks, executing normally
   - `Draining`: No new tasks, finishing queued tasks (graceful shutdown)
   - `ShuttingDown`: Workers exiting, queue may be discarded
   - `Stopped`: All threads joined, zero active workers
   - Thread-safe state transitions with atomic operations

3. **Shutdown Modes**
   - **Graceful**: Finish all queued tasks before shutdown
   - **Immediate**: Stop accepting tasks, discard queue immediately
   - Deterministic behavior guarantees

4. **Observability Metrics**
   - Tasks submitted/completed
   - Queue size (current and peak)
   - Rejected submissions
   - Active workers
   - Average wait time (time tasks spend in queue)
   - Scheduler uptime
   - Worker-specific metrics (tasks completed per worker)

5. **Worker Thread Tracking**
   - Real-time status for each worker thread (idle, executing, shutting_down)
   - Current task information (name, category)
   - Per-worker task completion count
   - Visual representation in web UI

6. **Queue Contents Tracking**
   - Real-time view of all queued tasks
   - Task names and categories
   - Time spent in queue for each task
   - Visual queue representation

7. **Activity Logging**
   - Comprehensive event logging
   - Task submissions, completions, rejections
   - Worker thread activities
   - Shutdown events
   - Timestamps for all events
   - Bounded log size (circular buffer)

8. **Web UI Dashboard**
   - Real-time metrics updates (500ms polling)
   - Worker thread visualization cards
   - Queue visualization with individual task items
   - Activity log with terminal-style interface
   - Queue utilization bar
   - Invariant status monitoring
   - Submit button state management (disabled when queue full)

### Scheduler Invariants

The scheduler maintains these invariants at all times:

1. `tasksCompleted ≤ tasksSubmitted`
2. `queueSize ≤ maxQueueSize`
3. No worker executes tasks after shutdown begins (except Draining mode)
4. All threads are joined before destruction
5. State transitions follow: Initialized → Running → Draining → ShuttingDown → Stopped

## 🏗️ Architecture

```
ThreadPoolScheduler
├── Bounded Task Queue (FIFO)
│   ├── Maximum capacity enforcement
│   ├── Backpressure mechanism (condition variables)
│   └── Thread-safe operations
├── Worker Thread Pool
│   ├── Configurable thread count
│   ├── Long-lived worker threads
│   ├── Task execution with error handling
│   └── Per-worker status tracking
├── State Machine
│   ├── Explicit state transitions
│   ├── Atomic state management
│   └── State validation
├── Metrics Collection
│   ├── Atomic counters for performance
│   ├── Timing measurements
│   └── Thread-safe metric access
└── Synchronization Primitives
    ├── Mutex for queue access
    ├── Condition variables for coordination
    └── Atomic operations for metrics

SchedulerUIServer (optional)
├── HTTP Server (cross-platform sockets)
├── REST API Endpoints
│   ├── GET /api/metrics - Current metrics
│   ├── GET /api/workers - Worker thread statuses
│   ├── GET /api/queue - Queue contents
│   ├── GET /api/activity - Activity log
│   ├── POST /api/submit - Submit tasks
│   ├── POST /api/shutdown - Graceful shutdown
│   └── POST /api/shutdown/immediate - Immediate shutdown
└── Web UI (HTML/CSS/JavaScript)
    ├── Real-time dashboard
    ├── Worker visualization
    ├── Queue visualization
    └── Activity log viewer
```

## 📖 Usage Examples

### Basic Usage

```cpp
#include "src/ThreadPoolScheduler.h"

// Create scheduler with 4 threads and queue size 100
ThreadPoolScheduler scheduler(4, 100);

// Start the scheduler
scheduler.start();

// Submit tasks
for (int i = 0; i < 10; ++i) {
    scheduler.submit(Task("Task-" + std::to_string(i), [i] {
        // Task work here
        std::cout << "Executing task " << i << std::endl;
    }, "CPU-bound"));
}

// Get metrics
auto metrics = scheduler.getMetrics();
std::cout << "Tasks completed: " << metrics.tasksCompleted << std::endl;

// Get worker statuses
auto workers = scheduler.getWorkerStatuses();
for (const auto& worker : workers) {
    std::cout << "Worker " << worker.workerId 
              << " status: " << worker.status << std::endl;
}

// Shutdown gracefully
scheduler.shutdown(ThreadPoolScheduler::ShutdownMode::Graceful);
```

### Backpressure Example

```cpp
ThreadPoolScheduler scheduler(4, 10);  // Small queue size
scheduler.start();

// Submit many tasks - will block when queue is full
for (int i = 0; i < 100; ++i) {
    scheduler.submit(Task("Task-" + std::to_string(i), [] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }, "Test"));
    // submit() blocks if queue is full, waiting for space
    // This ensures no tasks are lost
}
```

### Accessing Queue Contents

```cpp
// Get current queue contents
auto queueItems = scheduler.getQueueContents();
for (const auto& item : queueItems) {
    std::cout << "Queued: " << item.taskName 
              << " (category: " << item.category 
              << ", queued for: " << item.queuedAt.count() << "ms)" << std::endl;
}
```

### Activity Log Access

```cpp
// Get recent activity log entries
auto activities = scheduler.getActivityLog(50);  // Last 50 entries
for (const auto& entry : activities) {
    std::cout << "[" << entry.timestamp.count() << "ms] " 
              << entry.message << std::endl;
}
```

## 🔧 Build Instructions

### Windows

#### Using Visual Studio / MSVC

```powershell
# Compile manually
cl /EHsc /std:c++17 /I./src /Fe:scheduler.exe main.cpp src\ThreadPoolScheduler.cpp src\SchedulerUIServer.cpp ws2_32.lib

# Or using MinGW (if installed)
g++ -std=c++17 -Wall -pthread -I./src -o scheduler.exe main.cpp src/ThreadPoolScheduler.cpp src/SchedulerUIServer.cpp -lws2_32
```

#### Using MinGW-w64 or MSYS2

```bash
# If make is available
make

# Or manually
g++ -std=c++17 -Wall -pthread -I./src -o scheduler.exe main.cpp src/ThreadPoolScheduler.cpp src/SchedulerUIServer.cpp -lws2_32
```

#### Using WSL (Windows Subsystem for Linux)

```bash
# In WSL terminal
make

# Or manually
g++ -std=c++17 -Wall -pthread -I./src -o scheduler main.cpp src/ThreadPoolScheduler.cpp src/SchedulerUIServer.cpp
```

### Linux / macOS

```bash
# Using make
make

# Or manually
g++ -std=c++17 -Wall -pthread -I./src -o scheduler main.cpp src/ThreadPoolScheduler.cpp src/SchedulerUIServer.cpp
```

### Requirements

- C++17 compatible compiler (g++, clang++, or MSVC)
- pthread library (Linux/macOS - usually included)
- WinSock2 library (Windows - linked with `-lws2_32` or `ws2_32.lib`)

### Command Line Options

```
Usage: scheduler [mode] [options]

Modes:
  ui           - Start with web UI (default)
  demo         - Run demo mode without UI

Options:
  --threads N  - Number of worker threads (default: 4)
  --queue N    - Max queue size (default: 100)
  --port N     - UI server port (default: 8080)

Examples:
  ./scheduler ui --threads 8 --queue 200 --port 9090
  ./scheduler demo --threads 4 --queue 50
```

## 🎨 Web UI Features

The web UI provides comprehensive real-time monitoring:

### Dashboard Components

1. **Metrics Cards**
   - State, tasks submitted/completed, queue size
   - Peak queue depth, active workers, rejected submissions
   - Average wait time, uptime

2. **Worker Thread Visualization**
   - Individual cards for each worker thread
   - Status indicators (idle, executing, shutting_down)
   - Current task information (name, category)
   - Tasks completed per worker
   - Color-coded status with animations

3. **Queue Visualization**
   - Progress bar showing queue utilization percentage
   - Individual task items showing task names and categories
   - Real-time updates as tasks are added/removed
   - Empty state indication

4. **Activity Log**
   - Terminal-style dark theme interface
   - Chronological event log with timestamps
   - Auto-scrolling to latest events
   - Shows task submissions, worker activities, shutdown events

5. **Invariant Monitoring**
   - Real-time status of all scheduler invariants
   - Visual indicators (green/red) for invariant compliance

6. **Controls**
   - Submit buttons (disabled when queue is full or scheduler not running)
   - Shutdown controls (graceful and immediate)
   - Real-time state management

### API Endpoints

- `GET /api/metrics` - Get current scheduler metrics
- `GET /api/workers` - Get worker thread statuses
- `GET /api/queue` - Get queue contents
- `GET /api/activity` - Get activity log entries
- `POST /api/submit` - Submit tasks (body: `{"count": N}`)
- `POST /api/shutdown` - Initiate graceful shutdown
- `POST /api/shutdown/immediate` - Initiate immediate shutdown

## 🧪 Testing

The scheduler includes a demo mode that tests various scenarios:

- Normal operation with multiple concurrent tasks
- Backpressure when queue is full
- Graceful shutdown
- Immediate shutdown
- Metrics collection
- Worker status tracking

Run the demo:
```bash
./scheduler demo
```

## 🎓 Design Decisions and Rationale

### Why Bounded Queue?

**Problem**: Unbounded queues hide overload problems and can cause memory exhaustion.

**Solution**: Bounded queue with blocking backpressure forces the system to handle pressure explicitly.

> "Unbounded queues hide overload problems. A bounded queue forces the system to handle pressure explicitly."

### Why Explicit State Machine?

**Problem**: Concurrency bugs often come from unclear lifecycle transitions.

**Solution**: Explicit state machine with documented transitions prevents illegal operations and makes behavior provable.

> "Concurrency bugs often come from unclear lifecycle transitions. I made state transitions explicit."

### Why Two Shutdown Modes?

**Problem**: Different scenarios require different shutdown behaviors.

**Solution**: 
- **Graceful**: Finish all work (production systems)
- **Immediate**: Fast shutdown (emergency, testing)

This shows trade-off awareness and understanding of real-world requirements.

### Why Blocking Backpressure?

**Problem**: What happens when queue is full?

**Alternatives**:
1. Block (current): Ensures no task loss under normal conditions
2. Reject immediately: Fast failure, requires retry logic

**Choice**: Blocking - simpler semantics, no task loss, automatic flow control.

### Why Comprehensive Observability?

**Rationale**: Production systems require visibility into behavior. Metrics, worker tracking, queue visualization, and activity logging enable:
- Performance monitoring
- Debugging concurrency issues
- Understanding system behavior under load
- Verifying correctness properties

## 🚫 Non-Goals (Intentional Limitations)

The scheduler intentionally excludes certain features for clarity, correctness, and scope management:

### 1. Task Prioritization

**Why not?** Priority scheduling interacts poorly with bounded queues and fairness. FIFO scheduling maintains deterministic behavior and avoids starvation concerns.

> "I intentionally kept FIFO scheduling to focus on correctness and synchronization. Priority scheduling is a natural extension but adds fairness and starvation concerns."

### 2. Task Cancellation

**Why not?** Unsafe without cooperative task design. Cancellation could violate invariants and cause resource leaks.

> "Task cancellation requires cooperative design from tasks themselves. I avoided it to prevent unsafe forced termination and undefined behavior."

### 3. Real-Time Guarantees

**Why not?** User-space scheduling cannot guarantee deadlines without OS support. This scheduler is best-effort.

> "This scheduler is best-effort, not real-time. Real-time scheduling requires OS-level support and stricter constraints."

### 4. Cross-Process Scheduling

**Why not?** This scheduler enforces in-process invariants. IPC would require a fundamentally different design.

> "This scheduler operates within a single process. Cross-process scheduling introduces IPC and isolation concerns that deserve a separate design."

### 5. Lock-Free Data Structures

**Why not?** Correctness and clarity prioritized over micro-optimizations. Mutex-based synchronization is sufficient and easier to reason about.

> "I chose mutex-based synchronization for clarity and correctness. Lock-free structures are powerful but require careful memory ordering guarantees and extensive testing."

These limitations are acknowledged design decisions, not oversights. This demonstrates professional engineering judgment.

## 📊 Project Structure

```
project1/
├── src/
│   ├── ThreadPoolScheduler.h      - Scheduler header
│   ├── ThreadPoolScheduler.cpp    - Scheduler implementation
│   ├── SchedulerUIServer.h        - Web UI server header
│   ├── SchedulerUIServer.cpp      - Web UI server implementation
│   └── Task.h                     - Task structure definition
├── main.cpp                        - Entry point (UI and demo modes)
├── Makefile                        - Build configuration
└── README.md                       - This file
```

## 📊 Code Statistics

- **Total Lines of Code**: ~900-1000 lines (core scheduler + UI)
- **Header Files**: 3 (ThreadPoolScheduler.h, SchedulerUIServer.h, Task.h)
- **Implementation Files**: 3 (ThreadPoolScheduler.cpp, SchedulerUIServer.cpp, main.cpp)
- **Language**: C++17
- **Key Technologies**: Standard Library (threads, mutex, condition_variable, atomic), Sockets (WinSock2/POSIX)

## ✨ Key Strengths

1. **Systems Thinking**: Bounded resources, backpressure, invariants
2. **Correctness Focus**: Explicit state machine, deterministic behavior
3. **Observability**: Comprehensive metrics, real-time monitoring, visualization
4. **Real-World Design**: Shutdown modes, error handling, lifecycle management
5. **Clean Architecture**: Small codebase, deep understanding

## 📝 License

This project is for educational and demonstration purposes.

## 🙏 Acknowledgments

Designed following systems programming best practices, emphasizing correctness, observability, and clear design decisions over feature count.

---

**Small + deep > big + shallow**

The codebase remains focused while demonstrating deep systems programming understanding through bounded queues, explicit state management, comprehensive observability, and intentional design constraints.
