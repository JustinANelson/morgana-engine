#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

#include <nlohmann/json.hpp>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::sim;

json runSlice9bOracle(const json& req) {
    auto def = game::BlankGame::definition();
    game::WorldFlagsDefinition wf;
    wf.flags = {game::WorldFlagDefinition{"bridge_open", "Bridge Open", ""}};
    def.worldFlags = wf;

    game::RelationshipsDefinition rel;
    rel.pointsPerHeart = 100;
    rel.maxHearts = 10;
    rel.giftsPerDay = 1;
    rel.giftsPerWeek = 2;
    game::VillagerDefinition v;
    v.npcId = 5;
    v.loved = {20};
    rel.villagers = {v};
    def.relationships = rel;

    game::HousingDefinition hd;
    hd.enabled = true;
    hd.defaultAccess = entity::HomeAccessPolicy::OWNER_ONLY;
    hd.tiers = {game::HousingTierDefinition{1, "Cottage", 10, 2, 2, 10}};
    def.housing = hd;

    const int64_t seed = req.value("seed", int64_t(42));
    WorldSimulation sim(std::make_unique<SeededRandomSource>(seed), game::CompiledGame::compile(def));
    sim.install(systems::makeWorldFlagSystem());
    sim.install(systems::makeRelationshipSystem());
    sim.install(systems::makeHousingSystem());

    map::MapDefinition m1;
    m1.id = 1;
    m1.name = "Town";
    m1.width = 12;
    m1.height = 12;
    m1.cells.resize(144);
    sim.registerMap(m1);

    map::MapDefinition m10;
    m10.id = 10;
    m10.name = "Cottage";
    m10.width = 12;
    m10.height = 12;
    m10.instanced = true;
    m10.cells.resize(144);
    sim.registerMap(m10);

    content::NpcDefinition npc;
    npc.id = 5;
    npc.name = "Mira";
    sim.npcs[5] = npc;

    item::ItemDefinition coin;
    coin.id = 1;
    coin.name = "Gold";
    coin.type = item::ItemType::CURRENCY;
    coin.stackable = true;
    sim.items[1] = coin;

    item::ItemDefinition flower;
    flower.id = 20;
    flower.name = "Lily";
    flower.type = item::ItemType::MATERIAL;
    flower.stackable = true;
    sim.items[20] = flower;

    entity::CharacterState p1;
    p1.id = "p1";
    p1.accountId = "acc1";
    p1.name = "p1";
    p1.classId = 1;
    p1.level = 1;
    p1.position = spatial::WorldPosition::fromTile(1, 2, 2, spatial::Direction::RIGHT, 32);
    p1.inventory = p1.inventory.addItem(coin, 100).updatedInventory;
    p1.inventory = p1.inventory.addItem(flower, 3).updatedInventory;
    sim.spawnOrUpdatePlayer(p1);

    entity::CharacterState p2;
    p2.id = "p2";
    p2.accountId = "acc2";
    p2.name = "p2";
    p2.classId = 1;
    p2.level = 1;
    p2.position = spatial::WorldPosition::fromTile(1, 3, 2, spatial::Direction::LEFT, 32);
    p2.inventory = p2.inventory.addItem(coin, 25).updatedInventory;
    sim.spawnOrUpdatePlayer(p2);

    std::vector<WorldSimulationEvent> out;
    (void)systems::worldFlagSet(sim, "bridge_open", true, out);
    (void)systems::relationshipGiveGift(sim, "p1", 5, 20, out);
    (void)systems::relationshipAddPoints(sim, "p1", 5, 30, out);
    (void)systems::housingEnsureHome(sim, "p1", 1);
    (void)systems::housingInvite(sim, "p1", "p2");
    const bool p2Allowed = systems::housingCanEnter(sim, sim.players["p2"], "p1");
    (void)systems::housingEnterHome(sim, sim.players["p1"], "p1", out);
    const bool insideOwned = systems::homeOwnerOfMap(sim, sim.players["p1"].position.mapId) == std::optional<std::string>("p1");
    (void)systems::housingLeaveHome(sim, sim.players["p1"], out);

    (void)systems::initiateTradeImpl(sim, "p1", "p2");
    (void)systems::addTradeOfferItemImpl(sim, "p1", 0, 40);
    (void)systems::addTradeOfferItemImpl(sim, "p2", 0, 10);
    (void)systems::lockAndConfirmTradeImpl(sim, "p1", false);
    (void)systems::lockAndConfirmTradeImpl(sim, "p2", false);
    (void)systems::lockAndConfirmTradeImpl(sim, "p1", true);
    (void)systems::lockAndConfirmTradeImpl(sim, "p2", true);

    const auto fv = systems::relationshipView(sim, "p1", 5);
    json res = json::object();
    res["flagOpen"] = systems::worldFlagIsSet(sim, "bridge_open");
    res["relPoints"] = fv.has_value() ? fv->points : 0;
    res["relHearts"] = fv.has_value() ? fv->hearts : 0;
    res["lilies"] = sim.players["p1"].inventory.totalCountOf(20);
    res["p2Allowed"] = p2Allowed;
    res["insideOwned"] = insideOwned;
    res["p1Gold"] = sim.players["p1"].inventory.totalCountOf(1);
    res["p2Gold"] = sim.players["p2"].inventory.totalCountOf(1);
    return res;
}
