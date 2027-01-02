#include "test_harness.hpp"

#include "morgana/persistence/AddressRange.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/ContentSchemaExporter.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/HomeRepository.hpp"
#include "morgana/persistence/MapFileFormat.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/PasswordHasher.hpp"
#include "morgana/persistence/ReplayLogCodec.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/ServerState.hpp"
#include "morgana/persistence/SqliteStorage.hpp"
#include "morgana/persistence/StorageMigration.hpp"
#include "morgana/persistence/SystemScheduleCalendar.hpp"
#include "morgana/persistence/TiledMapConverter.hpp"
#include "morgana/persistence/WorldObjectRepository.hpp"
#include "morgana/persistence/WorldPack.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace morgana::persistence;
using namespace morgana::domain;
namespace fs = std::filesystem;

namespace {

struct TempDirGuard {
    fs::path path;
    explicit TempDirGuard(const std::string& tag) {
        const auto ns = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("morgana_p3b_" + tag + "_" + std::to_string(ns));
        fs::create_directories(path);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void writeText(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs << s;
}

} // namespace

void runPersistenceTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "PasswordHasher PBKDF2, legacy SHA-256, needsUpgrade", [&]() {
        const std::string h1 = PasswordHasher::hash("hunter2");
        const std::string h2 = PasswordHasher::hash("hunter2");
        MORGANA_CHECK(h1 != h2);
        MORGANA_CHECK(PasswordHasher::verify("hunter2", h1));
        MORGANA_CHECK(!PasswordHasher::verify("wrong", h1));
        MORGANA_CHECK(!PasswordHasher::needsUpgrade(h1));

        const std::string legacy = morgana::protocol::CryptoSha256::sha256Hex("hunter2");
        MORGANA_CHECK(PasswordHasher::verify("hunter2", legacy));
        MORGANA_CHECK(!PasswordHasher::verify("wrong", legacy));
        MORGANA_CHECK(PasswordHasher::needsUpgrade(legacy));

        const uint8_t salt[4] = {1, 2, 3, 4};
        const std::string lowIter = PasswordHasher::hashWithSalt("pw", salt, 4, 100);
        MORGANA_CHECK(PasswordHasher::verify("pw", lowIter));
        MORGANA_CHECK(PasswordHasher::needsUpgrade(lowIter));
    });

    morgana::test::runTest(ctx, "AddressRange IPv4, IPv6, IPv4-mapped, no DNS", [&]() {
        const auto v4 = AddressRange::parse("10.0.0.0/8");
        MORGANA_CHECK(v4.has_value());
        MORGANA_CHECK(v4->containsLiteral("10.25.3.4"));
        MORGANA_CHECK(!v4->containsLiteral("11.0.0.1"));
        MORGANA_CHECK(v4->containsLiteral("::ffff:10.1.2.3"));

        const auto v6 = AddressRange::parse("2001:db8::/32");
        MORGANA_CHECK(v6.has_value());
        MORGANA_CHECK(v6->containsLiteral("2001:db8:1234::1"));
        MORGANA_CHECK(!v6->containsLiteral("2001:db9::1"));
        MORGANA_CHECK(!v6->containsLiteral("10.0.0.1"));

        MORGANA_CHECK(!AddressRange::parse("example.com").has_value());
        MORGANA_CHECK(!AddressRange::parse("10.0.0.1/33").has_value());
    });

    morgana::test::runTest(ctx, "ServerState and ReplayLogCodec round-trip", [&]() {
        TempDirGuard tmp("state");
        ServerState st;
        st.worldEpochTicks = 999;
        st.worldSwitches["boss_dead"] = true;
        st.worldVariables["day"] = 3;
        ServerState::save(tmp.path, st);
        const ServerState loaded = ServerState::load(tmp.path);
        MORGANA_CHECK_EQ(loaded, st);

        replay::ReplayLog log;
        log.seed = 42;
        log.contentFingerprint = "abc123";
        const auto replayPath = tmp.path / "replay.json";
        ReplayLogCodec::write(replayPath, log);
        const auto rloaded = ReplayLogCodec::read(replayPath);
        MORGANA_CHECK_EQ(rloaded.seed, log.seed);
        MORGANA_CHECK_EQ(rloaded.contentFingerprint, log.contentFingerprint);
    });

    morgana::test::runTest(ctx, "SystemScheduleCalendar UTC parity and America/New_York DST", [&]() {
        const auto& sys = SystemScheduleCalendar::instance();
        const auto& utc = game::UtcScheduleCalendar::instance();
        game::ScheduleDefinition def;
        def.id = "raid";
        def.kind = game::ScheduleKind::WEEKLY;
        def.timezone = "UTC";
        def.dayOfWeek = "SATURDAY";
        def.time = "10:00";
        const int64_t after = game::UtcScheduleCalendar::parseIso("2026-03-01T00:00:00Z").value();
        const int64_t upTo = game::UtcScheduleCalendar::parseIso("2026-03-31T23:59:59Z").value();
        MORGANA_CHECK_EQ(sys.occurrences(def, after, upTo), utc.occurrences(def, after, upTo));

        game::ScheduleDefinition ny;
        ny.id = "spring";
        ny.kind = game::ScheduleKind::DAILY;
        ny.timezone = "America/New_York";
        ny.time = "02:30";
        const int64_t sAfter = game::UtcScheduleCalendar::parseIso("2026-03-08T00:00:00Z").value();
        const int64_t sUpTo = game::UtcScheduleCalendar::parseIso("2026-03-08T23:59:59Z").value();
        const auto sOcc = sys.occurrences(ny, sAfter, sUpTo);
        MORGANA_CHECK_EQ(sOcc.size(), size_t(1));
        MORGANA_CHECK_EQ(sOcc[0], game::UtcScheduleCalendar::parseIso("2026-03-08T07:30:00Z").value());
    });

    morgana::test::runTest(ctx, "SqliteDatabase CRUD, index, and transaction rollback", [&]() {
        TempDirGuard tmp("sqlite");
        const auto dbPath = tmp.path / "test.db";
        auto db = SqliteDatabase::open(dbPath);
        SqliteDocumentCollection<std::string, entity::AccountDocument> accounts(
            db, "accounts",
            {{"username", [](const entity::AccountDocument& a) {
                std::string s = a.username;
                for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return s;
            }}}
        );
        entity::AccountDocument a1;
        a1.id = "acc-1";
        a1.username = "Aria";
        a1.passwordHash = "hash";
        accounts.save(a1.id, a1);
        MORGANA_CHECK_EQ(accounts.count(), 1);
        const auto found = accounts.findByIndex("username", "aria");
        MORGANA_CHECK_EQ(found.size(), size_t(1));
        MORGANA_CHECK_EQ(found[0].id, std::string("acc-1"));

        bool threw = false;
        try {
            db->transaction([&]() {
                entity::AccountDocument a2;
                a2.id = "acc-2";
                a2.username = "Bob";
                accounts.save(a2.id, a2);
                throw std::runtime_error("boom");
            });
        } catch (...) { threw = true; }
        MORGANA_CHECK(threw);
        MORGANA_CHECK_EQ(accounts.count(), 1);
        MORGANA_CHECK(!accounts.findById("acc-2").has_value());
        db->close();
    });

    morgana::test::runTest(ctx, "MapFileSerializer compact tiles, extraAttributes, and migration", [&]() {
        map::MapDefinition m;
        m.id = 10;
        m.name = "Compact Test";
        m.width = 6;
        m.height = 5;
        m.cells.resize(30);
        m.cells[0].layers[map::MapLayer::GROUND] = map::TilePlacement{1, 2, 3};
        m.cells[0].attribute.data = map::tile_attr::Blocked{};
        map::TileAttribute extra;
        extra.data = map::tile_attr::BankTile{};
        m.cells[0].extraAttributes.push_back(extra);

        const std::string compactStr = MapFileSerializer::encode(m);
        MORGANA_CHECK(compactStr.find("\"tiles\"") != std::string::npos);
        MORGANA_CHECK(compactStr.find("\"cells\"") == std::string::npos);
        MORGANA_CHECK(compactStr.find("1+2") != std::string::npos);
        const auto back = MapFileSerializer::decode(compactStr, true);
        MORGANA_CHECK_EQ(back, m);

        TempDirGuard tmp("mapmig");
        writeText(tmp.path / "map_010.json", schema::toJson(m).dump(2));
        const auto dry = MapFileMigration::migrateDirectory(tmp.path, true);
        MORGANA_CHECK_EQ(dry.migrated.size(), size_t(1));
        const auto mig = MapFileMigration::migrateDirectory(tmp.path, false);
        MORGANA_CHECK_EQ(mig.migrated.size(), size_t(1));
        MORGANA_CHECK(mig.failed.empty());
        const auto second = MapFileMigration::migrateDirectory(tmp.path, false);
        MORGANA_CHECK_EQ(second.alreadyCompact.size(), size_t(1));
    });

    morgana::test::runTest(ctx, "Schemas, GameScaffolder, ContentLoader, WorldPack, and StorageMigration", [&]() {
        const auto schemas = ContentSchemaExporter::allSchemas();
        MORGANA_CHECK_EQ(schemas.size(), size_t(15));
        MORGANA_CHECK(schemas.at(validation::ContentCollection::MAPS).contains("$defs"));
        MORGANA_CHECK(ContentSchemaExporter::gameDefinitionSchema().contains("$schema"));

        TempDirGuard tmp("scaffold");
        const auto gameDir = tmp.path / "mygame";
        GameScaffolder::scaffold(gameDir, "Test Realm");
        const auto loadedGame = GameDefinitionLoader::load(gameDir);
        MORGANA_CHECK(loadedGame.source.has_value());
        MORGANA_CHECK_EQ(loadedGame.game.definition().id, std::string("test_realm"));

        const auto loadedContent = ContentLoader::load(gameDir / "data");
        MORGANA_CHECK(loadedContent.fileIssues.empty());
        MORGANA_CHECK(loadedContent.fullReport(loadedGame.game.definition()).isValid());

        const fs::path blankDir = fs::path(MORGANA_REPO_ROOT) / "games" / "blank";
        if (fs::is_directory(blankDir)) {
            const auto bg = GameDefinitionLoader::load(blankDir);
            const auto bc = ContentLoader::load(blankDir / "data");
            MORGANA_CHECK(bc.fullReport(bg.game.definition()).isValid());
        }

        const auto zipPath = tmp.path / "pack.zip";
        const auto manifest = WorldPack::exportPack(gameDir / "data", zipPath, "Test Pack", "Desc", "Tester");
        MORGANA_CHECK_EQ(manifest.name, std::string("Test Pack"));
        MORGANA_CHECK_EQ(WorldPack::inspect(zipPath).counts.at("maps"), 1);
        const auto importDir = tmp.path / "imported_world";
        const auto imp = WorldPack::importPack(zipPath, importDir, PackImportMode::NEW_ONLY);
        MORGANA_CHECK(imp.report.isValid());
        MORGANA_CHECK_EQ(imp.filesWritten, 4);

        const auto dataDir = tmp.path / "serverdata";
        {
            MorganaDataStore store(dataDir, PlayerDataBackend::JSON);
            entity::AccountDocument acc;
            acc.id = "a1";
            acc.username = "Alice";
            store.accounts.save(acc);
            WorldObjectRepository wor(dataDir / "world-objects");
            entity::WorldObject wo;
            wo.id = "wo1";
            wo.kind = "crate";
            wo.mapId = 1;
            wor.save(1, {wo});
            MORGANA_CHECK_EQ(wor.loadAll().size(), size_t(1));
            HomeRepository hr(dataDir / "homes");
            entity::OwnedHome home;
            home.ownerId = "p1";
            hr.save(home);
            MORGANA_CHECK_EQ(hr.loadAll().size(), size_t(1));
        }
        const auto r1 = StorageMigration::migrate(dataDir, PlayerDataBackend::SQLITE);
        MORGANA_CHECK_EQ(r1.counts.at("accounts"), 1);
        {
            MorganaDataStore store(dataDir);
            MORGANA_CHECK(store.playerDataBackend() == PlayerDataBackend::SQLITE);
            MORGANA_CHECK(store.accounts.findByUsername("alice").has_value());
        }
        std::filesystem::remove_all(dataDir / "accounts");
        std::filesystem::remove_all(dataDir / "characters");
        std::filesystem::remove_all(dataDir / "social");
        const auto r2 = StorageMigration::migrate(dataDir, PlayerDataBackend::JSON);
        MORGANA_CHECK_EQ(r2.counts.at("accounts"), 1);
    });

    morgana::test::runTest(ctx, "ServerConfig validation and TiledMapConverter round-trip", [&]() {
        TempDirGuard tmp("cfg");
        ServerConfig cfg;
        cfg.modules["trading"] = false;
        cfg.storage.playerData = "sqlite";
        ServerConfig::save(tmp.path, cfg);
        const auto loaded = ServerConfig::load(tmp.path);
        MORGANA_CHECK_EQ(loaded, cfg);

        writeText(tmp.path / "server.json", R"({"schemaVersion":1,"modules":{"not_a_real_module":false}})");
        MORGANA_CHECK_THROWS(ServerConfigException, ServerConfig::load(tmp.path));

        map::MapDefinition m;
        m.id = 3;
        m.name = "Tiled Roundtrip";
        m.width = 6;
        m.height = 5;
        m.cells.resize(30);
        m.cells[1].layers[map::MapLayer::GROUND] = map::TilePlacement{1, 2, 0};
        m.cells[2].attribute.data = map::tile_attr::Blocked{};
        const std::string tmj = TiledMapConverter::exportToTiledJson(m);
        const auto res = TiledMapConverter::importFromTiledJsonDetailed(tmj);
        MORGANA_CHECK(!res.authoredInTiled);
        MORGANA_CHECK_EQ(res.map.id, 3);
        MORGANA_CHECK_EQ(res.map.cells[1].layers.at(map::MapLayer::GROUND).srcTileX, 2);
        MORGANA_CHECK(res.map.cells[2].isBlocked());
    });
}
