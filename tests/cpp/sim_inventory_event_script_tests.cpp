#include "test_harness.hpp"

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

using namespace morgana::domain;
using namespace morgana::domain::sim;

namespace {

map::MapDefinition openMap(int id, int w = 10, int h = 10, map::MapMoral moral = map::MapMoral::SAFE_ZONE) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Town" + std::to_string(id);
    m.width = w;
    m.height = h;
    m.moral = moral;
    m.cells.resize(static_cast<size_t>(w * h));
    return m;
}

entity::CharacterState makeHero(const std::string& id, int mapId, int x, int y, spatial::Direction dir = spatial::Direction::RIGHT) {
    entity::CharacterState c;
    c.id = id;
    c.accountId = "acc-" + id;
    c.name = id;
    c.classId = 1;
    c.level = 1;
    c.position = spatial::WorldPosition::fromTile(mapId, x, y, dir, 32);
    return c;
}

std::optional<int> firstSlotOf(const item::Inventory& inv, int itemId) {
    for (size_t i = 0; i < inv.slots.size(); ++i) {
        if (inv.slots[i].has_value() && inv.slots[i]->itemId == itemId) return static_cast<int>(i);
    }
    return std::nullopt;
}

void testHarvestPickupAndUse(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "harvest, pickup, use, equip, unequip, drop, stat alloc", [] {
        WorldSimulation sim(std::make_unique<SeededRandomSource>(42), game::CompiledGame::compile(game::BlankGame::definition()));

        item::ItemDefinition ore;
        ore.id = 10;
        ore.name = "Iron Ore";
        ore.type = item::ItemType::MATERIAL;
        ore.stackable = true;
        ore.maxStack = 50;
        sim.items[10] = ore;

        item::ItemDefinition potion;
        potion.id = 11;
        potion.name = "Red Potion";
        potion.type = item::ItemType::CONSUMABLE;
        potion.stackable = true;
        potion.maxStack = 20;
        potion.restore["hp"] = 25;
        sim.items[11] = potion;

        item::ItemDefinition sword;
        sword.id = 12;
        sword.name = "Oak Sword";
        sword.type = item::ItemType::WEAPON;
        sword.attackDamage = 8;
        sim.items[12] = sword;

        content::ResourceDefinition rock;
        rock.id = 1;
        rock.name = "Iron Vein";
        rock.requiredTool = item::ToolType::NONE;
        rock.rewardItemId = 10;
        rock.minYield = 2;
        rock.maxYield = 2;
        rock.maxHealth = 1;
        rock.respawnTicks = 10;
        rock.xpReward = 15;
        sim.resources[1] = rock;

        auto m = openMap(1);
        m.cells[static_cast<size_t>(2 * m.width + 3)].attribute = map::tile_attr::ResourceNode{1};
        sim.registerMap(m);

        auto p = makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT);
        p.vitals["hp"].cur = 10;
        p.unspentStatPoints = 2;
        p.inventory = p.inventory.addItem(potion, 2).updatedInventory;
        p.inventory = p.inventory.addItem(sword, 1).updatedInventory;
        sim.spawnOrUpdatePlayer(p);

        auto evHarvest = playerInteractFacingImpl(sim, "p1");
        MORGANA_CHECK(!evHarvest.empty());
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(10), 2);
        MORGANA_CHECK_EQ(sim.players["p1"].xp, int64_t(15));

        entity::MapGroundItem drop;
        drop.instanceId = "g1";
        drop.mapId = 1;
        drop.stack.itemId = 10;
        drop.stack.amount = 3;
        drop.tileX = 2;
        drop.tileY = 2;
        sim.mapGroundItems[1].push_back(drop);
        auto evPick = pickupGroundItemImpl(sim, "p1");
        MORGANA_CHECK(!evPick.empty());
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(10), 5);

        const int hpBefore = sim.players["p1"].vitals["hp"].cur;
        (void)useInventorySlotImpl(sim, "p1", 0);
        MORGANA_CHECK(sim.players["p1"].vitals["hp"].cur > hpBefore);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(11), 1);

        (void)useInventorySlotImpl(sim, "p1", 1);
        MORGANA_CHECK(sim.players["p1"].equipment.equipped.contains(item::EquipmentSlot{"WEAPON"}));

        (void)unequipSlotImpl(sim, "p1", item::EquipmentSlot{"WEAPON"});
        MORGANA_CHECK(!sim.players["p1"].equipment.equipped.contains(item::EquipmentSlot{"WEAPON"}));
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(12), 1);

        auto oreSlotOpt = firstSlotOf(sim.players["p1"].inventory, 10);
        MORGANA_CHECK(oreSlotOpt.has_value());
        (void)dropInventorySlotImpl(sim, "p1", *oreSlotOpt, 1);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(10), 4);
        MORGANA_CHECK(!sim.mapGroundItems[1].empty());

        const std::string firstAttr = sim.game.definition().attributes.empty()
            ? std::string("str")
            : sim.game.definition().attributes.front().id;
        const int beforeAttr = sim.players["p1"].attributes[firstAttr];
        (void)allocateStatPointImpl(sim, "p1", firstAttr);
        MORGANA_CHECK_EQ(sim.players["p1"].unspentStatPoints, 1);
        MORGANA_CHECK_EQ(sim.players["p1"].attributes[firstAttr], beforeAttr + 1);
    });
}

void testEconomyShopBankCraftAndMerge(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "shop buy/sell/buyback, craft, bank deposit/withdraw, sort", [] {
        WorldSimulation sim(std::make_unique<SeededRandomSource>(7), game::CompiledGame::compile(game::BlankGame::definition()));

        item::ItemDefinition gold;
        gold.id = 1;
        gold.name = "Gold";
        gold.type = item::ItemType::CURRENCY;
        gold.stackable = true;
        gold.maxStack = 999999;
        sim.items[1] = gold;

        item::ItemDefinition potion;
        potion.id = 2;
        potion.name = "Tonic";
        potion.type = item::ItemType::CONSUMABLE;
        potion.stackable = true;
        potion.maxStack = 20;
        potion.price = 10;
        sim.items[2] = potion;

        item::ItemDefinition blade;
        blade.id = 3;
        blade.name = "Steel Blade";
        blade.type = item::ItemType::WEAPON;
        blade.attackDamage = 15;
        blade.price = 25;
        sim.items[3] = blade;

        content::ShopDefinition shop;
        shop.id = 1;
        shop.name = "General";
        shop.currencyItemId = 1;
        shop.buyRatePercent = 100;
        shop.sellRatePercent = 50;
        content::ShopEntry se;
        se.itemId = 2;
        shop.entries.push_back(se);
        sim.shops[1] = shop;

        content::RecipeDefinition recipe;
        recipe.id = 1;
        recipe.name = "Forge Blade";
        recipe.outputItemId = 3;
        recipe.outputAmount = 1;
        content::RecipeIngredient ing;
        ing.itemId = 2;
        ing.amount = 2;
        recipe.ingredients.push_back(ing);
        sim.recipes[1] = recipe;

        auto m = openMap(1);
        m.cells[static_cast<size_t>(2 * m.width + 3)].attribute = map::tile_attr::ShopTile{1};
        m.cells[static_cast<size_t>(1 * m.width + 2)].attribute = map::tile_attr::BankTile{};
        sim.registerMap(m);

        auto p = makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT);
        p.inventory = p.inventory.addItem(gold, 100).updatedInventory;
        sim.spawnOrUpdatePlayer(p);

        // Open shop by interacting with ShopTile
        (void)playerInteractFacingImpl(sim, "p1");
        (void)shopBuyImpl(sim, "p1", 1, 0, 3);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 70);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(2), 3);

        auto tonicSlot = firstSlotOf(sim.players["p1"].inventory, 2);
        MORGANA_CHECK(tonicSlot.has_value());
        (void)shopSellImpl(sim, "p1", 1, *tonicSlot, 1);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 75);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(2), 2);

        (void)shopBuybackImpl(sim, "p1", 1, 0);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(2), 3);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 70);

        (void)craftRecipeImpl(sim, "p1", 1);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(3), 1);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(2), 1);

        auto bladeSlot = firstSlotOf(sim.players["p1"].inventory, 3);
        MORGANA_CHECK(bladeSlot.has_value());
        (void)bankDepositImpl(sim, "p1", *bladeSlot, 1);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(3), 0);
        MORGANA_CHECK_EQ(sim.players["p1"].bank.totalCountOf(3), 1);

        auto bankSlot = firstSlotOf(sim.players["p1"].bank, 3);
        MORGANA_CHECK(bankSlot.has_value());
        (void)bankWithdrawImpl(sim, "p1", *bankSlot, 1);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(3), 1);

        (void)sortInventoryImpl(sim, "p1");
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(3), 1);
    });
}

void testEventsQuestsAdminAndScriptView(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "events, dialogue, quests, admin, live edits, script view & wait", [] {
        WorldSimulation sim(std::make_unique<SeededRandomSource>(99), game::CompiledGame::compile(game::BlankGame::definition()));

        item::ItemDefinition coin;
        coin.id = 1;
        coin.name = "Coin";
        coin.type = item::ItemType::CURRENCY;
        coin.stackable = true;
        sim.items[1] = coin;

        event::QuestDefinition q;
        q.id = 5;
        q.name = "Visit Arena";
        event::QuestObjective obj;
        obj.type = event::QuestObjectiveType::VISIT_MAP;
        obj.targetId = 2;
        obj.requiredCount = 1;
        q.objectives.push_back(obj);
        q.reward.xp = 40;
        q.reward.currencyAmount = 0;
        sim.quests[5] = q;

        event::EventDefinition ev;
        ev.id = 10;
        ev.name = "Greeter";
        ev.mapId = 1;
        ev.tileX = 3;
        ev.tileY = 2;
        event::EventPage pg;
        event::cmd::ShowDialogue dlg;
        dlg.speakerName = "Elder";
        dlg.text = "Hello {player}";
        event::DialogueChoice c0;
        c0.label = "Accept";
        event::cmd::SetSwitch sw;
        sw.switchId = "met_elder";
        sw.value = true;
        c0.commands.push_back(sw);
        event::cmd::AddVariable av;
        av.variableId = "favors";
        av.delta = 2;
        c0.commands.push_back(av);
        event::cmd::StartQuest sq;
        sq.questId = 5;
        c0.commands.push_back(sq);
        dlg.choices.push_back(c0);
        pg.commands.push_back(dlg);
        ev.pages = {pg};
        sim.events[10] = ev;

        sim.registerMap(openMap(1));
        sim.registerMap(openMap(2));

        auto p = makeHero("p1", 1, 2, 2, spatial::Direction::RIGHT);
        p.accessLevel = access::AccessLevel::OWNER;
        sim.spawnOrUpdatePlayer(p);

        MORGANA_CHECK_EQ(formatEventText(sim, sim.players["p1"], "Hi {player}"), std::string("Hi p1"));

        auto ev1 = playerInteractFacingImpl(sim, "p1");
        bool sawDialogue = false;
        for (const auto& e : ev1) {
            if (const auto* ui = std::get_if<ev::OpenUiRequested>(&e)) {
                if (ui->windowType == "DIALOGUE") sawDialogue = true;
            }
        }
        MORGANA_CHECK(sawDialogue);

        (void)selectDialogueChoiceImpl(sim, "p1", 10, 0);
        MORGANA_CHECK(sim.players["p1"].switches["met_elder"]);
        MORGANA_CHECK_EQ(sim.players["p1"].variables["favors"], 2);
        MORGANA_CHECK(sim.players["p1"].quests.contains(5));

        std::vector<WorldSimulationEvent> qOut;
        checkQuestVisitMap(sim, sim.players["p1"], 2, qOut);
        completeQuestIfEligible(sim, "p1", 5, qOut);
        MORGANA_CHECK_EQ(sim.players["p1"].xp, int64_t(40));

        script::effect::GiveItem gi;
        gi.playerId = "p1";
        gi.itemId = 1;
        gi.amount = 12;
        (void)applyScriptEffectImpl(sim, gi);
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 12);

        auto view = buildScriptWorldView(sim);
        MORGANA_CHECK(view != nullptr);
        MORGANA_CHECK(view->getPlayer("p1").has_value());

        (void)executeAdminSlashCommandImpl(sim, "p1", "/item 1 5");
        MORGANA_CHECK_EQ(sim.players["p1"].inventory.totalCountOf(1), 17);

        item::ItemDefinition editedCoin = coin;
        editedCoin.name = "Gold Crown";
        auto editEvs = applyLiveItemEditImpl(sim, "p1", editedCoin);
        MORGANA_CHECK(!editEvs.empty());
        MORGANA_CHECK_EQ(sim.items[1].name, std::string("Gold Crown"));

        event::cmd::Wait wt;
        wt.ticks = 2;
        event::cmd::SetSwitch afterWait;
        afterWait.switchId = "waited";
        afterWait.value = true;
        std::vector<event::EventCommand> cmds;
        cmds.push_back(wt);
        cmds.push_back(afterWait);
        std::vector<WorldSimulationEvent> wOut;
        executeEventCommandsImpl(sim, "p1", 99, cmds, wOut);
        MORGANA_CHECK(!sim.players["p1"].switches["waited"]);
        sim.stepTick(50);
        sim.stepTick(50);
        MORGANA_CHECK(sim.players["p1"].switches["waited"]);
    });
}

} // namespace

void runSimInventoryEventScriptTests(morgana::test::TestContext& ctx) {
    testHarvestPickupAndUse(ctx);
    testEconomyShopBankCraftAndMerge(ctx);
    testEventsQuestsAdminAndScriptView(ctx);
}
