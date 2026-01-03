#pragma once
#include "ThreadPoolScheduler.h"
#include <string>
#include <thread>
#include <atomic>
#include <functional>
#ifdef _WIN32
    #include <winsock2.h>
    typedef int socklen_t;
#else
    typedef int SOCKET;
    #define INVALID_SOCKET -1
#endif

/**
 * Simple HTTP server for scheduler UI
 * Provides REST API endpoints and serves static HTML/CSS/JS
 */
class SchedulerUIServer {
public:
    SchedulerUIServer(ThreadPoolScheduler& scheduler, int port = 8080);
    ~SchedulerUIServer();
    
    void start();
    void stop();
    bool isRunning() const { return running_.load(); }

private:
    void serverLoop();
    void handleConnection(SOCKET clientSocket);
    std::string handleRequest(const std::string& request);
    std::string generateHTML();
    std::string generateMetricsJSON();
    std::string generateWorkersJSON();
    std::string generateQueueJSON();
    std::string generateActivityLogJSON();
    std::string generateCSS();
    std::string generateJS();
    
    ThreadPoolScheduler& scheduler_;
    int port_;
#ifdef _WIN32
    SOCKET serverSocket_;
#else
    int serverSocket_;
#endif
    std::atomic<bool> running_;
    std::thread serverThread_;
};

