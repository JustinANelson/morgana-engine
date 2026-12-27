#include "core_tests_decls.hpp"

void testWorldObjectFarmParticles() {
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

void testGamepadProfile() {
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

void testClientSettingsRoundTrip() {
    core::ClientSettings s;
    s.bgmVolume = 0.72f;
    s.sfxVolume = 0.18f;
    s.muted = true;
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
    const auto clamped = core::parseClientSettings(R"({"bgmVolume": 2.5, "sfxVolume": -1.0, "uiScale": 3.0, "games": {"g": {"zoom": 99, "cameraTilt": 7, "autoPotionThresholdPercent": 80}}})");
    assert(clamped.bgmVolume == 1.0f && clamped.sfxVolume == 0.0f && clamped.uiScale == 1.5f);
    // 99 is no zoom step, so the game goes back to Auto; the steps between the whole ones are kept.
    assert(core::parseClientSettings(R"({"games": {"g": {"zoom": 150}}})").games.at("g").zoom == 150);
    assert(clamped.games.at("g").zoom == 0 && clamped.games.at("g").cameraTilt == 2 && clamped.games.at("g").autoPotionThresholdPercent == 50);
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

void testMapLightsParsing() {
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

    // Wire tiles on tileset 1 omit "tilesetId" (defaulting to 1 in TilePlacement); explicit 0 still yields empty.
    const auto omittedTs = world::parseMapDefinition(nlohmann::json::parse(R"({
        "id": 97, "name": "WireTiles", "width": 3, "height": 1, "tileSize": 32,
        "palette": [
            {"layers": {"GROUND": {}}},
            {"layers": {"GROUND": {"srcTileX": 3}}},
            {"layers": {"GROUND": {"tilesetId": 0, "srcTileX": 1}}}
        ],
        "runs": [1, 0, 1, 1, 1, 2]
    })"));
    assert(omittedTs.cells[0].layers[0].has_value() && omittedTs.cells[0].layers[0]->tilesetId == 1 && omittedTs.cells[0].layers[0]->srcTileX == 0);
    assert(omittedTs.cells[1].layers[0].has_value() && omittedTs.cells[1].layers[0]->tilesetId == 1 && omittedTs.cells[1].layers[0]->srcTileX == 3);
    assert(!omittedTs.cells[2].layers[0].has_value());
}

void testItemStatParsing() {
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

void testClientLogRotation() {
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

void testSeamMotionAndAudioFeedback() {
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

void testClientWatchdog() {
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

void testWorldObjectSprites() {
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
        "ui": {"skin": "cozy", "camera": "tilted", "cameraYawDeg": 30, "cameraLock": true, "cameraPerspective": 15, "backdropHex": "#7FC257"}
    })"));
    assert(cozyMeta.uiSkin == "cozy");
    assert(cozyMeta.defaultCameraTilt == 1);
    assert(std::abs(cozyMeta.defaultCameraYawRad - (30.0f * 0.017453292519943295f)) < 0.001f);
    assert(cozyMeta.cameraLock);
    assert(std::abs(cozyMeta.cameraPerspective - 0.15f) < 0.001f && cozyMeta.backdropHex == "#7FC257");
    const auto plainMeta = world::parseGameMetadata(nlohmann::json::parse(R"({"name": "Plain", "ui": {"camera": "steep"}})"));
    assert(plainMeta.cameraPerspective == 1.0f && plainMeta.backdropHex.empty());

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

void testMultiGameNeutrality() {
    // 1. Terminal Action Demo-style game definition: terminal skin, action combat, no clock/farming, unit_frame touch gauges.
    const auto fragmentMeta = world::parseGameMetadata(nlohmann::json::parse(R"({
        "id": "terminal_action_demo",
        "name": "Terminal Action Demo",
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

    // 2. Cozy Farming Demo-style game definition: classic skin, realtime combat, day/night clock, farming, hidden status, almanac + seeds HUD.
    const auto farmsMeta = world::parseGameMetadata(nlohmann::json::parse(R"({
        "id": "cozy_farming_demo",
        "name": "Cozy Farming Demo",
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

void testMirroredAdminAndUtilityPackets() {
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

void testGamepadMapping() {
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

void testAmbientTrackMetadata() {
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

void testAudioCuesAndEditorCommands() {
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

void testTileStandees() {
    world::TileStandees none;
    const world::TileRef tree{7, 4, 2};
    assert(none.empty() && none.find(tree) == nullptr);

    std::unordered_map<int, nlohmann::json> docs;
    docs[7] = nlohmann::json::parse(R"({"id": 7, "tiles": [
        {"x": 4, "y": 2, "width": 3, "height": 5, "standeeBasePx": 12},
        {"x": 0, "y": 0, "standeeBasePx": 0},
        {"x": 1, "y": 0, "blocks": true},
        {"standeeBasePx": 3, "x": 9}
    ]})");
    docs[8] = nlohmann::json::parse(R"({"id": 8})");
    world::TileStandees s;
    s.load(docs);
    const auto* t = s.find(tree);
    assert(t && t->widthTiles == 3 && t->heightTiles == 5 && t->basePx == 12);
    assert(s.find(world::TileRef{7, 5, 2}) == nullptr); // only the picture's top-left tile stands for it
    assert(s.find(world::TileRef{7, 1, 0}) == nullptr && s.find(world::TileRef{8, 4, 2}) == nullptr);
    assert(s.find(world::TileRef{7, 0, 0})->basePx == 0);
    assert(s.find(world::TileRef{7, 9, 0})->basePx == 3); // the server leaves out fields at their default (y 0, 1 x 1)
    assert(s.version() == 1);

    // The standing-tile rules never see a standee: its blocked cell is not a footprint and not wall.
    world::MapDefinition m;
    m.width = 3; m.height = 1; m.tileSize = 32;
    m.cells.resize(3);
    for (auto& c : m.cells) c.layers[static_cast<int>(world::MapLayer::GROUND)] = world::TileRef{1, 0, 0};
    m.cells[0].layers[static_cast<int>(world::MapLayer::MASK_2)] = tree;
    m.cells[0].blocked = true;
    m.cells[2].layers[static_cast<int>(world::MapLayer::MASK_1)] = world::TileRef{1, 3, 3};
    m.cells[2].blocked = true;
    const auto rest = s.withoutStandees(m);
    const auto sp = render::StandingProps::compute(rest);
    assert(!rest.cells[0].blocked && sp.flagsAt(0, 0) == 0);
    assert(rest.cells[0].layers[static_cast<int>(world::MapLayer::GROUND)].has_value());
    assert(sp.flagsAt(2, 0) & render::StandingProps::kMaskStands);
}

void testCozyInk() {
    namespace card = render::ui;
    card::beginSurfaces();
    card::noteSurface(0, 0, 100, 100, true);
    card::noteSurface(10, 10, 20, 20, false); // a coloured button on the card: the newest surface counts
    assert(card::onLightSurface(50, 50) && !card::onLightSurface(15, 15) && !card::onLightSurface(200, 5));
    std::uint8_t r = 240, g = 244, b = 255;
    card::inkFor(r, g, b);
    assert(r < 100 && r > b); // white words become brown ink
}
