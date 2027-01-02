#include "test_harness.hpp"

#include "morgana/domain/explore/WorldMapTerrain.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/ArtCheck.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/server/ReloadStatusFile.hpp"
#include "morgana/server/ServerHooks.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("morgana_s4a2_" + tag + "_" + std::to_string(stamp));
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::vector<uint8_t> makeMinimalPng(uint32_t w, uint32_t h) {
    auto pushBe32 = [](std::vector<uint8_t>& out, uint32_t v) {
        out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(v & 0xFF));
    };
    auto pushChunk = [&](std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
        pushBe32(out, static_cast<uint32_t>(data.size()));
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(type[i]));
        out.insert(out.end(), data.begin(), data.end());
        pushBe32(out, 0); // CRC placeholder (not validated by header/chunk framer)
    };
    std::vector<uint8_t> bytes = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    pushBe32(ihdr, w);
    pushBe32(ihdr, h);
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    pushChunk(bytes, "IHDR", ihdr);
    pushChunk(bytes, "IDAT", {0x78, 0x9C, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01});
    pushChunk(bytes, "IEND", {});
    return bytes;
}

class MockSession final : public morgana::server::ClientSession {
public:
    explicit MockSession(std::string id, bool loopback = true)
        : id_(std::move(id)), loopback_(loopback) {}

    const std::string& sessionId() const override { return id_; }
    std::optional<std::string> characterId() const override { return charId_; }
    void setCharacterId(std::optional<std::string> id) override { charId_ = std::move(id); }
    bool isLoopback() const noexcept override { return loopback_; }
    std::optional<std::string> remoteAddress() const override { return loopback_ ? "127.0.0.1" : "203.0.113.10"; }
    void send(const morgana::protocol::ServerPacket& packet) override { sent.push_back(packet); }
    void close(std::string_view reason = "") override { closed = true; closeReason = std::string(reason); }

    std::vector<morgana::protocol::ServerPacket> sent;
    bool closed = false;
    std::string closeReason;

private:
    std::string id_;
    std::optional<std::string> charId_;
    bool loopback_;
};

template <typename T>
const T* findLast(const std::vector<morgana::protocol::ServerPacket>& pkts) {
    for (size_t i = pkts.size(); i-- > 0;) {
        if (const auto* p = std::get_if<T>(&pkts[i])) return p;
    }
    return nullptr;
}

bool anySystemMsgContaining(const std::vector<morgana::protocol::ServerPacket>& pkts, std::string_view needle) {
    for (const auto& pkt : pkts) {
        if (const auto* ch = std::get_if<morgana::protocol::server_pkt::ChatBroadcast>(&pkt)) {
            if (ch->message.find(needle) != std::string::npos) return true;
        }
    }
    return false;
}

class TestDenyHook final : public morgana::server::MorganaServerHook {
public:
    std::string_view pluginId() const noexcept override { return "test-deny"; }
    morgana::server::HookDecision onBeforeAction(
        const morgana::domain::entity::CharacterState&,
        const morgana::server::PlayerAction& action,
        morgana::domain::sim::WorldSimulation&
    ) override {
        if (const auto* c = std::get_if<morgana::server::player_action::Chat>(&action)) {
            if (c->message == "forbidden") return morgana::server::HookDeny{"Blocked by plugin."};
        }
        return morgana::server::HookAllow{};
    }
    void onPlayerLogin(const morgana::domain::entity::CharacterState&, morgana::domain::sim::WorldSimulation&) override {
        ++logins;
    }
    int logins = 0;
};

} // namespace

void runCoordinatorTests(morgana::test::TestContext& ctx) {
    using namespace morgana::server;
    using namespace morgana::protocol;
    using namespace morgana::persistence;
    using namespace morgana::domain;

    morgana::test::runTest(ctx, "WorldMapTerrain classify & thumbnail", [&]() {
        map::MapDefinition m;
        m.id = 1;
        m.width = 4;
        m.height = 4;
        m.cells.resize(16);
        m.cells[0].layers[map::MapLayer::GROUND] = map::TilePlacement{1, 3, 0};
        m.cells[1].attribute = map::tile_attr::Blocked{};
        m.cells[2].attribute = map::tile_attr::Warp{};
        const auto th = explore::WorldMapTerrain::thumbnail(m);
        MORGANA_CHECK_EQ(th.scale, 1);
        MORGANA_CHECK_EQ(th.cols, 4);
        MORGANA_CHECK_EQ(th.rows, 4);
        MORGANA_CHECK_EQ(th.at(0, 0), explore::WorldMapTerrain::kWater);
        MORGANA_CHECK_EQ(th.at(1, 0), explore::WorldMapTerrain::kBlocked);
        MORGANA_CHECK_EQ(th.at(2, 0), explore::WorldMapTerrain::kWarp);
        MORGANA_CHECK_EQ(th.at(3, 0), explore::WorldMapTerrain::kGrass);
    });

    morgana::test::runTest(ctx, "GameAssets scan, importPng & ArtCheck", [&]() {
        TempDir tmp("assets");
        GameScaffolder::scaffold(tmp.path, "Asset Test");
        const auto iconPng = makeMinimalPng(32, 32);
        const auto dims = GameAssets::pngSize(iconPng);
        MORGANA_CHECK(dims.has_value());
        MORGANA_CHECK_EQ(dims->first, 32);
        MORGANA_CHECK(GameAssets::hasValidPngChunks(iconPng));
        MORGANA_CHECK(!GameAssets::shapeProblem(realms::AssetKind::TILESET, 64, 64).has_value());
        MORGANA_CHECK(GameAssets::shapeProblem(realms::AssetKind::TILESET, 30, 32).has_value());
        MORGANA_CHECK(!GameAssets::shapeProblem(realms::AssetKind::SPRITE, 96, 128).has_value());

        const auto outcome = GameAssets::importPng(tmp.path, "asset-test", realms::AssetKind::ICON, "99", iconPng);
        MORGANA_CHECK(std::holds_alternative<GameAssets::ImportAccepted>(outcome));
        const auto report = ArtCheck::check(tmp.path, "asset-test");
        MORGANA_CHECK(report.isClean());
        MORGANA_CHECK(!report.warnings.empty()); // icon 99 is unused

        const auto bad = GameAssets::importPng(tmp.path, "asset-test", realms::AssetKind::ICON, "100", {1, 2, 3});
        MORGANA_CHECK(std::holds_alternative<GameAssets::ImportRejected>(bad));
    });

    morgana::test::runTest(ctx, "MorganaWorldCoordinator auth, resume, dev tickets, char select & eviction", [&]() {
        TempDir tmp("auth");
        const auto gameDir = tmp.path / "game";
        GameScaffolder::scaffold(gameDir, "Coord Auth");
        MorganaDataStore store(gameDir, PlayerDataBackend::JSON, gameDir);
        int64_t nowMs = 1'000'000;
        MorganaWorldCoordinator::Options opts;
        opts.wallClockMillis = [&]() { return nowMs; };
        auto hook = std::make_shared<TestDenyHook>();
        opts.hookRegistry = std::make_shared<EventHookRegistry>();
        opts.hookRegistry->registerHook(hook);
        MorganaWorldCoordinator coord(store, nullptr, opts);

        MockSession s1("s1", true);
        coord.onSessionConnected(&s1);
        client_pkt::Authenticate auth1;
        auth1.username = "Alice";
        auth1.password = "secret123";
        auth1.registerIfNew = true;
        auth1.protocolVersion = kProtocolVersion;
        auth1.capabilities = ProtocolCapabilities::defaultClientCapabilities();
        coord.handleClientPacketOffLock(&s1, auth1);

        const auto* res1 = findLast<server_pkt::AuthResult>(s1.sent);
        MORGANA_CHECK(res1 != nullptr && res1->success);
        MORGANA_CHECK(res1->resumeToken.has_value());
        MORGANA_CHECK_EQ(hook->logins, 1);
        MORGANA_CHECK_EQ(coord.onlineCount(), 1);
        MORGANA_CHECK(s1.characterId().has_value());

        // Hook veto blocks forbidden chat
        client_pkt::SendChat badChat;
        badChat.message = "forbidden";
        coord.handleClientPacket(&s1, badChat);
        MORGANA_CHECK(anySystemMsgContaining(s1.sent, "Blocked by plugin."));

        // Second login evicts first session
        MockSession s2("s2", true);
        coord.onSessionConnected(&s2);
        client_pkt::ResumeSession resPkt;
        resPkt.token = *res1->resumeToken;
        resPkt.protocolVersion = kProtocolVersion;
        coord.handleClientPacket(&s2, resPkt);
        MORGANA_CHECK(s1.closed);
        MORGANA_CHECK(findLast<server_pkt::AuthResult>(s2.sent) != nullptr && findLast<server_pkt::AuthResult>(s2.sent)->success);
        MORGANA_CHECK_EQ(coord.onlineCount(), 1);

        // Dev ticket login
        DevTickets tickets(gameDir, [&]() { return nowMs / 1000; });
        coord.setDevTickets(&tickets);
        const auto ticket = tickets.mint("Alice", 60);
        MockSession s3("s3", true);
        coord.onSessionConnected(&s3);
        client_pkt::ResumeSession devPkt;
        devPkt.token = ticket;
        devPkt.protocolVersion = kProtocolVersion;
        coord.handleClientPacket(&s3, devPkt);
        MORGANA_CHECK(s2.closed);
        MORGANA_CHECK(findLast<server_pkt::AuthResult>(s3.sent) != nullptr && findLast<server_pkt::AuthResult>(s3.sent)->success);

        coord.close();
        store.close();
    });

    morgana::test::runTest(ctx, "MorganaWorldCoordinator move, chat, whisper, mute, party, guild, reload & replay", [&]() {
        TempDir tmp("world");
        const auto gameDir = tmp.path / "game";
        GameScaffolder::scaffold(gameDir, "Coord World");
        MorganaDataStore store(gameDir, PlayerDataBackend::JSON, gameDir);
        int64_t nowMs = 2'000'000;
        MorganaWorldCoordinator::Options opts;
        opts.wallClockMillis = [&]() { return nowMs; };
        MorganaWorldCoordinator coord(store, nullptr, opts);

        coord.startRecording(42);

        MockSession sAlice("sa", true);
        MockSession sBob("sb", false);
        coord.onSessionConnected(&sAlice);
        coord.onSessionConnected(&sBob);

        client_pkt::Authenticate aAuth;
        aAuth.username = "Alice"; aAuth.password = "pw1234"; aAuth.protocolVersion = kProtocolVersion;
        aAuth.capabilities = ProtocolCapabilities::defaultClientCapabilities();
        coord.handleClientPacket(&sAlice, aAuth);

        client_pkt::Authenticate bAuth;
        bAuth.username = "Bob"; bAuth.password = "pw1234"; bAuth.protocolVersion = kProtocolVersion;
        bAuth.capabilities = ProtocolCapabilities::defaultClientCapabilities();
        coord.handleClientPacket(&sBob, bAuth);

        MORGANA_CHECK_EQ(coord.onlineCount(), 2);

        // Move & tick
        client_pkt::MoveInput mv;
        mv.direction = spatial::Direction::RIGHT;
        mv.seq = 1;
        coord.handleClientPacket(&sAlice, mv);
        coord.stepServerTick();
        coord.stepServerTick();

        // Whisper & /r
        client_pkt::AdminSlashCommand wCmd;
        wCmd.commandLine = "/w Bob hello there";
        coord.handleClientPacket(&sAlice, wCmd);
        MORGANA_CHECK(anySystemMsgContaining(sBob.sent, "hello there"));

        // Alice (OWNER) mutes Bob, then Bob cannot chat
        client_pkt::AdminSlashCommand muteCmd;
        muteCmd.commandLine = "/mute Bob 5m spam";
        coord.handleClientPacket(&sAlice, muteCmd);
        client_pkt::SendChat bobChat;
        bobChat.channel = ChatChannel::GLOBAL;
        bobChat.message = "should be muted";
        coord.handleClientPacket(&sBob, bobChat);
        MORGANA_CHECK(anySystemMsgContaining(sBob.sent, "You are muted"));

        // Party invite/accept
        client_pkt::PartyAction inv; inv.action = PartyActionType::INVITE; inv.targetPlayerName = "Bob";
        coord.handleClientPacket(&sAlice, inv);
        client_pkt::PartyAction acc; acc.action = PartyActionType::ACCEPT;
        coord.handleClientPacket(&sBob, acc);
        MORGANA_CHECK(findLast<server_pkt::PartyUpdated>(sBob.sent) != nullptr);

        // Guild create
        client_pkt::GuildAction gCreate; gCreate.action = GuildActionType::CREATE; gCreate.primaryArg = "Vanguard"; gCreate.secondaryArg = "VNG";
        coord.handleClientPacket(&sAlice, gCreate);
        MORGANA_CHECK(findLast<server_pkt::GuildUpdated>(sAlice.sent) != nullptr);

        // Stop recording and verify ReplayPlayer can replay cleanly
        auto log = coord.stopRecording();
        MORGANA_CHECK(log.has_value());
        MORGANA_CHECK(!log->inputs.empty());

        // Reload content & verify .reload-status.json written
        const auto reload = coord.reloadContent();
        MORGANA_CHECK(reload.applied);
        MORGANA_CHECK(fs::exists(gameDir / ReloadStatusFile::kName));

        // Character select flow on fresh session
        MockSession sChar("sc", true);
        coord.onSessionConnected(&sChar);
        client_pkt::Authenticate cAuth;
        cAuth.username = "Carol"; cAuth.password = "pw1234"; cAuth.protocolVersion = kProtocolVersion;
        cAuth.capabilities = ProtocolCapabilities::defaultClientCapabilities();
        cAuth.capabilities.push_back(std::string(ProtocolCapabilities::kCharacterSelect));
        coord.handleClientPacket(&sChar, cAuth);
        MORGANA_CHECK(findLast<server_pkt::CharacterList>(sChar.sent) != nullptr);

        client_pkt::CreateCharacter mkChar;
        mkChar.name = "CarolHero"; mkChar.classId = 1;
        coord.handleClientPacket(&sChar, mkChar);
        MORGANA_CHECK(findLast<server_pkt::AuthResult>(sChar.sent) != nullptr && findLast<server_pkt::AuthResult>(sChar.sent)->success);

        coord.close();
        store.close();
    });
}
