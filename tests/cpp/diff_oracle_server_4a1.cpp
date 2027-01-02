#include "morgana/server/AreaOfInterest.hpp"
#include "morgana/server/ConnectionGate.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/ModerationService.hpp"
#include "morgana/server/MoveInputQueue.hpp"
#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/server/PacketLimits.hpp"
#include "morgana/server/PluginManifest.hpp"
#include "morgana/server/PluginStorage.hpp"
#include "morgana/server/RealmBlueprint.hpp"
#include "morgana/server/ServerGuiInfo.hpp"
#include "morgana/server/WorldLibrary.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
namespace fs = std::filesystem;

json runPhase4a1Oracle(const json& req) {
    using namespace morgana::server;
    using namespace morgana::protocol;
    json res = json::object();

    if (req.contains("aoi")) {
        const auto& a = req["aoi"];
        AreaOfInterest aoi(a.at("cellTiles").get<int>(), a.at("radiusCells").get<int>(), a.value("maxVisiblePlayers", 0));
        json out = json::array();
        for (const auto& c : a.at("cases")) {
            out.push_back(json{
                {"cell", aoi.cell(c.at("vx").get<int>())},
                {"sees", aoi.sees(c.at("vx").get<int>(), c.at("vy").get<int>(), c.at("ex").get<int>(), c.at("ey").get<int>())},
                {"newlyCovered", aoi.newlyCovered(c.at("ox").get<int>(), c.at("oy").get<int>(), c.at("vx").get<int>(), c.at("vy").get<int>(), c.at("ex").get<int>(), c.at("ey").get<int>())},
            });
        }
        res["aoi"] = std::move(out);
    }

    if (req.contains("keys")) {
        json out = json::array();
        for (const auto& addr : req["keys"]) {
            out.push_back(ConnectionGate::keyOf(addr.get<std::string>()));
        }
        res["keys"] = std::move(out);
    }

    if (req.contains("gate")) {
        const auto& g = req["gate"];
        int64_t nowMs = g.at("nowMs").get<int64_t>();
        ConnectionGateSettings s;
        s.maxPerIp = g.at("maxPerIp").get<int>();
        s.burst = g.at("burst").get<int>();
        s.newPerMinute = g.at("newPerMinute").get<int>();
        s.strikesToBan = g.at("strikesToBan").get<int>();
        s.banMinutes = g.at("banMinutes").get<int>();
        for (const auto& a : g.at("allow")) {
            if (auto r = morgana::persistence::AddressRange::parse(a.get<std::string>()); r.has_value()) {
                s.allow.push_back(*r);
            }
        }
        ConnectionGate gate(s, [&]() { return nowMs; });
        json verdicts = json::array();
        auto verdictName = [](GateVerdict v) -> const char* {
            switch (v) {
                case GateVerdict::ALLOW: return "ALLOW";
                case GateVerdict::BANNED: return "BANNED";
                case GateVerdict::TOO_MANY_FROM_ADDRESS: return "TOO_MANY_FROM_ADDRESS";
                case GateVerdict::TOO_FAST: return "TOO_FAST";
                case GateVerdict::SERVER_FULL: return "SERVER_FULL";
            }
            return "ALLOW";
        };
        for (const auto& op : g.at("ops")) {
            const std::string kind = op.at("op").get<std::string>();
            const std::string addr = op.at("addr").get<std::string>();
            if (kind == "admit") verdicts.push_back(verdictName(gate.admit(addr)));
            else if (kind == "release") gate.release(addr);
            else if (kind == "strike") gate.strike(addr, "test");
            else if (kind == "exempt") verdicts.push_back(gate.isExempt(addr));
        }
        res["gate"] = std::move(verdicts);
    }

    if (req.contains("durations")) {
        json parsed = json::array();
        for (const auto& t : req["durations"]) {
            auto v = ModerationService::parseDuration(t.get<std::string>());
            parsed.push_back(v.has_value() ? json(*v) : json(nullptr));
        }
        res["durations"] = std::move(parsed);
    }

    if (req.contains("describeDurations")) {
        json out = json::array();
        for (const auto& item : req["describeDurations"]) {
            out.push_back(ModerationService::describeDuration(
                item.at("until").get<int64_t>(),
                item.at("now").get<int64_t>()
            ));
        }
        res["describeDurations"] = std::move(out);
    }

    if (req.contains("moderationDir")) {
        ModerationService mod(fs::path(req["moderationDir"].get<std::string>()), []() { return int64_t(10000); });
        auto bans = mod.activeList(SanctionKind::BAN);
        res["moderationBanCount"] = static_cast<int>(bans.size());
        res["moderationFirstBan"] = bans.empty() ? json(nullptr) : json(bans[0].accountName);
    }

    if (req.contains("slugs")) {
        json out = json::array();
        for (const auto& s : req["slugs"]) out.push_back(WorldLibrary::slugify(s.get<std::string>()));
        res["slugs"] = std::move(out);
    }

    if (req.contains("blueprints")) {
        json out = json::array();
        for (const auto& b : req["blueprints"]) {
            RealmBlueprint bp;
            bp.name = b.at("name").get<std::string>();
            bp.tmpl = b.value("isPack", false) ? RealmTemplate::pack() : RealmTemplate::blank();
            if (b.value("hasPack", false)) bp.pack = fs::path("x.zip");
            out.push_back(bp.problems());
        }
        res["blueprints"] = std::move(out);
    }

    if (req.contains("manifests")) {
        json out = json::array();
        for (const auto& m : req["manifests"]) {
            auto [man, err] = PluginManifest::parse(m.get<std::string>());
            out.push_back(json{{"ok", man.has_value()}, {"id", man ? json(man->id) : json(nullptr)}, {"hasErr", err.has_value()}});
        }
        res["manifests"] = std::move(out);
    }

    if (req.contains("ticketRedeem")) {
        const auto& tr = req["ticketRedeem"];
        DevTickets dt(fs::path(tr.at("dataDir").get<std::string>()), [&]() { return tr.at("nowSec").get<int64_t>(); });
        auto who = dt.redeem(tr.at("ticket").get<std::string>());
        res["ticketRedeem"] = who.has_value() ? json(*who) : json(nullptr);
    }

    if (req.contains("ticketMint")) {
        const auto& tm = req["ticketMint"];
        DevTickets dt(fs::path(tm.at("dataDir").get<std::string>()), [&]() { return tm.at("nowSec").get<int64_t>(); });
        res["ticketMint"] = dt.mint(tm.at("username").get<std::string>(), tm.at("ttl").get<int64_t>());
    }

    if (req.contains("ownerPolicy")) {
        const auto& op = req["ownerPolicy"];
        OwnerPolicy policy(fs::path(op.at("dataDir").get<std::string>()), []() -> std::optional<std::string> { return std::nullopt; });
        res["ownerPolicy"] = json{
            {"firstLoopback", policy.grantsOwnerOnRegistration("alice", true, true)},
            {"firstRemote", policy.grantsOwnerOnRegistration("alice", true, false)},
            {"configured", policy.isConfiguredOwner(op.at("checkUser").get<std::string>())},
        };
    }

    if (req.contains("uptimes")) {
        json out = json::array();
        for (const auto& u : req["uptimes"]) out.push_back(formatUptime(u.get<int64_t>()));
        res["uptimes"] = std::move(out);
    }

    if (req.contains("packetLimits")) {
        PacketLimiter lim(PacketLimitSettings{true, 1.0}, 1.0, []() { return int64_t(1000); });
        client_pkt::SendChat chat;
        chat.message = "hi";
        json out = json::array();
        for (int i = 0; i < 8; ++i) {
            auto d = lim.admit("s", true, chat);
            out.push_back(d.verdict == LimitVerdict::ALLOW ? "ALLOW" : "DROP");
        }
        res["packetLimits"] = std::move(out);
    }

    if (req.contains("inputViolation")) {
        client_pkt::SendChat chat;
        chat.message = req["inputViolation"].get<std::string>();
        auto v = InputLimits::violation(chat);
        res["inputViolation"] = v.has_value() ? json(*v) : json(nullptr);
    }

    if (req.contains("moveQueue")) {
        MoveInputQueue q(2);
        client_pkt::MoveInput m1; m1.seq = 1;
        client_pkt::MoveInput m2; m2.seq = 2;
        client_pkt::MoveInput m3; m3.seq = 3;
        auto r1 = q.offer(m1, true);
        if (r1) q.markHandled(*r1);
        q.offer(m2, false);
        q.offer(m3, false);
        auto p = q.pollReady(true);
        res["moveQueue"] = p ? json(p->seq) : json(nullptr);
    }

    if (req.contains("pluginStorageDir")) {
        PluginStorage ps(fs::path(req["pluginStorageDir"].get<std::string>()));
        res["pluginStorageKeys"] = ps.keys();
        res["pluginStorageVal"] = ps.get("alpha").has_value() ? json(*ps.get("alpha")) : json(nullptr);
    }

    return res;
}
