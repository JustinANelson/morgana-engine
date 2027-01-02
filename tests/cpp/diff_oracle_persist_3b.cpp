#include "morgana/persistence/AddressRange.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/MapFileFormat.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/PasswordHasher.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/SqliteStorage.hpp"
#include "morgana/persistence/SystemScheduleCalendar.hpp"
#include "morgana/persistence/TiledMapConverter.hpp"
#include "morgana/persistence/WorldPack.hpp"

#include <cctype>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
using namespace morgana::persistence;
using namespace morgana::domain;

json runPhase3bOracle(const json& req) {
    json out = json::object();

    if (req.contains("passwordChecks")) {
        json checks = json::array();
        for (const auto& c : req["passwordChecks"]) {
            const std::string raw = c.at("raw").get<std::string>();
            const std::string stored = c.at("stored").get<std::string>();
            checks.push_back(json{
                {"verified", PasswordHasher::verify(raw, stored)},
                {"needsUpgrade", PasswordHasher::needsUpgrade(stored)}
            });
        }
        out["passwordChecks"] = std::move(checks);
    }

    if (req.contains("hashForKotlin")) {
        out["cppHash"] = PasswordHasher::hash(req["hashForKotlin"].get<std::string>());
    }

    if (req.contains("addressChecks")) {
        json checks = json::array();
        for (const auto& c : req["addressChecks"]) {
            auto r = AddressRange::parse(c.at("range").get<std::string>());
            if (!r.has_value()) checks.push_back(json(nullptr));
            else checks.push_back(r->containsLiteral(c.at("addr").get<std::string>()));
        }
        out["addressChecks"] = std::move(checks);
    }

    if (req.contains("compactMapText")) {
        const auto m = MapFileSerializer::decode(req["compactMapText"].get<std::string>(), false);
        out["compactMapReencoded"] = MapFileSerializer::encode(m, 2);
        out["tiledJson"] = TiledMapConverter::exportToTiledJson(m);
        const auto fromTiled = TiledMapConverter::importFromTiledJsonDetailed(out["tiledJson"].get<std::string>());
        out["tiledRoundTripOk"] = (fromTiled.map == m);
    }

    if (req.contains("schedule")) {
        const auto& s = req["schedule"];
        const auto def = schema::fromJson<game::ScheduleDefinition>(s.at("def"));
        const int64_t after = s.at("afterMillis").get<int64_t>();
        const int64_t upTo = s.at("upToMillis").get<int64_t>();
        out["scheduleOccurrences"] = SystemScheduleCalendar::instance().occurrences(def, after, upTo);
    }

    if (req.contains("blankGameDir")) {
        const std::filesystem::path dir(req["blankGameDir"].get<std::string>());
        const auto g = GameDefinitionLoader::load(dir);
        const auto c = ContentLoader::load(dir / "data");
        out["blankGameId"] = g.game.definition().id;
        out["blankMapCount"] = static_cast<int>(c.catalog.maps.size());
        out["blankValid"] = c.fullReport(g.game.definition()).isValid();
    }

    if (req.contains("worldPackZip")) {
        const auto m = WorldPack::inspect(std::filesystem::path(req["worldPackZip"].get<std::string>()));
        out["worldPackManifest"] = schema::toJson(m);
    }

    if (req.contains("sqlitePath")) {
        auto db = SqliteDatabase::open(std::filesystem::path(req["sqlitePath"].get<std::string>()));
        SqliteDocumentCollection<std::string, entity::AccountDocument> col(
            db, "accounts",
            {{"username", [](const entity::AccountDocument& a) {
                std::string s = a.username;
                for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                return s;
            }}}
        );
        json usernames = json::array();
        for (const auto& a : col.findAll()) usernames.push_back(a.username);
        out["sqliteAccounts"] = std::move(usernames);
        out["sqliteIndexedCount"] = static_cast<int>(col.findByIndex("username", "aria").size());
        db->close();
    }

    if (req.contains("serverConfigDir")) {
        try {
            const auto cfg = ServerConfig::load(std::filesystem::path(req["serverConfigDir"].get<std::string>()));
            out["serverConfigOk"] = true;
            out["serverConfig"] = schema::toJson(cfg);
        } catch (const std::exception& e) {
            out["serverConfigOk"] = false;
            out["serverConfigError"] = e.what();
        }
    }

    return out;
}
