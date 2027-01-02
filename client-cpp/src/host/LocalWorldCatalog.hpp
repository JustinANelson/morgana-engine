#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace morgana::host {

enum class LocalEntryKind {
    SAVED_WORLD,
    GAME_TEMPLATE
};

struct LocalWorldEntry {
    std::string id;
    std::string name;
    std::string origin;
    std::string description;
    LocalEntryKind kind = LocalEntryKind::SAVED_WORLD;
    std::filesystem::path dataDir;
    std::filesystem::path gameDir;
    int mapCount = 0;
    std::int64_t lastPlayedAtMillis = 0;
    bool isDefault = false;
};

struct ServerLaunchPlan {
    bool valid = false;
    std::string error;
    std::filesystem::path workingDir;
    std::string executable;
    std::vector<std::string> args;
    std::filesystem::path logFile;
    int tcpPort = 7001;
    int wsPort = 7002;
    bool isGradleFallback = false;
    bool isNativeServer = false;
};

struct CreateWorldResult {
    bool ok = false;
    std::string error;
    LocalWorldEntry entry;
};

/**
 * Mirrors `WorldLibrary.slugify`: lowercase ASCII `[a-z0-9-]`, collapsed dashes, trimmed,
 * fallback `"world"`, and never `"default"`.
 */
std::string slugifyWorldName(const std::string& raw);

/**
 * Walks up at most 4 parent directories from [startDir] looking for a Morgana workspace root
 * (`games/`, `worlds/`, `gradlew.bat`, `gradlew`, or `server/bin`).
 */
std::filesystem::path detectWorkspaceRoot(const std::filesystem::path& startDir);

/**
 * Scans [workspaceRoot] for playable local worlds:
 * 1. `Default World` (`server-data`) if `server-data/` or `games/blank/` exists.
 * 2. Saved worlds under `worlds/<slug>/` with a valid `world.meta.json`.
 * 3. Game templates under `games/<folder>/` with `game.json` (using isolated save dir `worlds/local-<folder>`).
 */
std::vector<LocalWorldEntry> scanLocalWorlds(const std::filesystem::path& workspaceRoot);

/**
 * Builds the process launch plan for hosting [entry] locally with `--exit-on-stdin-eof`.
 * Prefers the native C++20 `morgana_server_app` binary, then packaged/installed JVM launchers,
 * before falling back to `./gradlew :server-app:run`.
 */
ServerLaunchPlan resolveServerLaunchPlan(
    const std::filesystem::path& workspaceRoot,
    const LocalWorldEntry& entry,
    int tcpPort = 7001,
    int wsPort = 7002,
#ifdef _WIN32
    bool windows = true,
#else
    bool windows = false,
#endif
    const std::filesystem::path& clientExeDir = {}
);

/**
 * Copies a game template (`game.json`, `data/`, `scripts/`, `assets/`, `server.json`) into a new
 * saved world under `worlds/<unique-slug>/` with `world.meta.json`. Rolls back on any failure.
 */
CreateWorldResult createLocalWorldFromTemplate(
    const std::filesystem::path& workspaceRoot,
    const std::string& displayName,
    const std::filesystem::path& templateGameDir,
    std::int64_t nowMillis
);

/**
 * Deletes `worlds/<slug>/` after enforcing safety checks (refuses `"default"`, empty, `.`, `..`,
 * path separators, symlinks escaping `worlds/`, and folders lacking `world.meta.json`).
 */
bool deleteLocalWorld(
    const std::filesystem::path& workspaceRoot,
    const std::string& slug,
    std::string& outError
);

/** Updates `lastPlayedAtMillis` inside `<dataDir>/world.meta.json` when present. */
bool touchWorldLastPlayed(const std::filesystem::path& dataDir, std::int64_t nowMillis);

/** Applies a genre starter module preset (`all`, `rpg`, `roguelike`, `farming`, `action`, `roleplay`) to `<dataDir>/server.json`. */
bool applyGenreModulesToWorld(const std::filesystem::path& dataDir, const std::string& genreTag, std::string& outError);

/** Safely updates the display `name` inside `worlds/<slug>/world.meta.json`. */
bool renameLocalWorld(
    const std::filesystem::path& workspaceRoot,
    const std::string& slug,
    const std::string& newName,
    std::string& outError
);

} // namespace morgana::host
