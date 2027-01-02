#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/item/ItemRolls.hpp"
#include "morgana/domain/map/FloorGeneration.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr int64_t kLootSeedSalt = 0x10075EEDLL;

map::MapDefinition themedFloorTemplate(const map::MapDefinition& tmpl, const entity::CharacterState& opener) {
    if (!tmpl.generator.has_value()) return tmpl;
    map::MapDefinition result = tmpl;
    const auto& g = *tmpl.generator;
    const map::FloorTheme* theme = nullptr;
    if (!g.themes.empty()) {
        int val = 0;
        if (auto it = opener.variables.find(g.themeVariable); it != opener.variables.end()) val = it->second;
        theme = g.themeFor(val);
    }
    if (theme) {
        result.generator = g.withTheme(*theme);
        if (theme->ambientLightHex.has_value()) result.ambientLightHex = *theme->ambientLightHex;
        if (theme->bgmTrackId.has_value()) result.bgmTrackId = *theme->bgmTrackId;
        if (theme->ambientTrackId.has_value()) result.ambientTrackId = *theme->ambientTrackId;
        if (theme->weather.has_value()) result.weather = *theme->weather;
        if (theme->weatherIntensity.has_value()) result.weatherIntensity = *theme->weatherIntensity;
        if (theme->motes.has_value()) result.motes = theme->motes;
        if (theme->grade.has_value()) result.grade = theme->grade;
    }
    if (result.generator.has_value()) {
        auto& tg = *result.generator;
        if (!tg.bonusLootVariable.empty() && tg.bonusLootMax > 0) {
            auto vit = opener.variables.find(tg.bonusLootVariable);
            if (vit != opener.variables.end() && vit->second > 0) {
                tg.lootMin = tg.bonusLootMin;
                tg.lootMax = tg.bonusLootMax;
            }
        }
    }
    return result;
}

int chosenTier(const map::MapDefinition& tmpl, const entity::CharacterState& opener) {
    if (!tmpl.scaling.has_value()) return 0;
    int requested = 0;
    if (auto it = opener.variables.find(tmpl.scaling->tierVariable); it != opener.variables.end()) {
        requested = it->second;
    }
    return tmpl.scaling->tierFor(requested, opener.level);
}

void scaleInstanceMonsters(
    sim::WorldSimulation& sim,
    int instanceMapId,
    const entity::CharacterState& entering,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto iit = sim.instances.find(instanceMapId);
    if (iit == sim.instances.end()) return;
    const auto inst = iit->second;
    auto tmit = sim.maps.find(inst.templateMapId);
    if (tmit == sim.maps.end() || !tmit->second.scaling.has_value()) return;
    const auto& scaling = *tmit->second.scaling;

    int partyCount = 1;
    int levelSum = entering.level;
    for (const auto& [pid, p] : sim.players) {
        if (p.position.mapId == instanceMapId && pid != entering.id) {
            partyCount += 1;
            levelSum += p.level;
        }
    }
    const int avgLevel = levelSum / partyCount;
    const int tier = inst.tier;
    int depth = 1;
    if (auto rit = sim.activeRuns.find(inst.ownerKey); rit != sim.activeRuns.end()) {
        const auto& run = rit->second;
        const int floor = sim.game.definition().runs.has_value()
            ? sim.game.definition().runs->floorKey(inst.mapId, inst.templateMapId)
            : inst.templateMapId;
        const int visitedCount = static_cast<int>(run.floorsVisited.size()) +
            (run.floorsVisited.contains(floor) ? 0 : 1);
        depth = std::max(run.depth, visitedCount);
    }

    auto nit = sim.mapNpcs.find(instanceMapId);
    if (nit == sim.mapNpcs.end()) return;
    auto pit = sim.players.find(entering.id);
    const bool alreadyHere = (pit != sim.players.end() && pit->second.position.mapId == instanceMapId);
    if (!scaling.tiers.empty() && !alreadyHere) {
        const std::string tierName = (tier >= 0 && tier < static_cast<int>(scaling.tiers.size()))
            ? scaling.tiers[static_cast<size_t>(tier)].name
            : std::string("Normal");
        out.push_back(sim.tellPlayer(entering, "Difficulty: " + tierName + ".", "INFO"));
    }

    const auto& lifeId = sim.game.lifeVitalId();
    for (auto& npc : nit->second) {
        auto dit = sim.npcs.find(npc.npcId);
        if (dit == sim.npcs.end()) continue;
        if (dit->second.behavior != content::NpcBehavior::PASSIVE &&
            dit->second.behavior != content::NpcBehavior::ATTACK_ON_SIGHT) {
            continue;
        }
        const auto scale = scaling.scaleFor(partyCount, avgLevel, dit->second.level, tier, depth);
        if (npc.scale == scale) continue;
        if (!npc.isAlive(lifeId)) {
            npc.scale = scale;
            continue;
        }
        auto vit = npc.vitals.find(lifeId);
        const bool hurt = (vit != npc.vitals.end() && vit->second.cur < vit->second.max);
        if (hurt || npc.targetEntityId.has_value()) continue;
        npc.scale = scale;
        npc.vitals = sim.spawnVitalsForNpc(&dit->second, sim.rolledVariant(npc), scale);
        out.push_back(sim::ev::NpcUpdated{npc});
    }
}

std::optional<map::MapDefinition> openGeneratedFloor(
    sim::WorldSimulation& sim,
    const map::MapDefinition& recipe,
    int id,
    const std::string& key,
    const entity::CharacterState& player
) {
    const auto tmpl = themedFloorTemplate(recipe, player);
    int64_t seed = 0;
    const auto& runs = sim.game.definition().runs;
    bool usedCustom = false;
    if (runs.has_value() && runs->enabled && runs->allowCustomSeed) {
        auto cs = sim.customRunSeeds.find(player.id);
        if (cs != sim.customRunSeeds.end() && cs->second != 0) {
            seed = map::FloorGeneration::mix(cs->second + static_cast<int64_t>(tmpl.id) * 31LL);
            usedCustom = true;
        }
    }
    if (!usedCustom) {
        seed = map::FloorGeneration::mix(
            static_cast<int64_t>(tmpl.id) * 1'000'003LL + static_cast<int64_t>(id) * 7'919LL + sim.currentTick
        );
    }
    auto floor = map::FloorGeneration::generate(tmpl, id, seed);
    sim.registerMap(floor.map);

    if (!floor.loot.empty()) {
        auto& ground = sim.mapGroundItems[id];
        const int64_t baseSeed = (tmpl.generator.has_value() && tmpl.generator->fixedSeed != 0)
            ? tmpl.generator->fixedSeed
            : seed;
        sim::SeededRandomSource lootRng(map::FloorGeneration::mix(baseSeed ^ kLootSeedSalt));
        const int itemLevel = tmpl.generator.has_value() ? tmpl.generator->itemLevel : 1;
        const auto& lootCfg = sim.game.definition().loot;
        const int maxSockets = (sim.game.definition().gearUpgrade.has_value() && sim.game.definition().gearUpgrade->enabled)
            ? sim.game.definition().gearUpgrade->maxSockets
            : 0;
        for (const auto& pile : floor.loot) {
            auto iit = sim.items.find(pile.itemId);
            if (iit == sim.items.end()) continue;
            const auto& def = iit->second;
            if (lootCfg.has_value() && item::ItemRoller::canRoll(def)) {
                for (int n = 0; n < pile.amount; ++n) {
                    const auto rolled = item::ItemRoller::roll(def, itemLevel, &(*lootCfg), lootRng);
                    const auto rolledSockets = item::ItemRoller::rollDropSockets(rolled ? &(*rolled) : nullptr, &(*lootCfg), maxSockets, lootRng);
                    item::ItemStack st;
                    st.itemId = pile.itemId;
                    st.amount = 1;
                    st.rolls = rolled;
                    st.sockets = def.freshSockets();
                    if (st.sockets.empty()) st.sockets = rolledSockets;
                    ground.push_back(entity::MapGroundItem{sim.nextId("loot"), id, pile.x, pile.y, st});
                }
            } else {
                item::ItemStack st;
                st.itemId = pile.itemId;
                st.amount = pile.amount;
                if (pile.amount == 1) st.sockets = def.freshSockets();
                ground.push_back(entity::MapGroundItem{sim.nextId("loot"), id, pile.x, pile.y, st});
            }
        }
    }

    sim::MapInstance inst;
    inst.mapId = id;
    inst.templateMapId = tmpl.id;
    inst.ownerKey = key;
    inst.createdTick = sim.currentTick;
    inst.memberIds = {player.id};
    inst.entryX = floor.entryX;
    inst.entryY = floor.entryY;
    inst.seed = (tmpl.generator.has_value() && tmpl.generator->fixedSeed != 0) ? tmpl.generator->fixedSeed : seed;
    inst.tier = chosenTier(tmpl, player);
    sim.instances[id] = std::move(inst);
    return floor.map;
}

std::optional<map::MapDefinition> instanceFor(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const map::MapDefinition& target,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (!target.instanced || sim::MapInstances::isInstanceId(target.id)) return target;
    if (auto cur = sim.instances.find(player.position.mapId);
        cur != sim.instances.end() && cur->second.templateMapId == target.id) {
        auto mit = sim.maps.find(cur->second.mapId);
        if (mit != sim.maps.end()) return mit->second;
    }

    std::string key;
    if (target.instanceOwner == map::InstanceOwner::GUILD) {
        if (!player.guildId.has_value()) {
            out.push_back(sim::ev::ChatEmitted{
                "SYSTEM", player.position.mapId, "system", "System",
                player.id, target.name + " is for guild members only.", false, "#E2E8F0", "WARNING"
            });
            return std::nullopt;
        }
        key = sim::MapInstances::guildKey(*player.guildId);
    } else {
        key = sim::MapInstances::ownerKey(player);
    }

    int existingId = -1;
    for (const auto& [mid, inst] : sim.instances) {
        if (inst.templateMapId == target.id && inst.ownerKey == key) {
            existingId = mid;
            break;
        }
    }
    if (existingId >= 0) {
        auto& open = sim.instances[existingId];
        if (target.generator.has_value() && open.emptySinceTick.has_value()) {
            const int closedId = open.mapId;
            const int tmplId = open.templateMapId;
            sim.closeInstance(closedId);
            out.push_back(sim::ev::InstanceClosed{closedId, tmplId});
        } else {
            open.memberIds.insert(player.id);
            auto mit = sim.maps.find(open.mapId);
            if (mit != sim.maps.end()) return mit->second;
        }
    }

    if (static_cast<int>(sim.instances.size()) >= sim.instanceSettings.maxInstances) {
        out.push_back(sim::ev::ChatEmitted{
            "SYSTEM", player.position.mapId, "system", "System",
            player.id, target.name + " is full right now. Try again in a minute.", false, "#E2E8F0", "WARNING"
        });
        return std::nullopt;
    }

    const int id = sim.nextInstanceId++;
    if (target.generator.has_value()) return openGeneratedFloor(sim, target, id, key, player);
    auto copy = target;
    copy.id = id;
    sim.registerMap(copy);
    sim::MapInstance inst;
    inst.mapId = id;
    inst.templateMapId = target.id;
    inst.ownerKey = key;
    inst.createdTick = sim.currentTick;
    inst.memberIds = {player.id};
    inst.tier = chosenTier(target, player);
    sim.instances[id] = std::move(inst);
    return copy;
}

class InstancingSystemImpl final : public sim::WarpRouter, public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::INSTANCING);
    }

    std::optional<sim::WarpRoute> route(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const map::MapDefinition& target,
        int /*tileX*/,
        int /*tileY*/,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto dest = instanceFor(sim, player, target, out);
        if (!dest.has_value()) return sim::WarpRouteRefused{};
        if (dest->id == target.id) return std::nullopt;
        if (player.position.mapId != dest->id && sim.instances.contains(dest->id)) {
            scaleInstanceMonsters(sim, dest->id, player, out);
        }
        return sim::WarpRouteTo{*dest};
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeInstancingSystem() {
    static auto inst = std::make_shared<InstancingSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
