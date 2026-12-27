#include "core_tests_decls.hpp"
#include "editor/ContentSubEditors.hpp"
#include "editor/MapPropertiesUi.hpp"
#include "editor/TilesetRules.hpp"

void testMapEditSession() {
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

void testMapSavePreservesAttributesAndMetadata() {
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

void testEventEditSession() {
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

void testContentFormSession() {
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

    // 3. Class & Action Skill payload keys & authoritative file prefixes match Kotlin
    cs.createNew(editor::ContentKind::CLASS, 4);
    assert(cs.buildSavePacket()["pkt"] == "c_admin_save_class");
    assert(cs.buildSavePacket().contains("classDefinition"));
    assert(cs.formatDiskPath("/game") == "/game/data/classes/class_004.json");

    cs.createNew(editor::ContentKind::ANIMATION, 3);
    assert(cs.formatDiskPath("/game") == "/game/data/animations/anim_003.json");

    cs.createNew(editor::ContentKind::ACTION_SKILL, 8);
    assert(cs.buildSavePacket()["pkt"] == "c_admin_save_action_skill");
    assert(cs.buildSavePacket().contains("skill"));
    assert(cs.formatDiskPath("/game") == "/game/data/action_skills/action_skill_008.json");
    assert(cs.draft().contains("startupTicks") && cs.draft().contains("activeTicks") && cs.draft().contains("recoveryTicks"));

    // 3b. Default enum values match authoritative Kotlin enums
    cs.createNew(editor::ContentKind::NPC, 1);
    assert(cs.draft().value("behavior", "") == "PASSIVE");
    cs.createNew(editor::ContentKind::SPELL, 1);
    assert(cs.draft().value("targetType", "") == "SINGLE_TARGET");
    assert(cs.draft().contains("castTimeTicks") && cs.draft().contains("basePower") && cs.draft().contains("costs"));
    cs.createNew(editor::ContentKind::RESOURCE, 1);
    assert(cs.draft().value("category", "") == "TREE");
    assert(cs.draft().value("requiredTool", "") == "HATCHET");
    assert(cs.draft().contains("intactSpriteId") && cs.draft().contains("depletedSpriteId") && cs.draft().contains("minYield"));

    // 4. Game Rules singleton
    cs.createNew(editor::ContentKind::GAME_RULES, 0);
    assert(cs.setField("tileArtSize", 16));
    const auto gamePkt = cs.buildSavePacket();
    assert(gamePkt["pkt"] == "c_admin_save_game");
    assert(gamePkt["game"]["tileArtSize"] == 16);
    assert(cs.formatDiskPath("/game") == "/game/game.json");

    // 5. Modules toggles cover authoritative OptionalModule keys
    const auto& modKeys = editor::builtinModuleKeys();
    assert(modKeys.size() == 49);
    bool sawSubTile = false, sawFarming = false, sawKinematic = false;
    for (const char* k : modKeys) {
        if (std::string(k) == "subTileMovement") sawSubTile = true;
        if (std::string(k) == "farming") sawFarming = true;
        if (std::string(k) == "kinematicPhysics") sawKinematic = true;
    }
    assert(sawSubTile && sawFarming && sawKinematic);

    cs.loadModules({"arena", "housing"});
    assert(!cs.isDirty());
    assert(cs.isModuleDisabled("arena") && !cs.isModuleDisabled("guilds"));
    assert(cs.setModuleDisabled("guilds", true));
    assert(cs.setModuleDisabled("arena", false));
    const auto modPkt = cs.buildSavePacket();
    assert(modPkt["pkt"] == "c_admin_set_modules");
    assert(modPkt["disabled"].size() == 2);
    assert(cs.revert() && !cs.isDirty() && cs.isModuleDisabled("arena") && !cs.isModuleDisabled("guilds"));

    // 6. Dynamic attribute/vital maps preserve custom keys and undo cleanly
    cs.load(editor::ContentKind::ITEM, {
        {"id", 10}, {"name", "Ancient Ring"}, {"type", "RING"},
        {"attributeBonuses", {{"str", 2}, {"custom_luck", 5}}}
    });
    cs.pushUndoSnapshot();
    cs.draftMut()["attributeBonuses"]["vit"] = 3;
    assert(cs.draft()["attributeBonuses"]["custom_luck"] == 5);
    assert(cs.draft()["attributeBonuses"]["vit"] == 3);
    assert(cs.undo());
    assert(!cs.draft()["attributeBonuses"].contains("vit"));
    assert(cs.draft()["attributeBonuses"]["custom_luck"] == 5);
}

void testMapEditorNewTools() {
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

void testEventTemplatesAndDuplicate() {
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

void testTallGrass() {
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

void testShallowWater() {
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

void testPhase3EditorTools() {
    world::MapDefinition m;
    m.id = 5;
    m.width = 6;
    m.height = 6;
    m.cells.resize(36);
    m.extraFields = {{"npcSpawns", nlohmann::json::array({{{"npcId", 1}, {"x", 5}, {"y", 5}}})}};

    editor::MapEditSession ed;
    ed.load(m);
    ed.tool = editor::MapEditorTool::BLOCK_ATTR;
    assert(ed.apply(2, 2));
    ed.tool = editor::MapEditorTool::ATTRIBUTE;
    ed.attrKind = "heal_trap";
    ed.attrVitalType = "hp";
    ed.attrAmount = -15;
    ed.stackAttribute = true;
    assert(ed.apply(2, 2));
    assert(ed.draft().cellAt(2, 2)->attributes.size() == 2);

    // Non-stacking replaces existing attributes on the tile
    ed.attrKind = "npc_avoid";
    ed.stackAttribute = false;
    assert(ed.apply(2, 2));
    assert(ed.draft().cellAt(2, 2)->attributes.size() == 1);
    assert(ed.draft().cellAt(2, 2)->attributes[0]["_type"] == "npc_avoid");

    // Resize preserves top-left cells and drops out-of-bounds spawns
    assert(ed.resize(4, 4));
    assert(ed.draft().width == 4 && ed.draft().height == 4);
    assert(ed.draft().cellAt(2, 2)->attributes[0]["_type"] == "npc_avoid");
    assert(ed.draft().extraFields["npcSpawns"].empty());
    assert(ed.undo());
    assert(ed.draft().width == 6 && ed.draft().extraFields["npcSpawns"].size() == 1);

    // Catalog-aware EventEditSession::validate()
    world::ContentCatalog cat;
    cat.items[1] = world::ItemSummary{1, "Potion", "CONSUMABLE", 1, 10};
    editor::EventEditSession ev;
    ev.createNewEvent(1, 1, 0, 0);
    ev.addCommand({}, {{"pkt", "give_item"}, {"itemId", 999}, {"amount", 1}});
    const auto issues = ev.validate(&cat);
    bool foundUnknown = false;
    for (const auto& s : issues) if (s.find("unknown itemId 999") != std::string::npos) foundUnknown = true;
    assert(foundUnknown);
}

void testWave1EditorImprovements() {
    // Weather enum matches maps.schema.json (no legacy "STORM")
    assert(editor::kMapWeatherTypes.size() == 5);
    bool hasStorm = false;
    bool hasFog = false;
    bool hasAsh = false;
    for (const char* w : editor::kMapWeatherTypes) {
        std::string ws(w);
        if (ws == "STORM") hasStorm = true;
        if (ws == "FOG") hasFog = true;
        if (ws == "ASH") hasAsh = true;
    }
    assert(!hasStorm && hasFog && hasAsh);

    // ModuleCatalog covers every builtinModuleKeys() entry with displayName and description
    const auto& keys = editor::builtinModuleKeys();
    const auto& infos = editor::allModuleInfos();
    assert(infos.size() == keys.size());
    for (const char* key : keys) {
        bool found = false;
        for (const auto& info : infos) {
            if (std::string(info.key) == key) {
                found = true;
                assert(info.displayName && *info.displayName);
                assert(info.description && *info.description);
                assert(info.group && *info.group);
                break;
            }
        }
        assert(found);
    }

    // Genre presets toggle modules accurately and "all" enables every built-in module
    editor::ContentFormSession modSession;
    modSession.loadModules({});
    editor::applyModuleGenrePreset(modSession, "roguelike");
    assert(!modSession.isModuleDisabled("instancing"));
    assert(!modSession.isModuleDisabled("runLifecycle"));
    assert(!modSession.isModuleDisabled("boons"));
    assert(modSession.isModuleDisabled("farming"));
    assert(modSession.isModuleDisabled("guilds"));

    editor::applyModuleGenrePreset(modSession, "all");
    for (const char* key : keys) {
        assert(!modSession.isModuleDisabled(key));
    }
}

void testWave2TilesetAndRegistry() {
    // 1. TilesetRules property resolution & auto-blocking / unblocking
    std::unordered_map<int, nlohmann::json> tsDocs;
    tsDocs[1] = {
        {"id", 1},
        {"defaultMaterial", "grass"},
        {"tiles", nlohmann::json::array({
            {{"x", 0}, {"y", 0}, {"width", 4}, {"height", 2}, {"flat", true}},
            {{"x", 2}, {"y", 0}, {"blocks", true}, {"material", "stone"}, {"tags", nlohmann::json::array({"wall"})}},
            {{"x", 3}, {"y", 0}, {"animationFrames", 3}, {"animationSpeedMs", 150}}
        })},
        {"autotiles", nlohmann::json::array({
            {{"name", "path"}, {"layout", "CARDINAL_16"}, {"x", 0}, {"y", 4}, {"columns", 4}, {"edgesJoin", false}}
        })}
    };

    editor::TilesetRules rules;
    rules.load(tsDocs);
    assert(rules.hasAutotiles());

    const auto wallProps = rules.resolve(1, 2, 0);
    assert(wallProps.hasBlocks && wallProps.blocks);
    assert(wallProps.hasFlat && wallProps.flat);
    assert(wallProps.material == "stone");
    assert(wallProps.tags.size() == 1 && wallProps.tags[0] == "wall");

    world::MapDefinition m;
    m.id = 1;
    m.width = 5;
    m.height = 5;
    m.cells.resize(25);

    editor::MapEditSession ed;
    ed.load(m);
    ed.tilesetRules = &rules;

    // Painting a blocking tile auto-blocks cell; erasing clears auto-block
    ed.selectTile(1, 2, 0);
    assert(ed.apply(1, 1));
    assert(ed.draft().cellAt(1, 1)->blocked);
    ed.tool = editor::MapEditorTool::ERASER;
    assert(ed.apply(1, 1));
    assert(!ed.draft().cellAt(1, 1)->blocked);

    // Painting CARDINAL_16 autotiles stitches horizontal neighbors
    ed.tool = editor::MapEditorTool::BRUSH;
    ed.selectTile(1, 0, 4); // mask 0 piece
    assert(ed.apply(2, 2));
    assert(ed.apply(3, 2));
    // Left tile (2,2) has E neighbor (mask 2 -> x=2, y=4); right tile (3,2) has W neighbor (mask 8 -> x=0, y=6)
    assert(ed.draft().cellAt(2, 2)->layers[0]->srcTileX == 2);
    assert(ed.draft().cellAt(2, 2)->layers[0]->srcTileY == 4);
    assert(ed.draft().cellAt(3, 2)->layers[0]->srcTileX == 0);
    assert(ed.draft().cellAt(3, 2)->layers[0]->srcTileY == 6);

    // Animated brush + eyedropper round-trip
    ed.selectTile(1, 3, 0);
    ed.brushAnimFrames = 4;
    ed.brushAnimSpeedMs = 120;
    assert(ed.apply(0, 0));
    assert(ed.draft().cellAt(0, 0)->layers[0]->animationFrames == 4);
    assert(ed.draft().cellAt(0, 0)->layers[0]->animationSpeedMs == 120);
    ed.brushAnimFrames = 1;
    ed.brushAnimSpeedMs = 250;
    ed.tool = editor::MapEditorTool::EYEDROPPER;
    ed.apply(0, 0);
    assert(ed.brushAnimFrames == 4 && ed.brushAnimSpeedMs == 120);

    // 2. Switch & Variable registry across nested event branches and common events
    world::ContentCatalog cat;
    cat.events[1] = {
        {"id", 1},
        {"pages", nlohmann::json::array({
            {
                {"condition", {{"requiredSwitchId", "page_flag"}, {"variableId", "page_var"}}},
                {"commands", nlohmann::json::array({
                    {{"pkt", "set_switch"}, {"switchId", "door_open"}},
                    {{"pkt", "if"}, {"condition", {{"type", "VARIABLE"}, {"key", "gold_spent"}}},
                     {"then", nlohmann::json::array({{{"pkt", "set_variable"}, {"variableId", "nested_var"}}})},
                     {"otherwise", nlohmann::json::array()}}
                })}
            }
        })}
    };
    cat.commonEvents[2] = {
        {"id", 2},
        {"commands", nlohmann::json::array({{{"pkt", "set_switch"}, {"switchId", "ce_flag"}}})}
    };
    const auto reg = editor::collectSwitchesAndVariables(cat);
    assert(reg.switches.size() == 3);
    assert(reg.variables.size() == 3);
}
