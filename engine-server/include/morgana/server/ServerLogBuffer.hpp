#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../gui/ServerLogBuffer.kt (Logback bridge omitted in C++).
struct LogEntry {
    int64_t timestampMillis = 0;
    std::string level;
    std::string logger;
    std::string message;
};

class ServerLogBuffer {
public:
    explicit ServerLogBuffer(size_t maxEntries = 2000);

    void append(
        std::string_view level,
        std::string_view logger,
        std::string_view message,
        int64_t timestampMillis = -1
    );

    std::vector<LogEntry> snapshot(std::string_view minLevel = "ALL", std::string_view filter = "") const;
    void clear();
    size_t size() const;
    int64_t latestVersion() const noexcept { return version_.load(); }

private:
    static int levelRank(std::string_view level);

    size_t maxEntries_;
    mutable std::mutex mu_;
    std::deque<LogEntry> entries_;
    std::atomic<int64_t> version_{0};
};

} // namespace morgana::server
