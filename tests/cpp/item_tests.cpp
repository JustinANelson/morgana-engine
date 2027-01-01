#include "test_harness.hpp"

#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/sim/RandomSource.hpp"

#include <map>
#include <string>

using namespace morgana::domain::item;
using morgana::domain::sim::SeededRandomSource;
namespace schema = morgana::domain::schema;

namespace {

ItemDefinition makeSword(int id = 1) {
    ItemDefinition d;
    d.id = id;
    d.name = "Iron Sword";
    d.type = ItemType::WEAPON;
    d.price = 100;
    d.attackDamage = 20;
    d.attributeBonuses = {{"str", 4}};
    d.paperdollSpriteId = 11;
    d.paperdollOffHandSpriteId = 12;
    return d;
}

ItemDefinition makeArmor(int id = 2) {
    ItemDefinition d;
    d.id = id;
    d.name = "Plate Mail";
    d.type = ItemType::ARMOR;
    d.armorDefense = 15;
    d.attributeBonuses = {{"vit", 5}};
    d.vitalMaxBonuses = {{"hp", 30}};
    d.paperdollSpriteId = 21;
    d.paperdollTintHex = "#336699";
    return d;
}

ItemDefinition makeRuby(int id = 10) {
    ItemDefinition d;
    d.id = id;
    d.name = "Ruby";
    d.type = ItemType::MATERIAL;
    GemEffect g;
    g.attributeBonuses = {{"str", 2}};
    g.attackDamage = 3;
    g.xpPercent = 10;
    d.gem = g;
    return d;
}

LootRules makeLootRules() {
    LootRules r;
    RarityDefinition common;
    common.id = "common"; common.name = "Common"; common.color = "#ffffff";
    common.weight = 70; common.affixesMin = 0; common.affixesMax = 0;
    RarityDefinition rare;
    rare.id = "rare"; rare.name = "Rare"; rare.color = "#3b82f6";
    rare.weight = 30; rare.affixesMin = 2; rare.affixesMax = 2;
    rare.priceMultiplierPercent = 200; rare.socketChanceBasisPoints = 10000; rare.statPercent = 25;
    r.rarities = {common, rare};

    AffixDefinition cruel;
    cruel.id = "cruel"; cruel.name = "Cruel"; cruel.position = AffixPosition::PREFIX;
    cruel.stat = AffixStat::ATTACK_DAMAGE; cruel.min = 3; cruel.max = 7; cruel.weight = 100;
    AffixDefinition bear;
    bear.id = "bear"; bear.name = "of the Bear"; bear.position = AffixPosition::SUFFIX;
    bear.stat = AffixStat::ATTRIBUTE; bear.statId = "str"; bear.min = 2; bear.max = 5; bear.weight = 100;
    r.affixes = {cruel, bear};
    return r;
}

} // namespace

void runItemTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "item_roller_and_roll_text", []() {
        const auto sword = makeSword();
        const auto rules = makeLootRules();
        SeededRandomSource rng1(99);
        SeededRandomSource rng2(99);
        const auto r1 = ItemRoller::roll(sword, 10, &rules, rng1);
        const auto r2 = ItemRoller::roll(sword, 10, &rules, rng2);
        MORGANA_CHECK(r1.has_value());
        MORGANA_CHECK_EQ(*r1, *r2);

        const auto rare = rules.rarities[1];
        const auto rolledRare = ItemRoller::rollAtRarity(sword, 5, &rules, rare, rng1);
        MORGANA_CHECK(rolledRare.has_value());
        MORGANA_CHECK_EQ(rolledRare->affixes.size(), size_t(2));
        const std::string name = ItemRollText::displayName(sword, &(*rolledRare), &rules, 2);
        MORGANA_CHECK(name.find("Cruel") != std::string::npos);
        MORGANA_CHECK(name.find("of the Bear") != std::string::npos);
        MORGANA_CHECK(name.find("+2") != std::string::npos);
        MORGANA_CHECK_EQ(ItemRollText::price(100, &(*rolledRare), &rules, 2), 300);

        const auto sockets = ItemRoller::rollDropSockets(&(*rolledRare), &rules, 3, rng1);
        MORGANA_CHECK_EQ(sockets.size(), size_t(1));
        MORGANA_CHECK_EQ(sockets[0], 0);
    });

    morgana::test::runTest(ctx, "inventory_add_stack_remove_sort_and_room", []() {
        ItemDefinition potion;
        potion.id = 3; potion.name = "Potion"; potion.type = ItemType::CONSUMABLE; potion.maxStack = 999;
        const auto sword = makeSword(1);
        std::map<int, ItemDefinition> catalog{{1, sword}, {3, potion}};

        Inventory inv(4);
        auto res1 = inv.addItem(potion, 10);
        MORGANA_CHECK_EQ(res1.addedAmount, 10);
        MORGANA_CHECK_EQ(res1.overflowAmount, 0);

        ItemStack uniqueSword;
        uniqueSword.itemId = 1; uniqueSword.amount = 1; uniqueSword.durability = 65; uniqueSword.plus = 3; uniqueSword.sockets = {10, 0};
        auto res2 = res1.updatedInventory.addStack(sword, uniqueSword);
        MORGANA_CHECK_EQ(res2.addedAmount, 1);
        MORGANA_CHECK_EQ(res2.updatedInventory.getSlot(1)->durability, 65);
        MORGANA_CHECK_EQ(res2.updatedInventory.getSlot(1)->plus, 3);
        MORGANA_CHECK_EQ(res2.updatedInventory.roomFor(sword), 2);

        const auto sorted = res2.updatedInventory.sorted(catalog);
        MORGANA_CHECK_EQ(sorted.getSlot(0)->itemId, 1); // WEAPON precedes CONSUMABLE.
        MORGANA_CHECK_EQ(sorted.getSlot(1)->itemId, 3);

        auto expanded = sorted.expand(2, 10);
        MORGANA_CHECK_EQ(expanded.maxSlots, 6);
        auto removed = expanded.removeByItemId(3, 4);
        MORGANA_CHECK(removed.has_value());
        MORGANA_CHECK_EQ(removed->totalCountOf(3), 6);
    });

    morgana::test::runTest(ctx, "equipment_loadout_scaling_gems_dual_wield_and_paperdolls", []() {
        const auto sword = makeSword(1);
        auto armor = makeArmor(2);
        const auto ruby = makeRuby(10);
        std::map<int, ItemDefinition> catalog{{1, sword}, {2, armor}, {10, ruby}};
        const auto rulesLoot = makeLootRules();

        GearRules gr;
        gr.brokenPercent = 50;
        gr.plusAllStats = true;
        gr.plusPercentPerLevel = 10;
        gr.rarityStatPercent = {{"rare", 25}};

        ItemStack mainWep;
        mainWep.itemId = 1; mainWep.plus = 2; mainWep.sockets = {10};
        mainWep.rolls = ItemRolls{"rare", 5, {{"cruel", AffixStat::ATTACK_DAMAGE, "", 5}}};

        ItemStack offWep;
        offWep.itemId = 1; offWep.durability = 100;

        ItemStack brokenArmor;
        brokenArmor.itemId = 2; brokenArmor.durability = 0;

        EquipmentLoadout eq;
        eq.equipped = {{{"WEAPON"}, mainWep}, {{"SHIELD"}, offWep}, {{"ARMOR"}, brokenArmor}};

        MORGANA_CHECK(eq.getActiveOffHandWeapon(catalog, gr).has_value());
        // Broken armor at 50%: floorDiv(15 * 50 + 50, 100) == 8.
        MORGANA_CHECK_EQ(eq.totalArmorDefense(catalog, gr), 8);
        MORGANA_CHECK_EQ(eq.totalGemXpPercent(catalog, gr), 10);
        MORGANA_CHECK_EQ(eq.socketedGemCount(), 1);
        // Main hand extra damage excludes off-hand weapon.
        MORGANA_CHECK(eq.rolledAttackDamage(catalog, gr) > 0);

        const auto layers = eq.resolvedPaperdollLayers(catalog, 0, std::string("rare"));
        MORGANA_CHECK_EQ(layers.size(), size_t(3));
        bool foundOffHandSprite = false;
        bool foundGlow = false;
        for (const auto& l : layers) {
            if (l.spriteId == 12 && l.slot == PaperdollSlot::OFF_HAND) foundOffHandSprite = true;
            if (l.slot == PaperdollSlot::MAIN_HAND && l.glow) foundGlow = true;
        }
        MORGANA_CHECK(foundOffHandSprite);
        MORGANA_CHECK(foundGlow);

        // Tool swaps MAIN_HAND during HARVEST.
        std::vector<PaperdollLayer> withTool = {
            {PaperdollSlot::MAIN_HAND, 11, std::nullopt, {}, false},
            {PaperdollSlot::TOOL, 99, std::nullopt, {}, false}
        };
        const auto harvestLayers = PaperdollComposer::layersForState(withTool, morgana::domain::game::SpriteState::HARVEST);
        MORGANA_CHECK_EQ(harvestLayers.size(), size_t(1));
        MORGANA_CHECK_EQ(harvestLayers[0].slot, PaperdollSlot::TOOL);
    });

    morgana::test::runTest(ctx, "item_definition_and_inventory_schema_roundtrip", []() {
        const auto sword = makeSword(42);
        const auto rtSword = schema::fromJson<ItemDefinition>(schema::toJson(sword));
        MORGANA_CHECK_EQ(rtSword.id, 42);
        MORGANA_CHECK_EQ(rtSword.name, sword.name);
        MORGANA_CHECK_EQ(rtSword.attackDamage, 20);

        // Inventory JSON without "slots" pads to maxSlots empty slots.
        const auto inv = schema::fromJson<Inventory>(nlohmann::json{{"maxSlots", 12}});
        MORGANA_CHECK_EQ(inv.maxSlots, 12);
        MORGANA_CHECK_EQ(inv.slots.size(), size_t(12));
    });
}
