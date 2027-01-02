#include "core_tests_decls.hpp"

#include "editor/TilesetRules.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "offline/OfflineWorldHost.hpp"
#include "world/GameClock.hpp"

#include <atomic>
#include <fstream>
#include <sstream>

namespace {

struct TempDirGuard {
    std::filesystem::path path;
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void writeFile(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    assert(out.good());
    out << content;
}

std::filesystem::path makeTempGameDir() {
    static std::atomic<int> counter{0};
    const auto base = std::filesystem::temp_directory_path() /
                      ("morgana_offline_test_" + std::to_string(counter.fetch_add(1)));
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    std::filesystem::create_directories(base);

    const nlohmann::json gameJson = {
        {"schemaVersion", 1},
        {"engineApi", "1"},
        {"id", "offline-test"},
        {"name", "Offline Test"},
        {"attributes", nlohmann::json::array({
            {{"id", "str"}, {"name", "Strength"}, {"short", "STR"}, {"base", 10}, {"floor", 1}, {"cap", nullptr}, {"allocatable", true}},
            {{"id", "agi"}, {"name", "Agility"}, {"short", "AGI"}, {"base", 10}, {"floor", 1}, {"cap", nullptr}, {"allocatable", true}},
            {{"id", "int"}, {"name", "Intelligence"}, {"short", "INT"}, {"base", 10}, {"floor", 1}, {"cap", nullptr}, {"allocatable", true}},
            {{"id", "vit"}, {"name", "Vitality"}, {"short", "VIT"}, {"base", 10}, {"floor", 1}, {"cap", nullptr}, {"allocatable", true}}
        })},
        {"vitals", nlohmann::json::array({
            {{"id", "hp"}, {"name", "Health"}, {"short", "HP"}, {"color", "#ef4444"}, {"role", "life"}, {"max", "max(10, 50 + level * 10 + vit * 5 + bonus)"}}
        })},
        {"progression", {
            {"maxLevel", 50},
            {"xpTable", nullptr},
            {"xpExpr", "100 * level * level"}
        }},
        {"combat", {
            {"melee", "max(1, a.str * 2 + weapon - d.vit)"},
            {"ranged", "max(1, a.agi * 2 + weapon + ammo - d.agi)"},
            {"spell", "raw = max(1, basePower + (scales ? a.int * 2 : 0)); heals ? raw : max(1, raw - d.int / 2)"},
            {"critChanceBp", "clamp(a.agi * 50, 500, 5000)"},
            {"dodgeChanceBp", "clamp(d.agi * 50, 0, 4000)"},
            {"module", "realtime"}
        }},
        {"clock", {
            {"dayLengthTicks", 1200},
            {"daysPerSeason", 7},
            {"seasons", nlohmann::json::array({"Spring", "Summer", "Autumn", "Winter"})},
            {"startTimePermille", 350},
            {"dayNight", true}
        }}
    };
    writeFile(base / "game.json", gameJson.dump(2));

    nlohmann::json cells = nlohmann::json::array();
    for (int i = 0; i < 100; ++i) {
        cells.push_back(nlohmann::json::object());
    }
    const nlohmann::json mapJson = {
        {"id", 1},
        {"name", "Test Clearing"},
        {"width", 10},
        {"height", 10},
        {"cells", cells},
        {"npcSpawns", nlohmann::json::array({
            {{"slotIndex", 0}, {"npcId", 1}, {"spawnX", 7}, {"spawnY", 7}}
        })},
        {"schemaVersion", 2}
    };
    writeFile(base / "data/maps/map_001.json", mapJson.dump(2));

    const nlohmann::json classJson = {
        {"id", 1},
        {"name", "Explorer"},
        {"description", "Neutral test class"},
        {"spriteIds", nlohmann::json::array({1})},
        {"baseAttributes", {{"str", 12}}},
        {"startMapId", 1},
        {"startX", 2},
        {"startY", 2},
        {"schemaVersion", 2}
    };
    writeFile(base / "data/classes/class_001.json", classJson.dump(2));

    const nlohmann::json npcJson = {
        {"id", 1},
        {"name", "Scout"},
        {"spriteId", 2},
        {"behavior", "PASSIVE"},
        {"level", 1},
        {"schemaVersion", 2}
    };
    writeFile(base / "data/npcs/npc_001.json", npcJson.dump(2));

    const std::string luaSrc =
        "local count = 0\n"
        "register.tick({\n"
        "  every = 1,\n"
        "  run = function(w)\n"
        "    count = count + 1\n"
        "    if count == 3 then\n"
        "      w.broadcast('lua-tick-3')\n"
        "    end\n"
        "  end\n"
        "})\n";
    writeFile(base / "scripts/tick_probe.lua", luaSrc);

    return base;
}

void testSharedDomainDeduplication() {
    // VisibilityFog delegates shadowcasting to GridVisibility::computeFov.
    render::VisibilityFog fog;
    auto isOpaque = [](int x, int y) { return x == 5 && y >= 2 && y <= 6; };
    fog.update(1, 10, 10, 1, 0, 2, 4, 6, isOpaque);
    assert(fog.tileState(2, 4) == render::VisibilityFog::kVisible);
    assert(fog.tileState(4, 4) == render::VisibilityFog::kVisible);
    assert(fog.tileState(5, 4) == render::VisibilityFog::kVisible); // Wall face itself is visible.
    assert(fog.tileState(7, 4) == render::VisibilityFog::kUnseen);  // Shadowed behind wall.
    // Moving origin degrades previously visible tiles to remembered.
    fog.update(1, 10, 10, 1, 0, 0, 0, 0, isOpaque);
    assert(fog.tileState(0, 0) == render::VisibilityFog::kVisible);
    assert(fog.tileState(2, 4) == render::VisibilityFog::kRemembered);

    // GameClock delegates calendar math to morgana::domain::game::WorldClock.
    const auto clock = world::parseGameClock(nlohmann::json{
        {"dayLengthTicks", 1000},
        {"daysPerSeason", 4},
        {"seasons", {"Spring", "Summer", "Autumn", "Winter"}},
        {"startTimePermille", 250},
        {"dayNight", true}
    });
    assert(clock.present);
    domain::game::ClockDefinition def;
    def.dayLengthTicks = 1000;
    def.daysPerSeason = 4;
    def.seasons = {"Spring", "Summer", "Autumn", "Winter"};
    def.startTimePermille = 250;
    def.dayNight = true;
    const domain::game::WorldClock domainClock(def);
    for (long long tick : {0LL, 200LL, 600LL, 4500LL}) {
        const auto ct = clock.at(tick);
        const auto dt = domainClock.at(tick);
        assert(ct.day == dt.day);
        assert(ct.dayOfSeason == dt.dayOfSeason);
        assert(ct.seasonIndex == dt.seasonIndex);
        assert(ct.seasonName == dt.seasonName);
        assert(ct.year == dt.year);
        assert(ct.timeOfDayPermille == dt.timeOfDayPermille);
        assert(ct.light == dt.light);
        assert(ct.clockText() == dt.clockText());
    }

    // TilesetRules delegates autotile masks to morgana::domain::map::Autotiler.
    assert(editor::TilesetRules::blob47Masks().size() == 47);
    assert(editor::TilesetRules::cardinal16Masks().size() == 16);
    assert(editor::TilesetRules::blob47Masks() == domain::map::Autotiler::blob47Masks());
    assert(editor::TilesetRules::cardinal16Masks() == domain::map::Autotiler::cardinal16Masks());
    for (int m = 0; m < 256; ++m) {
        assert(editor::TilesetRules::canonicalBlobMask(m) == domain::map::Autotiler::canonicalBlob(m));
    }
}

void runScriptedSession(
    offline::OfflineWorldHost& host,
    const std::filesystem::path& gameDir,
    std::int64_t seed,
    state::WorldState& ws,
    bool& sawAuth,
    bool& sawMap,
    bool& sawChar,
    bool& sawPong,
    bool& sawLuaTick
) {
    const auto load = host.loadGameDir(gameDir, "Aria", 1, seed);
    assert(load.ok);
    assert(load.loadedScripts == 1);
    assert(load.startMapId == 1);
    assert(host.isLoaded());
    assert(host.scriptsHealthy());

    auto drainInto = [&](std::uint64_t nowMs) {
        for (const auto& jsonStr : host.drainServerJson()) {
            const auto pkt = protocol::decodeServerJson(jsonStr);
            if (const auto* auth = std::get_if<protocol::AuthResultPacket>(&pkt)) {
                assert(auth->success);
                sawAuth = true;
            } else if (std::holds_alternative<protocol::MapStateSnapshotPacket>(pkt)) {
                sawMap = true;
            } else if (std::holds_alternative<protocol::CharacterSyncPacket>(pkt)) {
                sawChar = true;
            } else if (const auto* pong = std::get_if<protocol::PongPacket>(&pkt)) {
                assert(pong->clientTimestampMs == 777);
                sawPong = true;
            } else if (const auto* chat = std::get_if<protocol::ChatBroadcastPacket>(&pkt)) {
                if (chat->message.find("lua-tick-3") != std::string::npos) {
                    sawLuaTick = true;
                }
            }
            ws.apply(pkt, nowMs);
        }
    };

    drainInto(0);
    assert(sawAuth && sawMap && sawChar);
    assert(ws.localPlayer() != nullptr);
    assert(static_cast<int>(ws.localPlayer()->targetX) == 2);
    assert(static_cast<int>(ws.localPlayer()->targetY) == 2);

    assert(host.sendClientJson(protocol::encodeClientJson(protocol::PingPacket{777})));
    drainInto(10);
    assert(sawPong);

    // Move right (x: 2 -> 3).
    protocol::MoveInputPacket moveRight;
    moveRight.direction = protocol::Direction::RIGHT;
    moveRight.mode = protocol::MovementMode::GRID_LOCKED;
    moveRight.seq = 1;
    assert(host.sendClientJson(protocol::encodeClientJson(moveRight)));
    drainInto(20);
    assert(ws.localPlayer() != nullptr);
    assert(static_cast<int>(ws.localPlayer()->targetX) == 3);
    assert(static_cast<int>(ws.localPlayer()->targetY) == 2);

    // Step 5 deterministic ticks; Lua tick_probe emits "lua-tick-3" on tick 3.
    for (int t = 1; t <= 5; ++t) {
        host.step(50);
        drainInto(static_cast<std::uint64_t>(20 + t * 50));
    }
    assert(host.currentTick() == 5);
    assert(host.scriptsHealthy());
    assert(sawLuaTick);

    // Hotbar update emits CharacterSync.
    bool sawHotbarSync = false;
    assert(host.sendClientJson(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{0, "ITEM", 42})));
    for (const auto& jsonStr : host.drainServerJson()) {
        const auto pkt = protocol::decodeServerJson(jsonStr);
        if (std::holds_alternative<protocol::CharacterSyncPacket>(pkt)) sawHotbarSync = true;
        ws.apply(pkt, 300);
    }
    assert(sawHotbarSync);

    // Chat echoes back as ChatBroadcast.
    bool sawChatEcho = false;
    assert(host.sendClientJson(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "hello offline"})));
    for (const auto& jsonStr : host.drainServerJson()) {
        const auto pkt = protocol::decodeServerJson(jsonStr);
        if (const auto* chat = std::get_if<protocol::ChatBroadcastPacket>(&pkt)) {
            if (chat->message == "hello offline") sawChatEcho = true;
        }
        ws.apply(pkt, 310);
    }
    assert(sawChatEcho);

    // CustomAction and JumpTo dispatch cleanly without crashing.
    assert(host.sendClientJson(protocol::encodeClientJson(protocol::CustomActionPacket{"scout", {}})));
    assert(host.sendClientJson(protocol::encodeClientJson(protocol::JumpToPacket{4, 4})));
    drainInto(320);
}

} // namespace

void testOfflineWorldHost() {
    testSharedDomainDeduplication();

    TempDirGuard temp{makeTempGameDir()};

    offline::OfflineWorldHost hostA;
    state::WorldState wsA;
    bool aAuth = false, aMap = false, aChar = false, aPong = false, aLua = false;
    runScriptedSession(hostA, temp.path, 0x12345678LL, wsA, aAuth, aMap, aChar, aPong, aLua);

    offline::OfflineWorldHost hostB;
    state::WorldState wsB;
    bool bAuth = false, bMap = false, bChar = false, bPong = false, bLua = false;
    runScriptedSession(hostB, temp.path, 0x12345678LL, wsB, bAuth, bMap, bChar, bPong, bLua);

    const std::string hashA = hostA.stateHash();
    const std::string hashB = hostB.stateHash();
    assert(hashA.size() == 16);
    assert(hashA == hashB);
}
