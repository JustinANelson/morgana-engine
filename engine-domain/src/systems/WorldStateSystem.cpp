#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/game/GameProgressionRules.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool isOnlyLightSources(const map::MapCell& cell) {
    if (!cell.attribute.is<map::tile_attr::None>() &&
        !cell.attribute.is<map::tile_attr::LightSource>()) {
        return false;
    }
    for (const auto& ex : cell.extraAttributes) {
        if (!ex.is<map::tile_attr::LightSource>()) return false;
    }
    return true;
}

bool hasSiegeWeaponType(const std::vector<std::string>& types, std::string_view w) {
    for (const auto& t : types) {
        if (t == w) return true;
    }
    return false;
}

class WorldStateSystemImpl final
    : public sim::ItemUseHandler,
      public sim::ChatCommandHandler,
      public sim::TickParticipant,
      public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::WORLD_STATE);
    }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        if (!sim.systemOn(key())) return;
        const int64_t now = sim.effectiveWorldTick();
        const auto& woDef = sim.game.definition().worldObjects;
        if (woDef.has_value() && !woDef->kinds.empty() && !sim.worldObjects.empty()) {
            std::vector<int> mapIds;
            mapIds.reserve(sim.worldObjects.size());
            for (const auto& [mid, _] : sim.worldObjects) mapIds.push_back(mid);
            for (const auto& kind : woDef->kinds) {
                if (kind.tickIntervalTicks <= 0 || !kind.behavior.has_value()) continue;
                for (const int mapId : mapIds) {
                    const auto snapshot = sim.worldObjectsOfKind(mapId, kind.id);
                    for (const auto& obj : snapshot) {
                        const int64_t elapsed = now - obj.createdAtTick;
                        if (elapsed > 0 && elapsed % kind.tickIntervalTicks == 0) {
                            runObjectBehavior(sim, obj, kind, *kind.behavior, out);
                        }
                    }
                }
            }
        }
        for (auto* handler : sim.worldObjectTickHandlers) {
            if (!handler) continue;
            if (auto* gs = dynamic_cast<sim::GameSystem*>(handler); gs && !sim.systemOn(gs->key())) continue;
            handler->tickObjects(sim, out);
        }
    }

    bool use(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        int slotIndex,
        const item::ItemDefinition& item,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (item.placesObject.empty()) return false;
        const auto facing = player.position.tileCoord().step(player.position.direction);
        const auto result = worldStatePlace(
            sim, item.placesObject, player.position.mapId, facing.x, facing.y,
            player.id, player.guildId.has_value() ? std::optional<std::string_view>(*player.guildId) : std::nullopt,
            {}, out
        );
        if (const auto* ref = std::get_if<sim::WorldObjectRefused>(&result)) {
            out.push_back(sim.tellPlayer(player, ref->reason, "WARNING"));
            return true;
        }
        auto pit = sim.players.find(player.id);
        if (pit == sim.players.end()) return true;
        auto removed = pit->second.inventory.removeFromSlot(slotIndex, 1);
        if (!removed.has_value()) return true;
        pit->second.inventory = std::move(removed->first);
        out.push_back(sim::ev::CharacterUpdated{pit->second});
        out.push_back(sim::ev::ItemUsed{pit->second.id, item.id, slotIndex});
        return true;
    }

    bool handle(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const std::vector<std::string>& parts,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "object") return false;
        const auto facing = player.position.tileCoord().step(player.position.direction);
        const auto* here = sim.worldObjectAt(player.position.mapId, facing.x, facing.y);
        const std::string sub = parts.size() > 1 ? lowerCopy(parts[1]) : "";
        if (sub.empty() || sub == "look") {
            if (!here) {
                out.push_back(sim.tellPlayer(player, "There is nothing built in front of you.", "INFO"));
            } else {
                const auto& woDef = sim.game.definition().worldObjects;
                const auto* kind = woDef.has_value() ? woDef->kind(here->kind) : nullptr;
                std::string text = (kind ? kind->displayName() : here->kind) + ": " +
                    std::to_string(here->hp) + "/" + std::to_string(kind ? kind->maxHp : here->hp) + " HP";
                if (here->ownerCharacterId.has_value()) {
                    auto oit = sim.players.find(*here->ownerCharacterId);
                    if (oit != sim.players.end()) text += ", built by " + oit->second.name;
                }
                out.push_back(sim.tellPlayer(player, std::move(text), "INFO"));
            }
        } else if (sub == "remove") {
            if (!here) {
                out.push_back(sim.tellPlayer(player, "There is nothing built in front of you.", "WARNING"));
                return true;
            }
            const auto homeOwner = homeOwnerOfMap(sim, player.position.mapId);
            const bool isAdmin = access::hasPermission(player.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE);
            const bool mayRemove = homeOwner.has_value()
                ? (*homeOwner == player.id || isAdmin)
                : (here->ownerCharacterId == player.id || isAdmin);
            if (!mayRemove) {
                out.push_back(sim.tellPlayer(player, "That is not yours to take down.", "WARNING"));
            } else {
                const std::string idCopy = here->id;
                (void)worldStateRemove(sim, idCopy, "removed", out);
                out.push_back(sim.tellPlayer(player, "Taken down.", "INFO"));
            }
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /object [look] | remove (the object you are facing)", "WARNING"));
        }
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeWorldStateSystem() {
    static auto inst = std::make_shared<WorldStateSystemImpl>();
    return inst;
}

sim::WorldObjectResult worldStatePlace(
    sim::WorldSimulation& sim,
    std::string_view kindId,
    int mapId,
    int tileX,
    int tileY,
    std::optional<std::string_view> ownerCharacterId,
    std::optional<std::string_view> ownerGuildId,
    const std::map<std::string, std::string>& data,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::WORLD_STATE))) {
        return sim::WorldObjectRefused{"Building is switched off."};
    }
    const auto& woDef = sim.game.definition().worldObjects;
    if (!woDef.has_value()) {
        return sim::WorldObjectRefused{"Nothing can be built here."};
    }
    const auto* kind = woDef->kind(kindId);
    if (!kind) {
        return sim::WorldObjectRefused{"Nothing is known as '" + std::string(kindId) + "'."};
    }
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) {
        return sim::WorldObjectRefused{"There is no such place."};
    }
    const auto& map = mit->second;
    const auto& lifeId = sim.game.lifeVitalId();
    for (const auto& tile : kind->footprintTiles(tileX, tileY)) {
        if (!map.isInBounds(tile)) return sim::WorldObjectRefused{"That is outside the map."};
        const auto* cell = map.getCell(tile.x, tile.y);
        if (cell && !isOnlyLightSources(*cell)) {
            return sim::WorldObjectRefused{"You cannot build on that."};
        }
        if (sim.worldObjectAt(mapId, tile.x, tile.y) != nullptr) {
            return sim::WorldObjectRefused{"Something is already built there."};
        }
        if (kind->blocksMovement) {
            bool occupied = false;
            for (const auto& [_, p] : sim.players) {
                if (p.position.mapId == mapId && p.position.tileX == tile.x && p.position.tileY == tile.y) {
                    occupied = true;
                    break;
                }
            }
            if (!occupied) {
                auto nit = sim.mapNpcs.find(mapId);
                if (nit != sim.mapNpcs.end()) {
                    for (const auto& n : nit->second) {
                        if (n.isAlive(lifeId) && sim.npcOccupiesTile(n, tile.x, tile.y)) {
                            occupied = true;
                            break;
                        }
                    }
                }
            }
            if (occupied) return sim::WorldObjectRefused{"Someone is standing there."};
        }
    }
    auto oit = sim.worldObjects.find(mapId);
    if (oit != sim.worldObjects.end() && static_cast<int>(oit->second.size()) >= woDef->maxPerMap) {
        return sim::WorldObjectRefused{"This place cannot hold anything more."};
    }
    const std::optional<std::string> ownerStr = ownerCharacterId.has_value() ? std::optional<std::string>(std::string(*ownerCharacterId)) : std::nullopt;
    for (auto* gate : sim.worldObjectGates) {
        if (!gate) continue;
        if (auto* gs = dynamic_cast<sim::GameSystem*>(gate); gs && !sim.systemOn(gs->key())) continue;
        if (auto refusal = gate->refusal(sim, *kind, mapId, tileX, tileY, ownerStr)) {
            return sim::WorldObjectRefused{*refusal};
        }
    }
    entity::WorldObject obj;
    obj.id = sim.nextId("obj");
    obj.kind = std::string(kindId);
    obj.mapId = mapId;
    obj.tileX = tileX;
    obj.tileY = tileY;
    if (ownerCharacterId.has_value()) obj.ownerCharacterId = std::string(*ownerCharacterId);
    if (ownerGuildId.has_value()) obj.ownerGuildId = std::string(*ownerGuildId);
    obj.hp = kind->maxHp;
    obj.createdAtTick = sim.effectiveWorldTick();
    obj.data = data;
    sim.storeWorldObject(obj);
    out.push_back(sim::ev::WorldObjectsChanged{mapId, {obj}, {}});
    sim.notifyWorldObject(obj, sim::WorldObjectChange::PLACED, "placed", out);
    return sim::WorldObjectPlaced{obj};
}

bool worldStateRemove(
    sim::WorldSimulation& sim,
    std::string_view id,
    std::string_view reason,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto* existing = sim.worldObject(id);
    if (!existing) return false;
    const entity::WorldObject copy = *existing;
    sim.eraseWorldObject(copy);
    out.push_back(sim::ev::WorldObjectsChanged{copy.mapId, {}, {copy.id}});
    sim.notifyWorldObject(copy, sim::WorldObjectChange::REMOVED, reason, out);
    return true;
}

bool worldStateDamage(
    sim::WorldSimulation& sim,
    std::string_view id,
    int amount,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto* existing = sim.worldObject(id);
    if (!existing || amount <= 0) return false;
    const int left = std::max(0, existing->hp - amount);
    if (left == 0) return worldStateRemove(sim, id, "destroyed", out);
    entity::WorldObject hurt = *existing;
    hurt.hp = left;
    sim.storeWorldObject(hurt);
    out.push_back(sim::ev::WorldObjectsChanged{hurt.mapId, {hurt}, {}});
    sim.notifyWorldObject(hurt, sim::WorldObjectChange::CHANGED, "damaged", out);
    return true;
}

bool worldStateHeal(
    sim::WorldSimulation& sim,
    std::string_view id,
    int amount,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto* existing = sim.worldObject(id);
    if (!existing || amount <= 0) return false;
    const auto& woDef = sim.game.definition().worldObjects;
    const auto* kind = woDef.has_value() ? woDef->kind(existing->kind) : nullptr;
    const int maxHp = kind ? kind->maxHp : existing->hp;
    const int next = std::min(maxHp, existing->hp + amount);
    if (next == existing->hp) return true;
    entity::WorldObject healed = *existing;
    healed.hp = next;
    sim.storeWorldObject(healed);
    out.push_back(sim::ev::WorldObjectsChanged{healed.mapId, {healed}, {}});
    sim.notifyWorldObject(healed, sim::WorldObjectChange::CHANGED, "healed", out);
    return true;
}

bool worldStateSetData(
    sim::WorldSimulation& sim,
    std::string_view id,
    const std::map<std::string, std::string>& data,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto* existing = sim.worldObject(id);
    if (!existing) return false;
    if (existing->data == data) return true;
    entity::WorldObject changed = *existing;
    changed.data = data;
    sim.storeWorldObject(changed);
    out.push_back(sim::ev::WorldObjectsChanged{changed.mapId, {changed}, {}});
    sim.notifyWorldObject(changed, sim::WorldObjectChange::CHANGED, "data", out);
    return true;
}

bool worldStateInteract(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const entity::WorldObject& obj,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::WORLD_STATE))) return false;
    const auto& woDef = sim.game.definition().worldObjects;
    const auto* kind = woDef.has_value() ? woDef->kind(obj.kind) : nullptr;
    if (!kind) return false;
    for (auto* sys : sim.worldObjectInteractions) {
        if (!sys) continue;
        if (auto* gs = dynamic_cast<sim::GameSystem*>(sys); gs && !sim.systemOn(gs->key())) continue;
        if (auto refusal = sys->interactionRefusal(sim, player, obj, *kind)) {
            out.push_back(sim.tellPlayer(player, *refusal, "WARNING"));
            return true;
        }
    }
    for (auto* sys : sim.worldObjectInteractions) {
        if (!sys) continue;
        if (auto* gs = dynamic_cast<sim::GameSystem*>(sys); gs && !sim.systemOn(gs->key())) continue;
        auto pit = sim.players.find(player.id);
        if (pit == sim.players.end()) return true;
        if (sys->interact(sim, pit->second, obj, *kind, out)) return true;
    }
    return false;
}

bool worldStateStrike(
    sim::WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::WorldObject& obj,
    int rawDamage,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::WORLD_STATE)) || rawDamage <= 0) return false;
    const auto& woDef = sim.game.definition().worldObjects;
    if (!woDef.has_value()) return false;
    const auto* kind = woDef->kind(obj.kind);
    if (!kind || !kind->attackable) return false;
    for (auto* gate : sim.worldObjectDamageGates) {
        if (!gate) continue;
        if (auto* gs = dynamic_cast<sim::GameSystem*>(gate); gs && !sim.systemOn(gs->key())) continue;
        if (auto refusal = gate->damageRefusal(sim, attacker, obj, *kind)) {
            if (!refusal->empty()) out.push_back(sim.tellPlayer(attacker, *refusal, "WARNING"));
            return true;
        }
    }
    const auto rules = sim.game.definition().gearRules();
    const auto weapon = attacker.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
    std::string weaponType;
    if (weapon.has_value()) {
        auto iit = sim.items.find(weapon->itemId);
        if (iit != sim.items.end()) weaponType = iit->second.weaponType;
    }
    const int percent = (!weaponType.empty() && hasSiegeWeaponType(woDef->siegeWeaponTypes, weaponType))
        ? kind->siegeDamagePercent
        : kind->weaponDamagePercent;
    const int dealt = std::max(1, static_cast<int>((static_cast<int64_t>(rawDamage) * percent) / 100LL));
    out.push_back(sim::ev::FloatingTextEmitted{
        obj.mapId, obj.tileX, obj.tileY, "-" + std::to_string(dealt), "DAMAGE", "#F59E0B"
    });
    (void)worldStateDamage(sim, obj.id, dealt, out);
    return true;
}

int worldStatePlainHitDamage(const sim::WorldSimulation& sim, const entity::CharacterState& player) {
    const auto attrs = player.effectiveAttributes(sim.game.toCore(), sim.items);
    const auto rules = sim.game.definition().gearRules();
    const auto weapon = player.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
    const int64_t weaponDamage =
        static_cast<int64_t>(player.equipment.weaponBaseDamage(weapon ? &(*weapon) : nullptr, sim.items, rules)) +
        static_cast<int64_t>(player.equipment.rolledAttackDamage(sim.items, rules)) +
        static_cast<int64_t>(game::BuildBonuses::attackDamageBonus(player, sim.game.definition()));
    std::map<std::string, int> defender;
    for (const auto& a : sim.game.definition().attributes) defender[a.id] = a.base;
    return std::max(1, static_cast<int>(sim.game.toCore().meleeDamage(attrs, defender, weaponDamage, 0, false)));
}

} // namespace morgana::domain::systems
