#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/script/ScriptContentTree.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"

#include <algorithm>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

template <typename E>
std::string enumName(E value) {
    for (const auto& e : schema::EnumTraits<E>::entries()) {
        if (e.value == value) return e.name;
    }
    return {};
}

class WorldSimulationScriptViewImpl final : public script::ScriptWorldView {
public:
    explicit WorldSimulationScriptViewImpl(WorldSimulation& sim) : sim_(sim) {}

    int64_t currentTick() const override { return sim_.effectiveWorldTick(); }
    std::optional<game::ClockTime> clock() const override { return sim_.clockNow(); }
    int64_t wallClockMillis() const override { return sim_.wallClockMillis; }

    std::vector<script::ScriptObjectSnapshot> worldObjectsOnMap(int mapId) const override {
        auto list = sim_.worldObjectsOn(mapId);
        std::sort(list.begin(), list.end(), [](const entity::WorldObject& a, const entity::WorldObject& b) {
            return a.id < b.id;
        });
        std::vector<script::ScriptObjectSnapshot> out;
        out.reserve(list.size());
        for (const auto& o : list) out.push_back(snapshotOf(o));
        return out;
    }

    std::optional<script::ScriptObjectSnapshot> getWorldObject(std::string_view id) const override {
        const auto* o = sim_.worldObject(id);
        return o ? std::optional<script::ScriptObjectSnapshot>(snapshotOf(*o)) : std::nullopt;
    }

    std::vector<script::ScriptObjectSnapshot> worldObjectsNear(int mapId, int x, int y, int radius) const override {
        auto distOf = [&](const entity::WorldObject& o) {
            const auto* wo = sim_.game.definition().worldObjects.has_value() ? &(*sim_.game.definition().worldObjects) : nullptr;
            const auto* k = wo ? wo->kind(o.kind) : nullptr;
            const int maxX = o.tileX + std::max(1, k ? k->widthTiles : 1) - 1;
            const int maxY = o.tileY + std::max(1, k ? k->heightTiles : 1) - 1;
            const int dx = (x < o.tileX) ? (o.tileX - x) : ((x > maxX) ? (x - maxX) : 0);
            const int dy = (y < o.tileY) ? (o.tileY - y) : ((y > maxY) ? (y - maxY) : 0);
            return std::max(dx, dy);
        };
        std::vector<std::pair<int, entity::WorldObject>> hits;
        for (const auto& o : sim_.worldObjectsOn(mapId)) {
            const int d = distOf(o);
            if (d <= radius) hits.push_back({d, o});
        }
        std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) {
            if (a.first != b.first) return a.first < b.first;
            return a.second.id < b.second.id;
        });
        std::vector<script::ScriptObjectSnapshot> out;
        out.reserve(hits.size());
        for (const auto& [_, o] : hits) out.push_back(snapshotOf(o));
        return out;
    }

    int random(int minVal, int maxVal) override {
        return sim_.rng->nextIntInclusive(minVal, maxVal);
    }

    std::optional<script::ScriptPlayerSnapshot> getPlayer(std::string_view playerId) const override {
        auto pit = sim_.players.find(std::string(playerId));
        if (pit == sim_.players.end()) return std::nullopt;
        const auto& p = pit->second;
        script::ScriptPlayerSnapshot s;
        s.id = p.id;
        s.name = p.name;
        s.mapId = p.position.mapId;
        s.x = p.position.tileX;
        s.y = p.position.tileY;
        s.direction = p.position.direction;
        s.level = p.level;
        s.attributes = p.attributes;
        s.effectiveAttributes = p.effectiveAttributes(sim_.game.toCore(), sim_.items);
        s.vitals = p.vitals;
        s.accessLevel = access::accessRank(p.accessLevel);
        s.classId = p.classId;
        s.lastAttackTick = p.lastAttackTick;
        if (auto w = p.equipment.getEquipped(item::EquipmentSlot{"WEAPON"})) s.weaponItemId = w->itemId;
        if (auto a = p.equipment.getEquipped(item::EquipmentSlot{"AMMO"})) s.ammoItemId = a->itemId;
        s.pixelX = static_cast<int>(p.position.pixelX + script::kPixelsPerTile / 2);
        s.pixelY = static_cast<int>(p.position.pixelY + script::kPixelsPerTile / 2);
        s.variables = p.variables;
        s.companionNpcIds = p.companionNpcIds;
        if (p.partyId.has_value()) {
            if (auto ptit = sim_.parties.find(*p.partyId); ptit != sim_.parties.end()) {
                s.partySize = static_cast<int>(ptit->second.memberCharacterIds.size());
            }
        }
        return s;
    }

    int populationPercent(int mapId) const override { return sim_.populationPercent(mapId); }

    int itemCount(std::string_view playerId, int itemId) const override {
        auto pit = sim_.players.find(std::string(playerId));
        return pit != sim_.players.end() ? pit->second.inventory.totalCountOf(itemId) : 0;
    }

    std::vector<script::ScriptBagSlot> bag(std::string_view playerId) const override {
        std::vector<script::ScriptBagSlot> out;
        auto pit = sim_.players.find(std::string(playerId));
        if (pit == sim_.players.end()) return out;
        const auto& slots = pit->second.inventory.slots;
        for (size_t i = 0; i < slots.size(); ++i) {
            if (!slots[i].has_value()) continue;
            const auto& st = *slots[i];
            out.push_back(script::ScriptBagSlot{
                static_cast<int>(i), st.itemId, st.amount, st.plus,
                st.rolls.has_value() ? st.rolls->rarity : ""
            });
        }
        return out;
    }

    std::map<std::string, nlohmann::json> equippedGear(std::string_view playerId) const override {
        std::map<std::string, nlohmann::json> out;
        auto pit = sim_.players.find(std::string(playerId));
        if (pit == sim_.players.end()) return out;
        const auto& p = pit->second;
        const int maxSockets = sim_.game.definition().gearUpgrade.has_value() ? sim_.game.definition().gearUpgrade->maxSockets : 0;
        std::vector<item::EquipmentSlot> slotList;
        if (sim_.game.definition().equipmentSlots.has_value() && !sim_.game.definition().equipmentSlots->empty()) {
            for (const auto& es : *sim_.game.definition().equipmentSlots) slotList.push_back(item::EquipmentSlot{es.id});
        } else {
            slotList = item::classicEquipmentSlots();
        }
        auto fillEntry = [&](const item::ItemStack& stack, const item::ItemDefinition* def, bool equipped, int bagSlot, const std::string& slotName) {
            const int nextId = def ? def->nextTierItemId : 0;
            std::string nextName;
            if (nextId > 0) {
                if (auto nit = sim_.items.find(nextId); nit != sim_.items.end()) nextName = nit->second.name;
            }
            nlohmann::json evolveCosts = nlohmann::json::object();
            int evolveGold = 0;
            if (def && def->upgradeCost.has_value()) {
                for (const auto& [mid, amt] : def->upgradeCost->materials) evolveCosts[std::to_string(mid)] = amt;
                evolveGold = def->upgradeCost->gold;
            }
            int filled = 0;
            for (int sock : stack.sockets) if (sock > 0) ++filled;
            nlohmann::json j = nlohmann::json::object();
            j["equipped"] = equipped;
            if (!equipped) j["bag_slot"] = bagSlot;
            j["slot_name"] = slotName;
            j["item_id"] = stack.itemId;
            j["name"] = def ? def->name : ("Item #" + std::to_string(stack.itemId));
            j["plus"] = stack.plus;
            j["rarity"] = stack.rolls.has_value() ? stack.rolls->rarity : "common";
            j["sockets"] = static_cast<int>(stack.sockets.size());
            j["filled_sockets"] = filled;
            j["max_sockets"] = maxSockets;
            j["next_tier_id"] = nextId;
            j["next_tier_name"] = nextName;
            j["evolve_costs"] = std::move(evolveCosts);
            j["evolve_gold"] = evolveGold;
            return j;
        };
        for (const auto& slot : slotList) {
            auto st = p.equipment.getEquipped(slot);
            if (!st.has_value()) continue;
            auto iit = sim_.items.find(st->itemId);
            out[slot.id] = fillEntry(*st, iit != sim_.items.end() ? &iit->second : nullptr, true, -1, slot.id);
        }
        for (size_t i = 0; i < p.inventory.slots.size(); ++i) {
            if (!p.inventory.slots[i].has_value()) continue;
            const auto& st = *p.inventory.slots[i];
            auto iit = sim_.items.find(st.itemId);
            if (iit == sim_.items.end()) continue;
            auto eqSlot = iit->second.equipmentSlotOrNull();
            if (!eqSlot.has_value()) continue;
            out["BAG_" + std::to_string(i)] = fillEntry(st, &iit->second, false, static_cast<int>(i), eqSlot->id);
        }
        return out;
    }

    std::vector<script::ScriptPlayerSnapshot> allPlayers() const override {
        std::vector<script::ScriptPlayerSnapshot> out;
        for (const auto& [pid, _] : sim_.players) {
            if (auto s = getPlayer(pid)) out.push_back(std::move(*s));
        }
        return out;
    }

    std::vector<script::ScriptPlayerSnapshot> playersOnMap(int mapId) const override {
        std::vector<script::ScriptPlayerSnapshot> out;
        for (const auto& [pid, p] : sim_.players) {
            if (p.position.mapId == mapId) {
                if (auto s = getPlayer(pid)) out.push_back(std::move(*s));
            }
        }
        return out;
    }

    std::vector<script::ScriptNpcSnapshot> npcsOnMap(int mapId) const override {
        std::vector<script::ScriptNpcSnapshot> out;
        auto nit = sim_.mapNpcs.find(mapId);
        if (nit == sim_.mapNpcs.end()) return out;
        std::vector<std::string> ids;
        ids.reserve(nit->second.size());
        for (const auto& n : nit->second) ids.push_back(n.instanceId);
        std::sort(ids.begin(), ids.end());
        for (const auto& iid : ids) {
            if (auto s = getNpc(mapId, iid)) out.push_back(std::move(*s));
        }
        return out;
    }

    std::optional<script::ScriptNpcSnapshot> getNpc(int mapId, std::string_view instanceId) const override {
        auto lit = sim_.mapNpcs.find(mapId);
        if (lit == sim_.mapNpcs.end()) return std::nullopt;
        const entity::MapNpcInstance* npc = nullptr;
        for (const auto& n : lit->second) {
            if (n.instanceId == instanceId) { npc = &n; break; }
        }
        if (!npc) return std::nullopt;
        auto dit = sim_.npcs.find(npc->npcId);
        const content::NpcDefinition* def = dit != sim_.npcs.end() ? &dit->second : nullptr;
        std::map<std::string, int> attrs;
        if (def) {
            for (const auto& a : sim_.game.definition().attributes) {
                auto it = def->attributes.find(a.id);
                attrs[a.id] = it != def->attributes.end() ? it->second : a.base;
            }
        }
        script::ScriptNpcSnapshot s;
        s.instanceId = npc->instanceId;
        s.npcId = npc->npcId;
        s.name = def ? def->name : ("NPC #" + std::string(instanceId));
        s.mapId = mapId;
        s.x = npc->tileX;
        s.y = npc->tileY;
        s.direction = npc->direction;
        s.vitals = npc->vitals;
        s.attributes = std::move(attrs);
        s.isAlive = npc->isAlive(sim_.game.lifeVitalId());
        s.targetId = npc->targetEntityId;
        s.threat = npc->threat;
        s.variant = npc->variantId;
        return s;
    }

    std::optional<script::ScriptMapSnapshot> getMap(int mapId) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return std::nullopt;
        const auto& m = mit->second;
        auto iit = sim_.instances.find(mapId);
        script::ScriptMapSnapshot s;
        s.templateId = iit != sim_.instances.end() ? iit->second.templateMapId : 0;
        s.instanceTick = iit != sim_.instances.end() ? iit->second.createdTick : 0;
        s.tier = iit != sim_.instances.end() ? iit->second.tier : 0;
        s.id = m.id;
        s.name = m.name;
        s.width = m.width;
        s.height = m.height;
        s.moral = enumName(m.moral);
        return s;
    }

    std::optional<item::ItemDefinition> getItem(int itemId) const override {
        auto it = sim_.items.find(itemId);
        return it != sim_.items.end() ? std::optional<item::ItemDefinition>(it->second) : std::nullopt;
    }

    script::ItemCropRoles itemCropRoles(int itemId) const override {
        script::ItemCropRoles r;
        if (!sim_.game.definition().farming.has_value()) return r;
        for (const auto& c : sim_.game.definition().farming->crops) {
            if (!r.seedOf.has_value() && c.seedItemId == itemId) r.seedOf = c.id;
            if (!r.harvestOf.has_value() && c.produceItemId == itemId) r.harvestOf = c.id;
        }
        return r;
    }

    std::optional<nlohmann::json> getContent(std::string_view kind, int id) const override {
        if (kind == "action_skill") {
            auto it = sim_.actionSkills.find(id);
            if (it != sim_.actionSkills.end()) return script::ScriptContentTree::of(it->second);
        } else if (kind == "weapon_set") {
            auto it = sim_.weaponSets.find(id);
            if (it != sim_.weaponSets.end()) return script::ScriptContentTree::of(it->second);
        }
        return std::nullopt;
    }

    std::optional<std::map<std::string, std::string>> getState(std::string_view key) const override {
        auto it = sim_.scriptState.find(std::string(key));
        return it != sim_.scriptState.end() ? std::optional<std::map<std::string, std::string>>(it->second) : std::nullopt;
    }

    std::optional<script::ScriptTileSnapshot> getTile(int mapId, int x, int y) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return std::nullopt;
        const auto* cell = mit->second.getCell(x, y);
        if (!cell) return std::nullopt;
        std::vector<map::TilesetDefinition> tsList;
        for (const auto& [_, ts] : sim_.tilesets) tsList.push_back(ts);
        map::TilesetCatalog catalog(tsList);
        return script::ScriptTileSnapshot::of(
            mapId, x, y, *cell, sim_.isTileEdited(mapId, x, y),
            [&](const map::TilePlacement& p) { return catalog.propertiesOf(p); }
        );
    }

    bool isWalkable(int mapId, int x, int y) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return false;
        const auto* cell = mit->second.getCell(x, y);
        if (!cell) return false;
        const spatial::TileCoord coord{x, y};
        for (const auto& attr : cell->attributes()) {
            if (attr.as<map::tile_attr::Blocked>()) return false;
            if (attr.as<map::tile_attr::KeyDoor>()) {
                auto dit = sim_.unlockedDoors.find(mapId);
                if (dit == sim_.unlockedDoors.end() || !dit->second.contains(coord)) return false;
            }
            if (attr.as<map::tile_attr::ResourceNode>()) {
                auto rit = sim_.mapResources.find(mapId);
                if (rit == sim_.mapResources.end()) return false;
                auto sit = rit->second.find(coord);
                if (sit == rit->second.end() || !sit->second.depleted) return false;
            }
        }
        return !sim_.isTileBlockedByObject(mapId, x, y);
    }

    std::optional<std::vector<spatial::TileCoord>> findPath(
        int mapId, int fromX, int fromY, int toX, int toY, int maxNodes
    ) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return std::nullopt;
        const auto& map = mit->second;
        std::set<spatial::TileCoord> unlocked;
        if (auto dit = sim_.unlockedDoors.find(mapId); dit != sim_.unlockedDoors.end()) {
            for (const auto& [k, _] : dit->second) unlocked.insert(k);
        }
        std::set<spatial::TileCoord> depleted;
        if (auto rit = sim_.mapResources.find(mapId); rit != sim_.mapResources.end()) {
            for (const auto& [k, st] : rit->second) if (st.depleted) depleted.insert(k);
        }
        return script::ScriptTileQueries::findPath(
            map, fromX, fromY, toX, toY, maxNodes,
            [&](const spatial::TileCoord& from, const spatial::TileCoord& to, spatial::Direction dir) {
                return map.canTraverse(from, to, dir, false, unlocked, depleted) &&
                       !sim_.isTileBlockedByObject(mapId, to.x, to.y);
            }
        );
    }

    std::optional<std::vector<spatial::TileCoord>> findPathEx(
        int mapId, int fromX, int fromY, int toX, int toY,
        int maxNodes, bool diagonal, bool ignoreEntities, bool ignoreObjects, int stopDistance,
        int maxClimb, int maxDrop, bool useTerrainCost, const std::map<std::string, int>& terrainCosts
    ) const override {
        const auto res = sim_.findTilePath(
            mapId, {fromX, fromY}, {toX, toY}, maxNodes, diagonal, stopDistance,
            ignoreEntities, ignoreObjects, maxClimb, maxDrop, useTerrainCost, terrainCosts
        );
        if (!res.reachedGoal || res.path.empty()) return std::nullopt;
        return std::vector<spatial::TileCoord>(res.path.begin() + 1, res.path.end());
    }

    std::map<spatial::TileCoord, int> reachableTiles(
        int mapId, int fromX, int fromY, int maxSteps,
        bool allowDiagonal, bool ignoreEntities, bool ignoreObjects,
        int maxClimb, int maxDrop, bool useTerrainCost, const std::map<std::string, int>& terrainCosts
    ) const override {
        const auto vec = sim_.reachableTilesFor(
            mapId, {fromX, fromY}, maxSteps, allowDiagonal, ignoreEntities, ignoreObjects,
            maxClimb, maxDrop, useTerrainCost, terrainCosts
        );
        std::map<spatial::TileCoord, int> out;
        for (const auto& [coord, d] : vec) out[coord] = d;
        return out;
    }

    std::optional<std::pair<spatial::Direction, int>> flowStep(
        int mapId, int fromX, int fromY, const std::vector<spatial::TileCoord>& goals, int maxRange
    ) const override {
        const auto field = sim_.flowFieldFor(mapId, goals, maxRange);
        if (!field.has_value()) return std::nullopt;
        const spatial::TileCoord here{fromX, fromY};
        const auto dir = field->stepFrom(here);
        if (!dir.has_value()) return std::nullopt;
        return std::pair<spatial::Direction, int>{*dir, field->distanceFrom(here)};
    }

    bool lineOfSight(int mapId, int x0, int y0, int x1, int y1) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return false;
        const auto& map = mit->second;
        return script::ScriptTileQueries::lineOfSight(map, x0, y0, x1, y1, [&](int x, int y) {
            const auto* c = map.getCell(x, y);
            return (c && c->isBlocked()) || sim_.isTileBlockedByObject(mapId, x, y);
        });
    }

    std::optional<spatial::RaycastHit> raycast(int mapId, int x0, int y0, int x1, int y1, int maxSteps) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return std::nullopt;
        const auto& map = mit->second;
        return spatial::GridVisibility::raycast(map.width, map.height, x0, y0, x1, y1, maxSteps, [&](int x, int y) {
            const auto* c = map.getCell(x, y);
            return (c && c->isBlocked()) || sim_.isTileBlockedByObject(mapId, x, y);
        });
    }

    std::vector<spatial::TileCoord> visibleTiles(
        int mapId, int x, int y, int radius, std::optional<spatial::Direction> facing, int coneHalfAngleDeg
    ) const override {
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return {};
        const auto& map = mit->second;
        return spatial::GridVisibility::visibleTiles(
            map.width, map.height, x, y, radius,
            [&](int ox, int oy) {
                const auto* c = map.getCell(ox, oy);
                return (c && c->isBlocked()) || sim_.isTileBlockedByObject(mapId, ox, oy);
            },
            facing, coneHalfAngleDeg
        );
    }

    std::vector<std::string> stateKeys(std::string_view prefix) const override {
        std::vector<std::string> out;
        for (auto it = sim_.scriptState.lower_bound(std::string(prefix)); it != sim_.scriptState.end(); ++it) {
            if (!it->first.starts_with(prefix)) break;
            out.push_back(it->first);
        }
        return out;
    }

    std::optional<std::string> getWorldText(std::string_view key) const override {
        auto it = sim_.worldStringVariables.find(std::string(key));
        return it != sim_.worldStringVariables.end() ? std::optional<std::string>(it->second) : std::nullopt;
    }

    std::optional<script::ScriptFriendship> friendship(std::string_view playerId, int npcId) const override {
        if (auto& fn = simExtensionHooks().friendshipView) return fn(sim_, playerId, npcId);
        return std::nullopt;
    }

    std::optional<script::ScriptGiftPreview> giftPreview(std::string_view playerId, int npcId, int itemId) const override {
        if (auto& fn = simExtensionHooks().giftPreview) return fn(sim_, playerId, npcId, itemId);
        return std::nullopt;
    }

    std::optional<bool> worldFlag(std::string_view id) const override {
        if (auto& fn = simExtensionHooks().worldFlagState) return fn(sim_, id);
        return std::nullopt;
    }

    std::optional<script::ScriptNpcSchedule> npcSchedule(int npcId) const override {
        if (!sim_.systemOn(optionalModuleInfo(OptionalModule::NPC_SCHEDULES).configKey)) return std::nullopt;
        if (auto& fn = simExtensionHooks().npcScheduleView) return fn(sim_, npcId);
        return std::nullopt;
    }

    std::vector<std::string> worldTextKeys(std::string_view prefix) const override {
        std::vector<std::string> out;
        for (const auto& [k, _] : sim_.worldStringVariables) {
            if (k.starts_with(prefix)) out.push_back(k);
        }
        return out;
    }

    std::optional<content::SpellDefinition> getSpell(int spellId) const override {
        auto it = sim_.spells.find(spellId);
        return it != sim_.spells.end() ? std::optional<content::SpellDefinition>(it->second) : std::nullopt;
    }

    std::vector<script::ScriptEntitySnapshot> getEntitiesInRange(int mapId, int x, int y, int radius) const override {
        std::vector<script::ScriptEntitySnapshot> list;
        for (const auto& [_, p] : sim_.players) {
            if (p.position.mapId == mapId && std::abs(p.position.tileX - x) <= radius && std::abs(p.position.tileY - y) <= radius) {
                list.push_back(script::ScriptEntitySnapshot{true, p.id, mapId, p.position.tileX, p.position.tileY, p.name, 0, 0});
            }
        }
        if (auto nit = sim_.mapNpcs.find(mapId); nit != sim_.mapNpcs.end()) {
            for (const auto& n : nit->second) {
                if (!n.isAlive(sim_.game.lifeVitalId())) continue;
                if (std::abs(n.tileX - x) <= radius && std::abs(n.tileY - y) <= radius) {
                    auto dit = sim_.npcs.find(n.npcId);
                    list.push_back(script::ScriptEntitySnapshot{
                        false, n.instanceId, mapId, n.tileX, n.tileY,
                        dit != sim_.npcs.end() ? dit->second.name : "NPC", 0, 0
                    });
                }
            }
        }
        return list;
    }

    std::optional<script::ScriptHomeSnapshot> homeOf(std::string_view ownerId) const override {
        auto hit = sim_.homes.find(std::string(ownerId));
        if (hit == sim_.homes.end()) return std::nullopt;
        const auto& home = hit->second;
        int cap = 0;
        if (sim_.game.definition().housing.has_value()) {
            if (const auto* t = sim_.game.definition().housing->tier(home.tier)) cap = t->maxObjects;
        }
        script::ScriptHomeSnapshot s;
        s.ownerId = home.ownerId;
        s.tier = home.tier;
        s.access = enumName(home.access);
        s.invitedIds.assign(home.invitedIds.begin(), home.invitedIds.end());
        s.objectCount = static_cast<int>(home.objects.size());
        s.maxObjects = cap;
        return s;
    }

    std::optional<std::string> homeOwnerOnMap(int mapId) const override {
        if (auto& fn = simExtensionHooks().homeOwnerOfMap) return fn(sim_, mapId);
        return std::nullopt;
    }

    bool claimAllows(std::string_view ownerId, std::string_view targetId) const override {
        if (ownerId == targetId) return true;
        if (auto& fn = simExtensionHooks().claimAllows) return fn(sim_, ownerId, targetId);
        return false;
    }

    std::pair<std::string, float> weatherAt(int mapId) const override {
        const auto [type, intensity] = sim_.effectiveWeatherAt(mapId);
        return {enumName(type), intensity};
    }

    std::vector<std::string> regionsAt(int mapId, int x, int y) const override {
        std::vector<std::string> out;
        auto mit = sim_.maps.find(mapId);
        if (mit == sim_.maps.end()) return out;
        for (const auto& r : mit->second.regionsAt(x, y)) out.push_back(r.id);
        return out;
    }

    bool playerInRegion(std::string_view playerId, std::string_view regionId) const override {
        auto pit = sim_.players.find(std::string(playerId));
        if (pit == sim_.players.end()) return false;
        auto mit = sim_.maps.find(pit->second.position.mapId);
        if (mit == sim_.maps.end()) return false;
        const auto* r = mit->second.regionById(regionId);
        return r && r->contains(pit->second.position.tileX, pit->second.position.tileY);
    }

    std::optional<game::TurnState> turnState(int mapId) const override {
        auto it = sim_.turnStates.find(mapId);
        return it != sim_.turnStates.end() ? std::optional<game::TurnState>(it->second) : std::nullopt;
    }

    int swarmCount(int mapId, std::optional<std::string_view> kind) const override {
        if (auto& fn = simExtensionHooks().swarmCount) return fn(sim_, mapId, kind);
        auto it = sim_.mapSwarms.find(mapId);
        if (it == sim_.mapSwarms.end()) return 0;
        if (!kind.has_value() || kind->empty()) return static_cast<int>(it->second.size());
        int n = 0;
        for (const auto& e : it->second) if (e.kind == *kind) ++n;
        return n;
    }

    std::optional<KinematicBody> physicsState(std::string_view entityId) const override {
        if (auto& fn = simExtensionHooks().kinematicBodyOf) return fn(sim_, entityId);
        return std::nullopt;
    }

private:
    script::ScriptObjectSnapshot snapshotOf(const entity::WorldObject& o) const {
        const auto* wo = sim_.game.definition().worldObjects.has_value() ? &(*sim_.game.definition().worldObjects) : nullptr;
        const auto* kind = wo ? wo->kind(o.kind) : nullptr;
        script::ScriptObjectSnapshot s;
        s.id = o.id;
        s.kind = o.kind;
        s.mapId = o.mapId;
        s.x = o.tileX;
        s.y = o.tileY;
        s.ownerId = o.ownerCharacterId;
        s.guildId = o.ownerGuildId;
        s.hp = o.hp;
        s.data = o.data;
        s.maxHp = kind ? kind->maxHp : 0;
        s.width = kind ? kind->widthTiles : 1;
        s.height = kind ? kind->heightTiles : 1;
        return s;
    }

    WorldSimulation& sim_;
};

} // namespace

std::unique_ptr<script::ScriptWorldView> buildScriptWorldView(WorldSimulation& sim) {
    return std::make_unique<WorldSimulationScriptViewImpl>(sim);
}

std::vector<WorldSimulationEvent> handleActionImpl(
    WorldSimulation& sim, std::string_view characterId, std::string_view actionId,
    const std::map<std::string, std::string>& params
) {
    auto combatRes = sim.combat->handleAction(sim, characterId, actionId, params);
    if (combatRes.handled) return combatRes.events;
    auto view = buildScriptWorldView(sim);
    auto effects = sim.scripts->registry().executeAction(characterId, actionId, params, *view);
    if (!effects.has_value()) return {};
    std::vector<WorldSimulationEvent> out;
    for (const auto& eff : *effects) {
        auto sub = applyScriptEffectImpl(sim, eff);
        out.insert(out.end(), sub.begin(), sub.end());
    }
    return out;
}

std::vector<WorldSimulationEvent> scriptWindowActionImpl(
    WorldSimulation& sim, std::string_view characterId, std::string_view hook,
    std::string_view window, std::string_view button,
    const std::map<std::string, std::string>& values
) {
    auto view = buildScriptWorldView(sim);
    auto snap = view->getPlayer(characterId);
    if (!snap.has_value()) return {};
    auto params = values;
    params["window"] = std::string(window);
    params["button"] = std::string(button);
    auto effects = sim.scripts->registry().executeEventCommand(hook, *snap, 0, params, *view);
    if (!effects.has_value()) return {};
    std::vector<WorldSimulationEvent> out;
    for (const auto& eff : *effects) {
        auto sub = applyScriptEffectImpl(sim, eff);
        out.insert(out.end(), sub.begin(), sub.end());
    }
    return out;
}

void wireInventoryEventScriptDelegates(WorldSimulation& sim) {
    sim.delegates.fireMapEntryEvents = [](WorldSimulation& s, std::string_view id, std::vector<WorldSimulationEvent>& o) {
        fireMapEntryEvents(s, id, o);
    };
    sim.delegates.checkQuestVisitMap = [](WorldSimulation& s, const entity::CharacterState& p, int mapId, std::vector<WorldSimulationEvent>& o) {
        checkQuestVisitMap(s, p, mapId, o);
    };
    sim.delegates.fireRegionEvents = [](WorldSimulation& s, std::string_view id, int mapId, int ox, int oy, int nx, int ny, std::vector<WorldSimulationEvent>& o) {
        fireRegionEvents(s, id, mapId, ox, oy, nx, ny, o);
    };
    sim.delegates.fireCommonEvents = [](WorldSimulation& s, std::string_view id, event::CommonEventTrigger t, std::vector<WorldSimulationEvent>& o, const std::function<bool(std::string_view)>& f) {
        fireCommonEvents(s, id, t, o, f);
    };
    sim.delegates.executeEventCommands = [](WorldSimulation& s, std::string_view id, int evId, const std::vector<event::EventCommand>& cmds, std::vector<WorldSimulationEvent>& o) {
        executeEventCommandsImpl(s, id, evId, cmds, o);
    };
    sim.delegates.runTouchEvent = [](WorldSimulation& s, const entity::CharacterState& p, const event::EventDefinition& ev, std::vector<WorldSimulationEvent>& o) {
        const auto* page = resolveActiveEventPageImpl(s, p, ev);
        if (!page || page->trigger != event::EventTriggerType::PLAYER_TOUCH) return false;
        executeEventCommandsImpl(s, p.id, ev.id, page->commands, o);
        return true;
    };
    sim.delegates.tickEventWaits = [](WorldSimulation& s, std::vector<WorldSimulationEvent>& o) { tickEventWaits(s, o); };
    sim.delegates.tickTimedCommonEvents = [](WorldSimulation& s, std::vector<WorldSimulationEvent>& o) { tickTimedCommonEvents(s, o); };
    sim.delegates.tickExtendedMapEvents = [](WorldSimulation& s, std::vector<WorldSimulationEvent>& o) { tickExtendedMapEvents(s, o); };
    sim.delegates.finishPendingEventsOnDisconnect = [](WorldSimulation& s, std::string_view id, std::vector<WorldSimulationEvent>& o) { finishPendingEventsOnDisconnect(s, id, o); };
    sim.delegates.advanceQuestProgress = [](WorldSimulation& s, std::string_view id, event::QuestObjectiveType t, int targetId, int delta, std::vector<WorldSimulationEvent>& o) {
        advanceQuestProgress(s, id, t, targetId, delta, o);
    };
    sim.delegates.harvestResourceAt = [](WorldSimulation& s, const entity::CharacterState& p, spatial::TileCoord c, int resId, std::vector<WorldSimulationEvent>& o, int nodeMapId) {
        harvestResourceAt(s, p, c, resId, o, nodeMapId);
    };
    sim.delegates.applyScriptEffect = [](WorldSimulation& s, const script::ScriptEffect& eff) { return applyScriptEffectImpl(s, eff); };
    sim.delegates.makeScriptWorldView = [](WorldSimulation& s) { return buildScriptWorldView(s); };
    sim.delegates.releaseGhost = [](WorldSimulation& s, std::string_view id) { return releaseGhostImpl(s, id); };
}

} // namespace morgana::domain::sim
