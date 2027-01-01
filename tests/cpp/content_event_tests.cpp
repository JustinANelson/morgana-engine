#include "test_harness.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/NpcExtras.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/EventConditions.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace {

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::content;
using namespace morgana::domain::entity;
using namespace morgana::domain::event;
using namespace morgana::domain::schema;

void testNpcFootprintsAndSpellHits() {
    NpcDefinition npc;
    npc.id = 42;
    npc.name = "Ogre";
    npc.footprintWidth = 3;
    npc.footprintHeight = 2;
    auto tiles = npc.footprintTiles(10, 5);
    MORGANA_CHECK_EQ(tiles.size(), size_t(6));
    MORGANA_CHECK(npc.occupies(10, 5, 10, 5));
    MORGANA_CHECK(npc.occupies(10, 5, 12, 6));
    MORGANA_CHECK(!npc.occupies(10, 5, 13, 5));
    MORGANA_CHECK(!npc.occupies(10, 5, 10, 7));
    auto [cx, cy] = npc.footprintCenterPixels(320.0f, 160.0f, 32);
    MORGANA_CHECK(std::fabs(cx - 368.0f) < 1e-4f);
    MORGANA_CHECK(std::fabs(cy - 192.0f) < 1e-4f);
    MORGANA_CHECK(std::fabs(npc.extraRadiusPixels(32) - 32.0f) < 1e-4f);

    NpcDropEntry d1{1, 1, 2, 2500, 0};
    NpcDropEntry d2{2, 1, 1, 2500, 400};
    MORGANA_CHECK_EQ(d1.chancePpm(), int64_t(250000));
    MORGANA_CHECK_EQ(d2.chancePpm(), int64_t(400));

    SpellDefinition sp;
    sp.hitCount = 2;
    sp.maxHitCount = 6;
    sp.maxSpellLevel = 5;
    MORGANA_CHECK_EQ(sp.effectiveHitCount(1), 2);
    MORGANA_CHECK_EQ(sp.effectiveHitCount(3), 4);
    MORGANA_CHECK_EQ(sp.effectiveHitCount(5), 6);
    MORGANA_CHECK_EQ(sp.effectiveHitCount(99), 6);
}

void testActionCombatAndInputTokens() {
    MORGANA_CHECK_EQ(InputTokens::canonical("lmb").value_or(""), "LMB");
    MORGANA_CHECK_EQ(InputTokens::canonical("rmb + shift").value_or(""), "SHIFT+RMB");
    MORGANA_CHECK_EQ(InputTokens::canonical(" space + back + ctrl + shift ").value_or(""), "SHIFT+CTRL+BACK+SPACE");
    MORGANA_CHECK(!InputTokens::canonical("SHIFT+CTRL").has_value());
    MORGANA_CHECK(!InputTokens::canonical("LMB+RMB").has_value());
    MORGANA_CHECK(!InputTokens::canonical("LEFT+RIGHT+Q").has_value());
    MORGANA_CHECK(!InputTokens::canonical("SHIFT+SHIFT+Q").has_value());
    MORGANA_CHECK(!InputTokens::canonical("FOO+Q").has_value());
    MORGANA_CHECK(InputTokens::isValid("SHIFT+BACK+SPACE"));
    MORGANA_CHECK(!InputTokens::isValid("RMB+SHIFT"));

    ActionSkillDefinition skill;
    skill.id = 7;
    skill.name = "Whirl";
    skill.startupTicks = 3;
    skill.activeTicks = 4;
    skill.recoveryTicks = 5;
    MORGANA_CHECK_EQ(skill.totalTicks(), 12);
    MORGANA_CHECK_EQ(skill.activeFromTick(), 3);
    MORGANA_CHECK_EQ(skill.recoveryFromTick(), 7);
    MORGANA_CHECK_EQ(skill.effectiveCancelFromTick(), 7);
    MORGANA_CHECK(skill.isFree());
    skill.cancelFromTick = 6;
    skill.costs["mp"] = 10;
    MORGANA_CHECK_EQ(skill.effectiveCancelFromTick(), 6);
    MORGANA_CHECK(!skill.isFree());

    auto back = fromCbor<ActionSkillDefinition>(toCbor(skill));
    MORGANA_CHECK(back == skill);
}

void testLoadBlankGameData() {
    const std::filesystem::path root = MORGANA_REPO_ROOT;
    {
        std::ifstream ifs(root / "games/blank/data/classes/class_001.json");
        MORGANA_CHECK(ifs.good());
        json j;
        ifs >> j;
        auto cls = fromJson<ClassDefinition>(j);
        MORGANA_CHECK_EQ(cls.id, 1);
        auto round = fromJson<ClassDefinition>(toJson(cls));
        MORGANA_CHECK(round == cls);
    }
    {
        std::ifstream ifs(root / "games/blank/data/npcs/npc_001.json");
        MORGANA_CHECK(ifs.good());
        json j;
        ifs >> j;
        auto npc = fromJson<NpcDefinition>(j);
        MORGANA_CHECK_EQ(npc.id, 1);
        auto round = fromJson<NpcDefinition>(toJson(npc));
        MORGANA_CHECK(round == npc);
    }
}

void testPolymorphicEventsAndSchema() {
    MORGANA_CHECK(comparisonHolds(Comparison::EQUAL, 5, 5));
    MORGANA_CHECK(!comparisonHolds(Comparison::EQUAL, 5, 6));
    MORGANA_CHECK(comparisonHolds(Comparison::NOT_EQUAL, 5, 6));
    MORGANA_CHECK(comparisonHolds(Comparison::AT_LEAST, 5, 5));
    MORGANA_CHECK(comparisonHolds(Comparison::AT_MOST, 5, 5));
    MORGANA_CHECK(comparisonHolds(Comparison::GREATER, 6, 5));
    MORGANA_CHECK(comparisonHolds(Comparison::LESS, 4, 5));

    cmd::Conditional branch;
    branch.condition = EventCondition{EventConditionType::LEVEL, "", 0, Comparison::AT_LEAST, 5};
    branch.extraConditions = {EventCondition{EventConditionType::HAS_ITEM, "", 1, Comparison::AT_LEAST, 2}};
    branch.matchMode = ConditionMatchMode::ALL;
    branch.then = {
        cmd::GiveItem{10, 2},
        cmd::UpgradeGear{GearUpgradeKind::ENHANCE, item::EquipmentSlot{"WEAPON"}, 0, 1, 100},
        cmd::ArenaQueue{ArenaQueueAction::JOIN, 2},
        cmd::Loop{{cmd::Wait{5}, cmd::BreakLoop{}}},
    };
    branch.otherwise = {cmd::ShowMessage{"Come back later."}, cmd::Stop{}};
    MORGANA_CHECK_EQ(branch.allConditions().size(), size_t(2));

    cmd::ShowDialogue dlg;
    dlg.speakerName = "Elder";
    dlg.text = "Ready?";
    dlg.portraitId = 3;
    dlg.choices = {
        DialogueChoice{"Yes", {branch}},
        DialogueChoice{"Camera", {cmd::CameraControl{"rail", 0.0f, 0.0f, 0, 1.5f, 40, {CameraWaypoint{3.0f, 4.0f, 20, 1.2f}}}}},
    };

    EventDefinition ev;
    ev.id = 9;
    ev.name = "Gate";
    ev.mapId = 1;
    ev.scope = EventScope::MAP;
    ev.pages[0].trigger = EventTriggerType::REGION_ENTER;
    ev.pages[0].commands = {
        dlg,
        cmd::HealPlayerFull{},
        cmd::OpenBank{},
        cmd::GuildContributions{},
        cmd::Promote{},
        cmd::SetSelfVariable{"visits", VariableOperation::ADD, 1},
    };

    const json j = toJson(ev);
    MORGANA_CHECK_EQ(j["pages"][0]["commands"][0]["_type"].get<std::string>(), "dialogue");
    MORGANA_CHECK_EQ(j["pages"][0]["commands"][1]["_type"].get<std::string>(), "heal_player");
    auto back = fromJson<EventDefinition>(j);
    MORGANA_CHECK(back == ev);

    auto cborBack = fromCbor<EventDefinition>(toCbor(ev));
    MORGANA_CHECK(cborBack == ev);

    MORGANA_CHECK_THROWS(std::runtime_error, fromJson<EventCommand>(json{{"_type", "bogus_step"}}));
    MORGANA_CHECK_THROWS(std::runtime_error, fromJson<EventCommand>(json{{"amount", 1}}));

    const json schemaDoc = emitJsonSchema<EventDefinition>("EventDefinition");
    MORGANA_CHECK(schemaDoc.contains("$defs"));
    MORGANA_CHECK(schemaDoc["$defs"].contains("com.morgana.domain.event.EventCommand"));
    MORGANA_CHECK_EQ(schemaDoc["$defs"]["com.morgana.domain.event.EventCommand"]["oneOf"].size(), size_t(50));
}

void testRuntimeEntitiesAndProgression() {
    auto compiled = game::CompiledGameCore::compile(game::BlankGameCore::definition());

    item::ItemDefinition sword;
    sword.id = 1;
    sword.name = "Blade";
    sword.type = item::ItemType::WEAPON;
    sword.attributeBonuses["str"] = 4;
    sword.vitalMaxBonuses["hp"] = 20;
    std::map<int, item::ItemDefinition> catalog = {{1, sword}};

    CharacterState ch;
    ch.id = "c1";
    ch.accountId = "a1";
    ch.name = "Hero";
    ch.attributes = {{"str", 10}, {"dex", 10}, {"int", 10}, {"vit", 10}};
    ch.equipment.equipped[item::EquipmentSlot{"WEAPON"}] = item::ItemStack{1, 1, 100, std::nullopt, 0, 0, {}};
    ch.statusEffects.push_back(stats::ActiveStatusEffect{"buff", stats::StatusEffectType::STAT_BUFF, "c1", 2, {{"str", 3}}, 100, 20, 20});

    auto eff = ch.effectiveAttributes(compiled, catalog);
    MORGANA_CHECK_EQ(eff.at("str"), 17);

    ch = ch.recalculateVitals(compiled, catalog, true);
    MORGANA_CHECK(ch.isAlive());
    MORGANA_CHECK(ch.isAlive(compiled.lifeVitalId()));
    const int64_t need1 = compiled.xpToNext(1).value_or(100);
    const int64_t need2 = compiled.xpToNext(2).value_or(200);
    auto [leveled, gained] = ch.gainExperience(compiled, need1 + need2 + 17, 3, catalog);
    MORGANA_CHECK_EQ(gained, 2);
    MORGANA_CHECK_EQ(leveled.level, 3);
    MORGANA_CHECK_EQ(leveled.xp, int64_t(17));
    MORGANA_CHECK_EQ(leveled.unspentStatPoints, 6);

    auto round = fromCbor<CharacterState>(toCbor(leveled));
    MORGANA_CHECK(round == leveled);

    MapNpcInstance npc;
    npc.instanceId = "n1";
    npc.tileX = 5;
    npc.tileY = 4;
    npc.subPixel = true;
    npc.pixelX = 165.0f;
    npc.pixelY = 130.0f;
    npc.vitals["hp"] = {10, 10};
    MORGANA_CHECK(npc.isAlive());
    MORGANA_CHECK(std::fabs(npc.bodyX(32) - 165.0f) < 1e-4f);
    MORGANA_CHECK(std::fabs(npc.bodyY(32) - 130.0f) < 1e-4f);
    npc.pixelX = 400.0f;
    MORGANA_CHECK(std::fabs(npc.bodyX(32) - 160.0f) < 1e-4f);
    MORGANA_CHECK(std::fabs(npc.bodyY(32) - 128.0f) < 1e-4f);

    CharacterTrainingState ts;
    ts.afkDayIndex = 10;
    ts.afkUsedSecondsToday = 300;
    MORGANA_CHECK_EQ(ts.remainingAfkSeconds(30, 10), 1500);
    MORGANA_CHECK_EQ(ts.remainingAfkSeconds(30, 11), 1800);

    CharacterLifeskillState ls;
    ls.levels["mining"] = 4;
    ls.journeymanBranches.insert("weaponsmith");
    MORGANA_CHECK_EQ(ls.levelOf("mining"), 4);
    MORGANA_CHECK_EQ(ls.levelOf("cooking"), 1);
    MORGANA_CHECK_EQ(ls.branchLevelOf("weaponsmith", 5), 6);
    MORGANA_CHECK_EQ(ls.branchLevelOf("armorsmith", 5), 0);

    Friendship fr{50, 7, 7, 1, 1, 2};
    MORGANA_CHECK(fr.talkedOn(7));
    MORGANA_CHECK(!fr.talkedOn(8));
    MORGANA_CHECK_EQ(fr.giftsOn(7), 1);
    MORGANA_CHECK_EQ(fr.giftsOn(8), 0);
    MORGANA_CHECK_EQ(fr.giftsInWeek(1), 2);
}

} // namespace

void runContentEventTests(morgana::test::TestContext& ctx) {
    using morgana::test::runTest;
    runTest(ctx, "content/npc_footprints_and_spell_hits", testNpcFootprintsAndSpellHits);
    runTest(ctx, "content/action_combat_and_input_tokens", testActionCombatAndInputTokens);
    runTest(ctx, "content/load_blank_game_data", testLoadBlankGameData);
    runTest(ctx, "event/polymorphic_commands_and_schema", testPolymorphicEventsAndSchema);
    runTest(ctx, "entity/runtime_entities_and_progression", testRuntimeEntitiesAndProgression);
}
