#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr std::string_view kPetPrefix = "pet-";

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool containsIgnoreCase(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) return true;
    const std::string h = lowerCopy(haystack);
    const std::string n = lowerCopy(needle);
    return h.find(n) != std::string::npos;
}

std::string petInstanceId(std::string_view ownerId) {
    return std::string(kPetPrefix) + std::string(ownerId);
}

std::map<std::string, stats::VitalState> deadPetLife(const sim::WorldSimulation& sim, const entity::MapNpcInstance& pet) {
    auto v = pet.vitals;
    const auto& lifeId = sim.game.lifeVitalId();
    auto it = v.find(lifeId);
    v[lifeId] = stats::VitalState{0, it != v.end() ? it->second.max : 1};
    return v;
}

int petDamage(const content::NpcDefinition& def, int level) {
    if (!def.pet.has_value()) return 0;
    const int64_t dmg = static_cast<int64_t>(def.attackDamage) * (100 + std::max(0, level - 1) * def.pet->damagePerLevelPercent) / 100;
    return std::max(1, static_cast<int>(dmg));
}

std::optional<entity::MapNpcInstance> petOf(const sim::WorldSimulation& sim, std::string_view ownerId) {
    const std::string pid = petInstanceId(ownerId);
    for (const auto& [_, list] : sim.mapNpcs) {
        for (const auto& n : list) {
            if (n.instanceId == pid) return n;
        }
    }
    return std::nullopt;
}

entity::MapNpcInstance placePet(
    sim::WorldSimulation& sim, const entity::CharacterState& owner,
    const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    const int ox = owner.position.tileX, oy = owner.position.tileY;
    const std::pair<int, int> offsets[] = {{-1, 0}, {1, 0}, {0, 1}, {0, -1}, {-1, 1}, {1, 1}};
    std::pair<int, int> spot{ox, oy};
    for (const auto& [dx, dy] : offsets) {
        const int x = ox + dx, y = oy + dy;
        const auto* c = map.getCell(x, y);
        if (map.isInBounds(x, y) && (!c || !c->isBlocked())) { spot = {x, y}; break; }
    }
    auto stIt = owner.pets.find(def.id);
    entity::MapNpcInstance pet;
    pet.instanceId = petInstanceId(owner.id);
    pet.spawnSlotIndex = -1;
    pet.npcId = def.id;
    pet.mapId = map.id;
    pet.tileX = spot.first;
    pet.tileY = spot.second;
    pet.homeX = spot.first;
    pet.homeY = spot.second;
    pet.vitals = sim.spawnVitalsForNpc(&def, std::nullopt);
    pet.ownerId = owner.id;
    pet.displayName = stIt != owner.pets.end() ? stIt->second.name : "";
    sim.mapNpcs[map.id].push_back(pet);
    out.push_back(sim::ev::NpcUpdated{pet});
    return pet;
}

void stepPet(
    sim::WorldSimulation& sim, const entity::CharacterState& owner, entity::MapNpcInstance pet,
    const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    if (!def.pet.has_value()) return;
    auto& list = sim.mapNpcs[pet.mapId];
    auto stIt = owner.pets.find(def.id);
    const std::string name = stIt != owner.pets.end() ? stIt->second.name : "";
    if (pet.displayName != name) {
        pet.displayName = name;
        for (auto& n : list) { if (n.instanceId == pet.instanceId) { n = pet; break; } }
        out.push_back(sim::ev::NpcUpdated{pet});
    }
    auto dist = [&](int x, int y) { return std::abs(pet.tileX - x) + std::abs(pet.tileY - y); };

    const entity::MapNpcInstance* foe = nullptr;
    if (def.pet->fights) {
        int bestD = 999999;
        for (const auto& n : list) {
            if (!sim.isHostileNpc(n) || n.targetEntityId != owner.id) continue;
            const int d = dist(n.tileX, n.tileY);
            if (d <= 8 && (!foe || d < bestD || (d == bestD && n.instanceId < foe->instanceId))) {
                foe = &n; bestD = d;
            }
        }
    }
    const int tx = foe ? foe->tileX : owner.position.tileX;
    const int ty = foe ? foe->tileY : owner.position.tileY;
    const int wanted = foe ? 1 : std::max(1, def.pet->followDistance);
    if (dist(owner.position.tileX, owner.position.tileY) > 14 && !foe) {
        auto dead = pet;
        dead.vitals = deadPetLife(sim, pet);
        dead.respawnAtTick = 0;
        list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& n) { return n.instanceId == pet.instanceId; }), list.end());
        out.push_back(sim::ev::NpcUpdated{dead});
        (void)placePet(sim, owner, def, map, out);
        return;
    }
    if (foe && dist(foe->tileX, foe->tileY) == 1) {
        if (sim.currentTick - pet.lastAttackTick >= def.attackSpeedTicks) {
            const entity::MapNpcInstance foeCopy = *foe;
            if (auto d = spatial::directionFromDelta(foeCopy.tileX - pet.tileX, foeCopy.tileY - pet.tileY)) pet.direction = *d;
            pet.lastAttackTick = sim.currentTick;
            for (auto& n : list) { if (n.instanceId == pet.instanceId) { n = pet; break; } }
            out.push_back(sim::ev::NpcUpdated{pet});
            const int level = stIt != owner.pets.end() ? stIt->second.level : 1;
            sim::applyDamageToNpc(sim, owner, foeCopy, petDamage(def, level), false, out);
        }
        return;
    }
    if (dist(tx, ty) > wanted && sim.currentTick - pet.lastMoveTick >= std::max(4, def.moveSpeedTicks)) {
        const int dx = std::clamp(tx - pet.tileX, -1, 1);
        const int dy = std::clamp(ty - pet.tileY, -1, 1);
        const spatial::TileCoord here{pet.tileX, pet.tileY};
        const spatial::Direction cands[4] = {
            spatial::directionFromDelta(dx, 0).value_or(spatial::Direction::RIGHT),
            spatial::directionFromDelta(0, dy).value_or(spatial::Direction::DOWN),
            spatial::Direction::UP, spatial::Direction::LEFT
        };
        for (const auto dir : cands) {
            const spatial::TileCoord next{here.x + spatial::directionDx(dir), here.y + spatial::directionDy(dir)};
            if (next.x == owner.position.tileX && next.y == owner.position.tileY) continue;
            if (std::abs(next.x - tx) + std::abs(next.y - ty) >= dist(tx, ty)) continue;
            bool occ = false;
            for (const auto& n : list) { if (n.instanceId != pet.instanceId && n.isAlive() && n.tileX == next.x && n.tileY == next.y) { occ = true; break; } }
            if (!occ && sim::canNpcStepTo(sim, map, here, next, dir)) {
                pet.tileX = next.x;
                pet.tileY = next.y;
                pet.direction = dir;
                pet.lastMoveTick = sim.currentTick;
                for (auto& n : list) { if (n.instanceId == pet.instanceId) { n = pet; break; } }
                out.push_back(sim::ev::NpcUpdated{pet});
                break;
            }
        }
    }
}

class PetSystemImpl final
    : public sim::TickParticipant, public sim::ChatCommandHandler, public sim::ItemUseHandler,
      public sim::KillObserver, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::PETS); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        for (auto& [_, list] : sim.mapNpcs) {
            std::vector<entity::MapNpcInstance> kept;
            kept.reserve(list.size());
            for (const auto& n : list) {
                bool stale = false;
                if (n.ownerId.has_value() && n.instanceId.starts_with(kPetPrefix)) {
                    auto oit = sim.players.find(*n.ownerId);
                    if (oit == sim.players.end() || oit->second.activePetNpcId != n.npcId) stale = true;
                }
                if (stale) {
                    auto dead = n;
                    dead.vitals = deadPetLife(sim, n);
                    dead.respawnAtTick = 0;
                    out.push_back(sim::ev::NpcUpdated{dead});
                } else {
                    kept.push_back(n);
                }
            }
            list = std::move(kept);
        }
        std::vector<std::string> ownerIds;
        for (const auto& [id, p] : sim.players) {
            if (p.activePetNpcId != 0) ownerIds.push_back(id);
        }
        for (const auto& oid : ownerIds) {
            auto oit = sim.players.find(oid);
            if (oit == sim.players.end()) continue;
            const auto owner = oit->second;
            auto nit = sim.npcs.find(owner.activePetNpcId);
            if (nit == sim.npcs.end() || !nit->second.pet.has_value()) continue;
            auto mit = sim.maps.find(owner.position.mapId);
            if (mit == sim.maps.end()) continue;
            auto pet = petOf(sim, owner.id);
            if (pet.has_value() && pet->mapId != owner.position.mapId) {
                auto& oldList = sim.mapNpcs[pet->mapId];
                oldList.erase(std::remove_if(oldList.begin(), oldList.end(), [&](const auto& n) { return n.instanceId == pet->instanceId; }), oldList.end());
                auto dead = *pet;
                dead.vitals = deadPetLife(sim, *pet);
                dead.respawnAtTick = 0;
                out.push_back(sim::ev::NpcUpdated{dead});
                pet = std::nullopt;
            }
            if (!pet.has_value()) (void)placePet(sim, owner, nit->second, mit->second, out);
            else stepPet(sim, owner, *pet, nit->second, mit->second, out);
        }
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "pet") return false;
        auto label = [&](int id) {
            auto nit = sim.npcs.find(id);
            const std::string kind = nit != sim.npcs.end() ? nit->second.name : ("pet " + std::to_string(id));
            auto sit = player.pets.find(id);
            if (sit == player.pets.end()) return kind;
            return (!sit->second.name.empty() ? (sit->second.name + " the " + kind) : kind) + " (level " + std::to_string(sit->second.level) + ")";
        };
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "list";
        if (sub == "list") {
            if (player.pets.empty()) {
                out.push_back(sim.tellPlayer(player, "You have no pets. Pet whistles are sold by pet handlers.", "INFO"));
            } else {
                std::string msg = "Your pets: ";
                bool first = true;
                for (const auto& [id, _] : player.pets) {
                    if (!first) msg += "; ";
                    msg += label(id) + (id == player.activePetNpcId ? " [with you]" : "");
                    first = false;
                }
                msg += ". /pet summon <name>, /pet dismiss";
                out.push_back(sim.tellPlayer(player, msg, "INFO"));
            }
        } else if (sub == "summon") {
            std::string want;
            for (size_t i = 2; i < parts.size(); ++i) { if (!want.empty()) want.push_back(' '); want += parts[i]; }
            std::optional<int> id;
            for (const auto& [k, _] : player.pets) { if (std::to_string(k) == want) { id = k; break; } }
            if (!id.has_value() && !want.empty()) {
                for (const auto& [k, st] : player.pets) {
                    auto nit = sim.npcs.find(k);
                    if ((nit != sim.npcs.end() && containsIgnoreCase(nit->second.name, want)) || containsIgnoreCase(st.name, want)) {
                        id = k; break;
                    }
                }
            }
            if (!id.has_value() && want.empty() && player.pets.size() == 1) id = player.pets.begin()->first;
            if (!id.has_value()) out.push_back(sim.tellPlayer(player, "Name one of your pets: /pet summon <name>.", "WARNING"));
            else {
                auto next = player;
                next.activePetNpcId = *id;
                sim.players[player.id] = next;
                out.push_back(sim.tellPlayer(next, label(*id) + " comes to your side.", "INFO"));
                out.push_back(sim::ev::CharacterUpdated{next});
            }
        } else if (sub == "dismiss") {
            if (player.activePetNpcId == 0) out.push_back(sim.tellPlayer(player, "You have no pet with you.", "WARNING"));
            else {
                const int oldId = player.activePetNpcId;
                auto next = player;
                next.activePetNpcId = 0;
                sim.players[player.id] = next;
                out.push_back(sim.tellPlayer(next, label(oldId) + " goes home.", "INFO"));
                out.push_back(sim::ev::CharacterUpdated{next});
            }
        } else if (sub == "name") {
            std::string name;
            for (size_t i = 2; i < parts.size(); ++i) { if (!name.empty()) name.push_back(' '); name += parts[i]; }
            if (name.size() > 16) name.resize(16);
            if (player.activePetNpcId == 0 || name.empty()) {
                out.push_back(sim.tellPlayer(player, "Summon a pet, then /pet name <new name>.", "WARNING"));
            } else {
                auto next = player;
                next.pets[player.activePetNpcId].name = name;
                sim.players[player.id] = next;
                out.push_back(sim.tellPlayer(next, "Your pet is now called " + name + ".", "GOOD"));
                out.push_back(sim::ev::CharacterUpdated{next});
            }
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /pet [list] | summon <name> | dismiss | name <new name>", "WARNING"));
        }
        return true;
    }

    void onKillReward(
        sim::WorldSimulation& sim, const entity::CharacterState& killer, int64_t xpReward,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        auto pit = sim.players.find(killer.id);
        if (pit == sim.players.end() || pit->second.activePetNpcId == 0) return;
        const int id = pit->second.activePetNpcId;
        auto nit = sim.npcs.find(id);
        if (nit == sim.npcs.end() || !nit->second.pet.has_value()) return;
        const auto& traits = *nit->second.pet;
        auto sit = pit->second.pets.find(id);
        if (sit == pit->second.pets.end() || sit->second.level >= traits.maxLevel) return;
        int xp = sit->second.xp + std::max(1, static_cast<int>(xpReward * traits.xpSharePercent / 100));
        int level = sit->second.level;
        bool grew = false;
        while (level < traits.maxLevel && xp >= level * traits.xpPerLevel) {
            xp -= level * traits.xpPerLevel;
            ++level;
            grew = true;
        }
        if (level >= traits.maxLevel) xp = 0;
        sit->second.level = level;
        sit->second.xp = xp;
        if (grew) {
            out.push_back(sim.tellPlayer(pit->second, nit->second.name + " reached level " + std::to_string(level) + "!", "GOOD"));
            out.push_back(sim::ev::CharacterUpdated{pit->second});
        }
    }

    bool use(
        sim::WorldSimulation& sim, const entity::CharacterState& player, int slotIndex,
        const item::ItemDefinition& itemDef, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (itemDef.type != item::ItemType::CONSUMABLE || itemDef.adoptPetNpcId <= 0) return false;
        auto nit = sim.npcs.find(itemDef.adoptPetNpcId);
        if (nit == sim.npcs.end() || !nit->second.pet.has_value()) {
            out.push_back(sim.tellPlayer(player, "Nothing happens.", "WARNING"));
            return true;
        }
        if (player.pets.contains(itemDef.adoptPetNpcId)) {
            out.push_back(sim.tellPlayer(player, "You already have " + nit->second.name + ".", "WARNING"));
            return true;
        }
        auto rem = player.inventory.removeFromSlot(slotIndex, 1);
        if (!rem.has_value()) return true;
        auto next = player;
        next.inventory = std::move(rem->first);
        next.pets[nit->second.id] = entity::PetState{};
        next.activePetNpcId = nit->second.id;
        sim.players[player.id] = next;
        out.push_back(sim.tellPlayer(next, nit->second.name + " joins you! /pet shows your pets.", "GOOD"));
        out.push_back(sim::ev::CharacterUpdated{next});
        out.push_back(sim::ev::ItemUsed{player.id, itemDef.id, slotIndex});
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makePetSystem() {
    static auto inst = std::make_shared<PetSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
