#include "test_harness.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameDefinition.hpp"

#include <fstream>
#include <map>
#include <string>

using namespace morgana::domain;
using namespace morgana::domain::game;

void runGameRulesTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "BlankGame matches games/blank/game.json and round-trips", [] {
        const std::string path = std::string(MORGANA_REPO_ROOT) + "/games/blank/game.json";
        std::ifstream ifs(path);
        MORGANA_CHECK(ifs.is_open());
        nlohmann::json j;
        ifs >> j;
        const auto loaded = schema::fromJson<GameDefinition>(j);
        MORGANA_CHECK_EQ(loaded.id, "blank");
        MORGANA_CHECK_EQ(loaded.name, "Blank Game");
        MORGANA_CHECK_EQ(loaded.attributes.size(), 4u);
        MORGANA_CHECK_EQ(loaded.vitals.size(), 2u);
        MORGANA_CHECK_EQ(loaded.tickRateHz(), 20);
        MORGANA_CHECK_EQ(loaded.tickDeltaMs(), 50);
        MORGANA_CHECK_EQ(loaded.tickPeriodNanos(), 50'000'000LL);

        const auto blank = BlankGame::definition();
        MORGANA_CHECK_EQ(loaded.id, blank.id);
        MORGANA_CHECK_EQ(loaded.attributes.size(), blank.attributes.size());
        MORGANA_CHECK_EQ(loaded.vitals.size(), blank.vitals.size());

        const auto roundTrip = schema::fromJson<GameDefinition>(schema::toJson(loaded));
        MORGANA_CHECK(roundTrip == loaded);
    });

    morgana::test::runTest(ctx, "CompiledGame evaluates vitals, regen, combat, and paragon xpToNext", [] {
        auto def = BlankGame::definition();
        ParagonDefinition p;
        p.enabled = true;
        p.variable = "paragon";
        p.xpBase = 100'000;
        p.xpStep = 10'000;
        p.maxLevels = 5;
        def.paragon = p;

        const auto compiled = CompiledGame::compileUnchecked(def);
        MORGANA_CHECK_EQ(compiled.lifeVitalId(), "hp");
        MORGANA_CHECK_EQ(compiled.attributeIds().size(), 4u);
        MORGANA_CHECK_EQ(compiled.vitalIds().size(), 2u);

        std::map<std::string, int> attrs = {{"str", 12}, {"agi", 10}, {"int", 8}, {"vit", 15}};
        MORGANA_CHECK_EQ(compiled.vitalMax("hp", 5, attrs, 20), 80 + 75 + 150 + 24 + 20);
        MORGANA_CHECK_EQ(compiled.regenEveryTicks("hp").value(), 40);
        MORGANA_CHECK_EQ(compiled.regenAmount("hp", 5, attrs).value(), 3);
        MORGANA_CHECK_EQ(compiled.xpToNext(1).value(), 100);
        MORGANA_CHECK_EQ(compiled.xpToNext(50).has_value(), false);
        MORGANA_CHECK_EQ(compiled.meleeDamage(attrs, attrs, 5, 0, false), 14);
        MORGANA_CHECK_EQ(compiled.critChanceBp(attrs), 500);
        MORGANA_CHECK_EQ(compiled.dodgeChanceBp(attrs, attrs), 500);
        MORGANA_CHECK_EQ(compiled.hasDamageTaken(), false);
        MORGANA_CHECK_EQ(compiled.damageTaken(attrs, 42, 10), 42);

        entity::CharacterState ch;
        ch.level = 50;
        ch.variables["paragon"] = 2;
        MORGANA_CHECK_EQ(compiled.xpToNext(ch).value(), 120'000);
        ch.variables["paragon"] = 5;
        MORGANA_CHECK_EQ(compiled.xpToNext(ch).has_value(), false);
    });

    morgana::test::runTest(ctx, "MasteryCurve, SkillMasteryConfig, ClassPassive, and GuildDonationsDefinition", [] {
        MORGANA_CHECK_EQ(MasteryCurve::toNext(25, 1.0, 3), 75);
        MORGANA_CHECK_EQ(MasteryCurve::bonusPermille(5, 2, 3, 5), 50);
        MORGANA_CHECK_EQ(ClassPassive::scale(100, 25), 125);
        MORGANA_CHECK_EQ(ClassPassive::scale(100, -95), 5);

        SkillMasteryConfig sm;
        sm.progressMode = SkillMasteryProgressMode::kDamage;
        MORGANA_CHECK(sm.isDamageMode());
        MORGANA_CHECK_EQ(sm.levelGapPercent(10, 12), 120);
        MORGANA_CHECK_EQ(sm.levelGapPercent(10, 4), 0);
        MORGANA_CHECK_EQ(sm.damageProgress(50, 100, 10, 10), 500);
        MORGANA_CHECK_EQ(sm.damageProgress(50, 100, 10, 4), 0);

        GuildDonationsDefinition gd;
        gd.itemPoints[7] = 15;
        gd.materialPricePercent = 20;
        gd.excludedItemIds.insert(9);
        gd.levels = {{0, "New", 0, 0}, {100, "Rising", 5, 10}, {500, "Famed", 10, 20}};
        item::ItemDefinition mat;
        mat.id = 8;
        mat.type = item::ItemType::MATERIAL;
        mat.price = 50;
        MORGANA_CHECK_EQ(gd.pointsFor(mat), 10);
        mat.id = 7;
        MORGANA_CHECK_EQ(gd.pointsFor(mat), 15);
        mat.id = 9;
        MORGANA_CHECK_EQ(gd.pointsFor(mat), 0);
        MORGANA_CHECK_EQ(gd.levelFor(99), 1);
        MORGANA_CHECK_EQ(gd.levelFor(100), 2);
        MORGANA_CHECK_EQ(gd.levelFor(900), 3);
    });

    morgana::test::runTest(ctx, "BuildBonuses, BattlePowerDefinition, and EquipmentPassiveBonuses", [] {
        auto def = BlankGame::definition();
        BoonDefinition b;
        b.id = "might";
        b.name = "Might";
        b.maxStacks = 2;
        b.attributeBonuses = {{"str", 3}};
        b.attackDamageBonus = 5;
        b.armorDefenseBonus = 2;
        b.critChanceBpBonus = 100;
        b.lifeLeechPercentBonus = 4;
        def.boons.push_back(b);

        SkillTreeDefinition tree;
        tree.enabled = true;
        tree.pointsPerLevel = 2;
        SkillNodeDefinition n;
        n.id = "iron";
        n.name = "Iron";
        n.maxRank = 3;
        n.attributeBonuses = {{"vit", 2}};
        n.armorDefenseBonus = 4;
        tree.nodes.push_back(n);
        def.skillTree = tree;

        EquipmentPassivesConfig ep;
        ep.enabled = true;
        ep.categories = {{
            "plate", "Plate", {"ARMOR"}, 3, "Bulk", "", 10, 5, 8, -2, 50, 4
        }};
        def.equipmentPassives = ep;

        NobilityDefinition nob;
        nob.ranks = {{"knight", "Knight", 100, 25}};
        def.nobility = nob;

        BattlePowerDefinition bp;
        bp.perLevel = 2;
        bp.perItemLevel = 1;
        bp.perPlus = 5;
        bp.perGem = 3;
        bp.rarityPoints = {{"rare", 20}};
        def.battlePower = bp;

        entity::CharacterState ch;
        ch.level = 5;
        ch.variables["boon:might"] = 5; // clamped to maxStacks=2
        ch.variables["skill:iron"] = 2;
        ch.variables["nobility_donated"] = 120;
        ch.equipmentProficiencyLevels["plate"] = 3;

        item::ItemDefinition armor;
        armor.id = 100;
        armor.type = item::ItemType::ARMOR;
        armor.levelReq = 4;
        item::ItemStack stack;
        stack.itemId = 100;
        stack.amount = 1;
        stack.plus = 2;
        stack.durability = 100;
        item::ItemRolls rolls;
        rolls.rarity = "rare";
        stack.rolls = rolls;
        stack.sockets = {1, 2};
        ch.equipment.equipped[item::EquipmentSlot{"ARMOR"}] = stack;

        const std::map<int, item::ItemDefinition> items = {{100, armor}};
        const auto attrB = BuildBonuses::attributeBonuses(ch, def);
        MORGANA_CHECK_EQ(attrB.at("str"), 6);
        MORGANA_CHECK_EQ(attrB.at("vit"), 4);
        MORGANA_CHECK_EQ(BuildBonuses::attackDamageBonus(ch, def), 10);
        MORGANA_CHECK_EQ(BuildBonuses::armorDefenseBonus(ch, def), 12);
        MORGANA_CHECK_EQ(BuildBonuses::critChanceBpBonus(ch, def), 200);
        MORGANA_CHECK_EQ(BuildBonuses::lifeLeechPercentBonus(ch, def), 8);
        MORGANA_CHECK_EQ(BuildBonuses::availableSkillPoints(ch, *def.skillTree), 6);

        const auto epb = EquipmentPassiveBonuses::resolve(ch, def, items);
        MORGANA_CHECK_EQ(epb.maxHpPercent, 10);
        MORGANA_CHECK_EQ(epb.maxMpPercent, 5);
        MORGANA_CHECK_EQ(epb.armorDefenseBonus, 8);
        MORGANA_CHECK_EQ(epb.moveSpeedPercent, -2);
        MORGANA_CHECK_EQ(epb.critChanceBpBonus, 50);
        MORGANA_CHECK_EQ(epb.attackDamagePercent, 4);
        MORGANA_CHECK_EQ(epb.vitalMaxPercent("hp"), 10);

        MORGANA_CHECK_EQ(bp.of(ch, def, items), 10 + 4 + 10 + 20 + 6 + 25);
    });

    morgana::test::runTest(ctx, "SpriteProfile columnRange, UiProfile validation, and Appearance resolution", [] {
        const auto tall = SpriteProfile::modernTall();
        MORGANA_CHECK_EQ(tall.totalFrames(), 13);
        MORGANA_CHECK_EQ(tall.sheetWidth(), 32 * 13);
        MORGANA_CHECK_EQ(tall.sheetHeight(), 64 * 4);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::IDLE).first, 0);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::IDLE).second, 0);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::WALK).first, 1);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::WALK).second, 3);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::HURT).first, 0);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::RIDE).first, 1);
        MORGANA_CHECK_EQ(tall.columnRange(SpriteState::RIDE).second, 3);

        MORGANA_CHECK(HudCondition::parse("var:link>=100").has_value());
        MORGANA_CHECK(HudCondition::parse("combat").has_value());
        MORGANA_CHECK(!HudCondition::parse("unknown:foo").has_value());
        MORGANA_CHECK(HudAction::parse("command:/reload").has_value());
        MORGANA_CHECK(HudAction::parse("open:inventory").has_value());
        MORGANA_CHECK(!HudAction::parse("hotbar:11").has_value());
        MORGANA_CHECK_EQ(HudKeys::canonical("space").value(), "SPACE");

        int errors = 0;
        UiProfile badUi;
        badUi.skin = "invalid_skin";
        badUi.cameraYawDeg = 200.0;
        validateUiProfile(badUi, nullptr, [&](const std::string&, const std::string&) { ++errors; });
        MORGANA_CHECK_EQ(errors, 2);

        CharacterAppearanceCatalog cat;
        cat.bodySpriteId = 1;
        cat.skinTones = {{"fair", "Fair", "#FDE0C8"}, {"deep", "Deep", "#8D5524"}};
        cat.hairStyles = {{"short", "Short", 10}, {"long", "Long", 11}};
        cat.hairColors = {{"dark", "Dark", "#1F2937"}};
        const auto layers = cat.resolveBaseLayers(CharacterAppearanceChoice{"deep", "long", "dark", "", "", "", "", ""});
        MORGANA_CHECK_EQ(layers.size(), 2u);
        const auto back = cat.choiceFromLayers(layers);
        MORGANA_CHECK_EQ(back.skinColorId, "deep");
        MORGANA_CHECK_EQ(back.hairStyleId, "long");
    });
}
