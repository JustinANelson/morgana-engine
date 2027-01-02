#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr std::string_view kHomeKeyPrefix = "home:";

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::string homeOwnerKey(std::string_view ownerId) {
    return std::string(kHomeKeyPrefix) + std::string(ownerId);
}

std::set<int>& hydratingMapIds() {
    static std::set<int> ids;
    return ids;
}

bool fitsOnTemplate(const sim::WorldSimulation& sim, const map::MapDefinition& tmpl, const entity::HomeObjectRecord& rec) {
    const spatial::TileCoord tile{rec.tileX, rec.tileY};
    if (!tmpl.isInBounds(tile)) return false;
    const auto* cell = tmpl.getCell(tile);
    if (cell && cell->isBlocked()) return false;
    return sim.game.definition().worldObjects.has_value() && sim.game.definition().worldObjects->kind(rec.kind) != nullptr;
}

void hydrateObjects(
    sim::WorldSimulation& sim, const map::MapDefinition& copy, std::string_view ownerId,
    const std::vector<entity::HomeObjectRecord>& records, std::optional<int> exitX, std::optional<int> exitY
) {
    const auto& woDef = sim.game.definition().worldObjects;
    if (!woDef.has_value()) return;
    hydratingMapIds().insert(copy.id);
    if (exitX.has_value() && exitY.has_value()) {
        const auto* exitKind = woDef->kind("home_exit");
        const spatial::TileCoord exitTile{*exitX, *exitY};
        const auto* cell = copy.getCell(exitTile);
        if (exitKind && copy.isInBounds(exitTile) && (!cell || !cell->isBlocked()) && !sim.worldObjectAt(copy.id, *exitX, *exitY)) {
            entity::WorldObject obj;
            obj.id = sim.nextId("obj");
            obj.kind = "home_exit";
            obj.mapId = copy.id;
            obj.tileX = *exitX;
            obj.tileY = *exitY;
            obj.hp = exitKind->maxHp;
            obj.createdAtTick = sim.effectiveWorldTick();
            sim.storeWorldObject(obj);
        }
    }
    for (const auto& rec : records) {
        const auto* kind = woDef->kind(rec.kind);
        if (!kind || !fitsOnTemplate(sim, copy, rec) || sim.worldObjectAt(copy.id, rec.tileX, rec.tileY)) continue;
        entity::WorldObject obj;
        obj.id = sim.nextId("obj");
        obj.kind = rec.kind;
        obj.mapId = copy.id;
        obj.tileX = rec.tileX;
        obj.tileY = rec.tileY;
        obj.ownerCharacterId = std::string(ownerId);
        obj.hp = kind->maxHp;
        obj.createdAtTick = sim.effectiveWorldTick();
        obj.data = rec.data;
        sim.storeWorldObject(obj);
    }
    hydratingMapIds().erase(copy.id);
}

void ejectUnauthorized(sim::WorldSimulation& sim, std::string_view ownerId, std::vector<sim::WorldSimulationEvent>& out) {
    const std::string key = homeOwnerKey(ownerId);
    const sim::MapInstance* open = nullptr;
    for (const auto& [_, inst] : sim.instances) {
        if (inst.ownerKey == key) { open = &inst; break; }
    }
    if (!open) return;
    const int openMapId = open->mapId;
    std::vector<std::string> inside;
    for (const auto& [id, p] : sim.players) {
        if (p.position.mapId == openMapId) inside.push_back(id);
    }
    for (const auto& vid : inside) {
        auto pit = sim.players.find(vid);
        if (pit == sim.players.end() || housingCanEnter(sim, pit->second, ownerId)) continue;
        const auto outside = sim.outsidePosition(pit->second);
        auto moved = pit->second;
        moved.position = outside;
        moved.instanceReturn = std::nullopt;
        sim.players[vid] = moved;
        out.push_back(sim::ev::PlayerMoved{moved, openMapId, outside.mapId});
        out.push_back(sim::ev::CharacterUpdated{moved});
        out.push_back(sim.tellPlayer(moved, "The homeowner changed access permissions, so you stepped outside.", "WARNING"));
    }
}

class HousingSystemImpl final
    : public sim::GameSystem, public sim::WorldObjectGate, public sim::WorldObjectObserver, public sim::ChatCommandHandler {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::HOUSING); }

    std::optional<std::string> refusal(
        sim::WorldSimulation& sim, const game::WorldObjectKind& kind, int mapId, int, int,
        const std::optional<std::string>& ownerCharacterId
    ) override {
        const auto& housing = sim.game.definition().housing;
        if (!housing.has_value() || !housing->enabled) return std::nullopt;
        const auto ownerId = homeOwnerOfMap(sim, mapId);
        if (!ownerId.has_value()) {
            if (ownerCharacterId.has_value() &&
                std::find(housing->furnitureKinds.begin(), housing->furnitureKinds.end(), kind.id) != housing->furnitureKinds.end()) {
                return "Place furniture inside your house.";
            }
            return std::nullopt;
        }
        if (ownerCharacterId.has_value() && *ownerCharacterId != *ownerId) return "Only the homeowner can decorate here.";
        if (ownerCharacterId.has_value() && !housing->furnitureKinds.empty() &&
            std::find(housing->furnitureKinds.begin(), housing->furnitureKinds.end(), kind.id) == housing->furnitureKinds.end()) {
            return "You cannot place that indoors.";
        }
        if (ownerCharacterId.has_value()) {
            auto hit = sim.homes.find(*ownerId);
            if (hit != sim.homes.end()) {
                const auto* td = housing->tier(hit->second.tier);
                if (td) {
                    int count = 0;
                    for (const auto& o : sim.worldObjectsOn(mapId)) { if (o.ownerCharacterId.has_value()) ++count; }
                    if (count >= td->maxObjects) {
                        return "This home is full (" + std::to_string(count) + "/" + std::to_string(td->maxObjects) + "). Upgrade to place more.";
                    }
                }
            }
        }
        return std::nullopt;
    }

    void onWorldObject(
        sim::WorldSimulation& sim, const entity::WorldObject& obj, sim::WorldObjectChange,
        std::string_view, std::vector<sim::WorldSimulationEvent>&
    ) override {
        if (hydratingMapIds().contains(obj.mapId)) return;
        const auto ownerId = homeOwnerOfMap(sim, obj.mapId);
        if (!ownerId.has_value()) return;
        auto hit = sim.homes.find(*ownerId);
        if (hit == sim.homes.end()) return;
        auto objs = sim.worldObjectsOn(obj.mapId);
        std::sort(objs.begin(), objs.end(), [](const auto& a, const auto& b) {
            if (a.tileY != b.tileY) return a.tileY < b.tileY;
            if (a.tileX != b.tileX) return a.tileX < b.tileX;
            if (a.kind != b.kind) return a.kind < b.kind;
            return a.id < b.id;
        });
        std::vector<entity::HomeObjectRecord> records;
        for (const auto& o : objs) {
            if (o.ownerCharacterId.has_value()) records.push_back(entity::HomeObjectRecord{o.kind, o.tileX, o.tileY, o.data});
        }
        hit->second.objects = std::move(records);
        sim.dirtyHomeOwners.insert(*ownerId);
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "house") return false;
        auto say = [&](std::string text, std::string kind = "INFO") { out.push_back(sim.tellPlayer(player, std::move(text), std::move(kind))); };
        const auto& housing = sim.game.definition().housing;
        if (!housing.has_value() || !housing->enabled) { say("Housing is not enabled here.", "WARNING"); return true; }
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
        if (sub.empty() || sub == "info" || sub == "status") {
            auto hit = sim.homes.find(player.id);
            if (hit == sim.homes.end()) { say("You have not built a house yet. Visit Bram's Workshop to get started."); return true; }
            const auto* td = housing->tier(hit->second.tier);
            const std::string tierName = td ? td->name : ("Tier " + std::to_string(hit->second.tier));
            const int cap = td ? td->maxObjects : 0;
            const char* accStr = hit->second.access == entity::HomeAccessPolicy::OWNER_ONLY ? "OWNER_ONLY"
                : (hit->second.access == entity::HomeAccessPolicy::PUBLIC ? "PUBLIC" : "FRIENDS");
            say(tierName + " (Tier " + std::to_string(hit->second.tier) + ") — Access: " + accStr +
                ", Furniture: " + std::to_string(hit->second.objects.size()) + "/" + std::to_string(cap) +
                ", Invites: " + std::to_string(hit->second.invitedIds.size()));
        } else if (sub == "access") {
            if (!sim.homes.contains(player.id)) { say("You do not own a house yet.", "WARNING"); return true; }
            const std::string arg = parts.size() >= 3 ? lowerCopy(parts[2]) : "";
            entity::HomeAccessPolicy policy;
            const char* policyName = "";
            if (arg == "owner" || arg == "owner_only" || arg == "private") { policy = entity::HomeAccessPolicy::OWNER_ONLY; policyName = "OWNER_ONLY"; }
            else if (arg == "friends" || arg == "friend") { policy = entity::HomeAccessPolicy::FRIENDS; policyName = "FRIENDS"; }
            else if (arg == "public" || arg == "open") { policy = entity::HomeAccessPolicy::PUBLIC; policyName = "PUBLIC"; }
            else { say("Usage: /house access <owner|friends|public>", "WARNING"); return true; }
            (void)housingSetAccess(sim, player.id, policy, out);
            say(std::string("House access set to ") + policyName + ".");
        } else if (sub == "invite" || sub == "uninvite") {
            if (!sim.homes.contains(player.id)) { say("You do not own a house yet.", "WARNING"); return true; }
            const std::string targetName = parts.size() >= 3 ? parts[2] : "";
            const entity::CharacterState* target = nullptr;
            for (const auto& [_, p] : sim.players) { if (equalsIgnoreCase(p.name, targetName)) { target = &p; break; } }
            if (!target) { say("Name a player who is online: /house " + sub + " <name>", "WARNING"); return true; }
            if (sub == "invite") {
                if (target->id == player.id) { say("You already own this house.", "WARNING"); return true; }
                (void)housingInvite(sim, player.id, target->id);
                say(target->name + " is now invited to your house.");
            } else {
                (void)housingUninvite(sim, player.id, target->id, out);
                say(target->name + " was removed from your house invite list.");
            }
        } else if (sub == "leave") {
            if (!housingLeaveHome(sim, player, out)) say("You are not inside a house.", "WARNING");
        } else {
            say("Usage: /house [info] | access <owner|friends|public> | invite <name> | uninvite <name> | leave", "WARNING");
        }
        return true;
    }
};

} // namespace

std::optional<std::string> homeOwnerOfMap(const sim::WorldSimulation& sim, int mapId) {
    auto it = sim.instances.find(mapId);
    if (it == sim.instances.end() || !it->second.ownerKey.starts_with(kHomeKeyPrefix)) return std::nullopt;
    return it->second.ownerKey.substr(kHomeKeyPrefix.size());
}

std::optional<entity::OwnedHome> housingEnsureHome(sim::WorldSimulation& sim, std::string_view ownerId, int tier) {
    const auto& housing = sim.game.definition().housing;
    if (!housing.has_value() || !housing->enabled) return std::nullopt;
    const std::string oid(ownerId);
    if (auto it = sim.homes.find(oid); it != sim.homes.end()) return it->second;
    int chosenTier = tier;
    if (const auto* td = housing->tier(tier)) chosenTier = td->tier;
    else if (!housing->tiers.empty()) {
        chosenTier = housing->tiers[0].tier;
        for (const auto& t : housing->tiers) chosenTier = std::min(chosenTier, t.tier);
    }
    entity::OwnedHome created;
    created.ownerId = oid;
    created.tier = chosenTier;
    created.access = housing->defaultAccess;
    sim.homes[oid] = created;
    sim.dirtyHomeOwners.insert(oid);
    return created;
}

bool housingCanEnter(const sim::WorldSimulation& sim, const entity::CharacterState& visitor, std::string_view ownerId) {
    if (visitor.id == ownerId) return true;
    auto it = sim.homes.find(std::string(ownerId));
    if (it == sim.homes.end()) return false;
    switch (it->second.access) {
        case entity::HomeAccessPolicy::OWNER_ONLY: return false;
        case entity::HomeAccessPolicy::PUBLIC: return true;
        case entity::HomeAccessPolicy::FRIENDS:
            return it->second.invitedIds.contains(visitor.id) || territoryIsAllowedByOwner(sim, ownerId, visitor.id);
    }
    return false;
}

std::pair<bool, std::optional<std::string>> housingEnterHome(
    sim::WorldSimulation& sim, const entity::CharacterState& visitor, std::string_view ownerId,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::HOUSING))) return {false, "Housing is switched off."};
    const auto& housing = sim.game.definition().housing;
    if (!housing.has_value() || !housing->enabled) return {false, "Housing is not enabled."};
    auto hit = sim.homes.find(std::string(ownerId));
    if (hit == sim.homes.end()) return {false, "No house has been built yet."};
    if (!housingCanEnter(sim, visitor, ownerId)) return {false, "That house is locked."};
    const auto* tierDef = housing->tier(hit->second.tier);
    if (!tierDef) return {false, "House tier " + std::to_string(hit->second.tier) + " is not configured."};
    auto tmit = sim.maps.find(tierDef->templateMapId);
    if (tmit == sim.maps.end()) return {false, "House interior map " + std::to_string(tierDef->templateMapId) + " is missing."};

    const std::string key = homeOwnerKey(ownerId);
    int instanceId = -1;
    for (auto& [id, inst] : sim.instances) {
        if (inst.ownerKey == key && inst.templateMapId == tierDef->templateMapId) {
            inst.memberIds.insert(visitor.id);
            inst.emptySinceTick = std::nullopt;
            instanceId = id;
            break;
        }
    }
    if (instanceId < 0) {
        if (static_cast<int>(sim.instances.size()) >= sim.instanceSettings.maxInstances) {
            return {false, tmit->second.name + " is full right now. Try again in a minute."};
        }
        instanceId = sim.nextInstanceId++;
        auto copy = tmit->second;
        copy.id = instanceId;
        sim.registerMap(copy);
        sim.instances[instanceId] = sim::MapInstance{
            instanceId, tmit->second.id, key, sim.effectiveWorldTick(), {visitor.id},
            std::nullopt, tierDef->entryX, tierDef->entryY, 0, 0
        };
        hydrateObjects(sim, copy, ownerId, hit->second.objects, tierDef->entryX, tierDef->entryY + 1);
    }
    auto dmit = sim.maps.find(instanceId);
    if (dmit == sim.maps.end()) return {false, "Could not open house interior."};
    const int oldMap = visitor.position.mapId;
    auto moved = visitor;
    if (!sim::MapInstances::isInstanceId(oldMap)) moved.instanceReturn = visitor.position;
    moved.position = spatial::WorldPosition::fromTile(
        instanceId, std::clamp(tierDef->entryX, 0, dmit->second.width - 1),
        std::clamp(tierDef->entryY, 0, dmit->second.height - 1), spatial::Direction::UP, dmit->second.tileSize
    );
    sim.players[visitor.id] = moved;
    out.push_back(sim::ev::PlayerMoved{moved, oldMap, instanceId});
    out.push_back(sim::ev::CharacterUpdated{moved});
    return {true, std::nullopt};
}

bool housingLeaveHome(sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out) {
    if (!homeOwnerOfMap(sim, player.position.mapId).has_value()) return false;
    const int oldMap = player.position.mapId;
    const auto outside = sim.outsidePosition(player);
    auto moved = player;
    moved.position = outside;
    moved.instanceReturn = std::nullopt;
    sim.players[player.id] = moved;
    out.push_back(sim::ev::PlayerMoved{moved, oldMap, outside.mapId});
    out.push_back(sim::ev::CharacterUpdated{moved});
    return true;
}

bool housingSetAccess(sim::WorldSimulation& sim, std::string_view ownerId, entity::HomeAccessPolicy policy, std::vector<sim::WorldSimulationEvent>& out) {
    const std::string oid(ownerId);
    auto hit = sim.homes.find(oid);
    if (hit == sim.homes.end()) return false;
    if (hit->second.access == policy) return true;
    hit->second.access = policy;
    sim.dirtyHomeOwners.insert(oid);
    ejectUnauthorized(sim, ownerId, out);
    return true;
}

bool housingInvite(sim::WorldSimulation& sim, std::string_view ownerId, std::string_view targetId) {
    const std::string oid(ownerId), tid(targetId);
    auto hit = sim.homes.find(oid);
    if (hit == sim.homes.end() || tid == oid || hit->second.invitedIds.contains(tid)) return false;
    hit->second.invitedIds.insert(tid);
    sim.dirtyHomeOwners.insert(oid);
    return true;
}

bool housingUninvite(sim::WorldSimulation& sim, std::string_view ownerId, std::string_view targetId, std::vector<sim::WorldSimulationEvent>& out) {
    const std::string oid(ownerId), tid(targetId);
    auto hit = sim.homes.find(oid);
    if (hit == sim.homes.end() || hit->second.invitedIds.erase(tid) == 0) return false;
    sim.dirtyHomeOwners.insert(oid);
    ejectUnauthorized(sim, ownerId, out);
    return true;
}

std::pair<bool, std::optional<std::string>> housingUpgradeHome(
    sim::WorldSimulation& sim, std::string_view ownerId, int newTier, std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::HOUSING))) return {false, "Housing is switched off."};
    const auto& housing = sim.game.definition().housing;
    if (!housing.has_value() || !housing->enabled) return {false, "Housing is not enabled."};
    const std::string oid(ownerId);
    auto hit = sim.homes.find(oid);
    if (hit == sim.homes.end()) return {false, "No house has been built yet."};
    if (newTier <= hit->second.tier) return {false, "House is already at tier " + std::to_string(hit->second.tier) + "."};
    const auto* tierDef = housing->tier(newTier);
    if (!tierDef) return {false, "House tier " + std::to_string(newTier) + " is not configured."};
    auto tmit = sim.maps.find(tierDef->templateMapId);
    if (tmit == sim.maps.end()) return {false, "House interior map " + std::to_string(tierDef->templateMapId) + " is missing."};

    std::vector<entity::HomeObjectRecord> kept;
    for (const auto& rec : hit->second.objects) {
        if (fitsOnTemplate(sim, tmit->second, rec)) kept.push_back(rec);
    }
    hit->second.tier = newTier;
    hit->second.objects = kept;
    sim.dirtyHomeOwners.insert(oid);

    const std::string key = homeOwnerKey(ownerId);
    int openId = -1;
    int openTmplId = 0;
    std::set<std::string> members;
    for (const auto& [id, inst] : sim.instances) {
        if (inst.ownerKey == key) { openId = id; openTmplId = inst.templateMapId; members = inst.memberIds; break; }
    }
    if (openId >= 0) {
        const int newId = sim.nextInstanceId++;
        auto copy = tmit->second;
        copy.id = newId;
        sim.registerMap(copy);
        sim.instances[newId] = sim::MapInstance{
            newId, tmit->second.id, key, sim.effectiveWorldTick(), members,
            std::nullopt, tierDef->entryX, tierDef->entryY, 0, 0
        };
        hydrateObjects(sim, copy, ownerId, kept, tierDef->entryX, tierDef->entryY + 1);
        const int x = std::clamp(tierDef->entryX, 0, copy.width - 1);
        const int y = std::clamp(tierDef->entryY, 0, copy.height - 1);
        for (auto& [_, p] : sim.players) {
            if (p.position.mapId != openId) continue;
            p.position = spatial::WorldPosition::fromTile(newId, x, y, p.position.direction, copy.tileSize);
            out.push_back(sim::ev::PlayerMoved{p, openId, newId});
            out.push_back(sim::ev::CharacterUpdated{p});
            out.push_back(sim.tellPlayer(p, "Your house has been upgraded to " + tierDef->name + "!", "INFO"));
        }
        sim.closeInstance(openId);
        out.push_back(sim::ev::InstanceClosed{openId, openTmplId});
    }
    return {true, std::nullopt};
}

std::shared_ptr<sim::SystemObject> makeHousingSystem() {
    static auto inst = std::make_shared<HousingSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
