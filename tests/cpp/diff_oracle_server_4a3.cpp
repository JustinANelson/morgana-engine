#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/server/AdminApi.hpp"
#include "morgana/server/ContentTool.hpp"
#include "morgana/server/CoordinatorAdminBackend.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/GameWiki.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/server/ServerStressTool.hpp"
#include "morgana/server/TiledCommands.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

using nlohmann::json;
namespace fs = std::filesystem;

json runPhase4a3Oracle(const json& req) {
    using namespace morgana::server;
    using namespace morgana::server::admin;
    using namespace morgana::server::wiki;
    using namespace morgana::server::tools;
    using namespace morgana::persistence;
    json res = json::object();

    if (req.contains("adminDir")) {
        const fs::path gameDir(req["adminDir"].get<std::string>());
        MorganaDataStore store(gameDir, PlayerDataBackend::JSON, gameDir);
        int64_t nowMs = 1'700'000'000'000LL;
        MorganaWorldCoordinator::Options opts;
        opts.wallClockMillis = [&]() { return nowMs; };
        MorganaWorldCoordinator coord(store, nullptr, std::move(opts));
        CoordinatorAdminBackend backend(coord);
        const std::string token = "parity-admin-token-0123456789abcdef";
        const std::string auth = "Bearer " + token;
        AdminApi api(backend, token, [&]() { return nowMs; });

        json statuses = json::object();
        statuses["unauth"] = api.handle("GET", "/api/status", "", "Bearer bad", "10.0.0.1").status;
        for (int i = 1; i < AdminApi::kMaxAuthFailures; ++i) {
            api.handle("GET", "/api/status", "", "Bearer bad", "10.0.0.1");
        }
        statuses["lockout"] = api.handle("GET", "/api/status", "", auth, "10.0.0.1").status;

        const auto st = api.handle("GET", "/api/status", "", auth, "127.0.0.1");
        statuses["status"] = st.status;
        const auto stJson = json::parse(std::string(st.body.begin(), st.body.end()));

        statuses["createAcc"] = api.handle("POST", "/api/accounts", R"({"username":"ParityUser","password":"pw1234"})", auth, "127.0.0.1").status;
        statuses["createChar"] = api.handle("POST", "/api/characters", R"({"account":"ParityUser","name":"ParityHero","classId":1})", auth, "127.0.0.1").status;
        statuses["badPut"] = api.handle("PUT", "/api/content/items/1", "{not json", auth, "127.0.0.1").status;

        const auto modsResp = api.handle("GET", "/api/modules", "", auth, "127.0.0.1");
        const auto modsJson = json::parse(std::string(modsResp.body.begin(), modsResp.body.end()));
        const auto schResp = api.handle("GET", "/api/schemas/game", "", auth, "127.0.0.1");
        const auto lintResp = api.handle("GET", "/api/lint/playability", "", auth, "127.0.0.1");
        const auto conResp = api.handle("POST", "/api/console", R"({"command":"accounts"})", auth, "127.0.0.1");
        const auto conJson = json::parse(std::string(conResp.body.begin(), conResp.body.end()));

        json patchReq = {
            {"dryRun", false},
            {"patch", {
                {"description", "parity block"},
                {"ops", json::array({{
                    {"_type", "set_attribute"},
                    {"mapId", 1}, {"x", 2}, {"y", 2}, {"w", 1}, {"h", 1},
                    {"attribute", {{"_type", "blocked"}}}
                }})}
            }}
        };
        const auto patchResp = api.handle("POST", "/api/maps/patch", patchReq.dump(), auth, "127.0.0.1");
        const auto patchJson = json::parse(std::string(patchResp.body.begin(), patchResp.body.end()));
        const auto undoResp = api.handle("POST", "/api/maps/undo", json{{"undoId", patchJson.at("undoId").get<std::string>()}}.dump(), auth, "127.0.0.1");
        const auto undoJson = json::parse(std::string(undoResp.body.begin(), undoResp.body.end()));

        res["admin"] = json{
            {"statuses", statuses},
            {"protocolVersion", stJson.at("protocolVersion")},
            {"maps", stJson.at("maps")},
            {"accounts", stJson.at("accounts")},
            {"moduleCount", static_cast<int>(modsJson.at("modules").size())},
            {"schemaStatus", schResp.status},
            {"lintStatus", lintResp.status},
            {"consoleOk", conJson.at("ok")},
            {"patchApplied", patchJson.at("applied")},
            {"undoApplied", undoJson.at("applied")},
        };
        coord.close();
        store.close();
    }

    if (req.contains("wikiDir")) {
        const fs::path gameDir(req["wikiDir"].get<std::string>());
        const auto game = GameDefinitionLoader::load(gameDir).game;
        const auto cat = ContentLoader::load(gameDir / "data").catalog;
        GameWiki gw(game, cat);
        const auto& pages = gw.pages();
        json files = json::array();
        for (const auto& [name, _] : pages) files.push_back(name);
        const auto dims = GameAssets::pngSize(pages.at("map-1.png"));
        const std::string sIdx(pages.at("search-index.js").begin(), pages.at("search-index.js").end());
        res["wiki"] = json{
            {"files", files},
            {"mapW", dims.has_value() ? dims->first : 0},
            {"mapH", dims.has_value() ? dims->second : 0},
            {"searchIndex", sIdx},
        };
    }

    if (req.contains("stressArgs")) {
        std::vector<std::string> args;
        for (const auto& a : req["stressArgs"]) args.push_back(a.get<std::string>());
        const auto opts = parseStressArgs(args);
        res["stress"] = json{
            {"counts", opts.counts},
            {"ticks", opts.ticksPerStage},
            {"aoi", opts.aoi},
            {"cap", opts.maxVisiblePlayers},
            {"capacityLine", stressCapacityLine({StressStageResult{10, 4.0, 8.0, 12.0, 0, 20, 2048}})},
        };
    }

    if (req.contains("toolDir")) {
        const fs::path gameDir(req["toolDir"].get<std::string>());
        std::ostringstream out, err;
        const int valCode = runContentTool({"validate", "--game", gameDir.string()}, out, err);
        const int playCode = runContentTool({"playability", "--game", gameDir.string()}, out, err);
        const auto parsed = parseOptions({"--game", "g", "--json", "--map", "1,2"});
        json optObj = json::object();
        for (const auto& [k, v] : parsed) optObj[k] = v;
        res["tool"] = json{
            {"validateCode", valCode},
            {"playabilityCode", playCode},
            {"options", optObj},
        };
    }

    return res;
}
