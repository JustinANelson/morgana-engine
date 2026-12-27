#include "core_tests_decls.hpp"

#include <fstream>

void testBlankGameDataLoad() {
    std::string blankGame;
    for (const char* candidate : {"games/blank", "../games/blank", "../../games/blank"}) {
        if (std::filesystem::exists(std::string(candidate) + "/game.json")) {
            blankGame = candidate;
            break;
        }
    }
    assert(!blankGame.empty());
    const auto game = world::loadGameMetadata(blankGame + "/game.json");
    assert(game.name == "Blank Game");

    const auto map1 = world::loadMapDefinition(blankGame + "/data/maps/map_001.json");
    assert(map1.id == 1);
    assert(map1.width == 20 && map1.height == 20);
    assert(map1.tileSize == 32);
    assert(!map1.bgmTrackId.empty());

    int groundTiles = 0;
    for (const auto& cell : map1.cells) {
        if (cell.layers[static_cast<int>(world::MapLayer::GROUND)].has_value()) ++groundTiles;
    }
    assert(groundTiles > 0);

    const auto items = world::loadContentCatalog(blankGame).items;
    assert(items.contains(1));
    assert(items.at(1).iconId > 0);
    assert(!items.at(1).name.empty());
}

void testWorldStateAndGameplayPackets() {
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
        "dialogueText": "Welcome to the town.",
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

    {
        const auto d = std::filesystem::temp_directory_path() / "morgana_cat_t1";
        std::filesystem::remove_all(d);
        for (auto* p : {"data/shops", "data/quests", "data/recipes", "data/resources", "data/maps", "data/items", "data/animations", "data/npcs", "data/action_skills", "data/weapon_sets"})
            std::filesystem::create_directories(d / p);
        std::ofstream(d / "data/shops/shop_001.json") << R"({"id":1,"name":"Town Apothecary","entries":[{"itemId":1,"buyPrice":10}]})";
        std::ofstream(d / "data/quests/quest_001.json") << R"({"id":1,"name":"First Hunt","objectives":[{"type":"KILL_NPC","targetId":1,"requiredCount":2},{"type":"COLLECT_ITEM","targetId":1,"requiredCount":1}]})";
        std::ofstream(d / "data/recipes/recipe_001.json") << R"({"id":1,"name":"Iron Blade","stationType":"ANVIL","resultItemId":1,"resultAmount":1,"ingredients":[{"itemId":1,"amount":1}]})";
        const auto c = world::loadContentCatalog(d.string());
        assert(c.shops.contains(1) && c.shops.at(1).name == "Town Apothecary" && !c.shops.at(1).entries.empty());
        assert(c.quests.contains(1) && c.quests.at(1).name == "First Hunt" && c.quests.at(1).objectives.size() == 2);
        assert(c.recipes.contains(1) && c.recipes.at(1).stationType == "ANVIL" && !c.recipes.at(1).ingredients.empty());
        std::filesystem::remove_all(d);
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

    {
        const auto d = std::filesystem::temp_directory_path() / "morgana_cat_t2";
        std::filesystem::remove_all(d); std::filesystem::create_directories(d / "data/resources");
        std::ofstream(d / "data/resources/resource_001.json") << R"({"id":1,"name":"Softwood Tree","category":"TREE","maxHealth":3,"rewardItemId":1})";
        const auto r = world::loadContentCatalog(d.string()).resources;
        assert(r.contains(1) && r.at(1).name == "Softwood Tree");
        std::filesystem::remove_all(d);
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

    {
        const auto d = std::filesystem::temp_directory_path() / "morgana_cat_t3";
        std::filesystem::remove_all(d);
        for (auto* p : {"data/maps", "data/items", "data/animations"}) std::filesystem::create_directories(d / p);
        std::ofstream(d / "game.json") << R"({"id":"test_game","name":"Test Game","attributes":[{"id":"str","name":"Strength"}],"vitals":[{"id":"hp","name":"HP"}],"equipmentSlots":[{"id":"WEAPON","name":"Weapon"}]})";
        std::ofstream(d / "data/maps/map_001.json") << R"({"id":1,"name":"Town","width":4,"height":4,"tileSize":32})";
        std::ofstream(d / "data/items/item_001.json") << R"({"id":1,"name":"Gold Coin","type":"CURRENCY","iconId":1})";
        std::ofstream(d / "data/animations/anim_001.json") << R"({"id":1,"name":"Slash","frameCount":4,"frameDurationMs":80})";
        const auto gm = world::loadGameMetadata((d / "game.json").string());
        assert(!gm.attributes.empty() && !gm.vitals.empty() && !gm.equipmentSlots.empty() && world::findFirstMapId(d.string()) == 1);
        const auto c = world::loadContentCatalog(d.string());
        assert(world::resolveCurrencyItem(c.items).first == 1 && c.animations.contains(1) && c.animations.at(1).frameCount == 4);
        std::filesystem::remove_all(d);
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
        "overview": [{"mapId": 27, "name": "Starter Town", "gridX": 0, "gridY": 0, "minLevel": 1, "maxLevel": 5}]
    })"), 1520);
    assert(ws.exploredMapIds.contains(27) && ws.worldMapOverview.size() == 1);

    // Phase 12: action combat skills, skill cooldowns, seamless neighbor maps
    const auto actJson = protocol::encodeClientJson(protocol::CustomActionPacket{"input", {{"token", "RMB"}}});
    assert(actJson.find("\"c_action\"") != std::string::npos && actJson.find("\"RMB\"") != std::string::npos);

    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_skill_cooldown", "skillId": 8, "durationTicks": 60})"), 2000);
    assert(ws.skillCooldownUntilMs.at(8) == 5000);
    ws.tickRateHz = 30; // cooldowns are counted in the game's own ticks
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_skill_cooldown", "skillId": 8, "durationTicks": 60})"), 2000);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_spell_cooldown", "spellId": 9, "durationTicks": 90})"), 2000);
    assert(ws.skillCooldownUntilMs.at(8) == 4000 && ws.spellCooldownUntilMs.at(9) == 5000);
    ws.tickRateHz = 20;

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

    {
        const auto d = std::filesystem::temp_directory_path() / "morgana_cat_t4";
        std::filesystem::remove_all(d);
        for (auto* p : {"data/action_skills", "data/weapon_sets"}) std::filesystem::create_directories(d / p);
        std::ofstream(d / "game.json") << R"({"id":"action_test","name":"Action Test","combat":{"module":"action"}})";
        std::ofstream(d / "data/action_skills/action_skill_001.json") << R"({"id":1,"name":"Slash","iconId":3,"startupTicks":2,"activeTicks":3,"recoveryTicks":4})";
        std::ofstream(d / "data/weapon_sets/weapon_set_001.json") << R"({"id":1,"name":"Sword","entries":[{"input":"LMB","skillId":1}]})";
        assert(world::loadGameMetadata((d / "game.json").string()).actionCombat);
        const auto c = world::loadContentCatalog(d.string());
        assert(c.actionSkills.contains(1) && c.actionSkills.at(1).iconId == 3 && c.weaponSets.contains(1) && !c.weaponSets.at(1).entries.empty());
        std::filesystem::remove_all(d);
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
    ws.apply(protocol::decodeServerJson(R"({
        "pkt": "s_plugin_window",
        "window": {
            "id": "demo:rich", "title": "Rich", "layout": "wide", "closable": false, "cardColumns": 3,
            "tabs": [{"id": "t1", "label": "One", "active": true}],
            "bars": [{"label": "HP", "value": 4, "max": 10, "color": "#ef4444", "text": "4/10"}],
            "cards": [{"id": "c1", "title": "Alpha", "subtitle": "Sub", "badge": "S", "badgeColor": "#facc15", "iconId": 5, "spriteId": 2, "barValue": 3, "barMax": 5, "barColor": "#22c55e", "color": "#38bdf8", "action": "pick:c1", "selected": true, "enabled": true}],
            "buttons": [{"id": "go", "label": "Go", "enabled": true, "color": "#22c55e", "iconId": 9}]
        }
    })"), 2312);
    assert(ws.activePluginWindow->layout == "wide" && !ws.activePluginWindow->closable && ws.activePluginWindow->cardColumns == 3);
    assert(ws.activePluginWindow->tabs.size() == 1 && ws.activePluginWindow->bars.size() == 1 && ws.activePluginWindow->cards.size() == 1);
    assert(ws.activePluginWindow->cards[0].action == "pick:c1" && ws.activePluginWindow->buttons[0].iconId == 9);
    ws.apply(protocol::decodeServerJson(R"({"pkt": "s_plugin_window_close", "windowId": "demo:rich"})"), 2315);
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

    {
        const auto d = std::filesystem::temp_directory_path() / "morgana_cat_t5";
        std::filesystem::remove_all(d); std::filesystem::create_directories(d / "data/npcs");
        std::ofstream(d / "data/npcs/npc_001.json") << R"({"id":1,"name":"Town Guide","spriteId":2,"behavior":"PASSIVE"})";
        const auto n = world::loadContentCatalog(d.string()).npcs;
        assert(n.contains(1) && n.at(1).name == "Town Guide" && n.at(1).spriteId == 2);
        std::filesystem::remove_all(d);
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

void testServerContent() {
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
