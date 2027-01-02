#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../ContentWatcher.kt (portable polling backend).
struct ChangeKind {
    static constexpr const char* kContent = "content";
    static constexpr const char* kScripts = "scripts";
    static constexpr const char* kAssets = "assets";
    static constexpr const char* kGame = "game";
};

struct WatchedTree {
    std::string kind;
    std::filesystem::path dir;
    bool recursive = false;
    std::function<bool(const std::string&)> accepts = [](const std::string&) { return true; };
};

class ContentWatcher {
public:
    ContentWatcher(
        std::vector<WatchedTree> trees,
        int64_t debounceMs = 400,
        std::function<void(const std::set<std::string>&)> onChange = {}
    );

    ContentWatcher(
        const std::filesystem::path& worldDir,
        int64_t debounceMs,
        std::function<void()> onChange
    );

    ~ContentWatcher();

    ContentWatcher(const ContentWatcher&) = delete;
    ContentWatcher& operator=(const ContentWatcher&) = delete;

    ContentWatcher& start();
    void close();

private:
    struct FileStamp {
        std::filesystem::file_time_type writeTime{};
        uintmax_t size = 0;
        bool operator==(const FileStamp&) const = default;
    };

    static bool counts(const std::string& name, const WatchedTree& tree);
    static std::map<std::string, FileStamp> scanTree(const WatchedTree& tree);
    void loop();

    std::vector<WatchedTree> trees_;
    int64_t debounceMs_;
    std::function<void(const std::set<std::string>&)> onChange_;
    std::vector<std::map<std::string, FileStamp>> baselines_;
    std::atomic<bool> running_{false};
    std::atomic<bool> closed_{false};
    std::mutex mu_;
    std::condition_variable cv_;
    std::thread thread_;
};

} // namespace morgana::server
