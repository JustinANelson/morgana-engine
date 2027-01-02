#include "morgana/server/ServerLogBuffer.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <stdexcept>

namespace morgana::server {

namespace {

int64_t nowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

std::string toUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

std::string toLowerTrim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool containsIgnoreCase(std::string_view haystack, const std::string& lowerNeedle) {
    if (lowerNeedle.empty()) return true;
    if (haystack.size() < lowerNeedle.size()) return false;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        lowerNeedle.begin(), lowerNeedle.end(),
        [](unsigned char a, unsigned char b) {
            return std::tolower(a) == static_cast<int>(b);
        }
    );
    return it != haystack.end();
}

} // namespace

ServerLogBuffer::ServerLogBuffer(size_t maxEntries) : maxEntries_(maxEntries) {
    if (maxEntries_ == 0) {
        throw std::invalid_argument("maxEntries must be positive");
    }
}

void ServerLogBuffer::append(
    std::string_view level,
    std::string_view logger,
    std::string_view message,
    int64_t timestampMillis
) {
    std::lock_guard<std::mutex> lock(mu_);
    if (entries_.size() >= maxEntries_) {
        entries_.pop_front();
    }
    entries_.push_back(LogEntry{
        timestampMillis >= 0 ? timestampMillis : nowMillis(),
        toUpper(level),
        std::string(logger),
        std::string(message)
    });
    version_.fetch_add(1);
}

std::vector<LogEntry> ServerLogBuffer::snapshot(std::string_view minLevel, std::string_view filter) const {
    const int threshold = levelRank(minLevel);
    const std::string query = toLowerTrim(filter);
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<LogEntry> out;
    for (const auto& entry : entries_) {
        if (levelRank(entry.level) < threshold) continue;
        if (query.empty() ||
            containsIgnoreCase(entry.message, query) ||
            containsIgnoreCase(entry.logger, query) ||
            containsIgnoreCase(entry.level, query)) {
            out.push_back(entry);
        }
    }
    return out;
}

void ServerLogBuffer::clear() {
    std::lock_guard<std::mutex> lock(mu_);
    entries_.clear();
    version_.fetch_add(1);
}

size_t ServerLogBuffer::size() const {
    std::lock_guard<std::mutex> lock(mu_);
    return entries_.size();
}

int ServerLogBuffer::levelRank(std::string_view level) {
    const std::string upper = toUpper(level);
    if (upper == "TRACE") return 0;
    if (upper == "DEBUG") return 1;
    if (upper == "INFO") return 2;
    if (upper == "WARN") return 3;
    if (upper == "ERROR") return 4;
    return -1;
}

} // namespace morgana::server
