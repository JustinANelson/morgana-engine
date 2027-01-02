#include "test_harness.hpp"

#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/PacketCodec.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <variant>

using namespace morgana::protocol;
using namespace morgana::domain;
using nlohmann::json;

namespace {

map::MapDefinition sampleMap(int id, int w, int h) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Packet Map";
    m.width = w;
    m.height = h;
    m.cells.resize(static_cast<size_t>(w * h));
    for (int i = 0; i < w * h; ++i) {
        if (i == 0 || i == w * h - 1) {
            m.cells[static_cast<size_t>(i)].attribute.data = map::tile_attr::Blocked{};
        }
    }
    return m;
}

} // namespace

void runProtocolPacketsTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "ClientPacket JSON + CBOR round-trip and defaults", [&]() {
        client_pkt::Authenticate auth;
        auth.username = "aria";
        auth.password = "secret";
        auth.protocolVersion = kProtocolVersion;
        const std::string encoded = PacketCodec::encodeClientJson(auth);
        const auto decoded = PacketCodec::decodeClientJson(encoded);
        MORGANA_CHECK(std::holds_alternative<client_pkt::Authenticate>(decoded));
        MORGANA_CHECK_EQ(std::get<client_pkt::Authenticate>(decoded), auth);

        const auto cborBytes = PacketCodec::encodeClientCbor(auth);
        const auto fromCbor = PacketCodec::decodeClientCbor(cborBytes);
        MORGANA_CHECK(std::holds_alternative<client_pkt::Authenticate>(fromCbor));
        MORGANA_CHECK_EQ(std::get<client_pkt::Authenticate>(fromCbor), auth);

        const auto oldAuth = PacketCodec::decodeClientJson(R"({"pkt":"c_auth","username":"bob","password":"pw"})");
        MORGANA_CHECK_EQ(std::get<client_pkt::Authenticate>(oldAuth).protocolVersion, 0);
        MORGANA_CHECK_EQ(std::get<client_pkt::Authenticate>(oldAuth).capabilities, ProtocolCapabilities::defaultClientCapabilities());
    });

    morgana::test::runTest(ctx, "Unknown forward-compatibility client and server packets", [&]() {
        const auto unkClient = PacketCodec::decodeClientJson(R"({"pkt":"c_future_99","x":42})");
        MORGANA_CHECK(std::holds_alternative<client_pkt::Unknown>(unkClient));
        MORGANA_CHECK_EQ(std::get<client_pkt::Unknown>(unkClient).rawType, std::string("c_future_99"));

        const auto unkServer = PacketCodec::decodeServerJson(R"({"pkt":"s_future_99","flag":true})");
        MORGANA_CHECK(std::holds_alternative<server_pkt::Unknown>(unkServer));
        MORGANA_CHECK_EQ(std::get<server_pkt::Unknown>(unkServer).rawType, std::string("s_future_99"));
    });

    morgana::test::runTest(ctx, "ServerPacket default omission vs keepsDefaults", [&]() {
        server_pkt::ChatBroadcast chat;
        chat.channel = ChatChannel::GLOBAL;
        chat.senderName = "Aria";
        chat.message = "hi";
        chat.colorHex = std::string(chatChannelColorHex(ChatChannel::GLOBAL));
        const std::string chatJson = PacketCodec::encodeServerJson(chat);
        const json cj = json::parse(chatJson);
        MORGANA_CHECK(!cj.contains("senderEntityId"));
        MORGANA_CHECK(!cj.contains("showOverheadBubble"));
        MORGANA_CHECK(!cj.contains("colorHex"));
        MORGANA_CHECK(!cj.contains("style"));
        MORGANA_CHECK(!cj.contains("notice"));
        const auto chatDec = std::get<server_pkt::ChatBroadcast>(PacketCodec::decodeServerJson(chatJson));
        MORGANA_CHECK_EQ(chatDec, chat);

        server_pkt::FloatingText ft;
        ft.mapId = 1;
        ft.tileX = 2;
        ft.tileY = 3;
        ft.text = "+10";
        ft.category = FloatingTextCategory::HEAL;
        ft.colorHex = std::string(floatingTextColorHex(FloatingTextCategory::HEAL));
        const std::string ftJson = PacketCodec::encodeServerJson(ft);
        MORGANA_CHECK(!json::parse(ftJson).contains("colorHex"));
        MORGANA_CHECK_EQ(std::get<server_pkt::FloatingText>(PacketCodec::decodeServerJson(ftJson)), ft);

        server_pkt::AuthResult ar;
        ar.success = true;
        ar.message = "Welcome";
        const json arJson = json::parse(PacketCodec::encodeServerJson(ar));
        MORGANA_CHECK(arJson.contains("serverProtocolVersion"));
        MORGANA_CHECK(arJson.contains("disabledModules"));
        MORGANA_CHECK(arJson.contains("serverTick"));
        MORGANA_CHECK(arJson.contains("capabilities"));

        server_pkt::ContentCatalogUpdated cat;
        const json catJson = json::parse(PacketCodec::encodeServerJson(cat));
        MORGANA_CHECK(catJson.contains("summaryMessage"));
        MORGANA_CHECK_EQ(catJson["summaryMessage"].get<std::string>(), std::string("World content updated."));
    });

    morgana::test::runTest(ctx, "Compact EntityMoves keys and CBOR frame round-trip", [&]() {
        server_pkt::EntityMoves moves;
        server_pkt::NpcMoved nm;
        nm.instanceId = "npc_1";
        nm.tileX = 4;
        nm.tileY = 7;
        nm.direction = spatial::Direction::RIGHT;
        moves.npcs.push_back(nm);
        server_pkt::PlayerMoved pm;
        pm.characterId = "p_1";
        pm.position.mapId = 1;
        pm.position.tileX = 5;
        pm.position.tileY = 6;
        moves.players.push_back(pm);

        const std::string mj = PacketCodec::encodeServerJson(moves);
        const json parsed = json::parse(mj);
        MORGANA_CHECK(parsed.contains("n"));
        MORGANA_CHECK(parsed.contains("p"));
        MORGANA_CHECK(parsed["n"][0].contains("i"));
        MORGANA_CHECK(!parsed["n"][0].contains("az"));

        const auto frame = PacketCodec::encodeServerCborFrame(moves);
        MORGANA_CHECK(frame.size() < mj.size());
        MORGANA_CHECK_EQ(frame, PacketCodec::cborFrameOf(mj));
        const auto dec = std::get<server_pkt::EntityMoves>(PacketCodec::decodeServerCborFrame(frame));
        MORGANA_CHECK_EQ(dec, moves);
    });

    morgana::test::runTest(ctx, "SaveMapDefinition and MapStateSnapshot with PackedMap and pkt discriminator", [&]() {
        const auto m = sampleMap(7, 6, 5);
        client_pkt::SaveMapDefinition saveMap{m};
        const std::string smJson = PacketCodec::encodeClientJson(saveMap);
        MORGANA_CHECK(smJson.find("\"_type\"") == std::string::npos);
        MORGANA_CHECK(smJson.find("\"pkt\":\"blocked\"") != std::string::npos);
        const auto smDec = std::get<client_pkt::SaveMapDefinition>(PacketCodec::decodeClientJson(smJson));
        MORGANA_CHECK_EQ(smDec, saveMap);

        server_pkt::MapStateSnapshot snap;
        snap.activeMap = m;
        snap.serverTick = 42;
        const auto frame = PacketCodec::encodeServerCborFrame(snap);
        const auto snapDec = std::get<server_pkt::MapStateSnapshot>(PacketCodec::decodeServerCborFrame(frame));
        MORGANA_CHECK(snapDec.activeMap.has_value());
        MORGANA_CHECK_EQ(*snapDec.activeMap, m);
        MORGANA_CHECK_EQ(snapDec.serverTick, int64_t(42));
    });

    morgana::test::runTest(ctx, "SwarmSnapshotPacket CBOR frame round-trip", [&]() {
        server_pkt::SwarmSnapshotPacket sw;
        sw.mapId = 3;
        sw.entities.push_back(server_pkt::SwarmEntityDto{1, "slime", 10, 2.5f, 3.5f, 20, 25, 0.4f});
        const auto dec = std::get<server_pkt::SwarmSnapshotPacket>(
            PacketCodec::decodeServerCborFrame(PacketCodec::encodeServerCborFrame(sw))
        );
        MORGANA_CHECK_EQ(dec, sw);
    });
}
