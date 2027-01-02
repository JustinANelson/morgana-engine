#include "test_harness.hpp"

#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/server/AreaOfInterest.hpp"
#include "morgana/server/AsyncPersistenceWriter.hpp"
#include "morgana/server/ConnectionGate.hpp"
#include "morgana/server/ContentWatcher.hpp"
#include "morgana/server/CoordinatorTypes.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/LuaPluginLoader.hpp"
#include "morgana/server/ModerationService.hpp"
#include "morgana/server/MoveInputQueue.hpp"
#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/server/PacketLimits.hpp"
#include "morgana/server/PluginManifest.hpp"
#include "morgana/server/PluginStorage.hpp"
#include "morgana/server/RealmBlueprint.hpp"
#include "morgana/server/ReloadStatusFile.hpp"
#include "morgana/server/ResumeTokens.hpp"
#include "morgana/server/SeamViews.hpp"
#include "morgana/server/ServerGuiInfo.hpp"
#include "morgana/server/ServerLogBuffer.hpp"
#include "morgana/server/TickProfiler.hpp"
#include "morgana/server/TipService.hpp"
#include "morgana/server/WorldLibrary.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("morgana_s4a1_" + tag + "_" + std::to_string(stamp));
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void writeFile(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs << content;
}

} // namespace

void runServerServicesTests(morgana::test::TestContext& ctx) {
    using namespace morgana::server;
    using namespace morgana::protocol;
    using namespace morgana::persistence;
    using namespace morgana::domain;

    morgana::test::runTest(ctx, "AreaOfInterest cell math & sticky cap", [&]() {
        AreaOfInterest aoi(30, 1, 2);
        MORGANA_CHECK_EQ(aoi.cell(0), 0);
        MORGANA_CHECK_EQ(aoi.cell(-1), -1);
        MORGANA_CHECK(aoi.sees(0, 0, 59, 59));
        MORGANA_CHECK(!aoi.sees(0, 0, 60, 0));
        MORGANA_CHECK(aoi.cellChanged(29, 0, 30, 0));
        MORGANA_CHECK(!aoi.cellChanged(1, 1, 29, 29));
        MORGANA_CHECK(aoi.newlyCovered(0, 0, 30, 0, 80, 0));
        MORGANA_CHECK(!aoi.newlyCovered(0, 0, 30, 0, 10, 0));

        std::vector<AreaOfInterest::Candidate> cands = {
            {"sticky", 24, 0, false},
            {"mid", 20, 0, false},
            {"pet", 90, 0, true},
        };
        auto picked = aoi.pickVisible(0, 0, cands, {"sticky"});
        MORGANA_CHECK(picked.has_value());
        MORGANA_CHECK(picked->contains("pet"));
        MORGANA_CHECK(picked->contains("sticky"));
        MORGANA_CHECK(!picked->contains("mid"));
    });

    morgana::test::runTest(ctx, "MoveInputQueue ordering & capacity", [&]() {
        MoveInputQueue q(2);
        client_pkt::MoveInput m1; m1.seq = 1;
        client_pkt::MoveInput m2; m2.seq = 2;
        client_pkt::MoveInput m3; m3.seq = 3;
        auto now = q.offer(m1, true);
        MORGANA_CHECK(now.has_value());
        q.markHandled(*now);
        MORGANA_CHECK_EQ(q.lastHandledSeq(), 1);
        MORGANA_CHECK(!q.offer(m2, false).has_value());
        MORGANA_CHECK(!q.offer(m3, false).has_value());
        client_pkt::MoveInput m4; m4.seq = 4;
        MORGANA_CHECK(!q.offer(m4, false).has_value());
        MORGANA_CHECK_EQ(q.lastHandledSeq(), 4);
        MORGANA_CHECK_EQ(q.size(), size_t(2));
        auto polled = q.pollReady(true);
        MORGANA_CHECK(polled.has_value());
        MORGANA_CHECK_EQ(polled->seq, 2);
        q.markHandled(*polled);
        q.clear();
        MORGANA_CHECK_EQ(q.size(), size_t(0));
    });

    morgana::test::runTest(ctx, "PacketLimiter classify, drop & kick", [&]() {
        int64_t nowMs = 1000;
        PacketLimiter lim(PacketLimitSettings{true, 1.0}, 1.0, [&]() { return nowMs; });
        client_pkt::SendChat chat;
        chat.message = "hi";
        MORGANA_CHECK(PacketLimiter::classify(chat, true) == PacketClass::CHAT);
        MORGANA_CHECK(PacketLimiter::classify(chat, false) == PacketClass::PRE_AUTH);
        for (int i = 0; i < 6; ++i) {
            MORGANA_CHECK(lim.admit("s1", true, chat).allowed());
        }
        auto dropped = lim.admit("s1", true, chat);
        MORGANA_CHECK(dropped.verdict == LimitVerdict::DROP);
        MORGANA_CHECK(dropped.notice.has_value());

        client_pkt::SendChat longChat;
        longChat.message = std::string(InputLimits::kMaxChat + 1, 'a');
        MORGANA_CHECK(InputLimits::violation(longChat).has_value());
        MORGANA_CHECK(!InputLimits::violation(chat).has_value());
    });

    morgana::test::runTest(ctx, "ConnectionGate keyOf, bans, strikes & exemption", [&]() {
        TempDir tmp("gate");
        int64_t nowMs = 100'000;
        ConnectionGateSettings s;
        s.maxPerIp = 2;
        s.burst = 3;
        s.newPerMinute = 6;
        s.strikesToBan = 2;
        s.banMinutes = 5;
        s.allow.push_back(*AddressRange::parse("10.0.0.0/8"));
        std::vector<std::string> bannedEvents;
        ConnectionGate gate(s, [&]() { return nowMs; }, tmp.path / "bans.json");
        gate.setOnBan([&](const std::string& k) { bannedEvents.push_back(k); });

        MORGANA_CHECK_EQ(ConnectionGate::keyOf("203.0.113.5"), std::string("203.0.113.5"));
        MORGANA_CHECK_EQ(ConnectionGate::keyOf("::ffff:192.0.2.1"), std::string("192.0.2.1"));
        MORGANA_CHECK_EQ(ConnectionGate::keyOf("2001:db8:abcd:1234::9"), std::string("2001:db8:abcd:1234:0:0:0:0/64"));
        MORGANA_CHECK(gate.isExempt("127.0.0.1"));
        MORGANA_CHECK(gate.isExempt("10.5.6.7"));
        MORGANA_CHECK(!gate.isExempt("203.0.113.5"));

        MORGANA_CHECK(gate.admit("203.0.113.5") == GateVerdict::ALLOW);
        MORGANA_CHECK(gate.admit("203.0.113.5") == GateVerdict::ALLOW);
        MORGANA_CHECK(gate.admit("203.0.113.5") == GateVerdict::TOO_MANY_FROM_ADDRESS);
        gate.release("203.0.113.5");
        gate.release("203.0.113.5");

        gate.strike("203.0.113.5", "flood");
        gate.strike("203.0.113.5", "flood");
        MORGANA_CHECK(gate.isBanned("203.0.113.5"));
        MORGANA_CHECK_EQ(bannedEvents.size(), size_t(1));
        MORGANA_CHECK(gate.admit("203.0.113.5") == GateVerdict::BANNED);

        ConnectionGate reloaded(s, [&]() { return nowMs; }, tmp.path / "bans.json");
        MORGANA_CHECK(reloaded.isBanned("203.0.113.5"));
        MORGANA_CHECK(reloaded.unban("203.0.113.5"));
        MORGANA_CHECK(!reloaded.isBanned("203.0.113.5"));
    });

    morgana::test::runTest(ctx, "ResumeTokens, OwnerPolicy, DevTickets & ReloadStatusFile", [&]() {
        int64_t nowMs = 1000;
        uint8_t byteSeed = 1;
        ResumeTokens rt(10'000, 5'000, [&]() { return nowMs; }, [&](uint8_t* buf, size_t n) {
            for (size_t i = 0; i < n; ++i) buf[i] = byteSeed++;
        });
        const auto tok = rt.issue("acc1", "sess1", "char1");
        MORGANA_CHECK_EQ(rt.size(), size_t(1));
        auto entry = rt.redeemEntry(tok);
        MORGANA_CHECK(entry.has_value());
        MORGANA_CHECK_EQ(entry->accountId, std::string("acc1"));
        MORGANA_CHECK(entry->characterId == std::optional<std::string>("char1"));
        rt.sessionEnded("sess1");
        nowMs += 11'000;
        MORGANA_CHECK(!rt.redeem(tok).has_value());

        TempDir tmp("policy");
        OwnerPolicy policy(tmp.path, []() -> std::optional<std::string> { return std::nullopt; });
        MORGANA_CHECK(policy.grantsOwnerOnRegistration("alice", true, true));
        MORGANA_CHECK(!policy.grantsOwnerOnRegistration("bob", true, false));
        MORGANA_CHECK(OwnerPolicy::grant(tmp.path, "Carol"));
        MORGANA_CHECK(policy.isConfiguredOwner("carol"));

        int64_t epochSec = 1000;
        DevTickets dt(tmp.path, [&]() { return epochSec; });
        const auto ticket = dt.mint("Alice", 60);
        MORGANA_CHECK(ticket.rfind("dev_", 0) == 0);
        auto who = dt.redeem(ticket);
        MORGANA_CHECK(who.has_value());
        MORGANA_CHECK_EQ(*who, std::string("Alice"));
        MORGANA_CHECK(!dt.redeem(ticket).has_value());

        ReloadStatus st;
        st.atMillis = 12345;
        st.applied = true;
        st.summary = "ok";
        ReloadStatusFile::write(tmp.path, st);
        MORGANA_CHECK(fs::exists(tmp.path / ReloadStatusFile::kName));
    });

    morgana::test::runTest(ctx, "TickProfiler & AsyncPersistenceWriter generation ordering", [&]() {
        TickProfiler prof(10);
        prof.record("ai", 5000);
        prof.record("ai", 15000);
        auto snap = prof.snapshot();
        MORGANA_CHECK_EQ(snap.size(), size_t(1));
        MORGANA_CHECK_EQ(snap[0].count, int64_t(2));
        MORGANA_CHECK(snap[0].maxUs >= 14.9);

        TempDir tmp("async");
        MorganaDataStore store(tmp.path / "data");
        AsyncPersistenceWriter writer(store);
        entity::CharacterState ch1;
        ch1.id = "c1";
        ch1.name = "Old";
        entity::CharacterState ch2 = ch1;
        ch2.name = "New";
        writer.enqueueAutosave({ch1}, ServerState{});
        writer.saveCharacterNow(ch2);
        writer.flush();
        auto loaded = store.characters.findById("c1");
        MORGANA_CHECK(loaded.has_value());
        MORGANA_CHECK_EQ(loaded->name, std::string("New"));
        writer.close();
        store.close();
    });

    morgana::test::runTest(ctx, "ContentWatcher detects edit and shuts down cleanly", [&]() {
        TempDir tmp("watch");
        const auto worldDir = tmp.path / "world";
        fs::create_directories(worldDir / "maps");
        std::atomic<int> changes{0};
        ContentWatcher watcher(worldDir, 50, [&]() { changes.fetch_add(1); });
        watcher.start();
        writeFile(worldDir / "maps" / "1.json", "{}");
        for (int i = 0; i < 40 && changes.load() == 0; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        watcher.close();
        MORGANA_CHECK(changes.load() >= 1);
    });

    morgana::test::runTest(ctx, "ModerationService sanctions, reports, audit & quarantine", [&]() {
        TempDir tmp("mod");
        int64_t nowMs = 1'000'000;
        ModerationService mod(tmp.path, [&]() { return nowMs; });
        MORGANA_CHECK(ModerationService::parseDuration("30m") == std::optional<int64_t>(1'800'000));
        MORGANA_CHECK(ModerationService::parseDuration("perm") == std::optional<int64_t>(0));
        MORGANA_CHECK(!ModerationService::parseDuration("999999d").has_value());
        MORGANA_CHECK_EQ(ModerationService::describeDuration(0, nowMs), std::string("permanent"));
        MORGANA_CHECK_EQ(ModerationService::describeDuration(nowMs + 90 * 60'000, nowMs), std::string("1 h 30 min"));

        mod.sanction(SanctionKind::MUTE, "a1", "Alice", "spam", "Mod", 60'000);
        MORGANA_CHECK(mod.active(SanctionKind::MUTE, "a1").has_value());
        nowMs += 61'000;
        MORGANA_CHECK(!mod.active(SanctionKind::MUTE, "a1").has_value());

        auto r1 = mod.report("a2", "Bob", "Alice", "griefing");
        MORGANA_CHECK(std::holds_alternative<ReportFiled>(r1));
        auto r2 = mod.report("a2", "Bob", "Alice", "again");
        MORGANA_CHECK(std::holds_alternative<ReportRefused>(r2));
        auto closed = mod.closeReport(std::get<ReportFiled>(r1).report.id, "Mod", "handled");
        MORGANA_CHECK(closed.has_value());
        MORGANA_CHECK(closed->status == ReportStatus::CLOSED);
        MORGANA_CHECK(!mod.recentAudit("alice", 5).empty());

        // Corrupt JSON is quarantined rather than crashing.
        writeFile(tmp.path / "bad" / ModerationService::kStateFile, "{broken");
        ModerationService badMod(tmp.path / "bad", [&]() { return nowMs; });
        MORGANA_CHECK(fs::exists(tmp.path / "bad" / "moderation.broken.json"));
    });

    morgana::test::runTest(ctx, "WorldLibrary & RealmBlueprint lifecycle", [&]() {
        TempDir tmp("worlds");
        MORGANA_CHECK_EQ(WorldLibrary::slugify("Default"), std::string("world-default"));
        MORGANA_CHECK_EQ(WorldLibrary::slugify("My Cool Realm!!"), std::string("my-cool-realm"));
        MORGANA_CHECK_EQ(WorldLibrary::slugify("!!!"), std::string("world"));

        RealmBlueprint bad;
        bad.name = " ";
        bad.tmpl = RealmTemplate::pack();
        MORGANA_CHECK_EQ(bad.problems().size(), size_t(2));

        int64_t nowMs = 5000;
        WorldLibrary lib(tmp.path / "worlds", tmp.path / "legacy", [&]() { return nowMs; }, std::map<RealmTemplate, fs::path>{});
        RealmBlueprint bp;
        bp.name = "Test Realm";
        bp.tmpl = RealmTemplate::blank();
        bp.disabledModules = {sim::OptionalModule::TRADING};
        auto info = lib.create(bp);
        MORGANA_CHECK_EQ(info.slug, std::string("test-realm"));
        auto sum = lib.summary(info.slug);
        MORGANA_CHECK(sum.has_value());
        MORGANA_CHECK(sum->mapCount >= 1);
        MORGANA_CHECK(!sum->disabledModules.empty());
        lib.markPlayed(info.slug);
        auto renamed = lib.rename(info.slug, "Renamed Realm");
        MORGANA_CHECK_EQ(renamed.name, std::string("Renamed Realm"));
        lib.remove(info.slug);
        MORGANA_CHECK(!lib.find(info.slug).has_value());
    });

    morgana::test::runTest(ctx, "ServerLogBuffer, ServerGuiInfo, PluginManifest, PluginStorage & LuaPluginLoader", [&]() {
        ServerLogBuffer log(3);
        log.append("info", "Net", "started", 1);
        log.append("warn", "Sim", "slow tick", 2);
        log.append("error", "Db", "disk full", 3);
        log.append("debug", "Net", "ping", 4);
        MORGANA_CHECK_EQ(log.size(), size_t(3));
        MORGANA_CHECK_EQ(log.snapshot("WARN").size(), size_t(2));
        MORGANA_CHECK_EQ(log.snapshot("ALL", "DISK").size(), size_t(1));
        log.clear();
        MORGANA_CHECK_EQ(log.size(), size_t(0));

        ServerGuiInfo info;
        info.tcpPort = 7001;
        info.webSocketPort = 7002;
        MORGANA_CHECK_EQ(formatUptime(90061), std::string("1d 1h 1m 1s"));
        MORGANA_CHECK_EQ(formatUptime(0), std::string("0s"));
        MORGANA_CHECK_EQ(formatPortsSummary(info), std::string("TCP 7001 | WS 7002"));

        auto [okManifest, okErr] = PluginManifest::parse(R"({"id":"hello-mod","apiVersion":1,"main":"init.lua","depends":[]})");
        MORGANA_CHECK(okManifest.has_value());
        MORGANA_CHECK(!okErr.has_value());
        auto [badManifest, badErr] = PluginManifest::parse(R"({"id":"Bad","apiVersion":1,"main":"init.lua"})");
        MORGANA_CHECK(!badManifest.has_value());
        MORGANA_CHECK(badErr.has_value());

        TempDir tmp("plugins");
        PluginStorage ps(tmp.path / "p" / "storage.json");
        ps.set("b", "2");
        ps.set("a", "1");
        MORGANA_CHECK_EQ(ps.get("a").value_or(""), std::string("1"));
        MORGANA_CHECK_EQ(ps.keys().size(), size_t(2));
        MORGANA_CHECK_EQ(ps.keys()[0], std::string("a"));
        MORGANA_CHECK(ps.remove("a"));
        MORGANA_CHECK(!ps.remove("a"));

        const auto pRoot = tmp.path / "plugins";
        writeFile(pRoot / "core" / "morgana-plugin.json", R"({"id":"core","apiVersion":1,"main":"main.lua"})");
        writeFile(pRoot / "core" / "main.lua", "return {}");
        writeFile(pRoot / "addon" / "morgana-plugin.json", R"({"id":"addon","apiVersion":1,"main":"main.lua","depends":["core"]})");
        writeFile(pRoot / "addon" / "main.lua", "return {}");
        writeFile(pRoot / "cyc-a" / "morgana-plugin.json", R"({"id":"cyc-a","apiVersion":1,"main":"main.lua","depends":["cyc-b"]})");
        writeFile(pRoot / "cyc-a" / "main.lua", "return {}");
        writeFile(pRoot / "cyc-b" / "morgana-plugin.json", R"({"id":"cyc-b","apiVersion":1,"main":"main.lua","depends":["cyc-a"]})");
        writeFile(pRoot / "cyc-b" / "main.lua", "return {}");
        writeFile(pRoot / "jvm" / "morgana-plugin.json", R"({"id":"jvm-old","apiVersion":1,"main":"com.example.OldPlugin"})");

        auto disc = LuaPluginLoader::discover(pRoot);
        MORGANA_CHECK_EQ(disc.ordered.size(), size_t(2));
        MORGANA_CHECK_EQ(disc.ordered[0].manifest.id, std::string("core"));
        MORGANA_CHECK_EQ(disc.ordered[1].manifest.id, std::string("addon"));
        MORGANA_CHECK(!disc.errors.empty());
    });
}
