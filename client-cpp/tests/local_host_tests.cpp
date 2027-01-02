#include "core_tests_decls.hpp"
#include "host/LocalWorldCatalog.hpp"

#include <chrono>
#include <fstream>

namespace {

std::filesystem::path makeTempDir(const std::string& label) {
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = std::filesystem::temp_directory_path() /
                     ("morgana_local_host_test_" + label + "_" + std::to_string(now));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

} // namespace

void testLocalWorldCatalog() {
    using namespace morgana::host;
    namespace fs = std::filesystem;

    // 1. Slugify rules match WorldLibrary.kt
    assert(slugifyWorldName("My Awesome Realm!") == "my-awesome-realm");
    assert(slugifyWorldName("  ---  ") == "world");
    assert(slugifyWorldName("default") == "world");
    assert(slugifyWorldName("Default") == "world");
    assert(slugifyWorldName("Camp_42") == "camp-42");

    const fs::path root = makeTempDir("catalog");
    // Build a realistic isolated workspace (never touching repo games/ or server-data/).
    writeFile(root / "games" / "sample" / "game.json", R"({"name":"Sample Quest","description":"A test template."})");
    writeFile(root / "games" / "sample" / "data" / "maps" / "map_001.json", "{}");
    writeFile(root / "games" / "sample" / "data" / "maps" / "map_002.json", "{}");
    writeFile(root / "games" / "sample" / "scripts" / "init.lua", "-- ok\n");
    writeFile(root / "games" / "sample" / "assets" / "readme.txt", "art");
    writeFile(root / "games" / "sample" / "server.json", R"({"schemaVersion":1})");

    writeFile(root / "server-data" / "world" / "maps" / "map_001.json", "{}");

    writeFile(root / "worlds" / "alpha" / "world.meta.json",
              R"({"name":"Alpha Realm","origin":"game:sample","createdAtMillis":100})");
    writeFile(root / "worlds" / "alpha" / "data" / "maps" / "map_001.json", "{}");
    // Directory without world.meta.json must be ignored by scanLocalWorlds.
    writeFile(root / "worlds" / "untracked" / "data" / "maps" / "map_001.json", "{}");

    // 2. detectWorkspaceRoot walks up from nested build directory
    const fs::path nested = root / "client-cpp" / "build" / "bin";
    fs::create_directories(nested);
    assert(fs::weakly_canonical(detectWorkspaceRoot(nested)) == fs::weakly_canonical(root));

    // 3. scanLocalWorlds finds default, saved worlds, and templates with isolated save dirs
    const auto entries = scanLocalWorlds(root);
    assert(entries.size() == 3);
    assert(entries[0].isDefault && entries[0].id == "default" && entries[0].mapCount == 1);
    assert(entries[1].kind == LocalEntryKind::SAVED_WORLD && entries[1].id == "alpha" && entries[1].name == "Alpha Realm");
    assert(entries[1].mapCount == 1);
    assert(entries[2].kind == LocalEntryKind::GAME_TEMPLATE && entries[2].id == "sample" && entries[2].name == "Sample Quest");
    assert(entries[2].mapCount == 2);
    assert(entries[2].dataDir == root / "worlds" / "local-sample");
    assert(entries[2].gameDir == root / "games" / "sample");

    // 4. resolveServerLaunchPlan prefers native morgana_server_app, then packaged launcher, over gradlew fallback
    writeFile(root / "gradlew.bat", "@echo off\n");
    const auto gradlePlan = resolveServerLaunchPlan(root, entries[2], 7011, 7012, /*windows=*/true);
    assert(gradlePlan.valid && gradlePlan.isGradleFallback && !gradlePlan.isNativeServer);
    assert(gradlePlan.tcpPort == 7011 && gradlePlan.wsPort == 7012);
    assert(gradlePlan.args.size() == 3);
    assert(gradlePlan.args[2].find("--exit-on-stdin-eof") != std::string::npos);
    assert(gradlePlan.args[2].find("--game") != std::string::npos);

    writeFile(root / "server" / "bin" / "server-app.bat", "@echo off\n");
    const auto binPlan = resolveServerLaunchPlan(root, entries[1], 7001, 7002, /*windows=*/true);
    assert(binPlan.valid && !binPlan.isGradleFallback && !binPlan.isNativeServer);
    assert(binPlan.executable.find("server-app.bat") != std::string::npos);
    bool hasEofFlag = false;
    bool hasGameFlag = false;
    for (const auto& a : binPlan.args) {
        if (a == "--exit-on-stdin-eof") hasEofFlag = true;
        if (a == "--game") hasGameFlag = true;
    }
    assert(hasEofFlag);
    assert(!hasGameFlag); // self-contained saved world needs no --game flag

    // Native C++20 server binary takes precedence over packaged JVM launcher and gradlew
    writeFile(root / "build" / "cpp" / "engine-server" / "morgana_server_app.exe", "mz");
    const auto nativeTplPlan = resolveServerLaunchPlan(root, entries[2], 7021, 7022, /*windows=*/true);
    assert(nativeTplPlan.valid && !nativeTplPlan.isGradleFallback && nativeTplPlan.isNativeServer);
    assert(nativeTplPlan.executable.find("morgana_server_app.exe") != std::string::npos);
    bool natPort = false, natWs = false, natData = false, natGame = false, natEof = false;
    for (const auto& a : nativeTplPlan.args) {
        if (a == "--port") natPort = true;
        if (a == "--ws-port") natWs = true;
        if (a == "--data") natData = true;
        if (a == "--game") natGame = true;
        if (a == "--exit-on-stdin-eof") natEof = true;
    }
    assert(natPort && natWs && natData && natGame && natEof);

    // Sibling native binary in clientExeDir takes precedence over build/cpp/engine-server/
    const fs::path siblingDir = root / "dist" / "client";
    writeFile(siblingDir / "morgana_server_app.exe", "mz");
    const auto siblingPlan = resolveServerLaunchPlan(root, entries[1], 7031, 7032, /*windows=*/true, siblingDir);
    assert(siblingPlan.valid && siblingPlan.isNativeServer && !siblingPlan.isGradleFallback);
    assert(fs::weakly_canonical(fs::path(siblingPlan.executable)) ==
           fs::weakly_canonical(siblingDir / "morgana_server_app.exe"));

    // POSIX naming resolves morgana_server_app without .exe
    const fs::path posixSibling = root / "dist" / "posix";
    writeFile(posixSibling / "morgana_server_app", "#!/bin/sh\n");
    const auto posixPlan = resolveServerLaunchPlan(root, entries[1], 7041, 7042, /*windows=*/false, posixSibling);
    assert(posixPlan.valid && posixPlan.isNativeServer && !posixPlan.isGradleFallback);
    assert(posixPlan.executable.find("morgana_server_app") != std::string::npos);
    assert(posixPlan.executable.find(".exe") == std::string::npos);

    // detectWorkspaceRoot detects a standalone bundle dir containing morgana_server_app.exe
    const fs::path standaloneBundle = makeTempDir("standalone");
    writeFile(standaloneBundle / "morgana_server_app.exe", "mz");
    const fs::path bundleSub = standaloneBundle / "sub";
    fs::create_directories(bundleSub);
    assert(fs::weakly_canonical(detectWorkspaceRoot(bundleSub)) == fs::weakly_canonical(standaloneBundle));
    std::error_code cleanupEc;
    fs::remove_all(standaloneBundle, cleanupEc);

    // 5. createLocalWorldFromTemplate copies files, creates unique slugs, skips dotfiles
    writeFile(root / "games" / "sample" / "data" / ".hidden.tmp", "skip");
    const auto created1 = createLocalWorldFromTemplate(root, "Alpha Realm", root / "games" / "sample", 5000);
    assert(created1.ok);
    assert(created1.entry.id == "alpha-realm");
    assert(fs::is_regular_file(created1.entry.dataDir / "game.json"));
    assert(fs::is_regular_file(created1.entry.dataDir / "world.meta.json"));
    assert(fs::is_regular_file(created1.entry.dataDir / "scripts" / "init.lua"));
    assert(!fs::exists(created1.entry.dataDir / "data" / ".hidden.tmp"));
    assert(created1.entry.mapCount == 2);

    const auto created2 = createLocalWorldFromTemplate(root, "Alpha Realm", root / "games" / "sample", 6000);
    assert(created2.ok && created2.entry.id == "alpha-realm-2");

    assert(touchWorldLastPlayed(created1.entry.dataDir, 9999));
    const auto rescanned = scanLocalWorlds(root);
    bool sawTouch = false;
    for (const auto& e : rescanned) {
        if (e.id == "alpha-realm" && e.lastPlayedAtMillis == 9999) sawTouch = true;
    }
    assert(sawTouch);

    // 6. deleteLocalWorld safety checks
    std::string delErr;
    assert(!deleteLocalWorld(root, "default", delErr));
    assert(!deleteLocalWorld(root, "../games", delErr));
    assert(!deleteLocalWorld(root, "untracked", delErr));
    assert(deleteLocalWorld(root, "alpha-realm-2", delErr));
    assert(!fs::exists(root / "worlds" / "alpha-realm-2"));

    std::error_code ec;
    fs::remove_all(root, ec);
}

void testWave3NoCodeCommandsAndWizard() {
    // 1. New EventCommands exist in catalog, makeDefaultCommand, and describeCommand
    const auto& cat = editor::eventCommandCatalog();
    for (const char* pkt : {"floating_text", "damage_player", "consume_vital", "set_tile", "restore_tile"}) {
        bool found = false;
        for (const auto& entry : cat) {
            if (std::string(entry.pktType) == pkt) { found = true; break; }
        }
        assert(found);
        const auto def = editor::makeDefaultCommand(pkt);
        assert(def.value("pkt", "") == pkt);
        assert(!editor::describeCommand(def).empty());
    }

    // 2. Desktop Local Worlds genre starter + renameLocalWorld in temp dir
    const auto tmpRoot = makeTempDir("wave3");
    const auto worldDir = tmpRoot / "worlds" / "my-dungeon";
    writeFile(worldDir / "world.meta.json", R"({"name":"Old Name"})");
    std::string err;
    assert(host::applyGenreModulesToWorld(worldDir, "roguelike", err));
    {
        std::ifstream in(worldDir / "server.json");
        nlohmann::json cfg = nlohmann::json::parse(in);
        assert(cfg["modules"]["instancing"] == true);
        assert(cfg["modules"]["boons"] == true);
        assert(cfg["modules"]["farming"] == false);
    }
    assert(host::renameLocalWorld(tmpRoot, "my-dungeon", "Starkeep", err));
    {
        std::ifstream in(worldDir / "world.meta.json");
        nlohmann::json meta = nlohmann::json::parse(in);
        assert(meta["name"] == "Starkeep");
    }
    std::error_code ec;
    std::filesystem::remove_all(tmpRoot, ec);
}
