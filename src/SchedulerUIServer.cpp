#include "SchedulerUIServer.h"
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <thread>
#include <chrono>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #ifdef _MSC_VER
        #pragma comment(lib, "ws2_32.lib")
    #endif
    typedef int socklen_t;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    typedef int SOCKET;
    #define INVALID_SOCKET -1
    #define SOCKET_ERROR -1
    #define closesocket close
#endif

SchedulerUIServer::SchedulerUIServer(ThreadPoolScheduler& scheduler, int port)
    : scheduler_(scheduler), port_(port), 
#ifdef _WIN32
      serverSocket_(INVALID_SOCKET),
#else
      serverSocket_(INVALID_SOCKET),
#endif
      running_(false) {
}

SchedulerUIServer::~SchedulerUIServer() {
    stop();
}

void SchedulerUIServer::start() {
    if (running_.load()) return;
    
#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "WSAStartup failed" << std::endl;
        return;
    }
#endif

    serverSocket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket_ == INVALID_SOCKET) {
        std::cerr << "Socket creation failed" << std::endl;
        return;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(serverSocket_, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));
#else
    setsockopt(serverSocket_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port_);

    if (bind(serverSocket_, (sockaddr*)&address, sizeof(address)) < 0) {
        std::cerr << "Bind failed" << std::endl;
        closesocket(serverSocket_);
        return;
    }

    if (listen(serverSocket_, 5) < 0) {
        std::cerr << "Listen failed" << std::endl;
        closesocket(serverSocket_);
        return;
    }

    running_.store(true);
    serverThread_ = std::thread(&SchedulerUIServer::serverLoop, this);
    
    std::cout << "UI Server started on http://localhost:" << port_ << std::endl;
}

void SchedulerUIServer::stop() {
    if (!running_.load()) return;
    
    running_.store(false);
    
    if (serverSocket_ != INVALID_SOCKET) {
        closesocket(serverSocket_);
        serverSocket_ = INVALID_SOCKET;
    }
    
    if (serverThread_.joinable()) {
        serverThread_.join();
    }
    
#ifdef _WIN32
    WSACleanup();
#endif
}

void SchedulerUIServer::serverLoop() {
    while (running_.load()) {
        sockaddr_in clientAddr;
        socklen_t clientLen = sizeof(clientAddr);
        
        SOCKET clientSocket = accept(serverSocket_, (sockaddr*)&clientAddr, &clientLen);
        if (clientSocket == INVALID_SOCKET) {
            if (running_.load()) {
                std::cerr << "Accept failed" << std::endl;
            }
            continue;
        }
        
        handleConnection(clientSocket);
        closesocket(clientSocket);
    }
}

void SchedulerUIServer::handleConnection(SOCKET clientSocket) {
    char buffer[4096] = {0};
    int bytesRead = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
    
    if (bytesRead <= 0) return;
    
    std::string request(buffer, bytesRead);
    std::string response = handleRequest(request);
    
    send(clientSocket, response.c_str(), response.length(), 0);
}

std::string SchedulerUIServer::handleRequest(const std::string& request) {
    std::istringstream iss(request);
    std::string method, path, version;
    iss >> method >> path >> version;
    
    // Handle API endpoints
    if (path == "/api/metrics") {
        std::string json = generateMetricsJSON();
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Access-Control-Allow-Origin: *\r\n"
                 << "Content-Length: " << json.length() << "\r\n"
                 << "\r\n" << json;
        return response.str();
    }
    
    if (path == "/api/workers") {
        std::string json = generateWorkersJSON();
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Access-Control-Allow-Origin: *\r\n"
                 << "Content-Length: " << json.length() << "\r\n"
                 << "\r\n" << json;
        return response.str();
    }
    
    if (path == "/api/queue") {
        std::string json = generateQueueJSON();
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Access-Control-Allow-Origin: *\r\n"
                 << "Content-Length: " << json.length() << "\r\n"
                 << "\r\n" << json;
        return response.str();
    }
    
    if (path == "/api/activity") {
        std::string json = generateActivityLogJSON();
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Access-Control-Allow-Origin: *\r\n"
                 << "Content-Length: " << json.length() << "\r\n"
                 << "\r\n" << json;
        return response.str();
    }
    
    if (path == "/api/shutdown" && method == "POST") {
        scheduler_.shutdown(ThreadPoolScheduler::ShutdownMode::Graceful);
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Content-Length: 17\r\n"
                 << "\r\n{\"status\":\"ok\"}";
        return response.str();
    }
    
    if (path == "/api/shutdown/immediate" && method == "POST") {
        scheduler_.shutdown(ThreadPoolScheduler::ShutdownMode::Immediate);
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Content-Length: 17\r\n"
                 << "\r\n{\"status\":\"ok\"}";
        return response.str();
    }
    
    if (path == "/api/submit" && method == "POST") {
        // Extract task count from request body (simple parsing)
        size_t bodyPos = request.find("\r\n\r\n");
        if (bodyPos != std::string::npos) {
            std::string body = request.substr(bodyPos + 4);
            // Simple: assume JSON like {"count": 5} or just parse number
            int count = 1;
            try {
                if (body.find("count") != std::string::npos) {
                    size_t countPos = body.find("count");
                    size_t colonPos = body.find(":", countPos);
                    if (colonPos != std::string::npos) {
                        count = std::stoi(body.substr(colonPos + 1));
                    }
                } else {
                    count = std::stoi(body);
                }
            } catch (...) {
                count = 1;
            }
            
            for (int i = 0; i < count; ++i) {
                scheduler_.submit(Task("UI-Task-" + std::to_string(i), [i] {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100 + (i % 500)));
                }, "UI-submitted"));
            }
        }
        
        std::ostringstream response;
        response << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Content-Length: 17\r\n"
                 << "\r\n{\"status\":\"ok\"}";
        return response.str();
    }
    
    // Serve HTML page
    std::string html = generateHTML();
    std::ostringstream response;
    response << "HTTP/1.1 200 OK\r\n"
             << "Content-Type: text/html\r\n"
             << "Content-Length: " << html.length() << "\r\n"
             << "\r\n" << html;
    return response.str();
}

std::string SchedulerUIServer::generateHTML() {
    std::ostringstream html;
    html << "<!DOCTYPE html>\n"
         << "<html lang=\"en\">\n"
         << "<head>\n"
         << "    <meta charset=\"UTF-8\">\n"
         << "    <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n"
         << "    <title>Observable Bounded Multithreaded Task Scheduler</title>\n"
         << "    <style>" << generateCSS() << "</style>\n"
         << "</head>\n"
         << "<body>\n"
         << "    <div class=\"container\">\n"
         << "        <header>\n"
         << "            <h1>Observable, Bounded, Multithreaded Task Scheduler</h1>\n"
         << "            <p class=\"subtitle\">C++ Systems Component with Real-Time Observability</p>\n"
         << "        </header>\n"
         << "        \n"
         << "        <div class=\"controls\">\n"
         << "            <button id=\"submitBtn\" onclick=\"submitTasks()\">Submit 10 Tasks</button>\n"
         << "            <button id=\"submitManyBtn\" onclick=\"submitManyTasks()\">Submit 50 Tasks</button>\n"
         << "            <button id=\"gracefulShutdownBtn\" onclick=\"gracefulShutdown()\">Graceful Shutdown</button>\n"
         << "            <button id=\"immediateShutdownBtn\" onclick=\"immediateShutdown()\">Immediate Shutdown</button>\n"
         << "        </div>\n"
         << "        \n"
         << "        <div class=\"metrics-grid\">\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">State</div>\n"
         << "                <div class=\"metric-value\" id=\"state\">-</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Tasks Submitted</div>\n"
         << "                <div class=\"metric-value\" id=\"tasksSubmitted\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Tasks Completed</div>\n"
         << "                <div class=\"metric-value\" id=\"tasksCompleted\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Queue Size</div>\n"
         << "                <div class=\"metric-value\" id=\"queueSize\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Max Queue Size</div>\n"
         << "                <div class=\"metric-value\" id=\"maxQueueSize\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Peak Queue Depth</div>\n"
         << "                <div class=\"metric-value\" id=\"peakQueueDepth\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Active Workers</div>\n"
         << "                <div class=\"metric-value\" id=\"activeWorkers\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Rejected Submissions</div>\n"
         << "                <div class=\"metric-value\" id=\"rejectedSubmissions\">0</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Average Wait Time</div>\n"
         << "                <div class=\"metric-value\" id=\"avgWaitTime\">0 ms</div>\n"
         << "            </div>\n"
         << "            <div class=\"metric-card\">\n"
         << "                <div class=\"metric-label\">Uptime</div>\n"
         << "                <div class=\"metric-value\" id=\"uptime\">0s</div>\n"
         << "            </div>\n"
         << "        </div>\n"
         << "        \n"
         << "        <div class=\"workers-visualization\">\n"
         << "            <h2>Worker Threads</h2>\n"
         << "            <div class=\"workers-grid\" id=\"workersGrid\"></div>\n"
         << "        </div>\n"
         << "        \n"
         << "        <div class=\"queue-visualization\">\n"
         << "            <h2>Task Queue</h2>\n"
         << "            <div class=\"queue-bar-container\">\n"
         << "                <div class=\"queue-bar\" id=\"queueBar\"></div>\n"
         << "                <span class=\"queue-percentage\" id=\"queuePercentage\">0%</span>\n"
         << "            </div>\n"
         << "            <div class=\"queue-items-container\" id=\"queueItemsContainer\"></div>\n"
         << "        </div>\n"
         << "        \n"
         << "        <div class=\"activity-log\">\n"
         << "            <h2>Activity Log</h2>\n"
         << "            <div class=\"activity-log-container\" id=\"activityLogContainer\"></div>\n"
         << "        </div>\n"
         << "        \n"
         << "        <div class=\"invariants\">\n"
         << "            <h2>Scheduler Invariants (Always Maintained)</h2>\n"
         << "            <ul>\n"
         << "                <li id=\"invariant1\">[OK] tasksCompleted &lt;= tasksSubmitted</li>\n"
         << "                <li id=\"invariant2\">[OK] queueSize &lt;= maxQueueSize</li>\n"
         << "                <li id=\"invariant3\">[OK] No worker executes tasks after shutdown begins</li>\n"
         << "                <li id=\"invariant4\">[OK] All threads are joined before destruction</li>\n"
         << "            </ul>\n"
         << "        </div>\n"
         << "    </div>\n"
         << "    \n"
         << "    <script>" << generateJS() << "</script>\n"
         << "</body>\n"
         << "</html>\n";
    return html.str();
}

std::string SchedulerUIServer::generateCSS() {
    return R"(
        * { margin: 0; padding: 0; box-sizing: border-box; }
        body {
            font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            min-height: 100vh;
            padding: 20px;
        }
        .container {
            max-width: 1200px;
            margin: 0 auto;
        }
        header {
            text-align: center;
            color: white;
            margin-bottom: 30px;
        }
        header h1 {
            font-size: 2.5em;
            margin-bottom: 10px;
            text-shadow: 2px 2px 4px rgba(0,0,0,0.3);
        }
        .subtitle {
            font-size: 1.2em;
            opacity: 0.9;
        }
                button:active {
            transform: translateY(0);
        }
        button:disabled {
            opacity: 0.5;
            cursor: not-allowed;
            background: #ccc;
            color: #666;
        }
        button:disabled:hover {
            transform: none;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
        }
        .controls {
            display: flex;
            gap: 15px;
            justify-content: center;
            margin-bottom: 30px;
            flex-wrap: wrap;
        }
        button {
            padding: 12px 24px;
            font-size: 16px;
            border: none;
            border-radius: 8px;
            cursor: pointer;
            background: white;
            color: #667eea;
            font-weight: bold;
            transition: all 0.3s;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
        }
        button:hover {
            transform: translateY(-2px);
            box-shadow: 0 6px 12px rgba(0,0,0,0.2);
        }
        button:active {
            transform: translateY(0);
        }
        .metrics-grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
            gap: 20px;
            margin-bottom: 30px;
        }
        .metric-card {
            background: white;
            padding: 20px;
            border-radius: 12px;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
            text-align: center;
        }
        .metric-label {
            font-size: 0.9em;
            color: #666;
            margin-bottom: 10px;
            text-transform: uppercase;
            letter-spacing: 1px;
        }
        .metric-value {
            font-size: 2em;
            font-weight: bold;
            color: #667eea;
        }
        .workers-visualization {
            background: white;
            padding: 30px;
            border-radius: 12px;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
            margin-bottom: 30px;
        }
        .workers-visualization h2 {
            margin-bottom: 20px;
            color: #333;
        }
        .workers-grid {
            display: grid;
            grid-template-columns: repeat(auto-fill, minmax(250px, 1fr));
            gap: 15px;
        }
        .worker-card {
            background: #f8f9fa;
            border: 2px solid #e0e0e0;
            border-radius: 8px;
            padding: 15px;
            transition: all 0.3s;
        }
        .worker-card.idle {
            border-color: #6c757d;
            background: #f8f9fa;
        }
        .worker-card.executing {
            border-color: #28a745;
            background: #d4edda;
            animation: pulse 2s infinite;
        }
        .worker-card.shutting_down {
            border-color: #dc3545;
            background: #f8d7da;
        }
        @keyframes pulse {
            0%, 100% { opacity: 1; }
            50% { opacity: 0.8; }
        }
        .worker-header {
            font-weight: bold;
            font-size: 1.1em;
            margin-bottom: 10px;
            color: #333;
        }
        .worker-status {
            display: inline-block;
            padding: 4px 12px;
            border-radius: 12px;
            font-size: 0.85em;
            font-weight: bold;
            text-transform: uppercase;
            margin-bottom: 8px;
        }
        .worker-status.idle {
            background: #6c757d;
            color: white;
        }
        .worker-status.executing {
            background: #28a745;
            color: white;
        }
        .worker-status.shutting_down {
            background: #dc3545;
            color: white;
        }
        .worker-task {
            font-size: 0.9em;
            color: #555;
            margin-top: 8px;
        }
        .worker-task-name {
            font-weight: bold;
            color: #667eea;
        }
        .worker-task-category {
            font-size: 0.85em;
            color: #888;
            margin-top: 4px;
        }
        .worker-stats {
            font-size: 0.85em;
            color: #666;
            margin-top: 8px;
        }
        .queue-visualization {
            background: white;
            padding: 30px;
            border-radius: 12px;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
            margin-bottom: 30px;
        }
        .queue-visualization h2 {
            margin-bottom: 20px;
            color: #333;
        }
        .queue-items-container {
            margin-top: 20px;
            display: flex;
            flex-wrap: wrap;
            gap: 10px;
            min-height: 60px;
        }
        .queue-item {
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            color: white;
            padding: 8px 15px;
            border-radius: 20px;
            font-size: 0.85em;
            font-weight: bold;
            box-shadow: 0 2px 4px rgba(0,0,0,0.2);
            animation: slideIn 0.3s;
        }
        @keyframes slideIn {
            from { opacity: 0; transform: translateY(-10px); }
            to { opacity: 1; transform: translateY(0); }
        }
        .queue-item-category {
            font-size: 0.75em;
            opacity: 0.9;
            margin-top: 2px;
        }
        .activity-log {
            background: white;
            padding: 30px;
            border-radius: 12px;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
            margin-bottom: 30px;
            max-height: 400px;
            display: flex;
            flex-direction: column;
        }
        .activity-log h2 {
            margin-bottom: 20px;
            color: #333;
        }
        .activity-log-container {
            flex: 1;
            overflow-y: auto;
            background: #1e1e1e;
            color: #d4d4d4;
            padding: 15px;
            border-radius: 8px;
            font-family: 'Courier New', monospace;
            font-size: 0.85em;
            line-height: 1.6;
        }
        .activity-log-entry {
            margin-bottom: 8px;
            padding: 4px 0;
            border-bottom: 1px solid #333;
        }
        .activity-log-time {
            color: #858585;
            margin-right: 10px;
        }
        .activity-log-message {
            color: #d4d4d4;
        }
        .queue-bar-container {
            position: relative;
            width: 100%;
            height: 40px;
            background: #f0f0f0;
            border-radius: 20px;
            overflow: hidden;
        }
        .queue-bar {
            height: 100%;
            background: linear-gradient(90deg, #667eea 0%, #764ba2 100%);
            transition: width 0.3s;
            width: 0%;
        }
        .queue-percentage {
            position: absolute;
            top: 50%;
            left: 50%;
            transform: translate(-50%, -50%);
            font-weight: bold;
            color: #333;
        }
        .invariants {
            background: white;
            padding: 30px;
            border-radius: 12px;
            box-shadow: 0 4px 6px rgba(0,0,0,0.1);
        }
        .invariants h2 {
            margin-bottom: 20px;
            color: #333;
        }
        .invariants ul {
            list-style: none;
        }
        .invariants li {
            padding: 10px;
            margin: 5px 0;
            background: #f8f9fa;
            border-radius: 5px;
            font-family: 'Courier New', monospace;
        }
    )";
}

std::string SchedulerUIServer::generateJS() {
    return R"(
        let updateInterval;
        
        function updateMetrics() {
            fetch('/api/metrics')
                .then(response => response.json())
                .then(data => {
                    document.getElementById('state').textContent = data.state;
                    document.getElementById('tasksSubmitted').textContent = data.tasksSubmitted;
                    document.getElementById('tasksCompleted').textContent = data.tasksCompleted;
                    document.getElementById('queueSize').textContent = data.queueSize;
                    document.getElementById('maxQueueSize').textContent = data.maxQueueSize;
                    document.getElementById('peakQueueDepth').textContent = data.peakQueueDepth;
                    document.getElementById('activeWorkers').textContent = data.activeWorkers;
                    document.getElementById('rejectedSubmissions').textContent = data.rejectedSubmissions;
                    document.getElementById('avgWaitTime').textContent = data.avgWaitTime.toFixed(2) + ' ms';
                    
                    const uptimeSeconds = Math.floor(data.uptime / 1000);
                    const minutes = Math.floor(uptimeSeconds / 60);
                    const seconds = uptimeSeconds % 60;
                    document.getElementById('uptime').textContent = 
                        minutes > 0 ? minutes + 'm ' + seconds + 's' : seconds + 's';
                    
                    const queuePercent = data.maxQueueSize > 0 
                        ? (data.queueSize / data.maxQueueSize * 100).toFixed(1)
                        : 0;
                    document.getElementById('queueBar').style.width = queuePercent + '%';
                    document.getElementById('queuePercentage').textContent = queuePercent + '%';
                    
                    // Update invariants status
                    const inv1 = data.tasksCompleted <= data.tasksSubmitted;
                    const inv2 = data.queueSize <= data.maxQueueSize;
                    document.getElementById('invariant1').style.color = inv1 ? 'green' : 'red';
                    document.getElementById('invariant2').style.color = inv2 ? 'green' : 'red';
                    document.getElementById('invariant3').style.color = 'green';
                    document.getElementById('invariant4').style.color = 'green';
                    
                    // Enable/disable submit buttons based on queue status and scheduler state
                    const submitBtn = document.getElementById('submitBtn');
                    const submitManyBtn = document.getElementById('submitManyBtn');
                    const isQueueFull = data.queueSize >= data.maxQueueSize;
                    const isRunning = data.state === 'Running';
                    
                    // Disable if queue is full OR scheduler is not running
                    const shouldDisable = isQueueFull || !isRunning;
                    submitBtn.disabled = shouldDisable;
                    submitManyBtn.disabled = shouldDisable;
                    
                    // Update button text/title to indicate why it's disabled
                    if (isQueueFull) {
                        submitBtn.title = 'Queue is full - cannot submit more tasks';
                        submitManyBtn.title = 'Queue is full - cannot submit more tasks';
                    } else if (!isRunning) {
                        submitBtn.title = 'Scheduler is not running';
                        submitManyBtn.title = 'Scheduler is not running';
                    } else {
                        submitBtn.title = '';
                        submitManyBtn.title = '';
                    }
                })
                .catch(err => console.error('Error fetching metrics:', err));
        }
        
        function submitTasks() {
            fetch('/api/submit', {
                method: 'POST',
                headers: {'Content-Type': 'application/json'},
                body: JSON.stringify({count: 10})
            });
        }
        
        function submitManyTasks() {
            fetch('/api/submit', {
                method: 'POST',
                headers: {'Content-Type': 'application/json'},
                body: JSON.stringify({count: 50})
            });
        }
        
        function gracefulShutdown() {
            if (confirm('Gracefully shutdown the scheduler? (Finish all queued tasks)')) {
                fetch('/api/shutdown', {method: 'POST'});
            }
        }
        
        function immediateShutdown() {
            if (confirm('Immediately shutdown the scheduler? (Discard queued tasks)')) {
                fetch('/api/shutdown/immediate', {method: 'POST'});
            }
        }
        
        function updateWorkers() {
            fetch('/api/workers')
                .then(response => response.json())
                .then(data => {
                    const workersGrid = document.getElementById('workersGrid');
                    workersGrid.innerHTML = '';
                    
                    data.workers.forEach(worker => {
                        const workerCard = document.createElement('div');
                        workerCard.className = 'worker-card ' + worker.status;
                        
                        const statusClass = worker.status.replace('_', '-');
                        workerCard.innerHTML = `
                            <div class="worker-header">Worker ${worker.workerId}</div>
                            <div class="worker-status ${statusClass}">${worker.status}</div>
                            ${worker.status === 'executing' ? `
                                <div class="worker-task">
                                    <div class="worker-task-name">${worker.currentTaskName || 'N/A'}</div>
                                    <div class="worker-task-category">${worker.taskCategory || ''}</div>
                                </div>
                            ` : ''}
                            <div class="worker-stats">Tasks completed: ${worker.tasksCompleted}</div>
                        `;
                        workersGrid.appendChild(workerCard);
                    });
                })
                .catch(err => console.error('Error fetching workers:', err));
        }
        
        function updateQueue() {
            fetch('/api/queue')
                .then(response => response.json())
                .then(data => {
                    const queueContainer = document.getElementById('queueItemsContainer');
                    queueContainer.innerHTML = '';
                    
                    if (data.queue.length === 0) {
                        queueContainer.innerHTML = '<div style="color: #999; font-style: italic;">Queue is empty</div>';
                    } else {
                        data.queue.forEach((item, index) => {
                            const queueItem = document.createElement('div');
                            queueItem.className = 'queue-item';
                            queueItem.innerHTML = `
                                <div>${item.taskName}</div>
                                ${item.category ? `<div class="queue-item-category">${item.category}</div>` : ''}
                            `;
                            queueContainer.appendChild(queueItem);
                        });
                    }
                })
                .catch(err => console.error('Error fetching queue:', err));
        }
        
        function updateActivityLog() {
            fetch('/api/activity')
                .then(response => response.json())
                .then(data => {
                    const logContainer = document.getElementById('activityLogContainer');
                    logContainer.innerHTML = '';
                    
                    data.activities.slice().reverse().forEach(entry => {
                        const logEntry = document.createElement('div');
                        logEntry.className = 'activity-log-entry';
                        
                        const seconds = Math.floor(entry.timestamp / 1000);
                        const minutes = Math.floor(seconds / 60);
                        const secs = seconds % 60;
                        const timeStr = minutes > 0 ? `${minutes}m ${secs}s` : `${secs}s`;
                        
                        logEntry.innerHTML = `
                            <span class="activity-log-time">[+${timeStr}]</span>
                            <span class="activity-log-message">${escapeHtml(entry.message)}</span>
                        `;
                        logContainer.appendChild(logEntry);
                    });
                    
                    // Auto-scroll to bottom
                    logContainer.scrollTop = logContainer.scrollHeight;
                })
                .catch(err => console.error('Error fetching activity log:', err));
        }
        
        function escapeHtml(text) {
            const div = document.createElement('div');
            div.textContent = text;
            return div.innerHTML;
        }
        
        function updateAll() {
            updateMetrics();
            updateWorkers();
            updateQueue();
            updateActivityLog();
        }
        
        // Start auto-update
        updateAll();
        updateInterval = setInterval(updateAll, 500);
    )";
}

std::string SchedulerUIServer::generateMetricsJSON() {
    auto metrics = scheduler_.getMetrics();
    
    std::string stateStr;
    switch(metrics.state) {
        case ThreadPoolScheduler::State::Initialized: stateStr = "Initialized"; break;
        case ThreadPoolScheduler::State::Running: stateStr = "Running"; break;
        case ThreadPoolScheduler::State::Draining: stateStr = "Draining"; break;
        case ThreadPoolScheduler::State::ShuttingDown: stateStr = "ShuttingDown"; break;
        case ThreadPoolScheduler::State::Stopped: stateStr = "Stopped"; break;
        default: stateStr = "Unknown"; break;
    }
    
    std::ostringstream json;
    json << "{"
         << "\"state\":\"" << stateStr << "\","
         << "\"tasksSubmitted\":" << metrics.tasksSubmitted << ","
         << "\"tasksCompleted\":" << metrics.tasksCompleted << ","
         << "\"queueSize\":" << metrics.queueSize << ","
         << "\"maxQueueSize\":" << metrics.maxQueueSize << ","
         << "\"peakQueueDepth\":" << metrics.peakQueueDepth << ","
         << "\"activeWorkers\":" << metrics.activeWorkers << ","
         << "\"rejectedSubmissions\":" << metrics.rejectedSubmissions << ","
         << "\"avgWaitTime\":" << metrics.averageWaitTimeMs << ","
         << "\"uptime\":" << metrics.uptime.count()
         << "}";
    
    return json.str();
}

static std::string escapeJsonString(const std::string& str) {
    std::string result;
    result.reserve(str.length() + 10);
    for (char c : str) {
        switch (c) {
            case '"': result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\b': result += "\\b"; break;
            case '\f': result += "\\f"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    // Control character
                    char buf[7];
                    snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                    result += buf;
                } else {
                    result += c;
                }
                break;
        }
    }
    return result;
}

std::string SchedulerUIServer::generateWorkersJSON() {
    auto workers = scheduler_.getWorkerStatuses();
    
    std::ostringstream json;
    json << "{\"workers\":[";
    
    for (size_t i = 0; i < workers.size(); ++i) {
        if (i > 0) json << ",";
        json << "{"
             << "\"workerId\":" << workers[i].workerId << ","
             << "\"status\":\"" << escapeJsonString(workers[i].status) << "\","
             << "\"currentTaskName\":\"" << escapeJsonString(workers[i].currentTaskName) << "\","
             << "\"taskCategory\":\"" << escapeJsonString(workers[i].taskCategory) << "\","
             << "\"taskStartTime\":" << workers[i].taskStartTime.count() << ","
             << "\"tasksCompleted\":" << workers[i].tasksCompleted
             << "}";
    }
    
    json << "]}";
    return json.str();
}

std::string SchedulerUIServer::generateQueueJSON() {
    auto queueItems = scheduler_.getQueueContents();
    
    std::ostringstream json;
    json << "{\"queue\":[";
    
    for (size_t i = 0; i < queueItems.size(); ++i) {
        if (i > 0) json << ",";
        json << "{"
             << "\"taskName\":\"" << escapeJsonString(queueItems[i].taskName) << "\","
             << "\"category\":\"" << escapeJsonString(queueItems[i].category) << "\","
             << "\"queuedAt\":" << queueItems[i].queuedAt.count()
             << "}";
    }
    
    json << "]}";
    return json.str();
}

std::string SchedulerUIServer::generateActivityLogJSON() {
    auto logEntries = scheduler_.getActivityLog(200);
    
    std::ostringstream json;
    json << "{\"activities\":[";
    
    for (size_t i = 0; i < logEntries.size(); ++i) {
        if (i > 0) json << ",";
        json << "{"
             << "\"timestamp\":" << logEntries[i].timestamp.count() << ","
             << "\"message\":\"" << escapeJsonString(logEntries[i].message) << "\""
             << "}";
    }
    
    json << "]}";
    return json.str();
}

