#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::offline {

struct OfflineLoadResult {
    bool ok = false;
    std::string error;
    std::string characterId;
    int startMapId = 0;
    int loadedScripts = 0;
};

/**
 * Headless, deterministic, in-process single-player host wrapping WorldSimulation,
 * LuaScriptRuntime, and PacketCodec. Exposes a pure wire-JSON boundary so callers
 * can include client-cpp protocol headers without colliding with engine-protocol types.
 */
class OfflineWorldHost {
public:
    OfflineWorldHost();
    ~OfflineWorldHost();

    OfflineWorldHost(const OfflineWorldHost&) = delete;
    OfflineWorldHost& operator=(const OfflineWorldHost&) = delete;

    OfflineLoadResult loadGameDir(
        const std::filesystem::path& gameDir,
        std::string_view playerName = "Hero",
        int classId = 0,
        int64_t seed = 0xFADE2026LL
    );

    bool isLoaded() const noexcept;
    int64_t currentTick() const noexcept;
    int64_t effectiveWorldTick() const noexcept;
    std::string characterId() const;
    std::string stateHash() const;
    bool scriptsHealthy() const noexcept;

    // Accepts a client wire JSON packet string (as produced by client-cpp encodeClientJson).
    bool sendClientJson(std::string_view jsonPayload);

    // Advances the deterministic simulation by deltaMs and enqueues resulting server packets.
    void step(int deltaMs = 50);

    // Drains queued server wire JSON packet strings (decodable by client-cpp decodeServerJson).
    std::vector<std::string> drainServerJson();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace morgana::offline
