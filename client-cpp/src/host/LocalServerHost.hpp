#pragma once

#include "host/LocalWorldCatalog.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace morgana::host {

enum class HostState {
    IDLE,
    STARTING,
    READY,
    FAILED
};

/** UI state for the desktop Login "Local Worlds" tab. */
struct LocalHostUiState {
    int loginTab = 0; // 0 = Connect, 1 = Local Worlds
    std::filesystem::path workspaceRoot;
    std::vector<LocalWorldEntry> entries;
    int selectedIdx = 0;
    int scrollOffset = 0;
    int tcpPort = 7001;
    int wsPort = 7002;
    bool pendingAutoConnect = false;
    bool creatingWorld = false;
    bool nameFocused = false;
    std::string newWorldName;
    int templateIdx = 0;
    int genreIdx = 0;
    std::string confirmDeleteId;
};

/**
 * Desktop child-process host for running a Morgana authoritative server alongside `client-cpp`.
 * Gracefully shuts down via `--exit-on-stdin-eof` (closing the child's stdin pipe) before any hard kill.
 * Stubbed cleanly to `isSupported() == false` on Emscripten, Android, and iOS.
 */
class LocalServerHost {
public:
    LocalServerHost() = default;
    ~LocalServerHost();

    LocalServerHost(const LocalServerHost&) = delete;
    LocalServerHost& operator=(const LocalServerHost&) = delete;

    static bool isSupported();

    bool start(
        const ServerLaunchPlan& plan,
        const std::string& worldName,
        const std::string& worldId,
        std::uint64_t nowMs
    );

    void poll(std::uint64_t nowMs);
    void stop();

    HostState state() const { return state_; }
    const std::string& worldName() const { return worldName_; }
    const std::string& worldId() const { return worldId_; }
    const std::string& lastError() const { return lastError_; }
    int tcpPort() const { return tcpPort_; }
    int wsPort() const { return wsPort_; }
    const std::filesystem::path& logFile() const { return logFile_; }

private:
    HostState state_ = HostState::IDLE;
    std::string worldName_;
    std::string worldId_;
    std::string lastError_;
    int tcpPort_ = 7001;
    int wsPort_ = 7002;
    std::filesystem::path logFile_;
    std::uint64_t startedMs_ = 0;
    std::uint64_t nextProbeMs_ = 0;

#ifdef _WIN32
    void* processHandle_ = nullptr;
    void* threadHandle_ = nullptr;
    void* stdinWriteHandle_ = nullptr;
    void* jobHandle_ = nullptr;
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    int childPid_ = -1;
    int stdinWriteFd_ = -1;
#endif
};

} // namespace morgana::host
