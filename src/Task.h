#pragma once
#include <functional>
#include <string>
#include <chrono>

struct Task {
    using TaskFunc = std::function<void()>;
    std::string name;
    std::chrono::steady_clock::time_point created_at;
    std::string category; // e.g., "CPU-bound", "IO-bound"
    TaskFunc func;

    Task(const std::string& n, TaskFunc f, const std::string& cat = "")
        : name(n), created_at(std::chrono::steady_clock::now()), category(cat), func(f) {}
};
