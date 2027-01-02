#include "core_tests_decls.hpp"
#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"

#include <stdexcept>

void testWorldZoom() {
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
    assert(core::WorldZoom::nextSetting(3) == core::WorldZoom::FIT);
    assert(core::WorldZoom::nextSetting(1) == core::WorldZoom::ONE_AND_HALF);
    assert(core::WorldZoom::nextSetting(core::WorldZoom::THREE_QUARTERS) == 0);
    int cycled = 0;
    for (int i = 0; i < 9; ++i) cycled = core::WorldZoom::nextSetting(cycled);
    assert(cycled == 0);
    assert(core::WorldZoom::step(1, 1) == core::WorldZoom::ONE_AND_HALF);
    assert(core::WorldZoom::step(3, 1) == 3);
    assert(core::WorldZoom::step(1, -1) == core::WorldZoom::THREE_QUARTERS);
    assert(core::WorldZoom::step(core::WorldZoom::THREE_QUARTERS, -1) == core::WorldZoom::HALF);
    assert(core::WorldZoom::normalize(core::WorldZoom::ONE_AND_HALF) == core::WorldZoom::ONE_AND_HALF);
    assert(core::WorldZoom::normalize(99) == 0);
    assert(core::WorldZoom::label(core::WorldZoom::ONE_AND_HALF) == "1.5x");
    assert(core::WorldZoom::resolveScale(core::WorldZoom::ONE_AND_HALF, 1280, 720, 1.0f, 64, 48, 32) == 1.5f);
    assert(core::WorldZoom::resolveScale(core::WorldZoom::THREE_QUARTERS, 1280, 720, 1.0f, 64, 48, 32) == 0.75f);
    assert(core::WorldZoom::step(core::WorldZoom::HALF, -1) == core::WorldZoom::FIT);
    assert(core::WorldZoom::step(core::WorldZoom::FIT, -1) == core::WorldZoom::FIT);
    assert(core::WorldZoom::label(0) == "Auto");
    assert(core::WorldZoom::label(3) == "3x");
    assert(core::WorldZoom::label(core::WorldZoom::HALF) == "0.5x");
    assert(core::WorldZoom::label(core::WorldZoom::FIT) == "Fit");
    assert(core::WorldZoom::resolveScale(core::WorldZoom::HALF, 1280, 720, 1.0f, 64, 48, 32) == 0.5f);
    assert(core::WorldZoom::resolveScale(core::WorldZoom::FIT, 1280, 720, 1.0f, 64, 48, 32) < 0.5f);
}

void testProtocolPackets() {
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
        // Shared engine-protocol wire library: version parity, JsonCbor::transcode, and nesting-depth guard.
        assert(protocol::PROTOCOL_VERSION == protocol::kProtocolVersion);
        const auto transcoded = protocol::JsonCbor::transcode(R"({"pkt":"s_pong","clientTimestampMs":12345,"serverTick":99})");
        const std::string transcodedFrame(transcoded.begin(), transcoded.end());
        assert(protocol::isCborPayload(transcodedFrame));
        const auto txPong = protocol::decodeServerJson(transcodedFrame);
        assert(std::holds_alternative<protocol::PongPacket>(txPong));
        assert(std::get<protocol::PongPacket>(txPong).serverTick == 99);
        std::string nestedBomb;
        nestedBomb.push_back(static_cast<char>(0xBF));
        nestedBomb.append(500, static_cast<char>(0x9F));
        nestedBomb.append(501, static_cast<char>(0xFF));
        bool caughtBomb = false;
        try {
            (void)protocol::parseServerPayload(nestedBomb);
        } catch (const std::invalid_argument&) {
            caughtBomb = true;
        }
        assert(caughtBomb);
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

void testPaperdollComposer() {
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

void testSkillButtonLabel() {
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

void testSpriteProfileDefaults() {
    // The server leaves out fields at their default: a 32 px game's sprites block arrives without cellWidth.
    const auto p = world::parseSpriteProfile(nlohmann::json::parse(R"({"cellHeight":48,"paperdollingV2":true})"));
    assert(p.cellWidth == 32);
    assert(p.cellHeight == 48);
    assert(p.paperdollingV2);
    const auto big = world::parseSpriteProfile(nlohmann::json::parse(R"({"cellWidth":64,"cellHeight":64})"));
    assert(big.cellWidth == 64 && big.cellHeight == 64);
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
    testSettingsLayout();
    testItemAndSkillText();
    testHudMenuButtons();
    testPluginWindowLayout();
    testTiltProjection();
    testStandingProps();
    testZLayering();
    testAtmosphere();
    testWorldFx();
    testGrade();
    testNameLabelFade();
    testGlowingTiles();
    testBlankGameDataLoad();
    testWorldStateAndGameplayPackets();
    testCombatJuiceFeedback();
    testWorldObjectFarmParticles();
    testGamepadProfile();
    testClientSettingsRoundTrip();
    testUiRules();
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
    testTileStandees();
    testCozyInk();
    testMultiGameNeutrality();
    testMirroredAdminAndUtilityPackets();
    testGamepadMapping();
    testAmbientTrackMetadata();
    testUiTelemetry();
    testMapRegionsMetadata();
    testAudioCuesAndEditorCommands();
    testTallGrass();
    testShallowWater();
    testPhase3EditorTools();
    testWave1EditorImprovements();
    testWave2TilesetAndRegistry();
    testWave3NoCodeCommandsAndWizard();
    testLocalWorldCatalog();
    testMultiTileAndEightDir();
    testTickRateSupport();
    testKinematicPhysics();
    testLightingAndShadows();
    testBulletPatterns();
    testWallRoofsJoinOverFaces();
    testStandeeTurns();
    testChatLiftedOverPanels();
    testRightPanelsKeepClear();
    testOfflineWorldHost();
    std::cout << "All morgana_core_tests passed.\n";
    return 0;
}
