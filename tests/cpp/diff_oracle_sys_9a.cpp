#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;

json runSlice9aOracle(const json& req) {
    auto def = game::BlankGame::definition();
    game::PromotionDefinition pr;
    pr.enabled = true;
    pr.tiers = {game::PromotionTier{"Knight", 5, 3, {}, {}, {}}};
    def.promotion = pr;

    game::RebirthDefinition rb;
    rb.enabled = true;
    rb.minLevel = 10;
    rb.resetLevel = 1;
    rb.maxRebirths = 2;
    rb.bonusStatPointsPerRebirth = 5;
    def.rebirth = rb;

    game::CombatStanceDefinition cs;
    cs.defaultPermission = game::StancePermission::OPTIONAL;
    cs.armTicks = 0;
    cs.disarmTicks = 0;
    cs.switchTicks = 0;
    def.combatStance = cs;

    game::DurabilityDefinition dur;
    dur.enabled = true;
    dur.weaponWearChancePercent = 100;
    dur.wearPerHit = 15;
    def.durability = dur;

    def.combat.npcs.threatSwitchPercent = 110;
    def.combat.npcs.tauntThreatPercent = 120;

    const int64_t seed = req.value("seed", int64_t(42));
    WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(def));
    sim.install(systems::makeRebirthSystem());
    sim.install(systems::makePromotionSystem());
    sim.install(systems::makeBountySystem());
    sim.install(systems::makeCombatStanceSystem());
    sim.install(systems::makeDurabilitySystem());
    sim.install(systems::makeGrappleSystem());
    sim.install(systems::makeThreatSystem());

    item::ItemDefinition gold;
    gold.id = 1;
    gold.name = "Gold";
    gold.type = item::ItemType::CURRENCY;
    gold.stackable = true;
    sim.items[1] = gold;

    item::ItemDefinition sword;
    sword.id = 10;
    sword.name = "Blade";
    sword.type = item::ItemType::WEAPON;
    sword.price = 100;
    sword.attackDamage = 10;
    sim.items[10] = sword;

    map::MapDefinition m;
    m.id = 1;
    m.name = "Field";
    m.width = 12;
    m.height = 12;
    m.moral = map::MapMoral::OPEN_PVP;
    m.cells.resize(144);
    m.cells[static_cast<size_t>(2 * 12 + 3)].attribute = map::tile_attr::Blocked{};
    m.cells[static_cast<size_t>(2 * 12 + 5)].attribute = map::tile_attr::GrappleAnchor{};
    sim.registerMap(m);

    entity::CharacterState p1;
    p1.id = "p1";
    p1.accountId = "acc1";
    p1.name = "p1";
    p1.classId = 1;
    p1.level = 10;
    p1.position = spatial::WorldPosition::fromTile(1, 2, 2, spatial::Direction::RIGHT, 32);
    p1.inventory = p1.inventory.addItem(gold, 500).updatedInventory;
    item::ItemStack w;
    w.itemId = 10;
    w.amount = 1;
    w.durability = 100;
    p1.equipment.equipped[item::EquipmentSlot{"WEAPON"}] = w;
    sim.spawnOrUpdatePlayer(p1);

    entity::CharacterState p2;
    p2.id = "p2";
    p2.accountId = "acc2";
    p2.name = "p2";
    p2.classId = 1;
    p2.level = 10;
    p2.position = spatial::WorldPosition::fromTile(1, 7, 2, spatial::Direction::LEFT, 32);
    sim.spawnOrUpdatePlayer(p2);

    std::vector<WorldSimulationEvent> out;
    (void)sim.runSystemCommand("p1", event::cmd::Promote{}, out);
    (void)sim.runChatCommand(sim.players["p1"], {"stance", "pvp"}, out);
    (void)sim.runChatCommand(sim.players["p1"], {"bounty", "set", "p2", "50"}, out);
    sim.afterAttack("p1", out);
    (void)sim.runSystemCommand("p1", event::cmd::RepairGear{1}, out);
    (void)systems::grappleCharacter(sim, "p1", 6);
    systems::bountyOnPlayerKilled(sim, "p1", sim.players["p2"], out);
    (void)sim.runSystemCommand("p1", event::cmd::Rebirth{1}, out);

    entity::MapNpcInstance npc;
    npc.instanceId = "n1";
    npc.mapId = 1;
    npc.vitals["hp"] = {100, 100};
    auto hit = sim.monsterHit(npc, sim.players["p1"], 40);
    auto taunted = sim.tauntedMonster(*hit, sim.players["p2"]);

    const auto& finalP = sim.players["p1"];
    json res = json::object();
    res["level"] = finalP.level;
    res["promo"] = finalP.variables.count("promotion") ? finalP.variables.at("promotion") : 0;
    res["rebirths"] = finalP.variables.count("rebirths") ? finalP.variables.at("rebirths") : 0;
    res["stance"] = finalP.stance == entity::Stance::PVP ? "PVP" : (finalP.stance == entity::Stance::SAFE ? "SAFE" : "PVE");
    res["tileX"] = finalP.position.tileX;
    res["gold"] = finalP.inventory.totalCountOf(1);
    res["weaponDur"] = finalP.equipment.getEquipped(item::EquipmentSlot{"WEAPON"})->durability;
    res["threatP1"] = taunted.threat.count("p1") ? taunted.threat.at("p1") : 0;
    res["threatP2"] = taunted.threat.count("p2") ? taunted.threat.at("p2") : 0;
    return res;
}
