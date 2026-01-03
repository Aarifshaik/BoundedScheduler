#include "src/ThreadPoolScheduler.h"
#include "src/SchedulerUIServer.h"
#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <string>

void printUsage(const char* programName) {
    std::cout << "Usage: " << programName << " [mode] [options]\n"
              << "Modes:\n"
              << "  ui           - Start with web UI (default)\n"
              << "  demo         - Run demo mode without UI\n"
              << "Options:\n"
              << "  --threads N  - Number of worker threads (default: 4)\n"
              << "  --queue N    - Max queue size (default: 100)\n"
              << "  --port N     - UI server port (default: 8080)\n";
}

void runDemoMode(int numThreads, size_t maxQueueSize) {
    std::cout << "=== Observable, Bounded, Multithreaded Task Scheduler Demo ===\n\n";
    
    ThreadPoolScheduler scheduler(numThreads, maxQueueSize);
    std::cout << "Created scheduler with " << numThreads 
              << " threads, max queue size: " << maxQueueSize << "\n\n";
    
    scheduler.start();
    std::cout << "Scheduler started. State: " 
              << (scheduler.getState() == ThreadPoolScheduler::State::Running ? "Running" : "Unknown")
              << "\n\n";
    
    // Submit tasks to demonstrate various scenarios
    std::cout << "Submitting 20 tasks...\n";
    for (int i = 0; i < 20; ++i) {
        scheduler.submit(Task("Task-" + std::to_string(i), [i] {
            std::cout << "Executing Task " << i << std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }, "CPU-bound"));
    }
    
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    
    // Show metrics
    auto metrics = scheduler.getMetrics();
    std::cout << "\n=== Metrics ===\n"
              << "Tasks Submitted: " << metrics.tasksSubmitted << "\n"
              << "Tasks Completed: " << metrics.tasksCompleted << "\n"
              << "Queue Size: " << metrics.queueSize << "\n"
              << "Peak Queue Depth: " << metrics.peakQueueDepth << "\n"
              << "Rejected Submissions: " << metrics.rejectedSubmissions << "\n"
              << "Active Workers: " << metrics.activeWorkers << "\n"
              << "Uptime: " << metrics.uptime.count() << " ms\n"
              << "Avg Wait Time: " << metrics.averageWaitTimeMs << " ms\n\n";
    
    // Test backpressure with many tasks
    std::cout << "Testing backpressure: Submitting " << (maxQueueSize + 20) << " tasks...\n";
    int submitted = 0;
    int rejected = 0;
    for (size_t i = 0; i < maxQueueSize + 20; ++i) {
        if (scheduler.submit(Task("Backpressure-Task-" + std::to_string(i), [i] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }, "Backpressure-test"))) {
            submitted++;
        } else {
            rejected++;
        }
    }
    std::cout << "Submitted: " << submitted << ", Rejected: " << rejected << "\n\n";
    
    std::this_thread::sleep_for(std::chrono::seconds(2));
    
    // Final metrics
    metrics = scheduler.getMetrics();
    std::cout << "=== Final Metrics ===\n"
              << "Tasks Submitted: " << metrics.tasksSubmitted << "\n"
              << "Tasks Completed: " << metrics.tasksCompleted << "\n"
              << "Queue Size: " << metrics.queueSize << "\n"
              << "Peak Queue Depth: " << metrics.peakQueueDepth << "\n"
              << "Rejected Submissions: " << metrics.rejectedSubmissions << "\n\n";
    
    // Graceful shutdown
    std::cout << "Initiating graceful shutdown...\n";
    scheduler.shutdown(ThreadPoolScheduler::ShutdownMode::Graceful);
    std::cout << "Shutdown complete. Final state: Stopped\n";
}

void runUIMode(int numThreads, size_t maxQueueSize, int port) {
    std::cout << "=== Observable, Bounded, Multithreaded Task Scheduler ===\n"
              << "Starting scheduler with " << numThreads << " threads\n"
              << "Max queue size: " << maxQueueSize << "\n\n";
    
    ThreadPoolScheduler scheduler(numThreads, maxQueueSize);
    scheduler.start();
    
    SchedulerUIServer server(scheduler, port);
    server.start();
    
    std::cout << "Scheduler and UI server running.\n"
              << "Open http://localhost:" << port << " in your browser to interact with the scheduler.\n"
              << "Press Enter to shutdown...\n";
    
    std::cin.get();
    
    server.stop();
    scheduler.shutdown(ThreadPoolScheduler::ShutdownMode::Graceful);
    std::cout << "Shutdown complete.\n";
}

int main(int argc, char* argv[]) {
    std::string mode = "ui";
    int numThreads = 4;
    size_t maxQueueSize = 100;
    int port = 8080;
    
    // Parse arguments
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "ui" || arg == "demo") {
            mode = arg;
        } else if (arg == "--threads" && i + 1 < argc) {
            numThreads = std::stoi(argv[++i]);
        } else if (arg == "--queue" && i + 1 < argc) {
            maxQueueSize = std::stoul(argv[++i]);
        } else if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        }
    }
    
    if (mode == "demo") {
        runDemoMode(numThreads, maxQueueSize);
    } else {
        runUIMode(numThreads, maxQueueSize, port);
    }
    
    return 0;
}
