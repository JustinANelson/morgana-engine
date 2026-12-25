#include "core_tests_decls.hpp"

void testKinematicPhysics() {
    const auto defMeta = world::parseGameMetadata(nlohmann::json::object());
    assert(defMeta.physics.mode == "TOP_DOWN");

    const auto sideMeta = world::parseGameMetadata(nlohmann::json{
        {"physics", {
            {"mode", "SIDE_VIEW"},
            {"gravityPxPerSec2", 1200.0},
            {"jumpVelocityPxPerSec", 420.0},
            {"maxRunSpeedPxPerSec", 220.0}
        }}
    });
    assert(sideMeta.physics.mode == "SIDE_VIEW");
    assert(std::abs(sideMeta.physics.gravityPxPerSec2 - 1200.0f) < 0.01f);
    assert(std::abs(sideMeta.physics.jumpVelocityPxPerSec - 420.0f) < 0.01f);

    const auto beltMeta = world::parseGameMetadata(nlohmann::json{{"physics", {{"mode", "BELT_Z"}}}});
    assert(beltMeta.physics.mode == "BELT_Z");

    // One-way platform and ladder flags parse from map cell attributes.
    nlohmann::json mapJson = {
        {"id", 1}, {"name", "Stage"}, {"width", 4}, {"height", 4}, {"tileSize", 32},
        {"cells", nlohmann::json::array()}
    };
    for (int i = 0; i < 16; ++i) {
        nlohmann::json cell = {{"layers", nlohmann::json::object()}, {"attribute", {{"_type", "none"}}}};
        if (i == 5) cell["attribute"] = {{"_type", "one_way_platform"}};
        if (i == 6) cell["attribute"] = {{"_type", "ladder"}};
        mapJson["cells"].push_back(cell);
    }
    const auto parsedMap = world::parseMapDefinition(mapJson);
    assert(parsedMap.cellAt(1, 1)->isOneWayPlatform);
    assert(!parsedMap.cellAt(1, 1)->isLadder);
    assert(parsedMap.cellAt(2, 1)->isLadder);
    assert(!parsedMap.cellAt(2, 1)->isOneWayPlatform);

    // Wire decoding of altitudePx on player move and az on EntityMoves NpcMoved.
    const auto pm = protocol::decodeServerJson(R"({"pkt":"s_player_pos","c":"p1","p":{"mapId":1,"tileX":2,"tileY":3,"direction":"RIGHT","altitudePx":24.5}})");
    assert(std::holds_alternative<protocol::PlayerMovedPacket>(pm));
    assert(std::abs(std::get<protocol::PlayerMovedPacket>(pm).move.position.altitudePx - 24.5f) < 0.01f);

    const auto em = protocol::decodeServerJson(R"({"pkt":"s_moves","n":[{"i":"n1","x":4,"y":5,"d":"LEFT","az":18.0}]})");
    assert(std::holds_alternative<protocol::EntityMovesPacket>(em));
    assert(std::abs(std::get<protocol::EntityMovesPacket>(em).npcs.front().altitudePx - 18.0f) < 0.01f);

    // WorldState interpolates visAltitudePx smoothly toward targetAltitudePx.
    state::WorldState ws;
    ws.localCharacterId = "p1";
    ws.players["p1"] = state::PlayerEntity{};
    ws.players["p1"].characterId = "p1";
    ws.apply(pm, 0);
    assert(std::abs(ws.players["p1"].targetAltitudePx - 24.5f) < 0.01f);
    ws.stepInterpolation(0.02f);
    assert(ws.players["p1"].visAltitudePx > 0.0f && ws.players["p1"].visAltitudePx <= 24.5f);
}
