#include "core_tests_decls.hpp"

void testAssetSync() {
    assert(assets::sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(assets::sha256Hex(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    assert(assets::decodeBase64("aGVsbG8=").value() == "hello");
    assert(!assets::decodeBase64("not!valid").has_value());
    assert(assets::resolveAssetBaseUrl("http://{host}:7002/assets", "play.example", 443, true) == "https://play.example/assets");
    assert(assets::resolveAssetBaseUrl("http://{host}:7002/assets", "127.0.0.1", 7002, false) == "http://127.0.0.1:7002/assets");
    assert(assets::resolveAssetBaseUrl("https://cdn.example/art", "play.example", 7002, false) == "https://cdn.example/art");

    const std::string icon = "icon-bytes";
    const std::string tile = "tile-bytes!";
    nlohmann::json manifest = {{"gameId", "g"}, {"assets", {
        {"icons/1.png", {{"path", "icons/1.png"}, {"sha256", assets::sha256Hex(icon)}, {"sizeBytes", icon.size()}}},
        {"tilesets/1.png", {{"path", "tilesets/1.png"}, {"sha256", assets::sha256Hex(tile)}, {"sizeBytes", tile.size()}}},
        {"bad", {{"path", "../escape.png"}, {"sha256", assets::sha256Hex("x")}, {"sizeBytes", 1}}},
        {"worse", {{"path", "icons/2.png"}, {"sha256", "../../nothex"}, {"sizeBytes", 1}}}}}};
    const auto entries = assets::parseManifest(manifest);
    assert(entries.size() == 2 && entries[0].path == "icons/1.png");

    const auto dir = std::filesystem::temp_directory_path() / "morgana_asset_sync_test";
    std::filesystem::remove_all(dir);
    assets::AssetLibrary library;
    library.setCacheDir(dir.string());
    library.useServer();
    library.setManifest(entries);
    assert(library.resolve("icons/1.png").empty());

    // One batch for both; the server leaves the second out, so it is asked for on its own.
    assets::AssetSync sync;
    sync.start(library, entries, "http://x/assets/", true);
    assert(sync.totalFiles() == 2);
    assert(sync.nextUrl().value() == "http://x/assets/_batch?p=icons/1.png&p=tilesets/1.png");
    assert(!sync.nextUrl().has_value());
    const auto number = [](std::uint32_t v) {
        std::string s;
        for (int shift = 24; shift >= 0; shift -= 8) s += static_cast<char>((v >> shift) & 0xFF);
        return s;
    };
    sync.deliver(library, true, "MAB1" + number(2) + number(static_cast<std::uint32_t>(icon.size())) + icon + number(0xFFFFFFFFu));
    assert(sync.doneFiles() == 1 && sync.busy());
    assert(sync.nextUrl().value() == "http://x/assets/tilesets/1.png");
    sync.deliver(library, true, "tampered!!!");  // right length, wrong hash
    assert(sync.failedFiles() == 1 && !sync.busy());
    assert(!library.resolve("icons/1.png").empty() && library.resolve("tilesets/1.png").empty());

    // The next visit asks only for what is missing.
    sync.start(library, entries, "http://x/assets", false);
    assert(sync.totalFiles() == 1);
    sync.nextUrl();
    sync.deliver(library, true, tile);
    assert(!library.resolve("tilesets/1.png").empty());

    // Another server's manifest does not see these files, and a local folder is used only offline.
    library.useServer();
    assert(library.resolve("icons/1.png").empty());
    library.useLocal("game");
    assert(library.resolve("icons/1.png") == "game/assets/icons/1.png");
    std::filesystem::remove_all(dir);
}

void testCombatJuiceFeedback() {
    state::WorldState ws;
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_map_snapshot",
        "mapRefs": [{"id": 1, "revision": 1}],
        "serverTick": 100,
        "players": [],
        "npcs": [{"instanceId": "m1", "npcId": 2, "name": "Slime", "spriteId": 3, "tileX": 10, "tileY": 10, "hp": 50, "maxHp": 50, "alive": true}]
    })"), 0);
    assert(ws.npcs.at("m1").hitFlashSec == 0.0f);
    assert(ws.particles.empty());

    // Damaging NPC triggers hit-flash and hit sparks
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {"instanceId": "m1", "npcId": 2, "name": "Slime", "spriteId": 3, "tileX": 10, "tileY": 10, "hp": 35, "maxHp": 50, "alive": true}
    })"), 10);
    assert(ws.npcs.at("m1").hitFlashSec > 0.0f);
    assert(!ws.particles.empty());

    // Killing NPC spawns death burst and requests hit-stop + shake
    ws.particles.clear();
    ws.pendingHitStopSec = 0.0f;
    ws.pendingShake = 0.0f;
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {"instanceId": "m1", "npcId": 2, "name": "Slime", "spriteId": 3, "tileX": 10, "tileY": 10, "hp": 0, "maxHp": 50, "alive": false}
    })"), 20);
    assert(ws.particles.size() >= 10);
    assert(ws.pendingHitStopSec > 0.0f);
    assert(ws.pendingShake > 0.0f);

    // Stepping expires hit-flash and particles cleanly
    for (int i = 0; i < 20; ++i) {
        ws.stepInterpolation(0.05f);
    }
    assert(ws.npcs.at("m1").hitFlashSec == 0.0f);
    assert(ws.particles.empty());
}
