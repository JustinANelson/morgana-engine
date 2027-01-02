#include "morgana/domain/explore/WorldMapTerrain.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/ArtCheck.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

class OracleSession final : public morgana::server::ClientSession {
public:
    explicit OracleSession(std::string id, bool loopback) : id_(std::move(id)), loopback_(loopback) {}
    const std::string& sessionId() const override { return id_; }
    std::optional<std::string> characterId() const override { return charId_; }
    void setCharacterId(std::optional<std::string> id) override { charId_ = std::move(id); }
    bool isLoopback() const noexcept override { return loopback_; }
    std::optional<std::string> remoteAddress() const override { return loopback_ ? "127.0.0.1" : "203.0.113.5"; }
    void send(const morgana::protocol::ServerPacket& packet) override { sent.push_back(packet); }
    void close(std::string_view) override { closed = true; }
    std::vector<morgana::protocol::ServerPacket> sent;
    bool closed = false;
private:
    std::string id_;
    std::optional<std::string> charId_;
    bool loopback_;
};

} // namespace

json runPhase4a2Oracle(const json& req) {
    using namespace morgana::server;
    using namespace morgana::protocol;
    using namespace morgana::persistence;
    using namespace morgana::domain;
    json res = json::object();

    if (req.contains("terrain")) {
        const auto m = schema::fromJson<map::MapDefinition>(req["terrain"]);
        const auto th = explore::WorldMapTerrain::thumbnail(m);
        res["terrain"] = json{{"scale", th.scale}, {"cols", th.cols}, {"rows", th.rows}, {"cells", th.cells}};
    }

    if (req.contains("shapeChecks")) {
        json out = json::array();
        for (const auto& sc : req["shapeChecks"]) {
            const auto kind = schema::fromJson<realms::AssetKind>(sc.at("kind"));
            const auto prob = GameAssets::shapeProblem(kind, sc.at("w").get<int>(), sc.at("h").get<int>(), std::nullopt, sc.value("tileArtSize", 32));
            out.push_back(prob.has_value() ? json(*prob) : json(nullptr));
        }
        res["shapeChecks"] = std::move(out);
    }

    if (req.contains("assetScanDir")) {
        const fs::path gdir(req["assetScanDir"].get<std::string>());
        const auto scan = GameAssets::scan(gdir, req.value("gameId", "test"));
        json paths = json::array();
        for (const auto& [p, _] : scan.manifest.assets) paths.push_back(p);
        const auto check = ArtCheck::check(gdir, req.value("gameId", "test"));
        res["assetScan"] = json{
            {"paths", paths},
            {"errorCount", static_cast<int>(scan.errors.size())},
            {"artClean", check.isClean()},
            {"warningCount", static_cast<int>(check.warnings.size())},
        };
    }

    if (req.contains("coordDir")) {
        const fs::path gameDir(req["coordDir"].get<std::string>());
        MorganaDataStore store(gameDir, PlayerDataBackend::JSON, gameDir);
        int64_t nowMs = 1'700'000'000'000LL;
        MorganaWorldCoordinator::Options opts;
        opts.wallClockMillis = [&]() { return nowMs; };
        MorganaWorldCoordinator coord(store, nullptr, opts);

        OracleSession s1("s1", true);
        OracleSession s2("s2", false);
        coord.onSessionConnected(&s1);
        coord.onSessionConnected(&s2);

        client_pkt::Authenticate a1;
        a1.username = "Alice"; a1.password = "pw1234"; a1.protocolVersion = kProtocolVersion;
        a1.capabilities = ProtocolCapabilities::defaultClientCapabilities();
        coord.handleClientPacket(&s1, a1);

        client_pkt::Authenticate a2;
        a2.username = "Bob"; a2.password = "pw1234"; a2.protocolVersion = kProtocolVersion;
        a2.capabilities = ProtocolCapabilities::defaultClientCapabilities();
        coord.handleClientPacket(&s2, a2);

        client_pkt::MoveInput mv;
        mv.direction = spatial::Direction::RIGHT;
        mv.seq = 1;
        coord.handleClientPacket(&s1, mv);
        coord.stepServerTick();
        coord.stepServerTick();

        client_pkt::AdminSlashCommand wCmd;
        wCmd.commandLine = "/w Bob hi";
        coord.handleClientPacket(&s1, wCmd);

        client_pkt::AdminSlashCommand muteCmd;
        muteCmd.commandLine = "/mute Bob 5m test";
        coord.handleClientPacket(&s1, muteCmd);

        const auto catalog = coord.buildCatalogDto();
        const auto alicePos = s1.characterId().has_value()
            ? coord.simulation().players.at(*s1.characterId()).position
            : spatial::WorldPosition{};
        const bool bobMuted = coord.moderation().active(SanctionKind::MUTE, coord.simulation().players.at(*s2.characterId()).accountId).has_value();

        res["coord"] = json{
            {"onlineCount", coord.onlineCount()},
            {"maps", static_cast<int>(catalog.maps.size())},
            {"classes", static_cast<int>(catalog.classes.size())},
            {"items", static_cast<int>(catalog.items.size())},
            {"aliceMap", alicePos.mapId},
            {"aliceX", alicePos.tileX},
            {"aliceY", alicePos.tileY},
            {"bobMuted", bobMuted},
            {"tick", coord.simulation().currentTick},
        };

        coord.close();
        store.close();
    }

    return res;
}
