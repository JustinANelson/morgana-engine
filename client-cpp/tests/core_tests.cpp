#include "assets/AssetSync.hpp"
#include "core/ClientLog.hpp"
#include "core/ClientSettings.hpp"
#include "core/GamepadMapping.hpp"
#include "core/GamepadProfile.hpp"
#include "core/WorldZoom.hpp"
#include "editor/ContentFormSession.hpp"
#include "editor/EventEditSession.hpp"
#include "editor/MapEditSession.hpp"
#include "protocol/Packets.hpp"
#include "render/TiltProjection.hpp"
#include "render/StandingProps.hpp"
#include "render/Atmosphere.hpp"
#include "render/WorldFx.hpp"
#include "render/PaperdollComposer.hpp"
#include "state/ClientWatchdog.hpp"
#include "state/WorldState.hpp"
#include "ui/CustomHud.hpp"
#include "ui/TipText.hpp"
#include "ui/NameLabels.hpp"
#include "ui/GateWindowText.hpp"
#include "ui/PluginWindowLayout.hpp"
#include "ui/TouchControlsLayout.hpp"
#include "ui/UiTelemetry.hpp"
#include "world/MapData.hpp"
#include "world/WorldObjectSprites.hpp"

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>

using namespace morgana;

void testLocalization(); // tests/i18n_tests.cpp

static void testWorldZoom() {
    assert(core::WorldZoom::pinchDelta(100.0f, 130.0f) == 1);
    assert(core::WorldZoom::pinchDelta(100.0f, 75.0f) == -1);
    assert(core::WorldZoom::pinchDelta(100.0f, 110.0f) == 0);
    assert(core::WorldZoom::pinchDelta(0.0f, 50.0f) == 0);
    assert(core::WorldZoom::autoScale(1280, 720, 1.0f) == 1);
    assert(core::WorldZoom::autoScale(1920, 1080, 1.0f) == 2);
    assert(core::WorldZoom::autoScale(2560, 1440, 1.0f) == 3);
    assert(core::WorldZoom::autoScale(3840, 2160, 1.0f) == 3);
    assert(core::WorldZoom::autoScale(400, 800, 3.0f) == 1);
    assert(core::WorldZoom::nextSetting(0) == 1);
    assert(core::WorldZoom::nextSetting(3) == core::WorldZoom::HALF);
    assert(core::WorldZoom::nextSetting(core::WorldZoom::HALF) == core::WorldZoom::FIT);
    assert(core::WorldZoom::nextSetting(core::WorldZoom::FIT) == 0);
    assert(core::WorldZoom::step(1, -1) == core::WorldZoom::HALF);
    assert(core::WorldZoom::step(core::WorldZoom::HALF, -1) == core::WorldZoom::FIT);
    assert(core::WorldZoom::step(core::WorldZoom::FIT, -1) == core::WorldZoom::FIT);
    assert(core::WorldZoom::label(0) == "Auto");
    assert(core::WorldZoom::label(3) == "3x");
    assert(core::WorldZoom::label(core::WorldZoom::HALF) == "0.5x");
    assert(core::WorldZoom::label(core::WorldZoom::FIT) == "Fit");
    assert(core::WorldZoom::resolveScale(core::WorldZoom::HALF, 1280, 720, 1.0f, 64, 48, 32) == 0.5f);
    assert(core::WorldZoom::resolveScale(core::WorldZoom::FIT, 1280, 720, 1.0f, 64, 48, 32) < 0.5f);
}

static void testProtocolPackets() {
    assert(protocol::PROTOCOL_VERSION == 4);

    const std::string authJson = protocol::encodeClientJson(
        protocol::AuthenticatePacket{"Krynn1", "pw"}
    );
    const auto parsedAuth = nlohmann::json::parse(authJson);
    assert(parsedAuth.at("pkt") == "c_auth");
    assert(parsedAuth.at("protocolVersion") == 4);

    const std::string chatJson = protocol::encodeClientJson(
        protocol::SendChatPacket{"MAP", "hello"}
    );
    assert(nlohmann::json::parse(chatJson).at("pkt") == "c_chat");

    const std::string pingJson = protocol::encodeClientJson(protocol::PingPacket{12345});
    assert(nlohmann::json::parse(pingJson).at("clientTimestampMs") == 12345);

    // The server leaves out fields at their default: a dead monster's hp vital arrives without "cur" and must read as 0.
    const auto deadNpc = protocol::decodeServerJson(
        R"({"pkt":"s_npc_sync","npc":{"instanceId":"m1","npcId":20,"vitals":{"hp":{"max":46}}}})");
    assert(std::holds_alternative<protocol::NpcUpdatedPacket>(deadNpc));
    assert(std::get<protocol::NpcUpdatedPacket>(deadNpc).npc.hp == 0);
    assert(std::get<protocol::NpcUpdatedPacket>(deadNpc).npc.maxHp == 46);
    assert(!std::get<protocol::NpcUpdatedPacket>(deadNpc).npc.alive);

    const auto pongPkt = protocol::decodeServerJson(R"({"pkt":"s_pong","clientTimestampMs":12345,"serverTick":99})");
    assert(std::holds_alternative<protocol::PongPacket>(pongPkt));
    assert(std::get<protocol::PongPacket>(pongPkt).clientTimestampMs == 12345);
    assert(std::get<protocol::PongPacket>(pongPkt).serverTick == 99);

    // s_spectate: watch a player while fallen; null means back to yourself.
    {
        const auto watch = protocol::decodeServerJson(R"({"pkt":"s_spectate","characterId":"char-9"})");
        assert(std::holds_alternative<protocol::SpectateTargetPacket>(watch));
        assert(std::get<protocol::SpectateTargetPacket>(watch).characterId == "char-9");
        const auto stop = protocol::decodeServerJson(R"({"pkt":"s_spectate","characterId":null})");
        assert(std::get<protocol::SpectateTargetPacket>(stop).characterId.empty());
    }
    // cbor_frames: the server sends the JSON tree as binary CBOR; it decodes to the same packet.
    {
        const auto bytes = nlohmann::json::to_cbor(nlohmann::json{{"pkt", "s_pong"}, {"clientTimestampMs", 12345}, {"serverTick", 99}});
        const std::string frame(bytes.begin(), bytes.end());
        assert(protocol::isCborPayload(frame));
        assert(!protocol::isCborPayload(R"({"pkt":"s_pong"})"));
        const auto cborPong = protocol::decodeServerJson(frame);
        assert(std::holds_alternative<protocol::PongPacket>(cborPong));
        assert(std::get<protocol::PongPacket>(cborPong).serverTick == 99);
        // The server's fast path writes maps and arrays with indefinite length (0xBF ... 0xFF).
        const std::string indefinite = std::string("\xBF\x63pkt\x66s_pong\x6AserverTick\x18\x63\xFF", 26);
        assert(protocol::isCborPayload(indefinite));
        const auto indefPong = protocol::decodeServerJson(indefinite);
        assert(std::holds_alternative<protocol::PongPacket>(indefPong));
        assert(std::get<protocol::PongPacket>(indefPong).serverTick == 99);
        const auto caps = protocol::AuthenticatePacket{}.capabilities;
#if !defined(__ANDROID__) && !defined(__APPLE__)
        assert(std::find(caps.begin(), caps.end(), "cbor_frames") != caps.end());
#endif
    }

    const auto authOk = protocol::decodeServerJson(R"({"pkt":"s_auth_res","success":true,"message":"ok","character":{"id":"char-1"}})");
    assert(std::holds_alternative<protocol::AuthResultPacket>(authOk));
    assert(std::get<protocol::AuthResultPacket>(authOk).success);
    assert(std::get<protocol::AuthResultPacket>(authOk).characterId == "char-1");

    const auto authFail = protocol::decodeServerJson(R"({"pkt":"s_auth_res","success":false,"message":"Protocol mismatch","serverProtocolVersion":4})");
    assert(std::holds_alternative<protocol::AuthResultPacket>(authFail));
    assert(!std::get<protocol::AuthResultPacket>(authFail).success);
    assert(std::get<protocol::AuthResultPacket>(authFail).serverProtocolVersion == 4);

    const std::string moveJson = protocol::encodeClientJson(
        protocol::MoveInputPacket{protocol::Direction::UP_RIGHT, protocol::MovementMode::SUB_TILE, 5.656f, -5.656f, 7}
    );
    const auto parsedMove = nlohmann::json::parse(moveJson);
    assert(parsedMove.at("pkt") == "c_move");
    assert(parsedMove.at("direction") == "UP_RIGHT");
    assert(parsedMove.at("mode") == "SUB_TILE");
    assert(parsedMove.at("seq") == 7);

    assert(protocol::primaryCardinal(protocol::Direction::UP_RIGHT) == protocol::Direction::UP);
    assert(protocol::primaryCardinal(protocol::Direction::DOWN_LEFT) == protocol::Direction::DOWN);

    assert(nlohmann::json::parse(protocol::encodeClientJson(protocol::InteractPacket{})).at("pkt") == "c_interact");
    assert(nlohmann::json::parse(protocol::encodeClientJson(protocol::PickupPacket{})).at("pkt") == "c_pickup");
    assert(nlohmann::json::parse(protocol::encodeClientJson(protocol::UseInventorySlotPacket{3})).at("slotIndex") == 3);
    assert(nlohmann::json::parse(protocol::encodeClientJson(protocol::DropInventorySlotPacket{2, 5})).at("amount") == 5);
    assert(nlohmann::json::parse(protocol::encodeClientJson(protocol::SelectDialogueChoicePacket{12, 1})).at("choiceIndex") == 1);

    protocol::CharacterAppearanceChoice choice{
        "fair", "spiky", "raven", "traveler", "crimson", "trousers", "charcoal"
    };
    const std::string createJson = protocol::encodeClientJson(
        protocol::CreateCharacterPacket{"Arthur", 1, 0, choice}
    );
    const auto parsedCreate = nlohmann::json::parse(createJson);
    assert(parsedCreate.at("pkt") == "c_create_character");
    assert(parsedCreate.at("name") == "Arthur");
    assert(parsedCreate.at("appearance").at("hairStyleId") == "spiky");

    const std::string updateJson = protocol::encodeClientJson(
        protocol::UpdateAppearancePacket{choice}
    );
    const auto parsedUpdate = nlohmann::json::parse(updateJson);
    assert(parsedUpdate.at("pkt") == "c_update_appearance");
    assert(parsedUpdate.at("appearance").at("shirtColorId") == "crimson");

    const std::string charListPayload = R"({
        "pkt": "s_character_list",
        "maxCharacters": 4,
        "characters": [{"id": "c1", "name": "Arthur", "classId": 1, "className": "Melee", "level": 5, "spriteId": 1}],
        "appearance": {
            "bodySpriteId": 70,
            "skinTones": [{"id": "fair", "name": "Fair", "hex": "#f5d0b5"}],
            "hairStyles": [{"id": "spiky", "name": "Spiky", "spriteId": 40}],
            "hairColors": [{"id": "raven", "name": "Raven", "hex": "#323442"}]
        }
    })";
    const auto pkt = protocol::decodeServerJson(charListPayload);
    assert(std::holds_alternative<protocol::CharacterListPacket>(pkt));
    const auto& list = std::get<protocol::CharacterListPacket>(pkt);
    assert(list.maxCharacters == 4);
    assert(list.characters.size() == 1);
    assert(list.appearance.has_value());
    assert(list.appearance->bodySpriteId == 70);

    const auto unk = protocol::decodeServerJson(R"({"pkt": "s_future_packet", "foo": 123})");
    assert(std::holds_alternative<protocol::UnknownServerPacket>(unk));
}

static void testPaperdollComposer() {
    using namespace protocol;
    const std::vector<PaperdollLayer> base = {
        {PaperdollSlot::BODY, 70, "#f5d0b5", {}, false},
        {PaperdollSlot::LEGS, 60, "#3c404c", {}, false},
        {PaperdollSlot::TORSO, 50, "#b83a3a", {}, false},
        {PaperdollSlot::HAIR, 40, "#323442", {}, false}
    };
    const std::vector<PaperdollLayer> eq = {
        {PaperdollSlot::TORSO, 11, std::nullopt, {}, false}
    };
    const auto resolved = render::PaperdollComposer::resolveCharacterLayers(base, eq, Direction::DOWN);
    assert(resolved.size() == 4);
    assert(resolved[0].slot == PaperdollSlot::BODY);
    assert(resolved[1].slot == PaperdollSlot::LEGS);
    assert(resolved[2].slot == PaperdollSlot::TORSO && resolved[2].spriteId == 11);
    assert(resolved[3].slot == PaperdollSlot::HAIR);

    render::RgbaBuffer whiteCell(2, 2);
    whiteCell.pixels = {0xFFFFFFFFu, 0xFFFFFFFFu, 0u, 0u};
    const auto tinted = render::PaperdollComposer::composite(
        2, 2, {render::ComposedPixelLayer{PaperdollSlot::TORSO, &whiteCell, "#804020", false}}
    );
    assert(tinted.pixels[0] == 0x804020FFu);
    assert(tinted.pixels[2] == 0u);

    // No BODY layer (a game without an appearance body): the character's own sheet is drawn under its gear.
    render::RgbaBuffer bodySheet(4, 2);  // two 2x1 columns: red, then green
    bodySheet.pixels = {0xFF0000FFu, 0xFF0000FFu, 0x00FF00FFu, 0x00FF00FFu, 0u, 0u, 0u, 0u};
    render::RgbaBuffer capSheet(4, 2);   // only the left pixel of each column
    capSheet.pixels = {0x0000FFFFu, 0u, 0x0000FFFFu, 0u, 0u, 0u, 0u, 0u};
    const auto lookup = [&](int id) -> const render::RgbaBuffer* { return id == 9 ? &capSheet : nullptr; };
    const std::vector<PaperdollLayer> gearOnly = {{PaperdollSlot::HEAD, 9, std::nullopt, {}, false}};
    const auto cell = render::PaperdollComposer::composeCell(gearOnly, Direction::DOWN, 2, 1, 1, 0, lookup, &bodySheet);
    assert(cell.pixels[0] == 0x0000FFFFu);  // the cap over the body
    assert(cell.pixels[1] == 0x00FF00FFu);  // column 1 of the body sheet
    const auto noBody = render::PaperdollComposer::composeCell(gearOnly, Direction::DOWN, 2, 1, 1, 0, lookup, nullptr);
    assert(noBody.pixels[1] == 0u);
    // A real BODY layer wins: the sprite sheet is not drawn.
    const std::vector<PaperdollLayer> withBody = {{PaperdollSlot::BODY, 9, std::nullopt, {}, false}};
    const auto own = render::PaperdollComposer::composeCell(withBody, Direction::DOWN, 2, 1, 0, 0, lookup, &bodySheet);
    assert(own.pixels[1] == 0u);
}

static void testSkillButtonLabel() {
    world::ActionSkillSummary s;
    s.name = "Sidestep";
    assert(world::skillButtonLabel(s) == "Sidestep");
    s.name = "Shoulder Charge";
    assert(world::skillButtonLabel(s) == "Shoulder");
    s.name = "Fan of Steel";
    assert(world::skillButtonLabel(s) == "Steel");
    s.name = "Extraordinarily";
    assert(world::skillButtonLabel(s) == "Extraord");
    s.shortName = "Fan";
    assert(world::skillButtonLabel(s) == "Fan");
}

static void testSpriteProfileDefaults() {
    // The server leaves out fields at their default: a 32 px game's sprites block arrives without cellWidth.
    const auto p = world::parseSpriteProfile(nlohmann::json::parse(R"({"cellHeight":48,"paperdollingV2":true})"));
    assert(p.cellWidth == 32);
    assert(p.cellHeight == 48);
    assert(p.paperdollingV2);
    const auto big = world::parseSpriteProfile(nlohmann::json::parse(R"({"cellWidth":64,"cellHeight":64})"));
    assert(big.cellWidth == 64 && big.cellHeight == 64);
}

static void testTiltProjection() {
    render::TiltProjection p;
    p.t = 0.85f; p.c = 0.7f; p.screenH = 720.0f;
    p.flatPivotX = 900.0f; p.flatPivotY = 1500.0f;
    p.screenPivotX = 640.0f; p.screenPivotY = 432.0f;
    float x = 0.0f, y = 0.0f;
    p.project(900.0f, 1500.0f, x, y);
    assert(std::fabs(x - 640.0f) < 0.01f && std::fabs(y - 432.0f) < 0.01f); // the focus stays put
    assert(p.scaleAt(1000.0f) < 1.0f && p.scaleAt(1800.0f) > 1.0f);        // far is smaller, near is bigger
    // Straight lines stay straight (a homography): three points on a slanted flat line stay collinear.
    float ax, ay, bx, by, cx, cy;
    p.project(500.0f, 1000.0f, ax, ay);
    p.project(700.0f, 1300.0f, bx, by);
    p.project(900.0f, 1600.0f, cx, cy);
    assert(std::fabs((bx - ax) * (cy - ay) - (by - ay) * (cx - ax)) < 0.5f);
    // unproject is the inverse, near and far.
    for (float fy : {300.0f, 1200.0f, 1500.0f, 2000.0f}) {
        float sx, sy, rx, ry;
        p.project(1234.0f, fy, sx, sy);
        assert(p.unproject(sx, sy, rx, ry));
        assert(std::fabs(rx - 1234.0f) < 0.05f && std::fabs(ry - fy) < 0.05f);
    }
    // Above the horizon there is no ground.
    float hx, hy;
    assert(!p.unproject(640.0f, -5000.0f, hx, hy));

    // Yaw rotation: pivot stays put, project/unproject round-trips, depth scaling & face culling follow yaw.
    constexpr float kPi = 3.14159265359f;
    for (float yaw : {0.0f, kPi * 0.25f, kPi * 0.5f, kPi, -kPi * 0.5f}) {
        p.setYaw(yaw);
        float px = 0.0f, py = 0.0f;
        p.project(p.flatPivotX, p.flatPivotY, px, py);
        assert(std::fabs(px - p.screenPivotX) < 0.01f && std::fabs(py - p.screenPivotY) < 0.01f);

        for (float ox : {-300.0f, 0.0f, 250.0f}) {
            for (float oy : {-400.0f, 0.0f, 220.0f}) {
                float sx = 0.0f, sy = 0.0f, rx = 0.0f, ry = 0.0f;
                p.project(p.flatPivotX + ox, p.flatPivotY + oy, sx, sy);
                assert(p.unproject(sx, sy, rx, ry));
                assert(std::fabs(rx - (p.flatPivotX + ox)) < 0.1f && std::fabs(ry - (p.flatPivotY + oy)) < 0.1f);
            }
        }
        // Moving ahead along (sinY, -cosY) shrinks scale (< 1); moving behind grows scale (> 1).
        assert(p.scaleAt(p.flatPivotX + p.sinY * 300.0f, p.flatPivotY - p.cosY * 300.0f) < 1.0f);
        assert(p.scaleAt(p.flatPivotX - p.sinY * 200.0f, p.flatPivotY + p.cosY * 200.0f) > 1.0f);
    }
    p.setYaw(0.0f);
    assert(p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, 1.0f));
    assert(!p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, -1.0f));
    p.setYaw(kPi);
    assert(!p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, 1.0f));
    assert(p.faceVisible(p.flatPivotX, p.flatPivotY, 0.0f, -1.0f));
}

static void testStandingProps() {
    // A 5 x 6 map: a tree with a trunk footprint at (2,4) and a three-wide canopy on rows 1-3 (the side columns have no
    // footprint), a lone blocked rock at (0,5), an awning at (4,0) with no footprint, and a fringe tile at (1,5) below
    // the tree's row that must not join it.
    world::MapDefinition m;
    m.width = 5; m.height = 6; m.tileSize = 32;
    m.cells.resize(30);
    auto at = [&](int x, int y) -> world::MapCell& { return m.cells[static_cast<std::size_t>(y * 5 + x)]; };
    const world::TileRef t{1, 0, 0};
    const int MASK = static_cast<int>(world::MapLayer::MASK_1);
    const int FR = static_cast<int>(world::MapLayer::FRINGE_1);
    at(2, 4).layers[MASK] = t; at(2, 4).blocked = true;
    for (int y = 1; y <= 3; ++y) for (int x = 1; x <= 3; ++x) at(x, y).layers[FR] = t;
    at(0, 5).layers[MASK] = t; at(0, 5).blocked = true;
    at(4, 0).layers[FR] = t;
    at(1, 4).layers[FR] = t; // joins the canopy at (1,3) on the trunk's own row
    at(1, 5).layers[FR] = t; // below the anchor row: never joins
    const auto sp = render::StandingProps::compute(m);
    assert(sp.anchorAt(2, 4) == 4 && (sp.flagsAt(2, 4) & render::StandingProps::kMaskStands));
    for (int y = 1; y <= 3; ++y) for (int x = 1; x <= 3; ++x) {
        assert(sp.anchorAt(x, y) == 4);
        assert(sp.flagsAt(x, y) & render::StandingProps::kFringeStands);
    }
    assert(sp.anchorAt(1, 4) == 4);                 // same row as the footprint: stands at ground level
    assert(sp.anchorAt(1, 5) == -1);                // in front of the footprint: lies on the ground
    assert(sp.anchorAt(0, 5) == 5 && sp.flagsAt(0, 5) == render::StandingProps::kMaskStands);
    assert(sp.anchorAt(4, 0) == -1 && sp.flagsAt(4, 0) == 0); // no footprint: stays flat
    assert(sp.anchorAt(-1, 0) == -1 && sp.anchorAt(9, 9) == -1);

    // Two props stacked in one column keep their own rows.
    world::MapDefinition s2;
    s2.width = 1; s2.height = 5; s2.tileSize = 32;
    s2.cells.resize(5);
    s2.cells[0].layers[FR] = t;
    s2.cells[1].layers[MASK] = t; s2.cells[1].blocked = true; s2.cells[1].layers[FR] = t;
    s2.cells[2].layers[FR] = t;
    s2.cells[3].layers[FR] = t;
    s2.cells[4].layers[MASK] = t; s2.cells[4].blocked = true;
    const auto sp2 = render::StandingProps::compute(s2);
    assert(sp2.anchorAt(0, 4) == 4 && sp2.anchorAt(0, 3) == 4 && sp2.anchorAt(0, 2) == 4);
    assert(sp2.anchorAt(0, 1) == 1 && sp2.anchorAt(0, 0) == 1);

    // Walls (faceRows 2): a 1 x 7 column, wall on rows 0-4 and floor on 5-6. Rows 3-4 are the face (base 4), rows 0-2
    // are tops anchored at their own physical row y (never shifted south by +F). Without `walls` nothing about them stands.
    world::MapDefinition wm;
    wm.width = 1; wm.height = 7; wm.tileSize = 32;
    wm.cells.resize(7);
    const int GR = static_cast<int>(world::MapLayer::GROUND);
    for (int y = 0; y < 7; ++y) { wm.cells[static_cast<std::size_t>(y)].layers[GR] = t; wm.cells[static_cast<std::size_t>(y)].blocked = y < 5; }
    assert(render::StandingProps::compute(wm).flagsAt(0, 3) == 0);
    wm.wallFaceRows = 2;
    const auto sw = render::StandingProps::compute(wm);
    assert(sw.wallFaceRows == 2);
    assert(sw.flagsAt(0, 4) == render::StandingProps::kWallFace && sw.anchorAt(0, 4) == 4);
    assert(sw.flagsAt(0, 3) == render::StandingProps::kWallFace && sw.anchorAt(0, 3) == 4);
    for (int y = 0; y <= 2; ++y) assert(sw.flagsAt(0, y) == render::StandingProps::kWallTop && sw.anchorAt(0, y) == y);
    assert(sw.flagsAt(0, 5) == 0 && sw.flagsAt(0, 6) == 0);
    // A blocked cell with a MASK tile is a prop footprint, not wall.
    wm.cells[4].layers[MASK] = t;
    const auto sw2 = render::StandingProps::compute(wm);
    assert(sw2.flagsAt(0, 4) == render::StandingProps::kMaskStands);
    assert(sw2.flagsAt(0, 3) == render::StandingProps::kWallTop && sw2.anchorAt(0, 3) == 3); // its base is no longer wall

    // Regression: dungeon walls on all sides (north, south, east, west, corners, 1-tile/2-tile thin walls, pillars,
    // and walls behind a standing prop whose FRINGE hangs over them) must all stay elevated at their physical tile
    // coordinates (no flat south-wall strips, no out-of-bounds anchors, no clobbered prop fringe anchors).
    {
        world::MapDefinition dm;
        dm.width = 12; dm.height = 12; dm.tileSize = 32; dm.wallFaceRows = 2;
        dm.cells.resize(144);
        auto dat = [&](int dx, int dy) -> world::MapCell& { return dm.cells[static_cast<std::size_t>(dy * 12 + dx)]; };
        for (int dy = 0; dy < 12; ++dy) {
            for (int dx = 0; dx < 12; ++dx) {
                dat(dx, dy).layers[GR] = t;
                dat(dx, dy).blocked = true;
            }
        }
        // Carve north room (2..9, 3..5) and south room (2..9, 8..9) separated by a 2-tile wall (y=6..7) with a
        // 1-tile thin section at x=2..3 (y=6 carved) and a 1x1 pillar at (5,4).
        for (int dy = 3; dy <= 5; ++dy) for (int dx = 2; dx <= 9; ++dx) dat(dx, dy).blocked = false;
        for (int dy = 8; dy <= 9; ++dy) for (int dx = 2; dx <= 9; ++dx) dat(dx, dy).blocked = false;
        dat(2, 6).blocked = false; dat(3, 6).blocked = false; // leaves 1-tile thin wall at (2..3, 7)
        dat(5, 4).blocked = true; // 1x1 pillar
        // Standing prop (shrine) at (7, 3) against north wall with FRINGE_1 hanging over wall cells (7, 2) and (7, 1).
        dat(7, 3).blocked = true;
        dat(7, 3).layers[MASK] = t;
        dat(7, 2).layers[FR] = t;
        dat(7, 1).layers[FR] = t;

        const auto dsw = render::StandingProps::compute(dm);
        for (int dy = 0; dy < 12; ++dy) {
            for (int dx = 0; dx < 12; ++dx) {
                const auto& cell = dat(dx, dy);
                const bool wallCell = cell.blocked && !cell.layers[MASK].has_value();
                const std::uint8_t fl = dsw.flagsAt(dx, dy);
                if (wallCell) {
                    assert((fl & (render::StandingProps::kWallFace | render::StandingProps::kWallTop)) != 0);
                    const int anc = dsw.anchorAt(dx, dy);
                    assert(anc >= 0 && anc < dm.height);
                    if ((fl & render::StandingProps::kWallTop) && !(fl & render::StandingProps::kFringeStands)) {
                        assert(anc == dy);
                    }
                } else {
                    assert((fl & (render::StandingProps::kWallFace | render::StandingProps::kWallTop)) == 0);
                }
            }
        }
        // South walls (y=10, 11) directly below floor (y=9) stay anchored at y=10, 11 (never shifted to 12, 13).
        assert(dsw.flagsAt(4, 10) == render::StandingProps::kWallTop && dsw.anchorAt(4, 10) == 10);
        assert(dsw.flagsAt(4, 11) == render::StandingProps::kWallTop && dsw.anchorAt(4, 11) == 11);
        // 1-tile thin wall (2, 7) and 1x1 pillar (5, 4) are both classified as kWallFace anchored at their own row.
        assert(dsw.flagsAt(2, 7) == render::StandingProps::kWallFace && dsw.anchorAt(2, 7) == 7);
        assert(dsw.flagsAt(5, 4) == render::StandingProps::kWallFace && dsw.anchorAt(5, 4) == 4);
        // Wall cells behind the shrine keep wall elevation AND preserve the shrine's kFringeStands anchor (row 3).
        assert((dsw.flagsAt(7, 2) & render::StandingProps::kWallTop) != 0);
        assert((dsw.flagsAt(7, 2) & render::StandingProps::kFringeStands) != 0);
        assert(dsw.anchorAt(7, 2) == 3);
        assert((dsw.flagsAt(7, 1) & render::StandingProps::kWallTop) != 0);
        assert((dsw.flagsAt(7, 1) & render::StandingProps::kFringeStands) != 0);
        assert(dsw.anchorAt(7, 1) == 3);
    }

    // The upright card: on the ground line, full height (not squashed by c), scaled by depth like a character.
    render::TiltProjection p;
    p.t = 0.85f; p.c = 0.7f; p.screenH = 720.0f;
    p.flatPivotX = 900.0f; p.flatPivotY = 1500.0f;
    p.screenPivotX = 640.0f; p.screenPivotY = 432.0f;
    float x, y, w, h, gx, gy;
    p.uprightRect(900.0f, 964.0f, 1500.0f, 0.0f, 64.0f, x, y, w, h);
    p.project(900.0f, 1500.0f, gx, gy);
    assert(std::fabs(x - gx) < 0.01f && std::fabs(y + h - gy) < 0.01f);
    assert(std::fabs(w - 64.0f) < 0.01f && std::fabs(h - 64.0f) < 0.01f);
    p.uprightRect(900.0f, 964.0f, 1000.0f, 32.0f, 64.0f, x, y, w, h); // farther: smaller, and lifted off the ground
    const float k = p.scaleAt(1000.0f);
    p.project(900.0f, 1000.0f, gx, gy);
    assert(k < 1.0f && std::fabs(w - 64.0f * k) < 0.01f && std::fabs(h - 32.0f * k) < 0.01f);
    assert(std::fabs(y + h - (gy - 32.0f * k)) < 0.01f);

    // Blocked building body rows with a ground MASK_1 overlay (different tileset from the building's FRINGE_1)
    // must not break the column's upward FRINGE run or stand the ground overlay upright.
    world::MapDefinition bm;
    bm.width = 3; bm.height = 4; bm.tileSize = 32;
    bm.cells.resize(12);
    auto bat = [&](int bx, int by) -> world::MapCell& { return bm.cells[static_cast<std::size_t>(by * 3 + bx)]; };
    const world::TileRef houseTile{189, 0, 0};
    const world::TileRef groundOverlay{181, 0, 0};
    for (int bx = 0; bx < 3; ++bx) {
        bat(bx, 3).layers[MASK] = houseTile;
        bat(bx, 3).blocked = true;
        for (int by = 0; by < 3; ++by) {
            bat(bx, by).layers[FR] = houseTile;
            if (by >= 1) bat(bx, by).blocked = true;
        }
    }
    bat(1, 1).layers[MASK] = groundOverlay;
    bat(1, 2).layers[MASK] = groundOverlay;
    const auto bsp = render::StandingProps::compute(bm);
    for (int bx = 0; bx < 3; ++bx) {
        assert(bsp.anchorAt(bx, 3) == 3 && (bsp.flagsAt(bx, 3) & render::StandingProps::kMaskStands) != 0);
        for (int by = 0; by < 3; ++by) {
            assert(bsp.anchorAt(bx, by) == 3);
            assert((bsp.flagsAt(bx, by) & render::StandingProps::kFringeStands) != 0);
        }
    }
    assert((bsp.flagsAt(1, 1) & render::StandingProps::kMaskStands) == 0);
    assert((bsp.flagsAt(1, 2) & render::StandingProps::kMaskStands) == 0);
}

static void testZLayering() {
    // 1. parseMapDefinition parses z_gateway and z_block attributes onto MapCell.
    const nlohmann::json mapJson = {
        {"id", 99},
        {"name", "Z Bridge Test"},
        {"width", 5},
        {"height", 3},
        {"tileSize", 32},
        {"tiles", {
            {"palette", {{{"tilesetId", 183}, {"srcTileX", 0}, {"srcTileY", 0}}}},
            {"layers", {
                {"GROUND", {"1,1,1,1,1", "1,1,1,1,1", "1,1,1,1,1"}},
                {"MASK_1", {"0,0,0,0,0", "0,0,0,0,0", "0,1,0,1,0"}},
                {"FRINGE_1", {"0,0,0,0,0", "1,1,1,1,1", "0,0,0,0,0"}},
                {"FRINGE_2", {"0,0,1,0,0", "0,0,0,0,0", "0,0,0,0,0"}}
            }},
            {"attributes", {
                {{"_type", "blocked"}},
                {{"_type", "z_gateway"}, {"targetZ", 1}},
                {{"_type", "z_block"}, {"zLevel", 1}},
                {{"_type", "z_block"}, {"zLevel", 0}}
            }},
            {"attributeRows", {
                "0,0,0,0,0",
                "2,3+4,3,3+4,2",
                "0,1,0,1,0"
            }}
        }}
    };
    const world::MapDefinition m = world::parseMapDefinition(mapJson);
    const auto* ramp = m.cellAt(0, 1);
    assert(ramp && ramp->isZGateway && ramp->zGatewayTarget == 1 && !ramp->isBlockedAtZ(0) && !ramp->isBlockedAtZ(1));
    const auto* railAndUnder = m.cellAt(1, 1);
    assert(railAndUnder && railAndUnder->isBlockedAtZ(0) && railAndUnder->isBlockedAtZ(1));
    const auto* deckCenter = m.cellAt(2, 1);
    assert(deckCenter && !deckCenter->isBlockedAtZ(0) && deckCenter->isBlockedAtZ(1));

    // 2. StandingProps::compute classifies the connected FRINGE_1 bridge (including open center tile) as kElevatedDeck
    //    even with blocked MASK_1 piers directly below at (1,2) and (3,2), and classifies FRINGE_2 as kElevatedCanopy.
    const auto sp = render::StandingProps::compute(m);
    for (int x = 0; x < 5; ++x) {
        assert((sp.flagsAt(x, 1) & render::StandingProps::kElevatedDeck) != 0);
        assert((sp.flagsAt(x, 1) & render::StandingProps::kFringeStands) == 0);
    }
    assert((sp.flagsAt(1, 2) & render::StandingProps::kMaskStands) != 0);
    assert((sp.flagsAt(3, 2) & render::StandingProps::kMaskStands) != 0);
    assert((sp.flagsAt(2, 0) & render::StandingProps::kElevatedCanopy) != 0);

    // 3. Elevated prop (MASK_2 + FRINGE_2) standing on top of a kElevatedDeck dais gets kElevatedProp, not kElevatedCanopy.
    world::MapDefinition dm = m;
    dm.cells[static_cast<std::size_t>(1 * 5 + 2)].layers[static_cast<int>(world::MapLayer::MASK_2)] = world::TileRef{1, 0, 0};
    const auto spDais = render::StandingProps::compute(dm);
    assert((spDais.flagsAt(2, 1) & render::StandingProps::kElevatedProp) != 0);
    assert((spDais.flagsAt(2, 0) & render::StandingProps::kElevatedProp) != 0);
    assert((spDais.flagsAt(2, 0) & render::StandingProps::kElevatedCanopy) == 0);

    // 4. A 1x2 prop whose FRINGE_1 head sits on a z_block(1)-only guardrail next to a kElevatedDeck dais
    //    must keep kFringeStands and must not be swallowed into kElevatedDeck.
    world::MapDefinition gm;
    gm.width = 3; gm.height = 3; gm.tileSize = 32;
    gm.cells.resize(9);
    auto gat = [&](int gx, int gy) -> world::MapCell& { return gm.cells[static_cast<std::size_t>(gy * 3 + gx)]; };
    const int F1 = static_cast<int>(world::MapLayer::FRINGE_1);
    const int M1 = static_cast<int>(world::MapLayer::MASK_1);
    gat(1, 0).layers[F1] = world::TileRef{184, 0, 0};
    gat(1, 0).zBlockMask = (1u << 0); // dais edge at z=0
    gat(1, 1).layers[F1] = world::TileRef{189, 12, 10};
    gat(1, 1).zBlockMask = (1u << 1); // z_block(1)-only guardrail
    gat(1, 2).layers[M1] = world::TileRef{189, 12, 11};
    gat(1, 2).blocked = true;         // lamp base
    const auto spGuard = render::StandingProps::compute(gm);
    assert((spGuard.flagsAt(1, 0) & render::StandingProps::kElevatedDeck) != 0);
    assert((spGuard.flagsAt(1, 1) & render::StandingProps::kElevatedDeck) == 0);
    assert((spGuard.flagsAt(1, 1) & render::StandingProps::kFringeStands) != 0);
    assert(spGuard.anchorAt(1, 1) == 2);
}

static void testGlowingTiles() {
    // A 4 x 2 tile mask (2 px tiles): only tile (1, 0) and tile (3, 1) hold an opaque pixel.
    std::vector<std::uint32_t> px(8 * 4, 0u);
    px[0 * 8 + 3] = 0x40F0EAFFu;
    px[3 * 8 + 6] = 0x40F0EA80u;
    const auto tiles = render::glowingTiles(px.data(), 8, 4, 2);
    assert(tiles.size() == 8);
    for (int i = 0; i < 8; ++i) assert(tiles[i] == ((i == 1 || i == 7) ? 1 : 0));
    assert(render::glowingTiles(px.data(), 1, 1, 2).empty());
    for (std::uint64_t t = 0; t < 20000; t += 997) {
        const float p = render::tileGlowPulse(t, 3, 4);
        assert(p >= 0.549f && p <= 1.001f);
    }
    assert(render::tileGlowPulse(5000, 3, 4) == render::tileGlowPulse(5000, 3, 4));
}

static void testNameLabelFade() {
    assert(ui::nameLabelFade(30.0f, 0, false) == 1.0f);   // no range: every name
    assert(ui::nameLabelFade(4.0f, 6, false) == 1.0f);    // within range
    assert(ui::nameLabelFade(7.0f, 6, false) == 0.5f);    // fading over the next two tiles
    assert(ui::nameLabelFade(8.0f, 6, false) == 0.0f && ui::nameLabelFade(20.0f, 6, false) == 0.0f);
    assert(ui::nameLabelFade(20.0f, 6, true) == 1.0f);    // yourself, target, party, quest marker: always
    const auto g = world::parseGameMetadata(nlohmann::json::parse(R"({"name": "G", "ui": {"nameRangeTiles": 99}})"));
    assert(g.nameRangeTiles == 64);
}

static void testGrade() {
    // Off unless the map has one; an unknown side falls back to north_west; values clamp.
    assert(!render::gradeStyleFrom(false, "#FFD9A0", "#5A6B9A", 0.5f, "west", 0.3f).active);
    assert(!render::gradeStyleFrom(true, "#FFD9A0", "#5A6B9A", 0.0f, "west", 0.0f).active);
    const auto g = render::gradeStyleFrom(true, "#FFC27A", "#4C5C96", 2.0f, "west", 0.4f);
    assert(g.active && g.strength == 1.0f && g.kr == 255 && g.kg == 0xC2 && g.sb == 0x96);
    assert(std::abs(g.lx + 1.0f) < 1e-4f && std::abs(g.ly) < 1e-4f);
    const auto nw = render::gradeStyleFrom(true, "#FFFFFF", "#000000", 0.5f, "sideways", 0.0f);
    assert(nw.lx < 0.0f && nw.ly < 0.0f && std::abs(nw.lx - nw.ly) < 1e-4f);
    // Lit from the west: the left edge gets the key light, the right edge the shade, the middle neither vignette.
    const auto left = render::gradeAt(g, -1.0f, 0.0f), right = render::gradeAt(g, 1.0f, 0.0f), mid = render::gradeAt(g, 0.0f, 0.0f);
    assert(left.key > mid.key && mid.key > right.key && right.key == 0.0f);
    assert(right.shade > mid.shade && left.shade == 0.0f);
    assert(mid.vignette == 0.0f && render::gradeAt(g, 1.0f, 1.0f).vignette > 0.25f);
    for (float u = -1.0f; u <= 1.0f; u += 0.25f) {
        for (float v = -1.0f; v <= 1.0f; v += 0.25f) {
            const auto s = render::gradeAt(g, u, v);
            assert(s.key >= 0.0f && s.key <= 0.31f && s.shade >= 0.0f && s.shade <= 0.56f && s.vignette >= 0.0f && s.vignette <= 0.76f);
        }
    }
    assert(render::gradeAt(render::GradeStyle{}, 1.0f, 1.0f).vignette == 0.0f); // inactive: nothing
    // A card lit from the west throws its shadow east, longer for its top than its foot; its foot stays on the ground line.
    const auto sq = render::castShadowQuad(g, 0.5f, 32.0f, 64.0f, 100.0f, 0.0f, 32.0f);
    assert(sq.x[3] == 32.0f && sq.y[3] == 100.0f && sq.x[2] == 64.0f);             // bottom corners: the footprint edge
    assert(std::abs(sq.x[0] - 48.0f) < 1e-3f && std::abs(sq.y[0] - 92.8f) < 1e-3f);  // top-left: 16 east, leaning 7.2 away
    const auto lifted = render::castShadowQuad(nw, 1.0f, 0.0f, 32.0f, 64.0f, 32.0f, 64.0f);
    assert(lifted.x[3] > 0.0f && lifted.y[3] > 64.0f && lifted.x[0] > lifted.x[3]); // from the north-west: falls south-east
    const auto withShadows = world::parseMapDefinition(nlohmann::json::parse(
        R"({"id": 3, "name": "P", "width": 2, "height": 2, "grade": {"shadows": 0.6, "shadowLength": 9}})"));
    assert(withShadows.gradeShadows == 0.6f && withShadows.gradeShadowLength == 3.0f);
    // The wire form: absent means no grade; present fills the fields (defaults where left out).
    const auto plain = world::parseMapDefinition(nlohmann::json::parse(R"({"id": 3, "name": "P", "width": 2, "height": 2})"));
    assert(!plain.grade);
    const auto graded = world::parseMapDefinition(nlohmann::json::parse(
        R"({"id": 3, "name": "P", "width": 2, "height": 2, "grade": {"keyHex": "#FFC27A", "lightFrom": "west", "vignette": 3}})"));
    assert(graded.grade && graded.gradeKeyHex == "#FFC27A" && graded.gradeShadowHex == "#5A6B9A" && graded.gradeLightFrom == "west");
    assert(graded.gradeStrength == 0.5f && graded.gradeVignette == 1.0f);
}

static void testWorldFx() {
    using render::AuraStyle;
    // Parsing clamps to the engine's ranges and reads the colour.
    const AuraStyle a = render::auraStyleFrom("glyph_rings", "#FF8000", 500, 9, 1, 10);
    assert(a.kind == AuraStyle::GLYPH_RINGS && a.r == 255 && a.g == 128 && a.b == 0);
    assert(a.radius == 256.0f && a.rings == 4 && a.glyphs == 3 && a.turnMs == 500.0f);
    assert(render::auraStyleFrom("spiral", "#000000", 40, 3, 12, 8000).kind == AuraStyle::NONE);
    const AuraStyle pg = render::auraStyleFrom("portal_gate", "#42F0EA", 42, 3, 14, 11000);
    assert(pg.kind == AuraStyle::PORTAL_GATE && pg.r == 0x42 && pg.g == 0xF0 && pg.b == 0xEA);

    const AuraStyle rings = render::auraStyleFrom("glyph_rings", "#7FD4FF", 40, 3, 12, 8000);
    std::vector<render::AuraSegment> s0, s1, s2;
    render::auraSegments(rings, 100.0f, 100.0f, 0, s0);
    render::auraSegments(rings, 100.0f, 100.0f, 2000, s1);
    render::auraSegments(rings, 100.0f, 100.0f, 8000, s2);
    assert(!s0.empty() && s0.size() == s1.size() && s0.size() == s2.size());
    // Everything stays within the outer ring plus its glyph margin.
    for (const auto& g : s0) {
        assert(std::hypot(g.x0 - 100.0f, g.y0 - 100.0f) <= 40.0f + 12.0f);
        assert(g.alpha >= 0.0f && g.alpha <= 1.0f);
    }
    // The outer ring's first glyph turns: moved a quarter turn later, back after a whole turn.
    assert(std::abs(s0[0].x0 - s1[0].x0) + std::abs(s0[0].y0 - s1[0].y0) > 5.0f);
    assert(std::abs(s0[0].x0 - s2[0].x0) < 0.01f && std::abs(s0[0].y0 - s2[0].y0) < 0.01f);
    // No aura, no strokes; a halo is two circles.
    std::vector<render::AuraSegment> none, halo;
    render::auraSegments(AuraStyle{}, 0.0f, 0.0f, 0, none);
    assert(none.empty());
    render::auraSegments(render::auraStyleFrom("halo", "#FFFFFF", 30, 1, 3, 2000), 0.0f, 0.0f, 0, halo);
    assert(halo.size() == 88);

    assert(render::mapTransitionFrom("data") == 2 && render::mapTransitionFrom("fade") == 1 && render::mapTransitionFrom("wipe") == 0);
    assert(render::mapTransitionDurationMs(0) == 0.0f && render::mapTransitionDurationMs(2) > render::mapTransitionDurationMs(1));

    // Motes: none for the default style, 10..80 particles by density, on screen, moving over time.
    std::vector<render::MoteRect> m0, m1;
    render::moteRects(render::moteStyleFrom("", "#FFFFFF", 1.0f), 800.0f, 450.0f, 0, 2.0f, m0);
    assert(m0.empty());
    for (const char* style : {"data", "embers", "dust", "fireflies"}) {
        m0.clear();
        m1.clear();
        const auto ms = render::moteStyleFrom(style, "#FF8800", 0.5f);
        assert(ms.kind != render::MoteStyle::DEFAULT && ms.r == 255 && ms.g == 136);
        render::moteRects(ms, 800.0f, 450.0f, 1000, 2.0f, m0);
        render::moteRects(ms, 800.0f, 450.0f, 3000, 2.0f, m1);
        assert(!m0.empty() && m0.size() <= 45 * 5 * 2);
        for (const auto& r : m0) {
            assert(r.x >= -4.0f && r.x <= 800.0f + 12.0f && r.y >= -4.0f && r.y <= 450.0f + 30.0f);
            assert(r.alpha >= 0.0f && r.alpha <= 1.0f);
        }
        assert(std::abs(m0[0].x - m1[0].x) + std::abs(m0[0].y - m1[0].y) > 0.5f);
    }
    std::vector<render::MoteRect> thin, thick;
    render::moteRects(render::moteStyleFrom("dust", "#FFFFFF", 0.0f), 800.0f, 450.0f, 0, 1.0f, thin);
    render::moteRects(render::moteStyleFrom("dust", "#FFFFFF", 1.0f), 800.0f, 450.0f, 0, 1.0f, thick);
    assert(thin.empty() && thick.size() == 160); // 80 particles, each with its halo
    const auto motesMap = world::parseMapDefinition(nlohmann::json{{"id", 1}, {"name", "P"}, {"width", 1}, {"height", 1},
        {"motes", {{"style", "data"}, {"colorHex", "#112233"}, {"density", 0.25}}}});
    assert(motesMap.motesStyle == "data" && motesMap.motesColorHex == "#112233" && motesMap.motesDensity == 0.25f);

    // Floating islands: the underside is 0 at the ends, deepest near the middle, never past its depth.
    assert(render::islandDepthAt(0, 40, 128.0f) == 0.0f && render::islandDepthAt(40, 40, 128.0f) < 1.0f);
    float deepest = 0.0f;
    for (int c = 0; c <= 40; ++c) {
        const float d = render::islandDepthAt(c, 40, 128.0f);
        assert(d >= 0.0f && d <= 128.0f);
        deepest = std::max(deepest, d);
    }
    assert(deepest > 90.0f && render::islandDepthAt(20, 40, 128.0f) > render::islandDepthAt(3, 40, 128.0f));
    std::vector<render::Islet> islets, later;
    render::isletLayout(6, 800.0f, 20.0f, 120.0f, 0, islets);
    render::isletLayout(6, 800.0f, 20.0f, 120.0f, 20000, later);
    assert(islets.size() == 6 && later.size() == 6);
    for (const auto& is : islets) assert(is.cy >= 10.0f && is.cy <= 125.0f && is.w > 0.0f && is.cx >= -is.w && is.cx <= 800.0f + is.w);
    assert(std::abs(islets[0].cx - later[0].cx) > 1.0f);
    std::vector<render::Islet> noIslets;
    render::isletLayout(6, 800.0f, 20.0f, 30.0f, 0, noIslets);
    assert(noIslets.empty());
    const auto islandMap = world::parseMapDefinition(nlohmann::json{{"id", 5}, {"name", "E"}, {"width", 1}, {"height", 1},
        {"island", {{"rockHex", "#101010"}, {"depthTiles", 6}}}});
    assert(islandMap.island && islandMap.islandRockHex == "#101010" && islandMap.islandDepthTiles == 6 && islandMap.islandSoilHex == "#6B4A2E");

    // An NPC's aura and a game's transition are read from content.
    const auto game = world::parseGameMetadata(nlohmann::json{{"ui", {{"mapTransition", "data"}}}});
    assert(game.mapTransition == "data");

    // The touch Use button offers tilling only where a game's farming section allows it.
    assert(!game.hasFarming && game.tillableMapIds.empty());
    const auto farm = world::parseGameMetadata(nlohmann::json::parse(R"({"farming": {"tillableMapIds": [2, 5], "tillToolItemIds": [10]}})"));
    assert(farm.hasFarming && farm.tillableMapIds == std::vector<int>({2, 5}) && farm.tillToolItemIds == std::vector<int>({10}));

    // The game clock matches the server's WorldClock: Morgana Farms' one-hour day starting at 06:00, 28-day seasons.
    assert(!game.clock.present);
    const auto timed = world::parseGameMetadata(nlohmann::json::parse(R"({"clock": {"dayLengthTicks": 72000, "daysPerSeason": 28,
        "seasons": ["Spring", "Summer", "Fall", "Winter"], "startTimePermille": 250, "dayNight": true, "dawnStartPermille": 230,
        "dayStartPermille": 280, "duskStartPermille": 770, "nightStartPermille": 830, "nightLight": 260}})"));
    assert(timed.clock.present && timed.clock.def.dayNight);
    const auto t0 = timed.clock.at(0);
    assert(t0.day == 0 && t0.dayOfSeason == 1 && t0.seasonName == "Spring" && t0.clockText() == "06:00");
    assert(t0.phase == "DAWN" && t0.light == 260 + 740 * 20 / 50);
    const auto noon = timed.clock.at(18000);           // a quarter of a day later
    assert(noon.clockText() == "12:00" && noon.phase == "DAY" && noon.light == 1000);
    const auto summer = timed.clock.at(72000LL * 28);  // 28 days on: Summer 1, same time of day
    assert(summer.seasonName == "Summer" && summer.dayOfSeason == 1 && summer.year == 0 && summer.clockText() == "06:00");
    const auto night = timed.clock.at(72000LL * 27 + 53999); // the last tick of day 28: 23:58, night
    assert(night.phase == "NIGHT" && night.light == 260 && night.dayOfSeason == 28);
    const auto defaults = world::parseGameMetadata(nlohmann::json::parse(R"({"clock": {}})"));
    assert(defaults.clock.present && defaults.clock.def.dayLengthTicks == 1200 && defaults.clock.def.seasons.size() == 4);

    // `clock:` HUD sources read it.
    ui::HudSourceState hs;
    assert(ui::sourceText("clock:season", hs).empty() && ui::sourceValue("clock:day", hs) == 0);
    hs.hasClock = true;
    hs.clock = summer;
    assert(ui::sourceText("clock:season", hs) == "Summer" && ui::sourceText("clock:time", hs) == "06:00");
    assert(ui::sourceText("clock:date", hs) == "Summer 1" && ui::sourceText("clock:phase", hs) == "Dawn");
    assert(ui::sourceValue("clock:day", hs) == 1 && ui::sourceValue("clock:season", hs) == 2 && ui::sourceValue("clock:hour", hs) == 6);
    assert(ui::conditionHolds("clock:season==2", hs) && !ui::conditionHolds("clock:night", hs));

    // Tips name this client's keys, or the touch button that does the same; an unknown action reads as words.
    assert(ui::fillTipText("Press {key:INTERACT} to till, {key:INVENTORY} for your bag.", false) == "Press E to till, I for your bag.");
    assert(ui::fillTipText("Press {key:INTERACT} to till, {key:INVENTORY} for your bag.", true) == "Press USE to till, Menu > Bag for your bag.");
    assert(ui::fillTipText("{key:DANCE_NOW} and {abilities} {key:", false) == "the dance now key and skills {key:");
    assert(ui::tipSeconds("", "") == 5.5f && ui::tipSeconds("", "x") > 5.5f && ui::tipSeconds("T", std::string(600, 'x')) == 20.0f);
}

static void testAtmosphere() {
    using render::atmosphereFor;
    using render::fogAlphaAt;
    const auto day = atmosphereFor("NONE", false, "#FFFFFF", 1.0f);
    const auto night = atmosphereFor("NONE", false, "#FFFFFF", 0.0f);
    assert(day.skyTop.b > night.skyTop.b && day.fog.r > night.fog.r);     // night is darker
    const auto dungeon = atmosphereFor("NONE", true, "#FFFFFF", 1.0f);
    assert(dungeon.fog.r < 60.0f && dungeon.fogStartTiles < day.fogStartTiles && dungeon.fogMaxAlpha > day.fogMaxAlpha);
    const auto foggy = atmosphereFor("FOG", false, "#FFFFFF", 1.0f);
    assert(foggy.fogStartTiles < day.fogStartTiles && foggy.fogMaxAlpha >= 0.8f);
    const auto ash = atmosphereFor("ASH", false, "#FFFFFF", 1.0f);
    assert(ash.fog.r > ash.fog.b);                                         // ash haze is warm
    const auto badHex = atmosphereFor("NONE", false, "not-a-colour", 1.0f);
    assert(badHex.fog.r == day.fog.r);                                     // a bad colour falls back to white light
    // Haze: none before it begins, smooth, at most fogMaxAlpha.
    assert(fogAlphaAt(day, 0.0f) == 0.0f && fogAlphaAt(day, day.fogStartTiles) == 0.0f);
    const float mid = fogAlphaAt(day, (day.fogStartTiles + day.fogFullTiles) * 0.5f);
    assert(mid > 0.0f && mid < day.fogMaxAlpha);
    assert(std::fabs(fogAlphaAt(day, day.fogFullTiles + 50.0f) - day.fogMaxAlpha) < 1e-5f);
    float last = 0.0f;
    for (float t = 0.0f; t < 30.0f; t += 0.5f) { const float a = fogAlphaAt(day, t); assert(a >= last); last = a; }
}

static void testGateWindowText() {
    // The lines Project Fragment's gate window sends once all three words are picked.
    const std::vector<std::string> lines = {
        "ADDRESS > Static Labyrinth of the Abyss [UNEXPLORED]",
        "Theme: broken signal: Signal Raptor, Glitch Wisp, Static Ape",
        "Shape: catacombs, 2 floors; guardian: the Hall Sentinel",
        "Danger: Nightmare. Brutal: Monsters hit a quarter harder. +25% experience.",
        "Depth: 3 floors. Area level 6+ (you: 8). Monsters grow with your party's level.",
        "Event today: Drowned Expanse of the Rift (anyone may open it: +50% experience, Rich caches)",
        "Party: just you (0/2)",
    };
    auto g = ui::parseGateWindowLines(lines);
    assert(g.address == lines[0] && !g.cleared);
    assert(g.theme == "broken signal: Signal Raptor, Glitch Wisp, Static Ape");
    assert(g.danger.rfind("Nightmare.", 0) == 0);
    assert(g.depth.rfind("3 floors. Area level 6+", 0) == 0); // the old client looked for "Area"/"Lv" and never found it
    assert(g.party == "Party: just you (0/2)");
    const std::string picked[3] = {"static", "labyrinth", "abyss"};
    auto rows = ui::gateMatrixRows(g, picked);
    assert(rows.size() == 6);
    assert(rows[0].value == "Static (broken signal)");
    assert(rows[1].value == "Labyrinth (catacombs, 2 floors)");
    assert(rows[2].value == "6+");
    assert(rows[3].value == "Signal Raptor, Glitch Wisp, Static Ape");
    assert(rows[4].value == "Standard");
    assert(rows[5].value == "Nightmare, Brutal");
    assert(rows[3].parts[0] && rows[3].parts[2] && !rows[3].parts[1]);
    assert(rows[0].tones[0] == ui::GatePipTone::Neutral);
    assert(rows[3].tones[2] == ui::GatePipTone::Hazard);
    assert(rows[5].tones[2] == ui::GatePipTone::Hazard);

    // Explicit Matrix line from script drives per-keyword columns and polarity tones, while unpicked columns stay None.
    auto withMatrix = ui::parseGateWindowLines({
        "ADDRESS > Volcanic Crypt of the Zenith [UNEXPLORED]",
        "Theme: Ember [Savage]: +1 Portal per floor & +10% XP",
        "Shape: tunnels [Treasury]: +2 extra Data Chests & loose floor drops",
        "Danger: Nightmare. Rich: Archive Monuments hold half again the gold and a second piece of gear.",
        "Depth: 3 floors. Area level 6+ (you: 8).",
        "Element: Volt (+30%)",
        "Matrix: P..,BB.,.BP,P.P,.GG,PP.",
        "Party: just you (0/2)",
    });
    assert(withMatrix.element == "Volt (+30%)");
    const std::string modPicked[3] = {"volcanic", "crypt", "zenith"};
    auto mrows = ui::gateMatrixRows(withMatrix, modPicked);
    assert(mrows[0].tones[0] == ui::GatePipTone::Hazard && mrows[0].tones[1] == ui::GatePipTone::None && mrows[0].tones[2] == ui::GatePipTone::None);
    assert(mrows[1].tones[0] == ui::GatePipTone::Neutral && mrows[1].tones[1] == ui::GatePipTone::Neutral && mrows[1].tones[2] == ui::GatePipTone::None);
    assert(mrows[2].tones[0] == ui::GatePipTone::None && mrows[2].tones[1] == ui::GatePipTone::Neutral && mrows[2].tones[2] == ui::GatePipTone::Hazard);
    assert(mrows[3].tones[0] == ui::GatePipTone::Hazard && mrows[3].tones[1] == ui::GatePipTone::None && mrows[3].tones[2] == ui::GatePipTone::Hazard);
    assert(mrows[4].tones[0] == ui::GatePipTone::None && mrows[4].tones[1] == ui::GatePipTone::Positive && mrows[4].tones[2] == ui::GatePipTone::Positive);
    assert(mrows[4].value == "Treasury, Rich");
    assert(mrows[5].tones[0] == ui::GatePipTone::Hazard && mrows[5].tones[1] == ui::GatePipTone::Hazard && mrows[5].tones[2] == ui::GatePipTone::None);
    assert(!mrows[0].parts[1] && mrows[4].parts[1] && mrows[4].parts[2]);

    const std::string onlyThemeMod[3] = {"volcanic", "", ""};
    auto mpartial = ui::gateMatrixRows(withMatrix, onlyThemeMod);
    assert(mpartial[0].tones[0] == ui::GatePipTone::Hazard);
    assert(mpartial[1].tones[1] == ui::GatePipTone::None && mpartial[4].tones[2] == ui::GatePipTone::None);

    // Only a theme picked: the theme rows fill, the others stay empty, and the hint asks for the next empty part.
    auto partial = ui::parseGateWindowLines({"ADDRESS > Static ___ of the ___", lines[1], lines[6]});
    const std::string themeWord[3] = {"static", "", ""};
    auto prow = ui::gateMatrixRows(partial, themeWord);
    assert(prow[0].value == "Static (broken signal)" && prow[1].value.empty() && prow[2].value.empty() && prow[5].value.empty());
    bool themeOnly[3] = {true, false, false};
    assert(ui::gateHelperText(partial, 1, themeOnly) == "Part B: pick a Shape word.");
    assert(ui::gateHelperText(partial, 0, themeOnly) == "Part B: pick a Shape word."); // the filled part points on to an empty one
    bool all[3] = {true, true, true};
    assert(ui::gateHelperText(g, 2, all) == "Brutal: Monsters hit a quarter harder. +25% experience. Tap Gate In to open it.");
    assert(ui::parseGateWindowLines({"ADDRESS > Static Labyrinth of the Abyss [CLEARED]"}).cleared);
}

static void testPluginWindowLayout() {
    const ui::TextMeasure m = [](const std::string& s) { return 8.0f * static_cast<float>(s.size()); };
    // Word wrap: whole words, long words cut, newlines kept.
    auto w = ui::wrapText("the silent places are quiet for a reason", 80.0f, m);
    assert(w.size() == 4 && w[0] == "the silent" && w[2] == "quiet for" && w[3] == "a reason");
    assert(ui::wrapText("abcdefghijklmnop", 40.0f, m).size() == 4);
    assert(ui::wrapText("a\nb", 400.0f, m).size() == 2);
    assert(ui::wrapText("", 100.0f, m).size() == 1);

    // A forum-like window: a header line, many tappable threads, an input and four buttons, on a phone screen.
    protocol::PluginWindowDto dto;
    dto.id = "script:forum";
    dto.title = "The Board";
    dto.lines = {"Threads, newest first. Tap one to read it."};
    for (int i = 0; i < 20; ++i) dto.rows.push_back({"Thread " + std::to_string(i), "juno.dat - 3 replies", "open:" + std::to_string(i)});
    dto.inputs.push_back({"text", "Post", "Say something", "", 200});
    for (const char* b : {"New thread", "Refresh", "Older", "Newer"}) dto.buttons.push_back({b, b, true});
    auto L = ui::layoutPluginWindow(dto, 390.0f, 700.0f, 0.0f, m);
    assert(L.window.w == 374.0f && L.window.h == 560.0f);
    assert(L.scrollable && L.maxScroll > 0.0f && L.scroll == 0.0f);
    assert(L.buttons.size() == 4);
    assert(L.buttons[0].y < L.buttons[3].y || L.buttons[0].y == L.buttons[3].y); // a grid of 3 + 1 at this width
    assert(L.buttons[3].y > L.buttons[0].y);
    assert(L.inputs.size() == 1 && L.inputs[0].y + L.inputs[0].h <= L.buttons[0].y);
    assert(L.content.y + L.content.h <= L.inputs[0].y);
    assert(!L.tapRows.empty() && L.tapRows.front().action == "open:0");
    for (const auto& tr : L.tapRows) assert(tr.rect.y >= L.content.y && tr.rect.y + tr.rect.h <= L.content.y + L.content.h + 0.5f);
    assert(ui::extractRankBadge("AREA CLEAR // RANK S") == "S");
    assert(ui::extractRankBadge("area clear // rank a") == "A");
    assert(ui::extractRankBadge("AREA CLEAR // RANK B") == "B");
    assert(ui::extractRankBadge("AREA CLEAR // RANK C") == "C");
    assert(ui::extractRankBadge("The Board").empty());
    for (const auto& t : L.texts) assert(t.y >= L.content.y && t.x + m(t.text) <= L.content.x + L.content.w + 0.5f);

    // Scrolling to the end shows the last thread; asking for too much is clamped.
    auto end = ui::layoutPluginWindow(dto, 390.0f, 700.0f, 99999.0f, m);
    assert(end.scroll == end.maxScroll);
    assert(end.tapRows.back().action == "open:19");
    assert(end.tapRows.front().action != "open:0");

    // A short window does not scroll and gives the text area its whole width.
    protocol::PluginWindowDto small;
    small.title = "Hi";
    small.lines = {"one line"};
    small.rows = {{"Gold", "100", ""}};
    auto S = ui::layoutPluginWindow(small, 1280.0f, 720.0f, 50.0f, m);
    assert(!S.scrollable && S.scroll == 0.0f && S.content.w == 560.0f - 32.0f);
    assert(S.texts.size() == 3 && S.texts[1].text == "Gold" && S.texts[2].x > S.texts[1].x);
}

static void testHudMenuButtons() {
    // A `menu` button is a row of the touch Menu: left out of the touch layout, drawn on desktop, listed by menuButtons.
    const auto def = ui::parseHud(nlohmann::json::parse(R"({
        "panels": [{"id": "p", "anchor": "left"}],
        "buttons": [
            {"id": "board", "panel": "p", "label": "Board", "action": "command:/board", "menu": true, "showWhen": "town"},
            {"id": "go", "panel": "p", "label": "Go", "action": "command:/go"}
        ]
    })"));
    assert(def.buttons.size() == 2 && def.buttons[0].menu && !def.buttons[1].menu);
    ui::HudSourceState st;
    auto touch = ui::layoutHud(def, st, 800.0f, 400.0f, true);
    assert(touch.size() == 1 && touch[0].widgets.size() == 1 && touch[0].widgets[0].index == 1);
    auto desk = ui::layoutHud(def, st, 800.0f, 400.0f, false);
    assert(desk.size() == 1 && desk[0].widgets.size() == 2);
    assert(ui::menuButtons(def, st) == std::vector<int>{0});
    st.combat = true; // `showWhen: town` no longer holds
    assert(ui::menuButtons(def, st).empty());
}

static void testCustomHud() {
    // The format of docs/GAME_DEFINITION.md section 12, as Project Fragment uses it.
    const auto def = ui::parseHud(nlohmann::json::parse(R"({
        "hide": ["tips"],
        "panels": [
            { "id": "side", "anchor": "left", "x": 8, "y": 40, "direction": "column", "spacing": 4 },
            { "id": "keys", "anchor": "bottom_right", "x": 10, "y": 20, "direction": "row", "wrap": 2, "background": false },
            { "id": "pc", "anchor": "top", "showOn": "desktop" }
        ],
        "readouts": [
            { "id": "static", "panel": "side", "source": "var:static", "label": "Static", "style": "bar", "max": 100, "color": "#22D3EE", "width": 120, "height": 10 },
            { "id": "hp", "panel": "pc", "source": "vital:hp" }
        ],
        "buttons": [
            { "id": "rewrite", "panel": "side", "label": "Rewrite", "action": "command:/rewrite", "key": "G", "enableWhen": "var:static" },
            { "id": "a", "panel": "keys", "label": "A", "action": "open:inventory" },
            { "id": "b", "panel": "keys", "label": "B", "action": "open:quests", "width": 50 },
            { "id": "c", "panel": "keys", "label": "C", "action": "open:chat", "showWhen": "switch:c_on" }
        ]
    })"));
    assert(def.panels.size() == 3 && def.readouts.size() == 2 && def.buttons.size() == 4);
    assert(def.panels[0].x == 8.0f && def.panels[1].wrap == 2 && !def.panels[1].background);
    assert(def.buttons[1].width == 64.0f && def.buttons[1].height == 44.0f);  // the schema's defaults
    assert(def.hides("tips") && !def.hides("chat"));

    ui::HudSourceState st;
    st.variables["static"] = 30;
    st.vitals["hp"] = {80, 120};
    st.xp = 40;
    st.xpToNext = 200;
    st.itemCount = [](int id) { return id == 42 ? 3 : 0; };
    assert(ui::sourceValue("var:static", st) == 30);
    assert(ui::sourceValue("var:missing", st) == 0);
    assert(ui::sourceValue("vital:hp", st) == 80);
    assert(ui::sourceValue("item:42", st) == 3);
    assert(ui::sourceText("switch:c_on", st) == "Off");
    assert(ui::conditionHolds("", st));
    assert(ui::conditionHolds("var:static", st));
    assert(!ui::conditionHolds("switch:c_on", st));
    assert(ui::conditionHolds("town", st) && !ui::conditionHolds("combat", st));
    st.combat = true;
    assert(ui::conditionHolds("combat", st) && !ui::conditionHolds("town", st));
    st.combat = false;
    assert(ui::readoutMax(def.readouts[0], st) == 100);
    assert(ui::readoutMax(def.readouts[1], st) == 120);
    ui::HudReadoutDef xpBar;
    xpBar.source = "xp";
    assert(ui::readoutMax(xpBar, st) == 200);

    // Touch: the desktop-only panel is left out; the hidden button takes no room.
    auto layout = ui::layoutHud(def, st, 800.0f, 400.0f, true);
    assert(layout.size() == 2);
    const auto& side = layout[0];
    assert(side.widgets.size() == 2);
    const float pad = ui::kHudPanelPadding;
    assert(side.x == 8.0f);
    assert(std::fabs(side.widgets[0].h - (10.0f + ui::kHudLabelLine)) < 0.01f);  // bar plus its label line
    assert(std::fabs(side.w - (120.0f + pad * 2)) < 0.01f);
    assert(std::fabs(side.h - (10.0f + ui::kHudLabelLine + 4.0f + 44.0f + pad * 2)) < 0.01f);
    assert(std::fabs(side.y - ((400.0f - side.h) * 0.5f - 40.0f)) < 0.01f);  // centred axis: positive y moves up
    assert(side.widgets[1].kind == ui::HudWidgetKind::BUTTON && side.widgets[1].enabled);
    assert(std::fabs(side.widgets[1].y - (side.widgets[0].y + side.widgets[0].h + 4.0f)) < 0.01f);
    const auto& keys = layout[1];
    assert(keys.widgets.size() == 2);  // C is hidden
    assert(std::fabs(keys.w - (64.0f + 4.0f + 50.0f)) < 0.01f);  // no background, no padding
    assert(std::fabs(keys.x - (800.0f - keys.w - 10.0f)) < 0.01f);
    assert(std::fabs(keys.y - (400.0f - 44.0f - 20.0f)) < 0.01f);

    // Desktop: the desktop panel appears; a zero Static disables Rewrite; wrap starts a second row.
    st.variables["static"] = 0;
    st.switches["c_on"] = true;
    layout = ui::layoutHud(def, st, 800.0f, 400.0f, false);
    assert(layout.size() == 3);
    assert(!layout[0].widgets[1].enabled);
    const auto& wrapped = layout[1];
    assert(wrapped.widgets.size() == 3);
    assert(wrapped.widgets[2].x == wrapped.widgets[0].x && wrapped.widgets[2].y > wrapped.widgets[0].y);
    assert(std::fabs(layout[2].x - ((800.0f - layout[2].w) * 0.5f + 8.0f)) < 0.01f);  // default x 8: right of centre

    assert(ui::sdlKeyName("G") == "G" && ui::sdlKeyName("F5") == "F5" && ui::sdlKeyName("PAGE_UP") == "PageUp");
    assert(ui::sdlKeyName("NOPE").empty());
    unsigned char r = 0, g = 0, b = 0, a = 0;
    assert(ui::parseColor("#22D3EE", r, g, b, a) && r == 0x22 && g == 0xD3 && b == 0xEE && a == 255);
    assert(!ui::parseColor("teal", r, g, b, a));

    // Compared conditions, round buttons and gauges under the status frame.
    st.variables["link"] = 100;
    assert(ui::conditionHolds("var:link>=100", st) && !ui::conditionHolds("var:link<100", st));
    assert(ui::conditionHolds("var:link == 100", st) && !ui::conditionHolds("var:link!=100", st));
    assert(ui::conditionHolds("vital:hp>79", st) && !ui::conditionHolds("vital:hp>80", st));
    assert(!ui::conditionHolds("var:link>=lots", st));
    const auto framed = ui::parseHud(nlohmann::json::parse(R"({
        "panels": [
            { "id": "g1", "anchor": "unit_frame", "x": 0, "y": 0, "background": false },
            { "id": "g2", "anchor": "unit_frame", "x": 4, "y": 0, "background": false },
            { "id": "arc", "anchor": "bottom_right", "x": 10, "y": 10, "background": false }
        ],
        "readouts": [
            { "id": "s", "panel": "g1", "source": "var:static", "label": "Static", "style": "gauge", "max": 100, "width": 150, "height": 12 },
            { "id": "l", "panel": "g2", "source": "var:link", "label": "Link", "style": "gauge", "max": 100, "width": 150, "height": 12 }
        ],
        "buttons": [
            { "id": "fin", "panel": "arc", "label": "Finisher", "action": "command:/finisher", "shape": "round", "width": 60, "height": 48, "enableWhen": "var:link>=100" }
        ]
    })"));
    const ui::HudUnitFrameSpot spot{10.0f, 73.0f};
    const auto fl = ui::layoutHud(framed, st, 800.0f, 400.0f, true, spot);
    assert(fl.size() == 3);
    assert(fl[0].x == 10.0f && fl[0].y == 73.0f && fl[0].h == 12.0f);  // a gauge takes no label line
    assert(fl[1].x == 14.0f && fl[1].y == 73.0f + 12.0f + 2.0f);       // the second stacks under the first
    assert(fl[2].widgets[0].w == 48.0f && fl[2].widgets[0].h == 48.0f && fl[2].widgets[0].enabled);
    assert(framed.buttons[0].shape == "round");
    assert(ui::unitFramePanelsHeight(framed, fl, spot) == 12.0f * 2 + 2.0f * 2);
    st.variables["link"] = 40;
    assert(!ui::layoutHud(framed, st, 800.0f, 400.0f, true, spot)[2].widgets[0].enabled);

    // A game definition's hud reaches GameMetadata; a char sync carries the variables the readouts read.
    const auto meta = world::parseGameMetadata(nlohmann::json::parse(R"({"id":"g","hud":{"panels":[{"id":"p"}],"buttons":[{"id":"b","panel":"p","label":"B","action":"open:menu"}]}})"));
    assert(meta.hud.buttons.size() == 1 && meta.hud.panels[0].id == "p");
    const auto sync = protocol::decodeServerJson(R"({"pkt":"s_char_sync","character":{"id":"c1","name":"A",
        "variables":{"static":45},"switches":{"seen":true},"stringVariables":{"gate":"ashen"}}})");
    const auto& cs = std::get<protocol::CharacterSyncPacket>(sync);
    assert(cs.variables.at("static") == 45 && cs.switches.at("seen") && cs.stringVariables.at("gate") == "ashen");

    // Gear skills: the char sync carries the skills learned from gear.
    const auto gearSync = protocol::decodeServerJson(R"({"pkt":"s_char_sync","character":{"id":"c1","name":"A","learnedItemSkillIds":[31,32]}})");
    const auto& gs = std::get<protocol::CharacterSyncPacket>(gearSync);
    assert(gs.learnedItemSkillIds.size() == 2 && gs.learnedItemSkillIds[1] == 32);
}

static void testTrevenaDataLoad() {
    const std::string trevenaGame = "C:/Users/jnels/Projects/Trevena/game";
    if (!std::filesystem::exists(trevenaGame + "/game.json")) return;
    const auto game = world::loadGameMetadata(trevenaGame + "/game.json");
    assert(game.name == "Trevena");
    assert(game.appearance.has_value());
    assert(game.appearance->bodySpriteId == 70);

    const auto map27 = world::loadMapDefinition(trevenaGame + "/data/maps/map_027.json");
    assert(map27.id == 27);
    assert(map27.width == 96 && map27.height == 96);
    assert(map27.tileSize == 32);

    int groundTiles = 0;
    int mask1Tiles = 0;
    int fringe1Tiles = 0;
    int blockedCells = 0;
    for (const auto& cell : map27.cells) {
        if (cell.layers[static_cast<int>(world::MapLayer::GROUND)].has_value()) ++groundTiles;
        if (cell.layers[static_cast<int>(world::MapLayer::MASK_1)].has_value()) ++mask1Tiles;
        if (cell.layers[static_cast<int>(world::MapLayer::FRINGE_1)].has_value()) ++fringe1Tiles;
        if (cell.blocked) ++blockedCells;
    }
    assert(groundTiles > 1000);
    assert(mask1Tiles > 0);
    assert(fringe1Tiles > 0);
    assert(blockedCells > 0);

    const auto items = world::loadContentCatalog(trevenaGame).items;
    assert(!items.empty());
    assert(items.at(1).iconId > 0);
    assert(!items.at(1).name.empty());
}

static void testWorldStateAndGameplayPackets() {
    const std::string snapPayload = R"({
        "pkt": "s_map_snapshot",
        "mapRefs": [{"id": 27, "revision": 4}],
        "serverTick": 420,
        "players": [{
            "characterId": "c1",
            "name": "Arthur",
            "level": 3,
            "spriteId": 1,
            "position": {"mapId": 27, "tileX": 48, "tileY": 83, "direction": "UP"},
            "vitals": {"hp": {"current": 90, "max": 120}},
            "paperdollLayers": [{"slot": "BODY", "spriteId": 70, "tintHex": "#f5d0b5"}]
        }],
        "npcs": [{
            "instanceId": "n1",
            "npcId": 2,
            "name": "Town Guide",
            "spriteId": 2,
            "tileX": 50,
            "tileY": 82,
            "direction": "DOWN",
            "hp": 100,
            "maxHp": 100,
            "alive": true
        }]
    })";

    state::WorldState ws;
    const auto snapPkt = protocol::decodeServerJson(snapPayload);
    const bool snapChanged = ws.apply(snapPkt, 0);
    assert(snapChanged == true);
    assert(ws.activeMapId == 27);
    assert(ws.players.size() == 1);
    assert(ws.npcs.size() == 1);
    assert(ws.players.at("c1").hp == 90);

    const auto syncPkt = protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "ackMoveSeq": 5,
        "character": {
            "id": "c1",
            "name": "Arthur",
            "level": 4,
            "xp": 350,
            "spriteId": 1,
            "vitals": {"hp": {"cur": 75, "max": 120}, "mp": {"cur": 18, "max": 30}},
            "inventory": {"slots": [{"itemId": 1, "amount": 1, "plus": 2}, null]},
            "position": {"mapId": 27, "tileX": 48, "tileY": 83, "pixelX": 1552.0, "pixelY": 2664.0, "direction": "UP"}
        }
    })");
    const bool syncChanged = ws.apply(syncPkt, 0);
    assert(syncChanged == false);
    assert(ws.lastAckMoveSeq == 5);
    assert(ws.localHp == 75 && ws.localMaxHp == 120);
    assert(ws.localMp == 18 && ws.localMaxMp == 30);
    assert(ws.localLevel == 4 && ws.localXp == 350);
    assert(ws.inventorySlots.size() == 2 && ws.inventorySlots[0].has_value() && ws.inventorySlots[0]->plus == 2);
    assert(ws.localPlayer() != nullptr);
    assert(ws.localPlayer()->name == "Arthur");
    assert(std::abs(ws.localPlayer()->visX - 48.5f) < 0.01f);
    assert(std::abs(ws.localPlayer()->visY - 83.25f) < 0.01f);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_float_text",
        "mapId": 27,
        "tileX": 49,
        "tileY": 82,
        "text": "-14",
        "colorHex": "#ff4444"
    })"), 10);
    assert(ws.floatingTexts.size() == 1);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_ground_items",
        "mapId": 27,
        "items": [{"instanceId": "gi1", "tileX": 50, "tileY": 83, "stack": {"itemId": 7, "quantity": 3}}]
    })"), 12);
    assert(ws.groundItems.size() == 1 && ws.groundItems[0].quantity == 3);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_projectiles",
        "mapId": 27,
        "projectiles": [{"projectileId": "pr1", "currentTileX": 51, "currentTileY": 83, "spriteId": 5, "direction": "RIGHT"}]
    })"), 14);
    assert(ws.projectiles.size() == 1);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_proj_delta", "mapId": 27, "removedIds": ["pr1"]})"), 15);
    assert(ws.projectiles.empty());

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_chat",
        "channel": "MAP",
        "senderEntityId": "c1",
        "senderName": "Arthur",
        "message": "Hello!",
        "showOverheadBubble": true
    })"), 20);
    assert(ws.chatLog.size() == 1);
    assert(ws.speechBubbles.at("c1").text == "Hello!");

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_open_ui",
        "windowType": "DIALOGUE",
        "eventId": 9,
        "speakerName": "Elder",
        "dialogueText": "Welcome to Trevena.",
        "choiceLabels": ["Thanks", "Bye"]
    })"), 25);
    assert(ws.activeDialogue.has_value() && ws.activeDialogue->eventId == 9);
    assert(ws.activeDialogue->choiceLabels.size() == 2);

    const auto movesPkt = protocol::decodeServerJson(R"({
        "pkt": "s_moves",
        "n": [{"i": "n1", "x": 52, "y": 82, "d": "RIGHT"}],
        "p": []
    })");
    ws.apply(movesPkt, 16);
    ws.stepInterpolation(0.1f);
    assert(ws.npcs.at("n1").targetX == 52.0f);
    assert(ws.npcs.at("n1").visX > 50.0f);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_player_left", "characterId": "c1", "mapId": 27})"), 32);
    assert(ws.players.empty());

    // Phase 5: packets, shops, equipment, stats, hotbar, cooldowns
    assert(protocol::encodeClientJson(protocol::UnequipSlotPacket{"WEAPON"}).find("\"c_unequip\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::AllocateStatPointPacket{"str"}).find("\"c_alloc_stat\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::ShopBuyPacket{1, 2, 1}).find("\"c_shop_buy\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::ShopSellPacket{1, 0, 1}).find("\"c_shop_sell\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::CastSpellPacket{4, "", 10, 12}).find("\"c_cast\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::SortInventoryPacket{}).find("\"c_sort_inventory\"") != std::string::npos);

    const auto sync5 = protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "ackMoveSeq": 6,
        "character": {
            "id": "c1",
            "name": "Arthur",
            "level": 5,
            "xp": 500,
            "unspentStatPoints": 3,
            "attributes": {"str": 14, "agi": 11, "int": 10, "vit": 12},
            "vitals": {
                "hp": {"cur": 90, "max": 120},
                "mp": {"cur": 20, "max": 30},
                "stamina": {"cur": 85, "max": 100}
            },
            "equipment": {"equipped": {"WEAPON": {"itemId": 1, "amount": 1, "plus": 1}}},
            "inventory": {"slots": [{"itemId": 5, "amount": 42, "plus": 0}, {"itemId": 5, "amount": 8, "plus": 0}]},
            "hotbar": [{"index": 0, "type": "ITEM", "targetId": 4}, {"index": 1, "type": "SPELL", "targetId": 7}]
        }
    })");
    ws.apply(sync5, 50);
    assert(ws.localStamina == 85 && ws.localMaxStamina == 100);
    assert(ws.unspentStatPoints == 3);
    assert(ws.attributes.at("str") == 14);
    assert(ws.equipped.at("WEAPON").itemId == 1);
    assert(ws.countItem(5) == 50);
    assert(ws.hotbar.size() == 2 && ws.hotbar[1].type == "SPELL" && ws.hotbar[1].targetId == 7);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_spell_cooldown", "spellId": 7, "durationTicks": 40})"), 1000);
    assert(ws.spellCooldownUntilMs.at(7) == 3000);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_open_ui", "windowType": "SHOP", "shopId": 1})"), 1050);
    assert(ws.activeShopId == 1 && !ws.activeDialogue.has_value());

    const std::string trevenaGame = "C:/Users/jnels/Projects/Trevena/game";
    if (std::filesystem::exists(trevenaGame + "/data/shops")) {
        const auto shops = world::loadContentCatalog(trevenaGame).shops;
        assert(shops.contains(1) && shops.at(1).name == "Trevena Apothecary" && !shops.at(1).entries.empty());
    }
    if (std::filesystem::exists(trevenaGame + "/data/quests")) {
        const auto map27 = world::loadMapDefinition(trevenaGame + "/data/maps/map_027.json");
        assert(!map27.bgmTrackId.empty());
        const auto quests = world::loadContentCatalog(trevenaGame).quests;
        assert(quests.contains(1) && quests.at(1).name == "First Blood" && quests.at(1).objectives.size() == 2);
        const auto recipes = world::loadContentCatalog(trevenaGame).recipes;
        assert(recipes.contains(1) && recipes.at(1).stationType == "ANVIL" && !recipes.at(1).ingredients.empty());
    }

    // Phase 6: crafting, quests, audio, boss telegraphs, skill FX
    assert(protocol::encodeClientJson(protocol::CraftRecipePacket{1}).find("\"c_craft\"") != std::string::npos);
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "ackMoveSeq": 7,
        "character": {
            "id": "c1",
            "name": "Arthur",
            "quests": {"1": {"questId": 1, "status": "IN_PROGRESS", "objectiveCounts": [2, 1]}}
        }
    })"), 1100);
    assert(ws.quests.contains(1) && ws.quests.at(1).objectiveCounts[0] == 2);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_open_ui", "windowType": "CRAFTING", "stationType": "ANVIL"})"), 1110);
    assert(ws.activeCraftingStation == "ANVIL" && ws.activeShopId == 0);

    ws.pendingSounds.clear();
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_play_sound", "soundId": "hit"})"), 1120);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_play_anim", "mapId": 27, "tileX": 10, "tileY": 10, "animationId": 1, "soundId": "fireball"})"), 1121);
    assert(ws.pendingSounds.size() == 2 && ws.pendingSounds[0].soundId == "hit" && ws.pendingSounds[1].soundId == "fireball" && ws.pendingSounds[1].spatial);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_boss_telegraph", "mapId": 27, "centerX": 48, "centerY": 83, "radius": 2, "windUpTicks": 10, "label": "Slam"})"), 1130);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_skill_fx", "mapId": 27, "effect": "SLASH", "fromX": 100.0, "fromY": 100.0, "toX": 160.0, "toY": 120.0, "radius": 24.0, "spanTicks": 5})"), 1131);
    assert(ws.bossTelegraphs.size() == 1 && ws.skillEffects.size() == 1);
    ws.stepInterpolation(0.6f);
    assert(ws.bossTelegraphs.empty() && ws.skillEffects.empty());

    // Phase 7: bank, momentum, orbs, resources, tips, notices
    assert(protocol::encodeClientJson(protocol::BankDepositPacket{2, 5}).find("\"c_bank_deposit\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::BankWithdrawPacket{0, 1}).find("\"c_bank_withdraw\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "ackMoveSeq": 8,
        "character": {
            "id": "c1",
            "name": "Arthur",
            "bank": {"slots": [{"itemId": 4, "amount": 3, "plus": 0}, null]}
        }
    })"), 1200);
    assert(ws.bankSlots.size() == 2 && ws.bankSlots[0].has_value() && ws.bankSlots[0]->amount == 3);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_open_ui", "windowType": "BANK"})"), 1210);
    assert(ws.bankOpen);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_momentum", "momentum": 75, "empoweredTicks": 20})"), 1220);
    assert(ws.momentum == 75 && ws.empoweredTicks == 20);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_orbs", "mapId": 27, "orbs": [{"id": "o1", "x": 49.0, "y": 83.0, "healPercent": 15}]})"), 1230);
    assert(ws.healthOrbs.size() == 1 && ws.healthOrbs[0].healPercent == 15);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_resource_sync", "resource": {"mapId": 27, "tileX": 45, "tileY": 80, "resourceId": 1, "currentHealth": 2, "depleted": false}})"), 1240);
    assert(ws.resources.contains("45,80") && !ws.resources.at("45,80").depleted);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_tip", "id": "move", "title": "Tip", "text": "Use WASD"})"), 1250);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_chat", "channel": "SYSTEM", "senderName": "", "message": "Level up!", "notice": "LEVEL"})"), 1251);
    assert(ws.toasts.size() == 2);
    ws.stepInterpolation(6.0f);                // the notice is gone; the tip stays a little longer to be read (tipSeconds)
    assert(ws.toasts.size() == 1 && ws.toasts.front().kind == "TIP");
    ws.stepInterpolation(1.0f);
    assert(ws.toasts.empty());

    if (std::filesystem::exists(trevenaGame + "/data/resources")) {
        const auto resources = world::loadContentCatalog(trevenaGame).resources;
        assert(resources.contains(1) && resources.at(1).name == "Softwood Tree");
    }

    // Phase 8: engine/game separation, resume session, animations, generic vitals
    assert(protocol::encodeClientJson(protocol::ResumeSessionPacket{"tok123"}).find("\"c_resume\"") != std::string::npos);
    const auto authRes = protocol::decodeServerJson(R"({"pkt": "s_auth_res", "success": true, "message": "ok", "resumeToken": "rt_abc"})");
    assert(std::holds_alternative<protocol::AuthResultPacket>(authRes));
    assert(std::get<protocol::AuthResultPacket>(authRes).resumeToken == "rt_abc");

    const auto sessEnd = protocol::decodeServerJson(R"({"pkt": "s_session_end", "reason": "Logged in elsewhere", "resumable": false})");
    assert(std::holds_alternative<protocol::SessionEndedPacket>(sessEnd));
    assert(!std::get<protocol::SessionEndedPacket>(sessEnd).resumable);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "ackMoveSeq": 9,
        "character": {
            "id": "c1",
            "name": "Arthur",
            "vitals": {"hp": {"cur": 80, "max": 100}, "energy": {"cur": 45, "max": 60}}
        }
    })"), 1300);
    assert(ws.vitals.contains("energy") && ws.vitals.at("energy").cur == 45 && ws.vitals.at("energy").max == 60);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_play_anim", "mapId": 27, "tileX": 48, "tileY": 83, "animationId": 1, "soundId": ""})"), 1310);
    assert(ws.activeAnimations.size() == 1);
    ws.stepInterpolation(0.7f);
    assert(ws.activeAnimations.empty());

    if (std::filesystem::exists(trevenaGame + "/game.json")) {
        const auto gameMeta = world::loadGameMetadata(trevenaGame + "/game.json");
        assert(!gameMeta.attributes.empty() && !gameMeta.vitals.empty() && !gameMeta.equipmentSlots.empty());
        assert(world::findFirstMapId(trevenaGame) > 0);
        const auto items = world::loadContentCatalog(trevenaGame).items;
        const auto cur = world::resolveCurrencyItem(items);
        assert(cur.first > 0);
        const auto anims = world::loadContentCatalog(trevenaGame).animations;
        assert(anims.contains(1) && anims.at(1).frameCount >= 1);
    }

    // Phase 9: world objects, shop buyback, hotbar bind, swap slots, ghost & cast state
    assert(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{0, "ITEM", 4}).find("\"c_hotbar\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::ShopBuybackPacket{1, 0}).find("\"c_shop_buyback\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::SwapInventorySlotsPacket{0, 1}).find("\"c_swap_slots\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 27,
        "upserted": [{"id": "obj-1", "kind": "chest", "mapId": 27, "tileX": 49, "tileY": 83, "hp": 50}]
    })"), 1400);
    assert(ws.worldObjects.contains("obj-1") && ws.worldObjects.at("obj-1").kind == "chest");
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_world_objects", "mapId": 27, "removedIds": ["obj-1"]})"), 1405);
    assert(ws.worldObjects.empty());

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_shop_buyback",
        "shopId": 1,
        "entries": [{"stack": {"itemId": 4, "amount": 2, "plus": 0}, "price": 10}]
    })"), 1410);
    assert(ws.buybackShopId == 1 && ws.shopBuybacks.size() == 1 && ws.shopBuybacks[0].price == 10);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "ackMoveSeq": 10,
        "character": {"id": "c1", "name": "Arthur", "isGhost": true, "castingSpellId": 3, "castTotalTicks": 20}
    })"), 1420);
    assert(ws.localIsGhost && ws.localCastingSpellId == 3 && ws.localCastTotalTicks == 20);

    // Phase 11: runtime tile edits, quest guides, world map, exploration
    assert(protocol::encodeClientJson(protocol::RequestWorldMapPacket{}).find("\"c_world_map\"") != std::string::npos);
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_map_tiles",
        "mapId": 27,
        "changes": [{"x": 5, "y": 6, "cell": {"layers": {"GROUND": {"tilesetId": 1, "srcTileX": 2, "srcTileY": 3}}, "attribute": {"type": "blocked"}}}]
    })"), 1500);
    assert(ws.pendingTileChanges.size() == 1);
    world::MapDefinition patchMap;
    patchMap.width = 10; patchMap.height = 10; patchMap.cells.resize(100);
    patchMap.applyTileChange(ws.pendingTileChanges[0]);
    assert(patchMap.isBlocked(5, 6));
    assert(patchMap.cellAt(5, 6)->layers[0].has_value() && patchMap.cellAt(5, 6)->layers[0]->srcTileX == 2);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_quest_guides",
        "guides": [{"questId": 1, "objectiveIndex": 0, "mapId": 27, "tileX": 60, "tileY": 80, "targetMapName": "East Road", "viaMapName": "Gate"}]
    })"), 1510);
    assert(ws.questGuides.size() == 1 && ws.questGuides[0].targetMapName == "East Road");

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_map",
        "maps": [{"mapId": 27}],
        "overview": [{"mapId": 27, "name": "Trevena", "gridX": 0, "gridY": 0, "minLevel": 1, "maxLevel": 5}]
    })"), 1520);
    assert(ws.exploredMapIds.contains(27) && ws.worldMapOverview.size() == 1);

    // Phase 12: action combat skills, skill cooldowns, seamless neighbor maps
    const auto actJson = protocol::encodeClientJson(protocol::CustomActionPacket{"input", {{"token", "RMB"}}});
    assert(actJson.find("\"c_action\"") != std::string::npos && actJson.find("\"RMB\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_skill_cooldown", "skillId": 8, "durationTicks": 60})"), 2000);
    assert(ws.skillCooldownUntilMs.at(8) == 5000);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_map_snapshot",
        "activeMap": {"id": 27},
        "neighborOffsets": {"28": {"dx": 120, "dy": 0}}
    })"), 2010);
    assert(ws.neighborOffsets.contains(28) && ws.neighborOffsets.at(28).dx == 120);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_seam_view",
        "maps": [{"mapId": 28, "npcs": [{"instanceId": "nb-n1", "npcId": 1, "name": "Slime", "spriteId": 1, "tileX": 2, "tileY": 10, "alive": true}]}]
    })"), 2020);
    assert(ws.seamMaps.size() == 1 && ws.seamMaps[0].npcs.size() == 1);

    if (std::filesystem::exists(trevenaGame + "/data/weapon_sets")) {
        const auto gameMeta = world::loadGameMetadata(trevenaGame + "/game.json");
        assert(gameMeta.actionCombat);
        const auto skills = world::loadContentCatalog(trevenaGame).actionSkills;
        assert(skills.contains(1) && skills.at(1).iconId > 0);
        const auto sets = world::loadContentCatalog(trevenaGame).weaponSets;
        assert(sets.contains(1) && !sets.at(1).entries.empty());
    }

    // Phase 13: Social & MMO systems (party, guild, friends, ignore, mail)
    assert(protocol::encodeClientJson(protocol::PartyActionPacket{"INVITE", "Merlin"}).find("\"c_party\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::GuildActionPacket{"CREATE", "Knights", "KNT"}).find("\"c_guild\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::FriendActionPacket{"ADD", "Merlin"}).find("\"c_friend\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::IgnoreActionPacket{"ADD", "Spammer"}).find("\"c_ignore\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::MailActionPacket{"CLAIM", "m-1"}).find("\"c_mail\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::SendMailPacket{"Merlin", "Hi", "Gift", 2, 5}).find("\"c_mail_send\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_party_sync",
        "party": {"partyId": "p1", "leaderCharacterId": "c1", "memberCharacterIds": ["c1", "c2"], "shareXp": true}
    })"), 2100);
    assert(ws.party.has_value() && ws.party->memberCharacterIds.size() == 2 && ws.party->shareXp);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_party_sync", "party": null})"), 2105);
    assert(!ws.party.has_value());

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_guild_sync",
        "guild": {"id": "g1", "name": "Order", "tag": "ORD", "founderCharacterId": "c1", "motd": "Welcome", "memberRanks": {"c1": "LEADER"}}
    })"), 2110);
    assert(ws.guild.has_value() && ws.guild->tag == "ORD");
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_guild_roster",
        "members": [{"name": "Arthur", "rank": "LEADER", "online": true, "level": 12}]
    })"), 2112);
    assert(ws.guildRoster.size() == 1 && ws.guildRoster[0].online);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_guild_sync", "guild": null})"), 2115);
    assert(!ws.guild.has_value() && ws.guildRoster.empty());

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_friends",
        "friends": [{"name": "Merlin", "online": true, "level": 9, "mapId": 27}]
    })"), 2120);
    assert(ws.friends.size() == 1 && ws.friends[0].name == "Merlin");

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_ignore", "names": ["Spammer"]})"), 2125);
    assert(ws.ignoredNames.size() == 1 && ws.ignoredNames[0] == "Spammer");

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_mail_inbox",
        "messages": [{"id": "m-1", "senderName": "Merlin", "recipientCharacterId": "c1", "subject": "Potion", "body": "Drink up", "attachedItem": {"itemId": 4, "amount": 2, "plus": 0}, "read": false, "claimed": false, "sentAtTick": 100}]
    })"), 2130);
    assert(ws.mailInbox.size() == 1 && ws.mailInbox[0].attachedItem.has_value() && ws.mailInbox[0].attachedItem->amount == 2);

    // Phase 14: Player Economy (Trade, Market, Stalls, Guild Bank)
    assert(protocol::encodeClientJson(protocol::TradeActionPacket{"REQUEST", "Merlin", 0, 1}).find("\"c_trade\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::MarketActionPacket{"BUY", "lst-1", -1, 1, 0}).find("\"c_market\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::GuildBankDepositPacket{2, 3, -1}).find("\"c_guild_bank_deposit\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::GuildBankWithdrawPacket{1, 2}).find("\"c_guild_bank_withdraw\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::GuildBankUpgradePacket{}).find("\"c_guild_bank_upgrade\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::GuildBankSetAccessPacket{"Officer"}).find("\"c_guild_bank_access\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_trade_sync",
        "session": {
            "sessionId": "t1", "initiatorId": "c1", "partnerId": "c2",
            "initiatorOffer": [{"itemId": 4, "amount": 2, "plus": 0}],
            "partnerOffer": [],
            "initiatorLocked": true, "partnerLocked": false,
            "initiatorConfirmed": false, "partnerConfirmed": false
        }
    })"), 2200);
    assert(ws.tradeSession.has_value() && ws.tradeSession->initiatorLocked && ws.tradeSession->initiatorOffer.size() == 1);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_trade_sync", "session": null})"), 2205);
    assert(!ws.tradeSession.has_value());

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_market",
        "listings": [{"id": "lst-1", "sellerCharacterId": "c2", "sellerName": "Merlin", "item": {"itemId": 4, "amount": 5, "plus": 0}, "priceCurrencyAmount": 50, "createdAtTick": 200}]
    })"), 2210);
    assert(ws.marketListings.size() == 1 && ws.marketListings[0].priceCurrencyAmount == 50);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_stall_view",
        "view": {"ownerName": "Merlin", "title": "Potions", "own": false, "open": true, "goods": [{"number": 1, "itemId": 4, "plus": 0, "amount": 3, "unitPrice": 12}]}
    })"), 2215);
    assert(ws.activeStall.has_value() && ws.activeStall->goods.size() == 1 && ws.activeStall->goods[0].unitPrice == 12);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_open_ui", "windowType": "GUILD_BANK"})"), 2220);
    assert(ws.guildBankOpen);
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_guild_sync",
        "guild": {
            "id": "g1", "name": "Order", "tag": "ORD", "founderCharacterId": "c1",
            "bankWithdrawRank": "Officer",
            "bank": {"slots": [{"itemId": 4, "amount": 10, "plus": 0}, null]},
            "bankLog": ["Arthur deposited 10x Potion"]
        }
    })"), 2225);
    assert(ws.guild.has_value() && ws.guild->bankSlots.size() == 2 && ws.guild->bankSlots[0].has_value() && ws.guild->bankSlots[0]->amount == 10 && ws.guild->bankLog.size() == 1);

    // Phase 15: Text Input Prompts, Plugin UI Windows, Training & Lifeskills, Picture Overlays
    assert(protocol::encodeClientJson(protocol::SubmitTextInputPacket{7, "42", false}).find("\"c_text_input\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::PluginActionPacket{"demo:win", "ok", {{"qty", "3"}}}).find("\"c_plugin_action\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{"demo:win"}).find("\"c_plugin_window_closed\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::SetTrainingFocusPacket{"WEAPON", "sword"}).find("\"c_training_focus\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::FuelOfflineTrainingPacket{1, 5}).find("\"c_training_fuel\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::ClearOfflineTrainingFuelPacket{}).find("\"c_training_clear\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::ToggleAfkTrainingPacket{true}).find("\"c_training_afk\"") != std::string::npos);
    assert(protocol::encodeClientJson(protocol::LifeskillActionPacket{"UNLOCK_JOURNEYMAN", "mining"}).find("\"c_lifeskill_action\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_text_input",
        "eventId": 7, "prompt": "Enter amount:", "isNumeric": true, "defaultValue": "1", "maxLength": 8
    })"), 2300);
    assert(ws.activeTextInput.has_value() && ws.activeTextInput->isNumeric && ws.textInputDraft == "1");

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_plugin_window",
        "window": {
            "id": "demo:win", "title": "Plugin",
            "lines": ["Hello"], "rows": [{"label": "Gold", "value": "100"}, {"label": "Thread", "action": "open:1"}],
            "inputs": [{"id": "qty", "label": "Qty", "hint": "1", "initial": "5", "maxLength": 10}],
            "buttons": [{"id": "ok", "label": "Confirm", "enabled": true}]
        }
    })"), 2310);
    assert(ws.activePluginWindow.has_value() && ws.pluginInputValues.at("qty") == "5");
    assert(ws.activePluginWindow->rows.size() == 2 && ws.activePluginWindow->rows[0].action.empty() && ws.activePluginWindow->rows[1].action == "open:1");
    assert(ws.pluginWindowSerial == 1);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_plugin_window_close", "windowId": "demo:win"})"), 2315);
    assert(!ws.activePluginWindow.has_value());

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_show_picture", "pictureId": "crest", "title": "Crest", "durationTicks": 20})"), 2320);
    assert(ws.activePicture.has_value() && ws.activePicture->pictureId == "crest");
    ws.stepInterpolation(1.1f);
    assert(!ws.activePicture.has_value());

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_offline_training_report",
        "minutesTrained": 30, "focusKind": "WEAPON", "focusId": "sword", "focusName": "Sword",
        "hitsAwarded": 120, "startLevel": 2, "endLevel": 3, "remainingFuelSeconds": 600
    })"), 2330);
    assert(ws.offlineTrainingReport.has_value() && ws.offlineTrainingReport->endLevel == 3);

    // Wire NPC vitals + catalog fallback tests
    const auto wireNpcAlive = protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {
            "instanceId": "npc-wire-1", "npcId": 1, "tileX": 10, "tileY": 12,
            "vitals": {"hp": {"cur": 45, "max": 100}},
            "respawnAtTick": 0
        }
    })");
    const auto& nAlive = std::get<protocol::NpcUpdatedPacket>(wireNpcAlive).npc;
    assert(nAlive.hp == 45 && nAlive.maxHp == 100 && nAlive.alive && nAlive.spriteId == 0 && nAlive.name.empty());

    const auto wireNpcDead = protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {
            "instanceId": "npc-wire-2", "npcId": 1, "tileX": 10, "tileY": 12,
            "vitals": {"hp": {"cur": 0, "max": 100}},
            "respawnAtTick": 500
        }
    })");
    assert(!std::get<protocol::NpcUpdatedPacket>(wireNpcDead).npc.alive);

    if (std::filesystem::exists(trevenaGame + "/data/npcs")) {
        const auto npcs = world::loadContentCatalog(trevenaGame).npcs;
        assert(npcs.contains(1) && npcs.at(1).name == "Town Guide" && npcs.at(1).spriteId == 2);
    }

    const auto nbSnapPkt = protocol::decodeServerJson(R"({
        "pkt": "s_map_snapshot",
        "mapId": 27,
        "neighborOffsets": {
            "26": {"x": -120, "y": 0},
            "28": {"x": 120, "y": 0}
        }
    })");
    const auto& nbSnap = std::get<protocol::MapStateSnapshotPacket>(nbSnapPkt);
    assert(nbSnap.neighborOffsets.at(26).dx == -120 && nbSnap.neighborOffsets.at(26).dy == 0);
    assert(nbSnap.neighborOffsets.at(28).dx == 120 && nbSnap.neighborOffsets.at(28).dy == 0);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {"instanceId": "n-respawn", "npcId": 1, "tileX": 30, "tileY": 78, "vitals": {"hp": {"cur": 0, "max": 100}}, "respawnAtTick": 200}
    })"), 100);
    assert(!ws.npcs.at("n-respawn").alive);
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {"instanceId": "n-respawn", "npcId": 1, "tileX": 29, "tileY": 77, "vitals": {"hp": {"cur": 100, "max": 100}}, "respawnAtTick": 0}
    })"), 200);
    assert(ws.npcs.at("n-respawn").alive);
    assert(ws.npcs.at("n-respawn").visX == 29.0f && ws.npcs.at("n-respawn").visY == 77.0f);
    assert(!ws.npcs.at("n-respawn").moving);
}

// The shapes the server sends: unset fields are null, map cells leave out defaults and attributes are tagged "pkt".
static void testServerContent() {
    const auto game = world::parseGameMetadata(nlohmann::json::parse(R"({
        "id":"wire","name":"Wire Game","equipmentSlots":null,"appearance":null,"combat":{"module":"action"},
        "sprites":{"cellWidth":48,"cellHeight":56,"paperdollingV2":true,"stateFrames":{"walk":6}},
        "vitals":[{"id":"hp","name":"Health","short":"HP","color":"#ff0000","role":null}]})"));
    assert(game.name == "Wire Game" && game.actionCombat);
    assert(game.sprites.cellWidth == 48 && game.sprites.cellHeight == 56 && game.sprites.walkFrames == 6);
    assert(game.vitals.size() == 1 && game.vitals[0].shortName == "HP");
    assert(!game.equipmentSlots.empty());

    const auto catalog = world::parseContentCatalog(nlohmann::json::parse(R"({
        "items":[{"id":5,"name":"Crowns","type":"CURRENCY","iconId":null}],
        "npcs":[{"id":2,"name":"Guide","title":null,"spriteId":7}],"spells":[]})"));
    assert(catalog.items.at(5).name == "Crowns");
    assert(catalog.npcs.at(2).spriteId == 7);
    assert(world::resolveCurrencyItem(catalog.items).first == 5);

    const auto packet = protocol::decodeServerJson(R"({"pkt":"s_map_snapshot","mapRefs":[{"id":9,"revision":3}],
        "activeMap":{"id":9,"name":"Yard","revision":3,"width":5,"height":5,"palette":[
            {"layers":{"GROUND":{"tilesetId":2}}},
            {"layers":{"GROUND":{"tilesetId":2,"srcTileX":4}},"attribute":{"pkt":"blocked"}},
            {"extraAttributes":[{"pkt":"resource_node","resourceId":1}]}],
          "runs":[23,0,1,1,1,2]}})");
    const auto& snapshot = std::get<protocol::MapStateSnapshotPacket>(packet);
    assert(snapshot.activeMapId == 9 && snapshot.maps.size() == 1);
    world::MapCache cache;
    cache.put(world::parseMapDefinition(snapshot.maps[0]));
    const auto* map = cache.find(9);
    assert(map && map->revision == 3 && map->cells.size() == 25);
    assert(map->cellAt(0, 0)->layers[0]->tilesetId == 2 && !map->isBlocked(0, 0));
    assert(map->isBlocked(3, 4) && map->cellAt(3, 4)->layers[0]->srcTileX == 4);
    assert(map->isBlocked(4, 4));

    cache.applyTileChanges(9, {protocol::TileChange{0, 0, true, {}}});
    assert(cache.find(9)->isBlocked(0, 0));

    // Runs that do not cover the map are refused rather than drawn half built.
    auto broken = snapshot.maps[0];
    broken["runs"] = nlohmann::json::array({26, 0});
    bool refused = false;
    try { world::parseMapDefinition(broken); } catch (const std::exception&) { refused = true; }
    assert(refused);
}

static void testAssetSync() {
    assert(assets::sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(assets::sha256Hex(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    assert(assets::decodeBase64("aGVsbG8=").value() == "hello");
    assert(assets::resolveAssetBaseUrl("http://{host}:7002/assets", "play.example", 443, true) == "https://play.example/assets");
    assert(assets::resolveAssetBaseUrl("http://{host}:7002/assets", "127.0.0.1", 7002, false) == "http://127.0.0.1:7002/assets");
    assert(assets::resolveAssetBaseUrl("https://cdn.example/art", "play.example", 7002, false) == "https://cdn.example/art");

    const std::string icon = "icon-bytes";
    const std::string tile = "tile-bytes!";
    nlohmann::json manifest = {{"gameId", "g"}, {"assets", {
        {"icons/1.png", {{"path", "icons/1.png"}, {"sha256", assets::sha256Hex(icon)}, {"sizeBytes", icon.size()}}},
        {"tilesets/1.png", {{"path", "tilesets/1.png"}, {"sha256", assets::sha256Hex(tile)}, {"sizeBytes", tile.size()}}},
        {"bad", {{"path", "../escape.png"}, {"sha256", assets::sha256Hex("x")}, {"sizeBytes", 1}}},
        {"worse", {{"path", "icons/2.png"}, {"sha256", "../../nothex"}, {"sizeBytes", 1}}}}}};
    const auto entries = assets::parseManifest(manifest);
    assert(entries.size() == 2 && entries[0].path == "icons/1.png");

    const auto dir = std::filesystem::temp_directory_path() / "morgana_asset_sync_test";
    std::filesystem::remove_all(dir);
    assets::AssetLibrary library;
    library.setCacheDir(dir.string());
    library.useServer();
    library.setManifest(entries);
    assert(library.resolve("icons/1.png").empty());

    // One batch for both; the server leaves the second out, so it is asked for on its own.
    assets::AssetSync sync;
    sync.start(library, entries, "http://x/assets/", true);
    assert(sync.totalFiles() == 2);
    assert(sync.nextUrl().value() == "http://x/assets/_batch?p=icons/1.png&p=tilesets/1.png");
    assert(!sync.nextUrl().has_value());
    const auto number = [](std::uint32_t v) {
        std::string s;
        for (int shift = 24; shift >= 0; shift -= 8) s += static_cast<char>((v >> shift) & 0xFF);
        return s;
    };
    sync.deliver(library, true, "MAB1" + number(2) + number(static_cast<std::uint32_t>(icon.size())) + icon + number(0xFFFFFFFFu));
    assert(sync.doneFiles() == 1 && sync.busy());
    assert(sync.nextUrl().value() == "http://x/assets/tilesets/1.png");
    sync.deliver(library, true, "tampered!!!");  // right length, wrong hash
    assert(sync.failedFiles() == 1 && !sync.busy());
    assert(!library.resolve("icons/1.png").empty() && library.resolve("tilesets/1.png").empty());

    // The next visit asks only for what is missing.
    sync.start(library, entries, "http://x/assets", false);
    assert(sync.totalFiles() == 1);
    sync.nextUrl();
    sync.deliver(library, true, tile);
    assert(!library.resolve("tilesets/1.png").empty());

    // Another server's manifest does not see these files, and a local folder is used only offline.
    library.useServer();
    assert(library.resolve("icons/1.png").empty());
    library.useLocal("game");
    assert(library.resolve("icons/1.png") == "game/assets/icons/1.png");
    std::filesystem::remove_all(dir);
}

static void testCombatJuiceFeedback() {
    state::WorldState ws;
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_map_snapshot",
        "mapRefs": [{"id": 1, "revision": 1}],
        "serverTick": 100,
        "players": [],
        "npcs": [{"instanceId": "m1", "npcId": 2, "name": "Slime", "spriteId": 3, "tileX": 10, "tileY": 10, "hp": 50, "maxHp": 50, "alive": true}]
    })"), 0);
    assert(ws.npcs.at("m1").hitFlashSec == 0.0f);
    assert(ws.particles.empty());

    // Damaging NPC triggers hit-flash and hit sparks
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {"instanceId": "m1", "npcId": 2, "name": "Slime", "spriteId": 3, "tileX": 10, "tileY": 10, "hp": 35, "maxHp": 50, "alive": true}
    })"), 10);
    assert(ws.npcs.at("m1").hitFlashSec > 0.0f);
    assert(!ws.particles.empty());

    // Killing NPC spawns death burst and requests hit-stop + shake
    ws.particles.clear();
    ws.pendingHitStopSec = 0.0f;
    ws.pendingShake = 0.0f;
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_npc_sync",
        "npc": {"instanceId": "m1", "npcId": 2, "name": "Slime", "spriteId": 3, "tileX": 10, "tileY": 10, "hp": 0, "maxHp": 50, "alive": false}
    })"), 20);
    assert(ws.particles.size() >= 10);
    assert(ws.pendingHitStopSec > 0.0f);
    assert(ws.pendingShake > 0.0f);

    // Stepping expires hit-flash and particles cleanly
    for (int i = 0; i < 20; ++i) {
        ws.stepInterpolation(0.05f);
    }
    assert(ws.npcs.at("m1").hitFlashSec == 0.0f);
    assert(ws.particles.empty());
}

static void testWorldObjectFarmParticles() {
    state::WorldState ws;
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_map_snapshot",
        "mapRefs": [{"id": 1, "revision": 1}],
        "serverTick": 100,
        "players": [],
        "npcs": []
    })"), 0);

    // Initial load into an empty worldObjects map should not emit particles.
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "upserted": [{"id": "s0", "kind": "soil", "mapId": 1, "tileX": 2, "tileY": 2, "data": {}}]
    })"), 10);
    assert(ws.particles.empty());

    // Tilling a new soil plot emits brown dust.
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "upserted": [{"id": "s1", "kind": "soil", "mapId": 1, "tileX": 3, "tileY": 2, "data": {}}]
    })"), 20);
    assert(ws.particles.size() == 6);
    ws.particles.clear();

    // Watering emits sky-blue droplets.
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "upserted": [{"id": "s1", "kind": "soil", "mapId": 1, "tileX": 3, "tileY": 2, "data": {"wateredUntil": "500"}}]
    })"), 30);
    assert(ws.particles.size() == 7);
    ws.particles.clear();

    // Planting a crop emits green sprouts.
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "upserted": [{"id": "s1", "kind": "soil", "mapId": 1, "tileX": 3, "tileY": 2, "data": {"wateredUntil": "500", "crop": "parsnip"}}]
    })"), 40);
    assert(ws.particles.size() == 5);
    ws.particles.clear();

    // Harvesting (clearing crop) emits gold sparkles.
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "upserted": [{"id": "s1", "kind": "soil", "mapId": 1, "tileX": 3, "tileY": 2, "data": {"wateredUntil": "500"}}]
    })"), 50);
    assert(ws.particles.size() == 9);
    ws.particles.clear();

    // Removing a planted crop object also emits gold sparkles.
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "upserted": [{"id": "s1", "kind": "soil", "mapId": 1, "tileX": 3, "tileY": 2, "data": {"crop": "parsnip"}}]
    })"), 60);
    ws.particles.clear();
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_world_objects",
        "mapId": 1,
        "removedIds": ["s1"]
    })"), 70);
    assert(ws.particles.size() == 9);
}

static void testGamepadProfile() {
    const auto xbox = core::glyphLabelsFor(core::GlyphFamily::XBOX);
    const auto ps = core::glyphLabelsFor(core::GlyphFamily::PLAYSTATION);
    const auto nin = core::glyphLabelsFor(core::GlyphFamily::NINTENDO);
    assert(std::string(xbox.confirm) == "A" && std::string(xbox.skillMod) == "RT");
    assert(std::string(ps.confirm) == "Cross" && std::string(ps.skillMod) == "R2");
    assert(std::string(nin.confirm) == "B" && std::string(nin.skillMod) == "ZR");

    const auto dead = core::applyRadialDeadzone(0.10f, -0.10f, 0.22f);
    assert(dead.magnitude == 0.0f && dead.x == 0.0f && dead.y == 0.0f);

    const auto diag = core::applyRadialDeadzone(1.0f, 1.0f, 0.22f);
    assert(std::abs(diag.magnitude - 1.0f) < 0.001f);
    assert(std::abs(std::hypot(diag.x, diag.y) - 1.0f) < 0.001f);

    const auto half = core::applyRadialDeadzone(0.61f, 0.0f, 0.22f);
    assert(std::abs(half.x - 0.5f) < 0.01f && half.y == 0.0f);

    assert(core::moveGridFocus(0, 5, 20, -1, 0) == 4);
    assert(core::moveGridFocus(4, 5, 20, +1, 0) == 0);
    assert(core::moveGridFocus(0, 5, 20, 0, -1) == 15);
    assert(core::moveGridFocus(19, 5, 20, 0, +1) == 4);
    assert(core::moveGridFocus(-1, 5, 20, 0, 0) == 0);
}

static void testClientSettingsRoundTrip() {
    core::ClientSettings s;
    s.bgmVolume = 0.72f;
    s.sfxVolume = 0.18f;
    s.muted = true;
    s.minimapVisible = false;
    s.zoomSetting = 2;
    s.ephemeralChat = false;
    s.autoLootEnabled = false;
    s.autoGatherEnabled = false;
    s.autoPotionThresholdPercent = 35;
    s.screenShakeEnabled = false;
    s.rumbleEnabled = false;
    s.tvSafeArea = true;
    s.colorblindPalette = true;
    s.reducedMotion = true;
    s.highContrast = true;
    s.soundCaptions = true;
    s.uiScale = 1.25f;
    s.lastServer = "play.example.com:7002";
    s.lastUseTls = true;
    s.lastUsername = "HeroOne";

    const std::string json = core::serializeClientSettings(s);
    const core::ClientSettings loaded = core::parseClientSettings(json);
    assert(std::abs(loaded.bgmVolume - 0.72f) < 0.001f);
    assert(std::abs(loaded.sfxVolume - 0.18f) < 0.001f);
    assert(loaded.muted == true);
    assert(loaded.minimapVisible == false);
    assert(loaded.zoomSetting == 2);
    assert(loaded.ephemeralChat == false);
    assert(loaded.autoLootEnabled == false);
    assert(loaded.autoGatherEnabled == false);
    assert(loaded.autoPotionThresholdPercent == 35);
    assert(loaded.screenShakeEnabled == false);
    assert(loaded.rumbleEnabled == false);
    assert(loaded.tvSafeArea == true);
    assert(loaded.colorblindPalette == true);
    assert(loaded.reducedMotion == true);
    assert(loaded.highContrast == true);
    assert(loaded.soundCaptions == true);
    assert(std::abs(loaded.uiScale - 1.25f) < 0.001f);
    assert(loaded.lastServer == "play.example.com:7002");
    assert(loaded.lastUseTls == true);
    assert(loaded.lastUsername == "HeroOne");

    // Clamping, omitted login fields, and malformed JSON fallback
    const auto clamped = core::parseClientSettings(R"({"bgmVolume": 2.5, "sfxVolume": -1.0, "zoomSetting": 99, "uiScale": 3.0, "autoPotionThresholdPercent": 80})");
    assert(clamped.bgmVolume == 1.0f && clamped.sfxVolume == 0.0f && clamped.zoomSetting == 3 && clamped.uiScale == 1.5f && clamped.autoPotionThresholdPercent == 50);
    assert(clamped.lastServer.empty() && clamped.lastUseTls == false && clamped.lastUsername.empty());

    const auto fallback = core::parseClientSettings("{not valid json");
    assert(std::abs(fallback.bgmVolume - 0.35f) < 0.001f && fallback.rumbleEnabled == true && fallback.colorblindPalette == false);

    const std::string mergeJson = protocol::encodeClientJson(protocol::MergeGearPacket{2, 5});
    assert(mergeJson.find("\"pkt\":\"c_merge_gear\"") != std::string::npos);
    assert(mergeJson.find("\"targetSlotIndex\":2") != std::string::npos);
    assert(mergeJson.find("\"materialSlotIndex\":5") != std::string::npos);

    const auto syncPkt = protocol::decodeServerJson(R"({
        "pkt": "s_char_sync",
        "character": {
            "id": "c1",
            "name": "Arthur",
            "inventory": {
                "slots": [
                    {
                        "itemId": 440,
                        "amount": 1,
                        "plus": 3,
                        "compositionPoints": 15,
                        "rolls": {"rarity": "super"},
                        "sockets": [420, 0]
                    }
                ]
            }
        }
    })");
    assert(std::holds_alternative<protocol::CharacterSyncPacket>(syncPkt));
    const auto& cs = std::get<protocol::CharacterSyncPacket>(syncPkt);
    assert(cs.inventorySlots.size() == 1 && cs.inventorySlots[0].has_value());
    assert(cs.inventorySlots[0]->plus == 3);
    assert(cs.inventorySlots[0]->compositionPoints == 15);
    assert(cs.inventorySlots[0]->rarity == "super");
    assert(cs.inventorySlots[0]->sockets.size() == 2 && cs.inventorySlots[0]->sockets[0] == 420 && cs.inventorySlots[0]->sockets[1] == 0);
}

static void testMapLightsParsing() {
    const auto map = world::parseMapDefinition(nlohmann::json::parse(R"({
        "id": 99,
        "name": "Torch Cavern",
        "width": 4,
        "height": 4,
        "tileSize": 32,
        "lights": [
            {"x": 1.5, "y": 2.0, "radius": 4.0, "color": "#FFAA44", "intensity": 0.9, "flicker": true},
            {"tileX": 3.0, "tileY": 1.0, "radiusTiles": 40.0, "colorHex": "#66CCFF", "intensity": 5.0, "flicker": false}
        ]
    })"));
    assert(map.lights.size() == 2);
    assert(std::abs(map.lights[0].tileX - 1.5f) < 0.01f && std::abs(map.lights[0].tileY - 2.0f) < 0.01f);
    assert(std::abs(map.lights[0].radiusTiles - 4.0f) < 0.01f && map.lights[0].colorHex == "#FFAA44" && map.lights[0].flicker == true);
    assert(std::abs(map.lights[1].radiusTiles - 16.0f) < 0.01f && std::abs(map.lights[1].intensity - 1.5f) < 0.01f && map.lights[1].flicker == false);

    // A `light_source` tile attribute (as the server sends it: packed, defaults left out) glows on each cell that has it.
    const auto packed = world::parseMapDefinition(nlohmann::json::parse(R"({
        "id": 98, "name": "Shrine", "width": 3, "height": 2, "tileSize": 32,
        "palette": [
            {},
            {"attribute": {"pkt": "blocked"}, "extraAttributes": [{"pkt": "light_source", "radiusPixels": 96.0, "colorHex": "#9DFFEA", "flicker": false}]},
            {"attribute": {"pkt": "light_source"}}
        ],
        "runs": [4, 0, 1, 1, 1, 2]
    })"));
    assert(packed.lights.size() == 2);
    assert(packed.lights[0].tileX == 1.0f && packed.lights[0].tileY == 1.0f && std::abs(packed.lights[0].radiusTiles - 3.0f) < 0.01f);
    assert(packed.lights[0].colorHex == "#9DFFEA" && !packed.lights[0].flicker && packed.cells[4].blocked);
    assert(packed.lights[1].tileX == 2.0f && std::abs(packed.lights[1].radiusTiles - 4.0f) < 0.01f && packed.lights[1].colorHex == "#FFAA44");
}

static void testItemStatParsing() {
    const auto cat = world::parseContentCatalog(nlohmann::json::parse(R"({
        "items": [
            {
                "id": 11,
                "name": "Knight's Blade",
                "type": "WEAPON",
                "iconId": 101,
                "price": 120,
                "levelReq": 5,
                "attackDamage": 34,
                "armorDefense": 2,
                "paperdollSlot": "MAIN_HAND",
                "attributeBonuses": {"STR": 4, "AGI": 1},
                "vitalMaxBonuses": {"hp": 25}
            }
        ]
    })"));
    const auto& item = cat.items.at(11);
    assert(item.levelReq == 5);
    assert(item.attackDamage == 34 && item.armorDefense == 2);
    assert(item.equipSlot == "MAIN_HAND");
    assert(item.attributeBonuses.at("STR") == 4 && item.attributeBonuses.at("AGI") == 1);
    assert(item.vitalMaxBonuses.at("hp") == 25);
}

static void testClientLogRotation() {
    const auto dir = std::filesystem::temp_directory_path() / "morgana_log_test";
    std::filesystem::remove_all(dir);
    const auto logPath = dir / "client.log";

    core::ClientLog log;
    assert(log.open(logPath, 64));
    log.info("First line exceeding sixty-four bytes when combined with another entry below.");
    log.warn("Second line to guarantee size exceeds sixty-four bytes.");
    log.close();
    assert(std::filesystem::exists(logPath));
    assert(std::filesystem::file_size(logPath) >= 64);

    // Reopening over maxBytes rotates client.log -> client.log.prev
    assert(log.open(logPath, 64));
    log.error("Fresh entry after rotation");
    log.close();

    auto prevPath = logPath;
    prevPath += ".prev";
    assert(std::filesystem::exists(prevPath));
    assert(std::filesystem::exists(logPath));
    assert(std::filesystem::file_size(logPath) < std::filesystem::file_size(prevPath));
    std::filesystem::remove_all(dir);
}

static void testMapEditSession() {
    world::MapDefinition base;
    base.id = 42;
    base.name = "Editor Test";
    base.width = 6;
    base.height = 6;
    base.tileSize = 32;
    base.cells.resize(36);

    editor::MapEditSession ed;
    ed.load(base);
    assert(ed.hasDraft() && !ed.isDirty());

    // 1. Brush stamp stroke + Undo/Redo
    ed.selectStamp(2, 1, 3, 2, 2);
    ed.beginStroke();
    assert(ed.apply(1, 1));
    ed.endStroke();
    assert(ed.isDirty() && ed.canUndo() && ed.undoDepth() == 1);
    assert(ed.draft().cellAt(2, 2)->layers[0]->srcTileX == 2);
    assert(ed.draft().cellAt(2, 2)->layers[0]->srcTileY == 4);

    assert(ed.undo() && !ed.isDirty() && ed.canRedo());
    assert(!ed.draft().cellAt(2, 2)->layers[0].has_value());
    assert(ed.redo() && ed.isDirty());

    // 2. Eyedropper picks tile back
    ed.tool = editor::MapEditorTool::EYEDROPPER;
    ed.selectTile(1, 0, 0);
    ed.apply(2, 2);
    assert(ed.tilesetId == 2 && ed.brushX == 2 && ed.brushY == 4);

    // 3. Block attribute & Point Light placement
    ed.tool = editor::MapEditorTool::BLOCK_ATTR;
    assert(ed.apply(3, 3));
    assert(ed.draft().isBlocked(3, 3));
    ed.tool = editor::MapEditorTool::LIGHT;
    assert(ed.apply(4, 4));
    assert(ed.draft().lights.size() == 1);

    // 4. serializeMapDefinition -> parseMapDefinition round-trip
    const auto packed = world::serializeMapDefinition(ed.draft());
    const auto reloaded = world::parseMapDefinition(packed);
    assert(reloaded == ed.draft());

    // 5. Revert restores original baseline
    assert(ed.revert() && !ed.isDirty() && ed.draft().lights.empty());
}

static void testMapSavePreservesAttributesAndMetadata() {
    const nlohmann::json src = nlohmann::json::parse(R"({
        "id": 77,
        "name": "Dungeon Gate",
        "revision": 3,
        "width": 4,
        "height": 2,
        "tileSize": 32,
        "zoneId": 2,
        "instanced": true,
        "instanceOwner": "PARTY",
        "neighbors": { "northMapId": 12 },
        "npcSpawns": [{ "npcId": 20, "x": 1, "y": 1 }],
        "eventIds": [5, 9],
        "generator": { "kind": "dungeon", "rooms": 8 },
        "palette": [
            {},
            { "attribute": { "pkt": "warp", "targetMapId": 12, "targetX": 4, "targetY": 6 } },
            { "attribute": { "pkt": "npc_avoid" } },
            { "attribute": { "pkt": "slide", "direction": "RIGHT" } },
            { "attribute": { "pkt": "heal_trap", "vitalType": "HP", "amount": -15 } },
            { "attribute": { "pkt": "blocked" }, "extraAttributes": [{ "pkt": "light_source", "radiusPixels": 96.0, "colorHex": "#9DFFEA", "intensity": 0.9, "flicker": false }] }
        ],
        "runs": [3, 0, 1, 1, 1, 2, 1, 3, 1, 4, 1, 5]
    })");

    const auto loaded = world::parseMapDefinition(src);
    assert(loaded.cells.size() == 8);
    assert(loaded.cells[3].isWarp && !loaded.cells[3].blocked);
    assert(loaded.cells[7].blocked && loaded.cells[7].attributes.size() == 2);
    assert(loaded.lights.size() == 1);

    editor::MapEditSession ed;
    ed.load(loaded);

    // Paint a tile, toggle BLOCK_ATTR on and off on the warp tile (3, 0) -> warp must stay intact
    ed.selectTile(1, 0, 0);
    assert(ed.apply(0, 0));
    ed.tool = editor::MapEditorTool::BLOCK_ATTR;
    assert(ed.apply(3, 0));
    assert(ed.draft().isBlocked(3, 0) && ed.draft().cellAt(3, 0)->isWarp);
    assert(ed.apply(3, 0, true));
    assert(!ed.draft().isBlocked(3, 0) && ed.draft().cellAt(3, 0)->isWarp);

    // Wire serialization ("pkt")
    const auto wire = world::serializeMapDefinition(ed.draft(), "pkt");
    assert(wire["zoneId"] == 2 && wire["instanced"] == true);
    assert(wire["neighbors"]["northMapId"] == 12);
    assert(wire["npcSpawns"].size() == 1 && wire["eventIds"].size() == 2);
    assert(wire["generator"]["kind"] == "dungeon");
    assert(!wire.contains("lights")); // light_source lives on cell 7, not duplicated

    bool sawWarp = false, sawNpcAvoid = false, sawSlide = false, sawHealTrap = false, sawExtraLight = false;
    for (const auto& entry : wire["palette"]) {
        if (entry.contains("attribute")) {
            const auto& a = entry["attribute"];
            assert(a.contains("pkt") && !a.contains("_type") && !a.contains("type"));
            const std::string t = a["pkt"].get<std::string>();
            if (t == "warp") { sawWarp = true; assert(a["targetMapId"] == 12); }
            if (t == "npc_avoid") sawNpcAvoid = true;
            if (t == "slide") { sawSlide = true; assert(a["direction"] == "RIGHT"); }
            if (t == "heal_trap") { sawHealTrap = true; assert(a["amount"] == -15); }
        }
        if (entry.contains("extraAttributes")) {
            for (const auto& ex : entry["extraAttributes"]) {
                assert(ex.contains("pkt") && !ex.contains("_type") && !ex.contains("type"));
                if (ex["pkt"] == "light_source") sawExtraLight = true;
            }
        }
    }
    assert(sawWarp && sawNpcAvoid && sawSlide && sawHealTrap && sawExtraLight);

    // Disk serialization ("_type") + round-trip
    const auto disk = world::serializeMapDefinition(ed.draft(), "_type");
    bool sawDiskWarp = false;
    for (const auto& entry : disk["palette"]) {
        if (entry.contains("attribute") && entry["attribute"].value("_type", "") == "warp") {
            sawDiskWarp = true;
            assert(!entry["attribute"].contains("pkt"));
        }
    }
    assert(sawDiskWarp);

    const auto reloaded = world::parseMapDefinition(wire);
    assert(reloaded == ed.draft());
}

static void testEventEditSession() {
    // 1. Discriminator rewrite between disk ("_type") and wire ("pkt") across nested branches
    const nlohmann::json diskEv = nlohmann::json::parse(R"({
        "id": 7,
        "name": "Test Gatekeeper",
        "mapId": 27,
        "tileX": 12,
        "tileY": 18,
        "pages": [{
            "pageIndex": 0,
            "condition": { "requiredSwitchId": null, "minPlayerLevel": 1 },
            "trigger": "ACTION_INTERACT",
            "spriteId": 0,
            "commands": [
                {
                    "_type": "dialogue",
                    "speakerName": "Guard",
                    "text": "Halt!",
                    "choices": [{
                        "label": "Pass",
                        "commands": [{ "_type": "give_xp", "amount": 25 }]
                    }]
                },
                {
                    "_type": "if",
                    "condition": { "type": "SWITCH", "key": "vip", "value": 1, "scope": "PLAYER" },
                    "then": [{ "_type": "open_bank" }],
                    "otherwise": [{ "_type": "loop", "commands": [{ "_type": "break_loop" }] }]
                }
            ]
        }]
    })");

    const auto wireCatalog = world::parseContentCatalog({
        {"events", nlohmann::json::array({diskEv})},
        {"commonEvents", nlohmann::json::array({
            {
                {"id", 3},
                {"name", "Login Welcome"},
                {"trigger", "ON_LOGIN"},
                {"commands", nlohmann::json::array({
                    {{"_type", "message"}, {"text", "Welcome!"}}
                })}
            }
        })}
    });
    assert(wireCatalog.events.contains(7));
    assert(wireCatalog.events.at(7)["pages"][0]["commands"][0]["pkt"] == "dialogue");
    assert(wireCatalog.events.at(7)["pages"][0]["commands"][0]["choices"][0]["commands"][0]["pkt"] == "give_xp");
    assert(wireCatalog.events.at(7)["pages"][0]["commands"][1]["otherwise"][0]["commands"][0]["pkt"] == "break_loop");
    assert(wireCatalog.events.at(7)["pages"][0]["condition"]["requiredSwitchId"].is_null());
    assert(wireCatalog.commonEvents.contains(3));
    assert(wireCatalog.commonEvents.at(3)["commands"][0]["pkt"] == "message");

    // 2. EventEditSession load, page management, nested branch edits, undo/redo, packet & disk serialization
    editor::EventEditSession es;
    es.loadEvent(wireCatalog.events.at(7));
    assert(es.hasDraft() && !es.isCommonEvent() && !es.isDirty() && es.pageCount() == 1);

    assert(es.addPage() == 1 && es.pageCount() == 2 && es.activePageIndex() == 1);
    assert(es.duplicatePage(0) == 1 && es.pageCount() == 3);
    assert(es.removePage(2) && es.pageCount() == 2);

    es.setActivePageIndex(0);
    assert(es.addCommand({}, editor::makeDefaultCommand("play_sound")));
    assert(es.resolveBranch({})->size() == 3);
    assert(es.moveCommand({}, 2, -1));
    assert((*es.resolveBranch({}))[1]["pkt"] == "play_sound");
    assert(es.duplicateCommand({}, 1));
    assert(es.resolveBranch({})->size() == 4);
    assert(es.removeCommand({}, 1));
    assert(es.resolveBranch({})->size() == 3);

    // Edit nested dialogue choice branch
    assert(es.addDialogueChoice({}, 0, "Bribe"));
    const editor::BranchPath choiceBranch{editor::BranchSegment{0, "choices", 1}};
    assert(es.addCommand(choiceBranch, editor::makeDefaultCommand("take_item")));
    assert(es.resolveBranch(choiceBranch)->size() == 1);

    // Undo / Redo & Revert
    assert(es.canUndo() && es.undo());
    assert(es.resolveBranch(choiceBranch)->empty());
    assert(es.canRedo() && es.redo());
    assert(es.resolveBranch(choiceBranch)->size() == 1);

    const auto savePkt = es.buildSavePacket();
    assert(savePkt["pkt"] == "c_admin_save_event");
    assert(savePkt["event"]["id"] == 7);
    const auto testPkt = es.buildTestPacket();
    assert(testPkt["pkt"] == "c_admin_test_event" && testPkt["eventId"] == 7);
    assert(testPkt["commands"].size() == 3);
    const auto diskOut = es.toDiskJson();
    assert(diskOut["pages"][0]["commands"][0]["_type"] == "dialogue");
    assert(!diskOut["pages"][0]["commands"][0].contains("pkt"));

    assert(es.revert() && !es.isDirty() && es.pageCount() == 1);

    // 3. Common Event editing
    es.loadCommonEvent(wireCatalog.commonEvents.at(3));
    assert(es.isCommonEvent() && es.draftId() == 3);
    assert(es.addCommand({}, editor::makeDefaultCommand("wait")));
    const auto cePkt = es.buildSavePacket();
    assert(cePkt["pkt"] == "c_admin_save_common_event");
    assert(cePkt["commonEvent"]["commands"].size() == 2);
}

static void testContentFormSession() {
    // 1. parseContentCatalog populates rawByFolder across content types
    const auto cat = world::parseContentCatalog(nlohmann::json::parse(R"({
        "items": [{"id": 1, "name": "Iron Blade", "type": "WEAPON", "price": 50}],
        "npcs": [{"id": 2, "name": "Guard", "spriteId": 3}],
        "classes": [{"id": 1, "name": "Warrior", "statPointsPerLevel": 3}],
        "tilesets": [{"id": 1, "name": "Overworld", "tileSize": 32}]
    })"));
    assert(cat.rawByFolder.at("items").at(1).value("name", "") == "Iron Blade");
    assert(cat.rawByFolder.at("npcs").at(2).value("name", "") == "Guard");
    assert(cat.rawByFolder.at("classes").at(1).value("statPointsPerLevel", 0) == 3);
    assert(cat.rawByFolder.at("tilesets").at(1).value("tileSize", 0) == 32);

    // 2. Item create/edit/undo/redo/revert & packet/disk serialization
    editor::ContentFormSession cs;
    cs.createNew(editor::ContentKind::ITEM, 99);
    assert(cs.hasDraft() && cs.isDirty() && cs.draftId() == 99);
    assert(cs.setField("name", "Ruby Blade"));
    assert(cs.setField("attackDamage", 42));
    assert(cs.canUndo() && cs.undo());
    assert(cs.draft().value("attackDamage", 0) == 0);
    assert(cs.canRedo() && cs.redo());
    assert(cs.draft().value("attackDamage", 0) == 42);
    const auto itemPkt = cs.buildSavePacket();
    assert(itemPkt["pkt"] == "c_admin_save_item");
    assert(itemPkt["item"]["name"] == "Ruby Blade");
    assert(cs.formatDiskPath("/game") == "/game/data/items/item_099.json");
    cs.markSaved();
    assert(!cs.isDirty());

    // 3. Class & Action Skill payload keys match Packets.kt
    cs.createNew(editor::ContentKind::CLASS, 4);
    assert(cs.buildSavePacket()["pkt"] == "c_admin_save_class");
    assert(cs.buildSavePacket().contains("classDefinition"));

    cs.createNew(editor::ContentKind::ACTION_SKILL, 8);
    assert(cs.buildSavePacket()["pkt"] == "c_admin_save_action_skill");
    assert(cs.buildSavePacket().contains("skill"));

    // 4. Game Rules singleton
    cs.createNew(editor::ContentKind::GAME_RULES, 0);
    assert(cs.setField("maxLevel", 120));
    const auto gamePkt = cs.buildSavePacket();
    assert(gamePkt["pkt"] == "c_admin_save_game");
    assert(gamePkt["game"]["maxLevel"] == 120);
    assert(cs.formatDiskPath("/game") == "/game/game.json");

    // 5. Modules toggles
    cs.loadModules({"arena", "housing"});
    assert(!cs.isDirty());
    assert(cs.isModuleDisabled("arena") && !cs.isModuleDisabled("guilds"));
    assert(cs.setModuleDisabled("guilds", true));
    assert(cs.setModuleDisabled("arena", false));
    const auto modPkt = cs.buildSavePacket();
    assert(modPkt["pkt"] == "c_admin_set_modules");
    assert(modPkt["disabled"].size() == 2);
    assert(cs.revert() && !cs.isDirty() && cs.isModuleDisabled("arena") && !cs.isModuleDisabled("guilds"));
}

static void testSeamMotionAndAudioFeedback() {
    protocol::AuthenticatePacket authPkt;
    assert(std::find(authPkt.capabilities.begin(), authPkt.capabilities.end(), "soft_seams") != authPkt.capabilities.end());
    protocol::ResumeSessionPacket resPkt;
    assert(std::find(resPkt.capabilities.begin(), resPkt.capabilities.end(), "soft_seams") != resPkt.capabilities.end());

    state::WorldState ws;
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_map_snapshot", "activeMapId": 27, "serverTick": 1})"), 1000);
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_seam_view",
        "maps": [{
            "mapId": 28,
            "npcs": [{"instanceId": "n1", "npcId": 2, "name": "Wolf", "spriteId": 2, "tileX": 2, "tileY": 10, "subPixel": true, "pixelX": 64.0, "pixelY": 320.0, "alive": true, "hp": 20, "maxHp": 20}],
            "resources": [{"tileX": 4, "tileY": 12, "resourceId": 5, "remainingHarvests": 3, "depleted": false}]
        }]
    })"), 1050);
    assert(ws.seamMotion.contains("n:n1"));
    assert(std::abs(ws.seamMotion.at("n:n1").visX - 2.0f) < 0.01f);
    assert(ws.seamMaps.size() == 1 && ws.seamMaps[0].resources.size() == 1 && ws.seamMaps[0].resources[0].resourceId == 5);

    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_seam_view",
        "maps": [{
            "mapId": 28,
            "npcs": [{"instanceId": "n1", "npcId": 2, "name": "Wolf", "spriteId": 2, "tileX": 1, "tileY": 10, "subPixel": true, "pixelX": 32.0, "pixelY": 320.0, "alive": true, "hp": 20, "maxHp": 20}]
        }]
    })"), 1150);
    ws.stepInterpolation(0.05f);
    assert(ws.seamMotion.at("n:n1").moving);
    assert(ws.seamMotion.at("n:n1").visX < 2.0f && ws.seamMotion.at("n:n1").visX >= 1.0f);

    ws.pendingSounds.clear();
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_open_ui", "windowType": "BANK"})"), 1200);
    assert(!ws.pendingSounds.empty() && ws.pendingSounds.back().soundId == "ui_click");

    ws.pendingSounds.clear();
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_float_text", "mapId": 0, "tileX": 5, "tileY": 5, "text": "-24", "colorHex": "#ef4444"})"), 1250);
    assert(!ws.pendingSounds.empty() && ws.pendingSounds.back().soundId == "hit");
}

static void testHudLabelsPartyAndLoot() {
    // Names: the first placed keeps its spot; one that would cover it moves up a line; with no room left a name that
    // must show stays where it is, any other is dropped.
    std::vector<ui::NameLabelRequest> reqs{
        {100.0f, 50.0f, 60.0f, 14.0f, 5, false},  // a monster
        {105.0f, 50.0f, 60.0f, 14.0f, 0, true},   // yourself, placed first
        {110.0f, 50.0f, 60.0f, 14.0f, 5, false},  // another monster: two lines up
        {108.0f, 50.0f, 60.0f, 14.0f, 5, false},  // a third: no room within two lines, dropped
        {400.0f, 50.0f, 60.0f, 14.0f, 5, false},  // far away: untouched
    };
    const auto spots = ui::placeNameLabels(reqs, 14.0f, 2);
    assert(spots[1] && *spots[1] == 50.0f);
    assert(spots[0] && *spots[0] == 36.0f);
    assert(spots[2] && *spots[2] == 22.0f);
    assert(!spots[3]);
    assert(spots[4] && *spots[4] == 50.0f);
    reqs[3].mustShow = true;
    assert(ui::placeNameLabels(reqs, 14.0f, 2)[3] == std::optional<float>(50.0f));

    // Party rows: the other members first (yourself left out), then the NPCs that follow you.
    state::WorldState ws;
    ws.localCharacterId = "me";
    protocol::PartyState party;
    party.leaderCharacterId = "ann";
    party.memberCharacterIds = {"me", "ann", "bob"};
    ws.party = party;
    state::PlayerEntity ann;
    ann.characterId = "ann";
    ann.name = "Ann";
    ann.hp = 30;
    ann.maxHp = 60;
    ws.players["ann"] = ann;
    state::NpcEntity juno;
    juno.instanceId = "companion-me-72";
    juno.name = "juno.dat";
    juno.hp = 90;
    juno.maxHp = 100;
    juno.ownerId = "me";
    juno.npcId = 82;
    ws.npcs[juno.instanceId] = juno;
    state::NpcEntity stray = juno;
    stray.instanceId = "companion-other-70";
    stray.ownerId = "other";
    ws.npcs[stray.instanceId] = stray;
    const auto rows = ws.partyRows();
    assert(rows.size() == 3);
    assert(rows[0].name == "Ann" && rows[0].leader && rows[0].here && rows[0].hp == 30);
    assert(rows[1].id == "bob" && !rows[1].here);
    assert(rows[2].name == "juno.dat" && rows[2].companion && rows[2].maxHp == 100 && rows[2].npcId == 82);
    assert(ws.partyRows(2).size() == 2);

    // Loot lines close together join into one; anything else, or a later pickup, starts a new line.
    state::WorldState chat;
    chat.addChatLine("System", "+12 Gold", "#fff", 1000);
    chat.addChatLine("System", "+Data Scrap", "#fff", 2000);
    chat.addChatLine("System", "+Hollow Shard", "#fff", 3000);
    assert(chat.chatLog.size() == 1 && chat.chatLog.back().message == "+12 Gold, Data Scrap, Hollow Shard");
    chat.addChatLine("Ann", "hi", "#fff", 3100);
    chat.addChatLine("System", "+2 Gold", "#fff", 3200);
    chat.addChatLine("System", "+1 Gold", "#fff", 3200 + state::WorldState::kLootMergeMs + 1);
    assert(chat.chatLog.size() == 4);
}

static void testTouchControlsLayout() {
    // 1. Landscape combat layout matches web index.html CSS coordinates.
    ui::TouchLayoutInput in;
    in.screenW = 800.0f;
    in.screenH = 400.0f;
    in.combatMap = true;
    in.portraitLayout = false;
    in.contextAction = "tgt";
    in.skillVisible = {true, true, false, true, true};
    in.hasPotion = true;
    const auto lay = ui::computeTouchLayout(in);

    assert(std::abs(lay.joyArea.x - 0.0f) < 0.01f);
    assert(std::abs(lay.joyArea.y - 164.0f) < 0.01f);
    assert(std::abs(lay.joyArea.w - 336.0f) < 0.01f);
    assert(std::abs(lay.joyArea.h - 236.0f) < 0.01f);

    // anchorR = 800 - 10 = 790, anchorB = 400 - 14 = 386
    // atk: right=10, bottom=10, diam=80 -> cx = 790 - 10 - 40 = 740, cy = 386 - 10 - 40 = 336, r = 40
    assert(lay.atk.visible);
    assert(std::abs(lay.atk.cx - 740.0f) < 0.01f);
    assert(std::abs(lay.atk.cy - 336.0f) < 0.01f);
    assert(std::abs(lay.atk.r - 40.0f) < 0.01f);

    assert(lay.skills[0].visible);
    assert(lay.skills[1].visible);
    assert(!lay.skills[2].visible);
    assert(lay.skills[3].visible);
    assert(lay.skills[4].visible);
    assert(lay.context.visible);
    assert(std::abs(lay.context.r - 26.0f) < 0.01f);
    assert(lay.potion.visible);

    // Menu button in landscape: top=10, right=10, w=58, h=28
    assert(std::abs(lay.menuBtn.x - 732.0f) < 0.01f);
    assert(std::abs(lay.menuBtn.y - 10.0f) < 0.01f);

    // 2. Non-combat town layout: hides ATK & skills, enlarges USE to 72px at (18, 18), hides when idle.
    in.combatMap = false;
    in.contextAction = "talk";
    const auto townLay = ui::computeTouchLayout(in);
    assert(!townLay.atk.visible);
    assert(!townLay.potion.visible);
    assert(!townLay.potion2.visible);
    assert(!townLay.cmdToggle.visible);
    for (int i = 0; i < 5; ++i) assert(!townLay.skills[static_cast<std::size_t>(i)].visible);
    assert(townLay.context.visible);
    assert(std::abs(townLay.context.r - 36.0f) < 0.01f);
    assert(std::abs(townLay.context.cx - (790.0f - 18.0f - 36.0f)) < 0.01f);
    assert(std::abs(townLay.context.cy - (386.0f - 18.0f - 36.0f)) < 0.01f);

    in.contextAction = "idle";
    const auto idleLay = ui::computeTouchLayout(in);
    assert(!idleLay.context.visible);

    // 3. Portrait layout offsets menu button by +110px.
    in.screenW = 390.0f;
    in.screenH = 844.0f;
    in.portraitLayout = true;
    const auto portLay = ui::computeTouchLayout(in);
    assert(std::abs(portLay.menuBtn.y - 120.0f) < 0.01f);

    // 4. Menu drawer uses 2 columns on short screens (<= 560px) and 1 column on tall screens.
    std::vector<ui::TouchMenuRow> rows = {
        {"hdr", "// MENU", false, true, false, -1},
        {"bag", "Items", true, false, false, -1},
        {"skills", "Skills", true, false, false, -1},
        {"logout", "Log Out", true, false, true, -1},
    };
    const auto shortDrawer = ui::computeTouchMenuDrawer(lay, 400.0f, rows);
    assert(shortDrawer.twoColumns);
    assert(shortDrawer.rowRects.size() == rows.size());
    assert(std::abs(shortDrawer.rowRects[1].y - shortDrawer.rowRects[2].y) < 0.01f);

    const auto tallDrawer = ui::computeTouchMenuDrawer(portLay, 844.0f, rows);
    assert(!tallDrawer.twoColumns);
    assert(tallDrawer.rowRects[2].y > tallDrawer.rowRects[1].y);

    // 5. Joystick deadzone (< 0.18), 40px clamp, hit-test, and attack repeat (360ms).
    ui::TouchControlState st;
    assert(st.hitTestButton(lay, 735.0f, 331.0f) == ui::TouchButtonId::Atk);
    assert(st.hitTestButton(lay, 740.0f, 25.0f) == ui::TouchButtonId::MenuBtn);
    assert(st.inJoyArea(lay, 100.0f, 200.0f));
    assert(!st.inJoyArea(lay, 100.0f, 50.0f));

    st.startJoystick(1, 120.0f, 240.0f);
    st.updateJoystick(124.0f, 240.0f); // 4/40 = 0.10 < 0.18 deadzone
    assert(st.moveX == 0.0f && st.moveY == 0.0f);
    st.updateJoystick(220.0f, 240.0f); // +100px clamped to +40px -> moveX = 1.0
    assert(std::abs(st.knobOffsetX - 40.0f) < 0.01f);
    assert(std::abs(st.moveX - 1.0f) < 0.01f);

    st.startAtkHold(2, 1000ULL);
    assert(!st.shouldRepeatAttack(1359ULL));
    assert(st.shouldRepeatAttack(1360ULL));
    assert(!st.shouldRepeatAttack(1500ULL));

    st.menuOpen = true;
    st.resetAll();
    assert(!st.joyActive && !st.atkHeld && !st.menuOpen && st.moveX == 0.0f && st.moveY == 0.0f);

    // 6. Right-side 1:1 swipe camera engages only on drag >= kCamJoyEngageDist and emits per-step deltas.
    assert(st.inCamJoyArea(lay, 600.0f, 240.0f));
    assert(!st.inCamJoyArea(lay, 100.0f, 240.0f));
    st.beginCamJoystick(3, 600.0f, 240.0f);
    assert(st.camJoyPending && !st.camJoyActive);
    st.updateCamJoystick(605.0f, 240.0f); // 5px < 10px engage threshold
    assert(st.camJoyPending && !st.camJoyActive && st.camDeltaX == 0.0f && st.camDeltaY == 0.0f);
    st.updateCamJoystick(620.0f, 245.0f); // engages -> delta from origin (20, 5)
    assert(!st.camJoyPending && st.camJoyActive);
    assert(std::abs(st.camDeltaX - 20.0f) < 0.01f && std::abs(st.camDeltaY - 5.0f) < 0.01f);
    st.updateCamJoystick(632.0f, 242.0f); // next step delta (12, -3)
    assert(std::abs(st.camDeltaX - 12.0f) < 0.01f && std::abs(st.camDeltaY + 3.0f) < 0.01f);
    st.resetCamJoystick();
    assert(!st.camJoyPending && !st.camJoyActive && st.camDeltaX == 0.0f && st.camDeltaY == 0.0f);
}

static void testClientWatchdog() {
    state::ClientWatchdog wd;

    // 1. Interaction response received before timeout -> no alert
    wd.expectResponse(1000, "NPC interaction");
    assert(wd.hasPendingResponse());
    assert(wd.tick(2000).empty());
    wd.onResponseReceived();
    assert(!wd.hasPendingResponse());
    assert(wd.tick(5000).empty());

    // 2. Interaction timeout with no response -> emits WARNING naming the action
    wd.expectResponse(5000, "NPC interaction");
    auto alerts = wd.tick(7499);
    assert(alerts.empty());
    alerts = wd.tick(7500);
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "WARNING");
    assert(alerts[0].text.find("NPC interaction") != std::string::npos);
    assert(!wd.hasPendingResponse());

    // 3. Ping timeout after 10s -> WARNING, then GOOD on recovery pong
    wd.onPingSent(10000);
    assert(wd.tick(19999).empty());
    alerts = wd.tick(20000);
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "WARNING");
    assert(alerts[0].title == "Server Unresponsive");
    alerts = wd.onPongReceived(21000, 100, true, {});
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "GOOD");
    assert(alerts[0].title == "Connection Restored");

    // 4. Server pong with healthy = false -> WARNING, then GOOD on recovery
    alerts = wd.onPongReceived(26000, 200, false, {"scripts"});
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "WARNING");
    assert(alerts[0].text.find("scripts") != std::string::npos);
    assert(!wd.isServerHealthy());
    alerts = wd.onPongReceived(31000, 300, true, {});
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "GOOD");
    assert(wd.isServerHealthy());

    // 5. Server pong with stalled serverTick across consecutive pongs -> WARNING, then GOOD when advancing
    assert(wd.onPongReceived(36000, 300, true, {}).empty());
    alerts = wd.onPongReceived(41000, 300, true, {});
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "WARNING");
    assert(alerts[0].title == "Server Stalled");
    alerts = wd.onPongReceived(46000, 305, true, {});
    assert(alerts.size() == 1);
    assert(alerts[0].kind == "GOOD");

    // 6. decodeServerJson for s_pong parses healthy & degradedSystems and defaults healthy=true when omitted
    {
        const auto pkt1 = protocol::decodeServerJson(R"({"pkt":"s_pong","clientTimestampMs":42,"serverTick":99})");
        assert(std::holds_alternative<protocol::PongPacket>(pkt1));
        const auto& p1 = std::get<protocol::PongPacket>(pkt1);
        assert(p1.clientTimestampMs == 42 && p1.serverTick == 99 && p1.healthy && p1.degradedSystems.empty());

        const auto pkt2 = protocol::decodeServerJson(R"({"pkt":"s_pong","clientTimestampMs":43,"serverTick":100,"healthy":false,"degradedSystems":["scripts"]})");
        assert(std::holds_alternative<protocol::PongPacket>(pkt2));
        const auto& p2 = std::get<protocol::PongPacket>(pkt2);
        assert(!p2.healthy && p2.degradedSystems.size() == 1 && p2.degradedSystems[0] == "scripts");
    }
}

static void testWorldObjectSprites() {
    // A world object arrives with its data (ADR 0019: a crop and the ticks its stages begin).
    const auto pkt = protocol::decodeServerJson(R"({"pkt":"s_world_objects","mapId":1,"upserted":[{"id":"obj-3","kind":"soil","mapId":1,"tileX":4,"tileY":5,"hp":100,"createdAtTick":12,"data":{"crop":"parsnip","stages":"100,200,400","wateredUntil":"250","witherAt":"900"}}],"removedIds":[]})");
    const auto* upd = std::get_if<protocol::WorldObjectsUpdatedPacket>(&pkt);
    assert(upd && upd->upserted.size() == 1);
    const auto& soil = upd->upserted[0];
    assert(soil.createdAtTick == 12);
    assert(soil.data.at("crop") == "parsnip");

    const auto def = nlohmann::json::parse(R"({
        "worldObjects": {"kinds": [{"id": "soil", "spriteTilesetId": 3, "spriteTileX": 1, "spriteTileY": 0},
                                   {"id": "wall", "spriteTilesetId": 0}]},
        "farming": {"soilKind": "soil", "crops": [{"id": "parsnip",
            "stages": [{"tilesetId": 5, "tileX": 0, "tileY": 0}, {"tilesetId": 5, "tileX": 1, "tileY": 0}, {"tilesetId": 0}],
            "witheredSprite": {"tilesetId": 5, "tileX": 9, "tileY": 0}}]}
    })");
    world::WorldObjectSprites sprites;
    sprites.load(def);

    assert(world::WorldObjectSprites::stageAt(soil.data, 99) == 0);
    assert(world::WorldObjectSprites::stageAt(soil.data, 200) == 1);
    assert(world::WorldObjectSprites::stageAt(soil.data, 5000) == 2);

    auto look = sprites.lookOf(soil, 150);
    assert(look.layers.size() == 2 && look.layers[0].tilesetId == 3 && look.layers[1].srcTileX == 0);
    assert(look.watered);
    look = sprites.lookOf(soil, 300);
    assert(look.layers.size() == 2 && look.layers[1].srcTileX == 1 && !look.watered);
    look = sprites.lookOf(soil, 500);
    assert(look.layers.size() == 1 && "a stage with no sprite draws only the soil");
    look = sprites.lookOf(soil, 900);
    assert(look.layers.size() == 2 && look.layers[1].srcTileX == 9 && "withered");

    protocol::WorldObject wall;
    wall.kind = "wall";
    assert(sprites.lookOf(wall, 0).layers.empty() && "tileset 0: no sprite, the box is drawn");
    protocol::WorldObject empty = soil;
    empty.data.clear();
    assert(sprites.lookOf(empty, 0).layers.size() == 1);
    world::WorldObjectSprites none;
    assert(none.lookOf(soil, 150).layers.empty());

    // Looks: a kind's extra sprites, picked by the object's data (`look`, then `lookAt` from a tick on).
    const auto lookDef = nlohmann::json::parse(R"({
        "worldObjects": {"kinds": [{"id": "jar", "spriteTilesetId": 7, "spriteTileX": 0, "spriteTileY": 0,
            "looks": [{"id": "working", "spriteTilesetId": 7, "spriteTileX": 1}, {"id": "ready", "spriteTilesetId": 7, "spriteTileX": 2},
                      {"id": "hidden", "spriteTilesetId": 0}]}]}
    })");
    world::WorldObjectSprites lookSprites;
    lookSprites.load(lookDef);
    protocol::WorldObject jar;
    jar.kind = "jar";
    assert(lookSprites.lookOf(jar, 0).layers.at(0).srcTileX == 0 && "no look data: the kind's sprite");
    jar.data["look"] = "working";
    jar.data["lookAt"] = "500:ready";
    assert(world::WorldObjectSprites::lookIdAt(jar.data, 499) == "working");
    assert(world::WorldObjectSprites::lookIdAt(jar.data, 500) == "ready");
    assert(lookSprites.lookOf(jar, 100).layers.at(0).srcTileX == 1);
    assert(!lookSprites.lookOf(jar, 100).ready && "working look is not ready");
    assert(lookSprites.lookOf(jar, 900).layers.at(0).srcTileX == 2 && "switches on time with no packet");
    assert(lookSprites.lookOf(jar, 900).ready && "ready look sets ready flag for floating bubble");
    jar.data["lookAt"] = "900:hidden, 300:ready,bad,:x";
    assert(world::WorldObjectSprites::lookIdAt(jar.data, 400) == "ready" && "entries need not be in order; malformed ones are skipped");
    assert(lookSprites.lookOf(jar, 950).layers.empty() && "a look with no sprite draws the box");
    jar.data["look"] = "unknown";
    jar.data.erase("lookAt");
    assert(lookSprites.lookOf(jar, 0).layers.at(0).srcTileX == 0 && "an unknown look keeps the kind's sprite");
    // Claim borders: territory.claimKinds resolves radius by level (1-based, clamped).
    const auto claimDef = nlohmann::json::parse(R"({
        "territory": {
            "claimKinds": [
                { "kind": "deed_post", "levels": [ { "radiusTiles": 5 }, { "radiusTiles": 7 } ] }
            ]
        }
    })");
    sprites.load(claimDef);
    protocol::WorldObject post;
    post.kind = "deed_post";
    assert(sprites.claimRadiusOf(post) == 5);
    post.data["level"] = "2";
    assert(sprites.claimRadiusOf(post) == 7);
    post.data["level"] = "9";
    assert(sprites.claimRadiusOf(post) == 7);
    assert(sprites.claimRadiusOf(soil) == 0);

    // UI metadata: cozy skin, cameraYawDeg, and cameraLock.
    const auto cozyMeta = world::parseGameMetadata(nlohmann::json::parse(R"({
        "name": "Cozy Test",
        "ui": {"skin": "cozy", "camera": "tilted", "cameraYawDeg": 30, "cameraLock": true}
    })"));
    assert(cozyMeta.uiSkin == "cozy");
    assert(cozyMeta.defaultCameraTilt == 1);
    assert(std::abs(cozyMeta.defaultCameraYawRad - (30.0f * 0.017453292519943295f)) < 0.001f);
    assert(cozyMeta.cameraLock);

    // Toast deduplication: identical repeated notices refresh instead of stacking.
    state::WorldState ws;
    protocol::ChatBroadcastPacket notice;
    notice.channel = "SYSTEM";
    notice.message = "Out of season.";
    notice.notice = "WARNING";
    ws.apply(notice, 0);
    ws.stepInterpolation(1.5f);
    ws.apply(notice, 1500);
    assert(ws.toasts.size() == 1 && "duplicate toast must not stack");
    assert(ws.toasts.front().ageSec == 0.0f && "duplicate toast refreshes age");

    world::ServerTickEstimate est;
    assert(est.at(1000) == 0);
    est.observe(500, 1000);
    assert(est.at(1000) == 500 && est.at(1049) == 500 && est.at(1100) == 502);
}

static void testMultiGameNeutrality() {
    // 1. Project Fragment-style game definition: terminal skin, action combat, no clock/farming, unit_frame touch gauges.
    const auto fragmentMeta = world::parseGameMetadata(nlohmann::json::parse(R"({
        "id": "project_fragment",
        "name": "Project Fragment",
        "combat": { "module": "action" },
        "clock": null,
        "ui": { "skin": "terminal" },
        "hud": {
            "panels": [
                { "id": "fragment_gauge", "anchor": "unit_frame", "x": 0, "y": 0, "direction": "column", "spacing": 2, "background": false, "showOn": "touch" }
            ],
            "readouts": [
                { "id": "static_touch", "panel": "fragment_gauge", "source": "var:static", "label": "Static", "style": "gauge", "max": 100, "width": 210, "height": 12, "showWhen": "combat" },
                { "id": "link_touch", "panel": "fragment_gauge", "source": "var:link", "label": "Link", "style": "gauge", "max": 100, "width": 210, "height": 12, "showWhen": "combat" }
            ],
            "buttons": [
                { "id": "rewrite", "panel": "fragment_gauge", "label": "Rewrite", "action": "command:/rewrite", "key": "G", "showWhen": "combat" }
            ]
        }
    })"));
    assert(fragmentMeta.uiSkin == "terminal");
    assert(fragmentMeta.actionCombat);
    assert(!fragmentMeta.clock.present);
    assert(!fragmentMeta.hasFarming);
    assert(!fragmentMeta.hud.hides("status"));
    {
        ui::HudSourceState st;
        st.combat = true;
        st.variables["static"] = 25;
        st.variables["link"] = 50;
        const ui::HudUnitFrameSpot spot{10.0f, 75.0f};
        const auto fl = ui::layoutHud(fragmentMeta.hud, st, 800.0f, 480.0f, true, spot);
        assert(fl.size() == 1);
        assert(fl[0].y == 75.0f);
        assert(ui::unitFramePanelsHeight(fragmentMeta.hud, fl, spot) > 0.0f);
    }

    // 2. Morgana Farms-style game definition: classic skin, realtime combat, day/night clock, farming, hidden status, almanac + seeds HUD.
    const auto farmsMeta = world::parseGameMetadata(nlohmann::json::parse(R"({
        "id": "morgana_farms",
        "name": "Morgana Farms",
        "combat": { "module": "realtime" },
        "clock": { "dayLengthTicks": 72000, "daysPerSeason": 28, "seasons": ["Spring", "Summer", "Fall", "Winter"], "startTimePermille": 250, "dayNight": true },
        "ui": null,
        "farming": { "tillableMapIds": [2], "tillToolItemIds": [10] },
        "hud": {
            "hide": ["status"],
            "panels": [
                { "id": "almanac", "anchor": "top_left", "x": 8, "y": 8, "direction": "column", "spacing": 2, "background": true, "showOn": "all" },
                { "id": "seeds", "anchor": "right", "x": 8, "y": 0, "direction": "column", "wrap": 4, "spacing": 6, "background": false, "showOn": "touch" }
            ],
            "readouts": [
                { "id": "date", "panel": "almanac", "source": "clock:date", "style": "text", "width": 150, "height": 18 },
                { "id": "time", "panel": "almanac", "source": "clock:time", "label": "Time ", "style": "text", "width": 150, "height": 18 },
                { "id": "coins", "panel": "almanac", "source": "item:2", "label": "Coins ", "style": "text", "width": 150, "height": 18 }
            ],
            "buttons": [
                { "id": "sow_20", "panel": "seeds", "label": "Parsnip", "action": "item:20", "icon": 20, "badge": "item:20", "showWhen": "item:20", "width": 52, "height": 52, "shape": "round" }
            ]
        }
    })"));
    assert(farmsMeta.uiSkin == "classic");
    assert(!farmsMeta.actionCombat);
    assert(farmsMeta.clock.present && farmsMeta.clock.def.dayNight);
    assert(farmsMeta.hasFarming);
    assert(farmsMeta.tillableMapIds.size() == 1 && farmsMeta.tillableMapIds[0] == 2);
    assert(farmsMeta.tillToolItemIds.size() == 1 && farmsMeta.tillToolItemIds[0] == 10);
    assert(farmsMeta.hud.hides("status"));
    {
        ui::HudSourceState st;
        st.hasClock = true;
        st.clock = farmsMeta.clock.at(0);
        st.itemCount = [](int id) { return id == 2 ? 500 : (id == 20 ? 15 : 0); };
        assert(ui::sourceText("clock:date", st) == "Spring 1");
        assert(ui::sourceText("clock:time", st) == "06:00");
        assert(ui::sourceText("item:2", st) == "500");

        const auto touchLayout = ui::layoutHud(farmsMeta.hud, st, 800.0f, 480.0f, true);
        assert(touchLayout.size() == 2);
        assert(touchLayout[0].x == 8.0f && touchLayout[0].y == 8.0f);
        assert(touchLayout[1].widgets.size() == 1 && touchLayout[1].widgets[0].w == 52.0f);

        const auto desktopLayout = ui::layoutHud(farmsMeta.hud, st, 1280.0f, 720.0f, false);
        assert(desktopLayout.size() == 1);
    }
}

static void testMirroredAdminAndUtilityPackets() {
    {
        const auto s = protocol::encodeClientJson(protocol::RequestRealmInfoPacket{});
        assert(nlohmann::json::parse(s).at("pkt") == "c_realm_info");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::RequestMapResyncPacket{});
        assert(nlohmann::json::parse(s).at("pkt") == "c_map_resync");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::SetPkModePacket{"SPAR"});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_set_pk_mode" && j.at("mode") == "SPAR");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::JumpToPacket{12, 34});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_jump_to" && j.at("targetX") == 12 && j.at("targetY") == 34);
    }
    {
        const auto s = protocol::encodeClientJson(protocol::TipsControlPacket{"RESET"});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_tips" && j.at("action") == "RESET");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::ClientPluginMessagePacket{"demo:ping", {{"k", "v"}}});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_plugin_msg" && j.at("channel") == "demo:ping" && j.at("payload").at("k") == "v");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::AdminSlashCommandPacket{"/heal"});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_admin_cmd" && j.at("commandLine") == "/heal");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::RequestAdminCatalogPacket{});
        assert(nlohmann::json::parse(s).at("pkt") == "c_admin_req_catalog");
    }
    {
        const auto s = protocol::encodeClientJson(protocol::AdminSetModulesPacket{{"trading", "guilds"}});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_admin_set_modules" && j.at("disabled").size() == 2);
    }
    {
        const auto s = protocol::encodeClientJson(protocol::AdminImportArtPacket{"ITEM", "1", "AAAA"});
        const auto j = nlohmann::json::parse(s);
        assert(j.at("pkt") == "c_admin_import_art" && j.at("kind") == "ITEM" && j.at("assetId") == "1");
    }
    {
        const auto pkt = protocol::decodeServerJson(R"({"pkt":"s_realm_info","gameId":"blank","gameName":"Blank","classes":[{"id":1,"name":"Hero","description":"Desc","spriteId":1}]})");
        assert(std::holds_alternative<protocol::RealmInfoPacket>(pkt));
        const auto& r = std::get<protocol::RealmInfoPacket>(pkt);
        assert(r.gameId == "blank" && r.classes.size() == 1 && r.classes[0].name == "Hero");
    }
    {
        const auto pkt = protocol::decodeServerJson(R"({"pkt":"s_plugin_msg","channel":"p:hi","payload":{"msg":"ok"}})");
        assert(std::holds_alternative<protocol::ServerPluginMessagePacket>(pkt));
        const auto& m = std::get<protocol::ServerPluginMessagePacket>(pkt);
        assert(m.channel == "p:hi" && m.payload.at("msg") == "ok");
    }
}

static void testGamepadMapping() {
    auto m = core::GamepadMapping::defaults();
    assert(m.buttonFor(core::GamepadAction::ATTACK) == core::GamepadButton::WEST);
    assert(m.buttonFor(core::GamepadAction::INTERACT) == core::GamepadButton::SOUTH);
    assert(m.buttonFor(core::GamepadAction::SKILL_MOD) == core::GamepadButton::RIGHT_TRIGGER);
    assert(m.actionFor(core::GamepadButton::WEST, false) == core::GamepadAction::ATTACK);
    assert(!m.actionFor(core::GamepadButton::RIGHT_TRIGGER, false).has_value());
    assert(m.actionFor(core::GamepadButton::RIGHT_TRIGGER, true) == core::GamepadAction::SKILL_MOD);

    // Conflict-swapping rebind: binding ATTACK to SOUTH moves INTERACT to WEST
    m.rebind(core::GamepadAction::ATTACK, core::GamepadButton::SOUTH);
    assert(m.buttonFor(core::GamepadAction::ATTACK) == core::GamepadButton::SOUTH);
    assert(m.buttonFor(core::GamepadAction::INTERACT) == core::GamepadButton::WEST);

    // Glyph family labels and overrides
    assert(std::string(core::GamepadMapping::buttonLabel(core::GamepadButton::SOUTH, core::GlyphFamily::XBOX)) == "A");
    assert(std::string(core::GamepadMapping::buttonLabel(core::GamepadButton::SOUTH, core::GlyphFamily::PLAYSTATION)) == "Cross");
    assert(std::string(core::GamepadMapping::buttonLabel(core::GamepadButton::SOUTH, core::GlyphFamily::NINTENDO)) == "B");
    m.glyphOverride = 2;
    assert(m.effectiveGlyphFamily(core::GlyphFamily::XBOX) == core::GlyphFamily::PLAYSTATION);

    // Clamping + ClientSettings JSON round-trip
    core::ClientSettings s;
    s.gamepadMapping = m;
    s.gamepadMapping.stickDeadzone = 0.01f;
    s.gamepadMapping.triggerThreshold = 0.99f;
    const auto parsed = core::parseClientSettings(core::serializeClientSettings(s));
    assert(parsed.gamepadMapping.buttonFor(core::GamepadAction::ATTACK) == core::GamepadButton::SOUTH);
    assert(parsed.gamepadMapping.buttonFor(core::GamepadAction::INTERACT) == core::GamepadButton::WEST);
    assert(std::abs(parsed.gamepadMapping.stickDeadzone - 0.05f) < 0.001f);
    assert(std::abs(parsed.gamepadMapping.triggerThreshold - 0.90f) < 0.001f);
    assert(parsed.gamepadMapping.glyphOverride == 2);

    // Legacy settings.json without gamepadMapping falls back to defaults
    const auto legacy = core::parseClientSettings(R"({"bgmVolume": 0.5})");
    assert(legacy.gamepadMapping.buttonFor(core::GamepadAction::ATTACK) == core::GamepadButton::WEST);
}

static void testMapEditorNewTools() {
    world::MapDefinition m;
    m.id = 1;
    m.width = 6;
    m.height = 6;
    m.cells.resize(36);

    editor::MapEditSession ed;
    ed.load(m);

    // WARP placement + removal + undo
    ed.tool = editor::MapEditorTool::WARP;
    ed.warpTargetMapId = 4;
    ed.warpTargetX = 12;
    ed.warpTargetY = 8;
    assert(ed.apply(2, 3));
    assert(ed.draft().cellAt(2, 3)->isWarp);
    assert(ed.apply(2, 3, true));
    assert(!ed.draft().cellAt(2, 3)->isWarp);
    assert(ed.undo());
    assert(ed.draft().cellAt(2, 3)->isWarp);

    // NPC_SPAWN placement + removal
    ed.tool = editor::MapEditorTool::NPC_SPAWN;
    ed.npcSpawnId = 7;
    assert(ed.apply(1, 1));
    assert(ed.draft().extraFields["npcSpawns"].size() == 1);
    assert(ed.apply(1, 1, true));
    assert(ed.draft().extraFields["npcSpawns"].empty());

    // copyRect / pasteAt / clearActiveLayer / fillBorderBlocked
    ed.tool = editor::MapEditorTool::BRUSH;
    ed.selectTile(2, 3, 4);
    assert(ed.apply(1, 1));
    assert(ed.copyRect(1, 1, 1, 1));
    assert(ed.pasteAt(4, 4));
    assert(ed.draft().cellAt(4, 4)->layers[0].has_value());
    assert(ed.draft().cellAt(4, 4)->layers[0]->srcTileX == 3);
    assert(ed.clearActiveLayer());
    assert(!ed.draft().cellAt(4, 4)->layers[0].has_value());
    assert(ed.fillBorderBlocked());
    assert(ed.draft().cellAt(0, 0)->blocked);
    assert(!ed.draft().cellAt(2, 2)->blocked);

    // Layer visibility & solo
    ed.layer = world::MapLayer::MASK_1;
    ed.soloActiveLayer = true;
    assert(!ed.isLayerVisible(world::MapLayer::GROUND));
    assert(ed.isLayerVisible(world::MapLayer::MASK_1));
}

static void testEventTemplatesAndDuplicate() {
    editor::EventEditSession ev;
    ev.createNewEvent(1, 1, 2, 3);
    assert(ev.applyTemplate(editor::EventTemplateKind::SHOPKEEPER, 4));
    assert(ev.draft()["pages"][0]["commands"][0]["choices"][0]["commands"][0]["pkt"] == "open_shop");
    assert(ev.draft()["pages"][0]["commands"][0]["choices"][0]["commands"][0]["shopId"] == 4);
    assert(ev.applyTemplate(editor::EventTemplateKind::QUEST_GIVER, 9));
    assert(ev.draft()["pages"][0]["commands"].size() == 3);
    assert(ev.validate().empty());

    // Invalid jump_to_label + open_shop(0) should be flagged by validate()
    assert(ev.addCommand({}, {{"pkt", "jump_to_label"}, {"name", "missing_lbl"}}));
    assert(ev.addCommand({}, {{"pkt", "open_shop"}, {"shopId", 0}}));
    const auto issues = ev.validate();
    assert(issues.size() >= 2);

    assert(ev.undo());
    assert(ev.undo());
    assert(ev.undo());
    assert(ev.draft()["pages"][0]["commands"].size() == 1);
}

static void testAmbientTrackMetadata() {
    world::MapDefinition m;
    m.id = 42;
    m.name = "Lakeside";
    m.width = 4;
    m.height = 4;
    m.cells.resize(16);
    m.bgmTrackId = "spring";
    m.ambientTrackId = "creek";
    const auto j = world::serializeMapDefinition(m);
    assert(j.value("ambientTrackId", "") == "creek");
    const auto parsed = world::parseMapDefinition(j);
    assert(parsed.ambientTrackId == "creek");
    assert(parsed.bgmTrackId == "spring");
    assert(parsed.extraFields.find("ambientTrackId") == parsed.extraFields.end());
    // Default empty when absent (legacy map compatibility).
    nlohmann::json legacy = j;
    legacy.erase("ambientTrackId");
    assert(world::parseMapDefinition(legacy).ambientTrackId.empty());
}

void testMapRegionsMetadata() {
    const std::string raw = R"({
        "id": 1, "name": "Square", "width": 10, "height": 10, "tileSize": 32,
        "regions": [{"id": "market", "name": "Market", "x": 1, "y": 2, "width": 4, "height": 3, "tags": ["safe", "hub"], "bgmTrackId": "bazaar"}]
    })";
    auto map = world::parseMapDefinition(nlohmann::json::parse(raw));
    assert(map.regions.size() == 1);
    assert(map.regions[0].id == "market");
    assert(map.regions[0].width == 4 && map.regions[0].height == 3);
    assert(map.regions[0].bgmTrackId == "bazaar");
    assert(map.regions[0].tags.size() == 2);
    auto serialized = world::serializeMapDefinition(map);
    assert(serialized.contains("regions"));
    assert(serialized["regions"][0]["id"] == "market");
}

void testUiTelemetry() {
    morgana::ui::UiTelemetryRecorder rec;
    rec.beginFrame(1280, 720);
    rec.record({"btn_a", "button", 10, 10, 100, 40, true, false});
    rec.record({"btn_b", "button", 80, 20, 100, 40, true, true});
    rec.record({"off_r", "panel", 1250, 10, 60, 40, false, false});
    const auto report = rec.audit();
    assert(report.widgets.size() == 3);
    assert(report.offscreenIds.size() == 1 && report.offscreenIds[0] == "off_r");
    assert(report.overlaps.size() == 1 && report.overlaps[0].first == "btn_a" && report.overlaps[0].second == "btn_b");
    assert(report.textOverflows.size() == 1 && report.textOverflows[0] == "btn_b");
    const std::string json = rec.toJson();
    assert(json.find("\"off_r\"") != std::string::npos);
    assert(json.find("\"overlaps\"") != std::string::npos);
}

static void testAudioCuesAndEditorCommands() {
    const auto musPkt = protocol::decodeServerJson(R"({"pkt":"s_play_music","trackId":"boss_theme","fadeMs":800,"restoreDefault":false})");
    assert(std::holds_alternative<protocol::PlayMusicPacket>(musPkt));
    const auto& mp = std::get<protocol::PlayMusicPacket>(musPkt);
    assert(mp.trackId == "boss_theme" && mp.fadeMs == 800 && !mp.restoreDefault);

    const auto ambPkt = protocol::decodeServerJson(R"({"pkt":"s_play_ambient","trackId":"cyber_rain","fadeMs":1500,"restoreDefault":false})");
    assert(std::holds_alternative<protocol::PlayAmbientPacket>(ambPkt));
    const auto& ap = std::get<protocol::PlayAmbientPacket>(ambPkt);
    assert(ap.trackId == "cyber_rain" && ap.fadeMs == 1500 && !ap.restoreDefault);

    state::WorldState ws;
    ws.apply(musPkt, 100);
    assert(ws.pendingMusicCue.has_value() && ws.pendingMusicCue->trackId == "boss_theme" && ws.pendingMusicCue->fadeMs == 800);
    ws.apply(ambPkt, 100);
    assert(ws.pendingAmbientCue.has_value() && ws.pendingAmbientCue->trackId == "cyber_rain" && ws.pendingAmbientCue->fadeMs == 1500);

    auto musicCmd = editor::makeDefaultCommand("play_music");
    assert(musicCmd["pkt"] == "play_music" && musicCmd.contains("fadeMs"));
    assert(editor::describeCommand(musicCmd).find("town_theme") != std::string::npos);

    auto ambCmd = editor::makeDefaultCommand("play_ambient");
    assert(ambCmd["pkt"] == "play_ambient");
    assert(editor::describeCommand(ambCmd).find("birdsong") != std::string::npos);
}

static void testTallGrass() {
    const nlohmann::json mapJson = {
        {"id", 9},
        {"name", "Meadow"},
        {"width", 3},
        {"height", 2},
        {"tileSize", 32},
        {"cells", nlohmann::json::array({
            {
                {"attribute", {
                    {"_type", "tall_grass"},
                    {"colorHex", "#2E7D32"},
                    {"tipColorHex", "#81C784"},
                    {"swayStrength", 1.5f},
                    {"rustleSoundId", "reeds_swish"}
                }}
            },
            {
                {"attribute", {{"_type", "light_source"}, {"radiusPixels", 96.0f}, {"colorHex", "#FFCC77"}}},
                {"extraAttributes", nlohmann::json::array({
                    {{"_type", "tall_grass"}, {"swayStrength", 9.0f}}
                })}
            },
            nlohmann::json::object(),
            nlohmann::json::object(),
            nlohmann::json::object(),
            nlohmann::json::object()
        })}
    };
    const auto parsed = world::parseMapDefinition(mapJson);
    const auto* c0 = parsed.cellAt(0, 0);
    assert(c0 && c0->isTallGrass && !c0->blocked);
    assert(c0->tallGrassColorHex == "#2E7D32");
    assert(c0->tallGrassTipColorHex == "#81C784");
    assert(std::abs(c0->tallGrassSway - 1.5f) < 0.001f);
    assert(c0->tallGrassSoundId == "reeds_swish");

    const auto* c1 = parsed.cellAt(1, 0);
    assert(c1 && c1->isTallGrass);
    assert(c1->tallGrassColorHex == "#3E8E41");
    assert(c1->tallGrassTipColorHex == "#74C365");
    assert(std::abs(c1->tallGrassSway - 2.0f) < 0.001f); // clamped

    // Helper functions keep sibling attributes intact.
    world::MapCell cell = *c1;
    assert(cell.attributes.size() == 2);
    world::setCellTallGrassAttribute(cell, "#C29B38", "#F0D570", 0.8f, "wheat_rustle");
    assert(cell.isTallGrass && cell.tallGrassColorHex == "#C29B38" && cell.tallGrassSoundId == "wheat_rustle");
    assert(cell.attributes.size() == 2);
    assert(world::removeCellTallGrassAttribute(cell));
    assert(!cell.isTallGrass && cell.attributes.size() == 1);
    assert(cell.attributes[0].value("_type", "") == "light_source");
    assert(!world::removeCellTallGrassAttribute(cell));

    // F1 MapEditSession TALL_GRASS brush + undo/redo.
    editor::MapEditSession session;
    session.load(parsed);
    session.tool = editor::MapEditorTool::TALL_GRASS;
    session.tallGrassColorHex = "#44AA55";
    session.tallGrassTipColorHex = "#99EE88";
    session.tallGrassSway = 1.25f;
    session.tallGrassSoundId = "grass_rustle";
    assert(session.apply(2, 1, false));
    const auto* painted = session.draft().cellAt(2, 1);
    assert(painted && painted->isTallGrass && painted->tallGrassColorHex == "#44AA55");
    assert(std::abs(painted->tallGrassSway - 1.25f) < 0.001f);
    assert(session.apply(2, 1, true));
    assert(!session.draft().cellAt(2, 1)->isTallGrass);
    assert(session.undo());
    assert(session.draft().cellAt(2, 1)->isTallGrass);
    assert(session.undo());
    assert(!session.draft().cellAt(2, 1)->isTallGrass);
    assert(session.redo());
    assert(session.draft().cellAt(2, 1)->isTallGrass);
}

static void testShallowWater() {
    const nlohmann::json mapJson = {
        {"id", 10},
        {"name", "Brook"},
        {"width", 3},
        {"height", 2},
        {"tileSize", 32},
        {"cells", nlohmann::json::array({
            {
                {"attribute", {
                    {"_type", "shallow_water"},
                    {"colorHex", "#2B7A9E"},
                    {"foamColorHex", "#D2F4FF"},
                    {"rippleStrength", 1.4f},
                    {"splashSoundId", "stream_splash"}
                }}
            },
            {
                {"attribute", {{"_type", "light_source"}, {"radiusPixels", 96.0f}, {"colorHex", "#FFCC77"}}},
                {"extraAttributes", nlohmann::json::array({
                    {{"_type", "shallow_water"}, {"rippleStrength", 8.0f}}
                })}
            },
            nlohmann::json::object(),
            nlohmann::json::object(),
            nlohmann::json::object(),
            nlohmann::json::object()
        })}
    };
    const auto parsed = world::parseMapDefinition(mapJson);
    const auto* c0 = parsed.cellAt(0, 0);
    assert(c0 && c0->isShallowWater && !c0->blocked);
    assert(c0->shallowWaterColorHex == "#2B7A9E");
    assert(c0->shallowWaterFoamColorHex == "#D2F4FF");
    assert(std::abs(c0->shallowWaterRipple - 1.4f) < 0.001f);
    assert(c0->shallowWaterSoundId == "stream_splash");

    const auto* c1 = parsed.cellAt(1, 0);
    assert(c1 && c1->isShallowWater);
    assert(c1->shallowWaterColorHex == "#3A8EC2");
    assert(c1->shallowWaterFoamColorHex == "#BCE8FF");
    assert(std::abs(c1->shallowWaterRipple - 2.0f) < 0.001f); // clamped

    // Helper functions keep sibling attributes intact.
    world::MapCell cell = *c1;
    assert(cell.attributes.size() == 2);
    world::setCellShallowWaterAttribute(cell, "#246C99", "#A8E2FF", 0.9f, "puddle_plop");
    assert(cell.isShallowWater && cell.shallowWaterColorHex == "#246C99" && cell.shallowWaterSoundId == "puddle_plop");
    assert(cell.attributes.size() == 2);
    assert(world::removeCellShallowWaterAttribute(cell));
    assert(!cell.isShallowWater && cell.attributes.size() == 1);
    assert(cell.attributes[0].value("_type", "") == "light_source");
    assert(!world::removeCellShallowWaterAttribute(cell));

    // F1 MapEditSession SHALLOW_WATER brush + undo/redo.
    editor::MapEditSession session;
    session.load(parsed);
    session.tool = editor::MapEditorTool::SHALLOW_WATER;
    session.shallowWaterColorHex = "#3399CC";
    session.shallowWaterFoamColorHex = "#EEFAFF";
    session.shallowWaterRipple = 1.3f;
    session.shallowWaterSoundId = "water_splash";
    assert(session.apply(2, 1, false));
    const auto* painted = session.draft().cellAt(2, 1);
    assert(painted && painted->isShallowWater && painted->shallowWaterColorHex == "#3399CC");
    assert(std::abs(painted->shallowWaterRipple - 1.3f) < 0.001f);
    assert(session.apply(2, 1, true));
    assert(!session.draft().cellAt(2, 1)->isShallowWater);
    assert(session.undo());
    assert(session.draft().cellAt(2, 1)->isShallowWater);
    assert(session.undo());
    assert(!session.draft().cellAt(2, 1)->isShallowWater);
    assert(session.redo());
    assert(session.draft().cellAt(2, 1)->isShallowWater);
}

int main() {
    testLocalization();
    testWorldZoom();
    testTouchControlsLayout();
    testHudLabelsPartyAndLoot();
    testServerContent();
    testAssetSync();
    testProtocolPackets();
    testPaperdollComposer();
    testSkillButtonLabel();
    testSpriteProfileDefaults();
    testCustomHud();
    testHudMenuButtons();
    testPluginWindowLayout();
    testGateWindowText();
    testTiltProjection();
    testStandingProps();
    testZLayering();
    testAtmosphere();
    testWorldFx();
    testGrade();
    testNameLabelFade();
    testGlowingTiles();
    testTrevenaDataLoad();
    testWorldStateAndGameplayPackets();
    testCombatJuiceFeedback();
    testWorldObjectFarmParticles();
    testGamepadProfile();
    testClientSettingsRoundTrip();
    testMapLightsParsing();
    testItemStatParsing();
    testClientLogRotation();
    testMapEditSession();
    testMapEditorNewTools();
    testEventTemplatesAndDuplicate();
    testEventEditSession();
    testContentFormSession();
    testSeamMotionAndAudioFeedback();
    testClientWatchdog();
    testMapSavePreservesAttributesAndMetadata();
    testWorldObjectSprites();
    testMultiGameNeutrality();
    testMirroredAdminAndUtilityPackets();
    testGamepadMapping();
    testAmbientTrackMetadata();
    testUiTelemetry();
    testMapRegionsMetadata();
    testAudioCuesAndEditorCommands();
    testTallGrass();
    testShallowWater();
    std::cout << "All morgana_core_tests passed.\n";
    return 0;
}
