#include "test_harness.hpp"

#include "morgana/domain/map/MapPatch.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/server/AdminApi.hpp"
#include "morgana/server/AdminToken.hpp"
#include "morgana/server/ContentTool.hpp"
#include "morgana/server/CoordinatorAdminBackend.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/GameWiki.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/server/ServerConsoleCommands.hpp"
#include "morgana/server/ServerLogBuffer.hpp"
#include "morgana/server/ServerStressTool.hpp"
#include "morgana/server/TiledCommands.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("morgana_s4a3_" + tag + "_" + std::to_string(stamp));
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::string bodyStr(const morgana::server::admin::AdminResponse& r) {
    return std::string(r.body.begin(), r.body.end());
}

std::vector<uint8_t> makeMinimalPng(uint32_t w, uint32_t h) {
    auto be32 = [](std::vector<uint8_t>& out, uint32_t v) {
        out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(v & 0xFF));
    };
    auto chunk = [&](std::vector<uint8_t>& out, const char* tag, const std::vector<uint8_t>& data) {
        be32(out, static_cast<uint32_t>(data.size()));
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(tag[i]));
        out.insert(out.end(), data.begin(), data.end());
        be32(out, 0);
    };
    std::vector<uint8_t> bytes = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    be32(ihdr, w); be32(ihdr, h);
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(bytes, "IHDR", ihdr);
    chunk(bytes, "IDAT", {0x78, 0x9C, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01});
    chunk(bytes, "IEND", {});
    return bytes;
}

} // namespace

void runAdminToolsTests(morgana::test::TestContext& ctx) {
    using namespace morgana::server;
    using namespace morgana::server::admin;
    using namespace morgana::server::wiki;
    using namespace morgana::server::tools;
    using namespace morgana::persistence;
    using namespace morgana::protocol;
    using namespace morgana::domain;

    morgana::test::runTest(ctx, "AdminToken generate, env override & file persistence", [&]() {
        TempDir tmp("token");
        const std::string gen = AdminToken::generate();
        MORGANA_CHECK_EQ(gen.size(), static_cast<size_t>(64));

        const std::string envTok = AdminToken::loadOrCreate(tmp.path, std::string("super-secret-token-1234"), false);
        MORGANA_CHECK_EQ(envTok, std::string("super-secret-token-1234"));

        const std::string created = AdminToken::loadOrCreate(tmp.path, std::nullopt, false);
        MORGANA_CHECK_EQ(created.size(), static_cast<size_t>(64));
        MORGANA_CHECK(fs::exists(AdminToken::fileIn(tmp.path)));
        const std::string reloaded = AdminToken::loadOrCreate(tmp.path, std::nullopt, false);
        MORGANA_CHECK_EQ(reloaded, created);
    });

    morgana::test::runTest(ctx, "AdminApi auth, rate limit, panel CSP, accounts, content rollback, modules, assets, world, patch & console", [&]() {
        TempDir tmp("api");
        const auto gameDir = tmp.path / "game";
        GameScaffolder::scaffold(gameDir, "Admin Test");
        MorganaDataStore store(gameDir, PlayerDataBackend::JSON, gameDir);
        int64_t nowMs = 1'700'000'000'000LL;
        MorganaWorldCoordinator::Options opts;
        opts.wallClockMillis = [&]() { return nowMs; };
        MorganaWorldCoordinator coord(store, nullptr, std::move(opts));
        CoordinatorAdminBackend backend(coord);
        ServerLogBuffer logBuf;
        const std::string token = "test-admin-token-0123456789abcdef";
        const std::string auth = "Bearer " + token;
        AdminApi api(
            backend, token, [&]() { return nowMs; },
            [](const std::string& name) -> std::optional<std::vector<uint8_t>> {
                if (name == "index.html") {
                    const std::string html = "<html>admin</html>";
                    return std::vector<uint8_t>(html.begin(), html.end());
                }
                return std::nullopt;
            },
            &logBuf, nullptr
        );

        // Panel static file + CSP header
        const auto panel = api.handle("GET", "/", "", std::nullopt, "127.0.0.1");
        MORGANA_CHECK_EQ(panel.status, 200);
        MORGANA_CHECK(panel.headers.contains("Content-Security-Policy"));
        MORGANA_CHECK(panel.headers.contains("X-Frame-Options"));

        // 401 -> 429 lockout after 10 failures
        for (int i = 0; i < AdminApi::kMaxAuthFailures; ++i) {
            const auto fail = api.handle("GET", "/api/status", "", "Bearer wrong", "198.51.100.7");
            MORGANA_CHECK_EQ(fail.status, 401);
        }
        MORGANA_CHECK_EQ(api.handle("GET", "/api/status", "", auth, "198.51.100.7").status, 429);

        // /api/status
        const auto st = api.handle("GET", "/api/status", "", auth, "127.0.0.1");
        MORGANA_CHECK_EQ(st.status, 200);
        const auto stJson = json::parse(bodyStr(st));
        MORGANA_CHECK_EQ(stJson.at("protocolVersion").get<int>(), kProtocolVersion);
        MORGANA_CHECK(stJson.at("maps").get<int>() >= 1);

        // Create account & character
        MORGANA_CHECK_EQ(api.handle("POST", "/api/accounts", R"({"username":"OpUser","password":"secret"})", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("POST", "/api/characters", R"({"account":"OpUser","name":"OpHero","classId":1})", auth, "127.0.0.1").status, 200);
        const auto chars = json::parse(bodyStr(api.handle("GET", "/api/characters?account=OpUser", "", auth, "127.0.0.1")));
        MORGANA_CHECK_EQ(chars.size(), static_cast<size_t>(1));

        // Content GET/PUT + rollback on invalid JSON
        const auto itemDoc = api.handle("GET", "/api/content/items/1", "", auth, "127.0.0.1");
        MORGANA_CHECK_EQ(itemDoc.status, 200);
        const auto badPut = api.handle("PUT", "/api/content/items/1", "{bad json", auth, "127.0.0.1");
        MORGANA_CHECK_EQ(badPut.status, 400);
        MORGANA_CHECK_EQ(bodyStr(api.handle("GET", "/api/content/items/1", "", auth, "127.0.0.1")), bodyStr(itemDoc));

        // Modules & schemas & playability
        const auto mods = json::parse(bodyStr(api.handle("GET", "/api/modules", "", auth, "127.0.0.1")));
        MORGANA_CHECK(mods.at("modules").size() >= 40);
        MORGANA_CHECK_EQ(api.handle("GET", "/api/schemas/game", "", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("GET", "/api/lint/playability", "", auth, "127.0.0.1").status, 200);

        // Assets PNG upload
        const std::string pngB64 = Base64Codec::encode(makeMinimalPng(32, 32));
        json uploadBody = {{"kind", "ICON"}, {"assetId", 77}, {"pngBase64", pngB64}};
        MORGANA_CHECK_EQ(api.handle("POST", "/api/assets/upload", uploadBody.dump(), auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("GET", "/api/assets/icons/77.png", "", auth, "127.0.0.1").status, 200);

        // World state, text, advance-ticks, snapshot/restore, weather
        MORGANA_CHECK_EQ(api.handle("GET", "/api/world/state", "", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("PUT", "/api/world/text", R"({"key":"motto","value":"hello"})", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("POST", "/api/sim/snapshot", R"({"name":"cp1"})", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("POST", "/api/world/advance-ticks", R"({"ticks":5})", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("POST", "/api/sim/restore", R"({"name":"cp1"})", auth, "127.0.0.1").status, 200);
        MORGANA_CHECK_EQ(api.handle("POST", "/api/world/weather", R"({"mapId":1,"weather":"RAIN"})", auth, "127.0.0.1").status, 200);

        // Lua eval dry-run
        const auto luaRes = json::parse(bodyStr(api.handle("POST", "/api/lua/eval", R"({"code":"return 40 + 2","dryRun":true})", auth, "127.0.0.1")));
        MORGANA_CHECK(luaRes.at("ok").get<bool>());
        MORGANA_CHECK_EQ(luaRes.at("returnValue").get<std::string>(), std::string("42"));

        // Map patch dry-run -> apply -> undo
        json patchReq = {
            {"dryRun", false},
            {"patch", {
                {"description", "block tile"},
                {"ops", json::array({{
                    {"_type", "set_attribute"},
                    {"mapId", 1}, {"x", 2}, {"y", 2}, {"w", 1}, {"h", 1},
                    {"attribute", {{"_type", "blocked"}}}
                }})}
            }}
        };
        const auto patchRes = json::parse(bodyStr(api.handle("POST", "/api/maps/patch", patchReq.dump(), auth, "127.0.0.1")));
        MORGANA_CHECK(patchRes.at("applied").get<bool>());
        const std::string undoId = patchRes.at("undoId").get<std::string>();
        MORGANA_CHECK(!undoId.empty());
        const auto undoRes = json::parse(bodyStr(api.handle("POST", "/api/maps/undo", json{{"undoId", undoId}}.dump(), auth, "127.0.0.1")));
        MORGANA_CHECK(undoRes.at("applied").get<bool>());

        // Console + logs
        const auto con = json::parse(bodyStr(api.handle("POST", "/api/console", R"({"command":"status"})", auth, "127.0.0.1")));
        MORGANA_CHECK(con.at("ok").get<bool>());
        const auto logs = json::parse(bodyStr(api.handle("GET", "/api/logs", "", auth, "127.0.0.1")));
        MORGANA_CHECK(logs.at("available").get<bool>());
        MORGANA_CHECK(!logs.at("entries").empty());

        // ServerConsoleCommands tokenizer
        const auto toks = ServerConsoleCommands::tokenize(R"(kick "Alice Smith" 'being loud')");
        MORGANA_CHECK_EQ(toks.size(), static_cast<size_t>(3));
        MORGANA_CHECK_EQ(toks[1], std::string("Alice Smith"));
        MORGANA_CHECK_EQ(toks[2], std::string("being loud"));

        coord.close();
        store.close();
    });

    morgana::test::runTest(ctx, "GameWiki builds pages, balance report, search index & valid PNG map", [&]() {
        TempDir tmp("wiki");
        const auto gameDir = tmp.path / "game";
        GameScaffolder::scaffold(gameDir, "Wiki Test");
        const auto game = GameDefinitionLoader::load(gameDir).game;
        const auto cat = ContentLoader::load(gameDir / "data").catalog;
        GameWiki wiki(game, cat);
        const auto& pages = wiki.pages();
        MORGANA_CHECK(pages.contains("index.html"));
        MORGANA_CHECK(pages.contains("balance.html"));
        MORGANA_CHECK(pages.contains("search-index.js"));
        MORGANA_CHECK(pages.contains("wiki.css"));
        MORGANA_CHECK(pages.contains("wiki.js"));
        MORGANA_CHECK(pages.contains("map-1.png"));
        const auto dims = GameAssets::pngSize(pages.at("map-1.png"));
        MORGANA_CHECK(dims.has_value());
        MORGANA_CHECK(dims->first >= 10 && dims->second >= 10);
    });

    morgana::test::runTest(ctx, "TiledCommands round-trip, ContentTool & ServerStressTool", [&]() {
        TempDir tmp("tools");
        const auto gameDir = tmp.path / "game";
        std::ostringstream out, err;

        MORGANA_CHECK_EQ(runContentTool({"new-game", "--name", "Tool Test", "--dir", gameDir.string()}, out, err), 0);
        MORGANA_CHECK_EQ(runContentTool({"validate", "--game", gameDir.string()}, out, err), 0);
        MORGANA_CHECK_EQ(runContentTool({"playability", "--game", gameDir.string()}, out, err), 0);
        MORGANA_CHECK_EQ(runContentTool({"validate-scripts", "--game", gameDir.string()}, out, err), 0);
        MORGANA_CHECK_EQ(runContentTool({"validate-art", "--game", gameDir.string()}, out, err), 0);

        const auto wikiOut = tmp.path / "wiki";
        MORGANA_CHECK_EQ(runContentTool({"game-wiki", "--game", gameDir.string(), "--out", wikiOut.string()}, out, err), 0);
        MORGANA_CHECK(fs::exists(wikiOut / "index.html"));

        const auto schemaOut = tmp.path / "schemas";
        MORGANA_CHECK_EQ(runContentTool({"schema", "--out", schemaOut.string()}, out, err), 0);
        MORGANA_CHECK(fs::exists(schemaOut / "game.schema.json"));

        const auto tiledOut = tmp.path / "tiled";
        MORGANA_CHECK_EQ(tiledExportCommand(gameDir, {1}, tiledOut, out, err), 0);
        const auto tmj = tiledOut / "map_001.tmj";
        MORGANA_CHECK(fs::exists(tmj));
        MORGANA_CHECK_EQ(tiledImportCommand(gameDir, tmj, std::nullopt, false, out, err), 0);
        // Second import without re-export fails revision check unless --force
        MORGANA_CHECK_EQ(tiledImportCommand(gameDir, tmj, std::nullopt, false, out, err), 1);
        MORGANA_CHECK_EQ(tiledImportCommand(gameDir, tmj, std::nullopt, true, out, err), 0);

        const auto sopts = parseStressArgs({"--counts", "10,20", "--ticks", "5", "--layout", "clumped", "--wire", "cbor", "--cap", "8"});
        MORGANA_CHECK_EQ(sopts.counts.size(), static_cast<size_t>(2));
        MORGANA_CHECK_EQ(sopts.ticksPerStage, 5);
        MORGANA_CHECK(sopts.layout == StressLayout::CLUMPED);
        MORGANA_CHECK(sopts.wire == StressWire::CBOR);
        MORGANA_CHECK(sopts.aoi && sopts.maxVisiblePlayers == 8);

        const auto stage = runStressStage(2, StressOptions{{2}, 4, StressLayout::SPREAD, false, false, std::nullopt, StressWire::JSON, 0}, tmp.path / "stress");
        MORGANA_CHECK_EQ(stage.players, 2);
        MORGANA_CHECK(stage.outboundPerTick >= 0);
        MORGANA_CHECK(stressCapacityLine({stage}).find("Capacity:") != std::string::npos);
    });
}
