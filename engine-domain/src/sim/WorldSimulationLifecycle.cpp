#include "morgana/domain/sim/WorldSimulation.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

bool containsIgnoreCase(std::string_view hay, std::string_view needle) {
    if (needle.empty()) return true;
    if (hay.size() < needle.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

} // namespace

int WorldSimulation::populationPercent(int mapId) const {
    if (!game.definition().populationScaling.has_value()) return 100;
    const auto& scaling = *game.definition().populationScaling;
    if (std::find(scaling.exemptMapIds.begin(), scaling.exemptMapIds.end(), mapId) != scaling.exemptMapIds.end() ||
        MapInstances::isInstanceId(mapId)) {
        return 100;
    }
    int count = 0;
    for (const auto& [_, p] : players) {
        if (p.position.mapId == mapId) ++count;
    }
    return scaling.densityPercent(count);
}

int WorldSimulation::despawnNpcs(int mapId, int npcId, std::vector<WorldSimulationEvent>* out) {
    auto it = mapNpcs.find(mapId);
    if (it == mapNpcs.end()) return 0;
    const size_t before = it->second.size();
    it->second.erase(
        std::remove_if(it->second.begin(), it->second.end(), [npcId](const entity::MapNpcInstance& n) {
            return npcId == 0 || n.npcId == npcId;
        }),
        it->second.end()
    );
    const int removed = static_cast<int>(before - it->second.size());
    if (removed > 0 && out) out->push_back(ev::MapRuntimeReset{mapId});
    return removed;
}

bool WorldSimulation::spawnScriptNpc(const script::effect::SpawnNpc& eff, std::vector<WorldSimulationEvent>& out) {
    auto mit = maps.find(eff.mapId);
    auto dit = npcs.find(eff.npcId);
    if (mit == maps.end() || dit == npcs.end()) return false;
    const auto& map = mit->second;
    const auto& def = dit->second;
    auto& list = mapNpcs[map.id];
    if (eff.instanceId.empty()) return false;
    for (const auto& n : list) {
        if (n.instanceId == eff.instanceId) return false;
    }
    auto isFree = [&](int x, int y) {
        if (!map.isInBounds(x, y)) return false;
        const auto* cell = map.getCell(x, y);
        if (cell && cell->isBlocked()) return false;
        for (const auto& n : list) {
            if (n.isAlive() && n.tileX == x && n.tileY == y) return false;
        }
        for (const auto& [_, p] : players) {
            if (p.position.mapId == map.id && p.position.tileX == x && p.position.tileY == y) return false;
        }
        return true;
    };
    std::optional<std::pair<int, int>> spot;
    for (int r = 0; r <= 3 && !spot.has_value(); ++r) {
        for (int dy = -r; dy <= r && !spot.has_value(); ++dy) {
            for (int dx = -r; dx <= r && !spot.has_value(); ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                if (isFree(eff.x + dx, eff.y + dy)) spot = {eff.x + dx, eff.y + dy};
            }
        }
    }
    if (!spot.has_value()) return false;

    std::optional<game::EnemyVariantDefinition> variant;
    if (!eff.variant.has_value()) {
        variant = rollVariantForNpc(&def);
    } else if (*eff.variant != "none") {
        for (const auto& v : game.definition().combat.enemyVariants) {
            if (v.id == *eff.variant) { variant = v; break; }
        }
    }
    std::optional<entity::NpcScale> scale;
    if (def.behavior == content::NpcBehavior::PASSIVE || def.behavior == content::NpcBehavior::ATTACK_ON_SIGHT) {
        for (const auto& n : list) {
            if (n.npcId == def.id && n.scale.has_value()) { scale = n.scale; break; }
        }
        if (!scale.has_value()) {
            for (const auto& n : list) {
                if (n.scale.has_value() && !n.ownerId.has_value()) { scale = n.scale; break; }
            }
        }
    }
    entity::MapNpcInstance npc;
    npc.instanceId = eff.instanceId;
    npc.spawnSlotIndex = -1;
    npc.npcId = def.id;
    npc.mapId = map.id;
    npc.tileX = spot->first;
    npc.tileY = spot->second;
    npc.homeX = spot->first;
    npc.homeY = spot->second;
    npc.vitals = spawnVitalsForNpc(&def, variant, scale);
    if (variant.has_value()) npc.variantId = variant->id;
    npc.scale = scale;
    list.push_back(npc);
    out.push_back(ev::NpcUpdated{npc});
    return true;
}

bool WorldSimulation::resetMapRuntime(int mapId, std::vector<WorldSimulationEvent>* out) {
    restoreAllTiles(mapId, out);
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return false;
    mapNpcs[mapId].clear();
    mapResources[mapId].clear();
    mapGroundItems.erase(mapId);
    mapProjectiles.erase(mapId);
    syncMapNpcSpawns(mit->second);
    syncMapResourceNodes(mit->second);
    clearMapNavCaches(mapId);
    if (out) out->push_back(ev::MapRuntimeReset{mapId});
    return true;
}

void WorldSimulation::registerMap(const map::MapDefinition& map) {
    tileOriginals.erase(map.id);
    maps[map.id] = map;
    if (map.worldX.has_value() && game.definition().worldLayout.has_value() &&
        game.definition().worldLayout->enabled) {
        relinkWorld();
    }
    syncMapNpcSpawns(maps.at(map.id));
    syncMapResourceNodes(maps.at(map.id));
    clearMapNavCaches(map.id);
}

bool WorldSimulation::setTileCell(int mapId, int x, int y, const map::MapCell& cell, std::vector<WorldSimulationEvent>* out) {
    auto mit = maps.find(mapId);
    if (mit == maps.end() || !mit->second.isInBounds(x, y)) return false;
    const int idx = mit->second.cellIndex(x, y);
    const map::MapCell old = mit->second.cells[static_cast<size_t>(idx)];
    if (old == cell) return false;
    auto& originals = tileOriginals[mapId];
    auto oit = originals.find(idx);
    if (oit == originals.end()) originals[idx] = old;
    else if (oit->second == cell) originals.erase(oit);
    if (originals.empty()) tileOriginals.erase(mapId);
    mit->second = mit->second.withCell(x, y, cell, false);
    if (layout.isPlaced(mapId)) relinkWorld();
    bumpMapNavVersion(mapId);
    if (out) out->push_back(ev::TilesChanged{mapId, {map::TileChange{x, y, cell}}});
    return true;
}

bool WorldSimulation::restoreTile(int mapId, int x, int y, std::vector<WorldSimulationEvent>* out) {
    auto mit = maps.find(mapId);
    if (mit == maps.end() || !mit->second.isInBounds(x, y)) return false;
    auto oit = tileOriginals.find(mapId);
    if (oit == tileOriginals.end()) return false;
    auto cit = oit->second.find(mit->second.cellIndex(x, y));
    if (cit == oit->second.end()) return false;
    const map::MapCell original = cit->second;
    return setTileCell(mapId, x, y, original, out);
}

void WorldSimulation::restoreAllTiles(int mapId, std::vector<WorldSimulationEvent>* out) {
    auto oit = tileOriginals.find(mapId);
    if (oit == tileOriginals.end()) return;
    auto originals = std::move(oit->second);
    tileOriginals.erase(oit);
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return;
    std::vector<map::TileChange> changes;
    changes.reserve(originals.size());
    for (const auto& [idx, cell] : originals) {
        mit->second.cells[static_cast<size_t>(idx)] = cell;
        changes.push_back(map::TileChange{idx % mit->second.width, idx / mit->second.width, cell});
    }
    if (layout.isPlaced(mapId)) relinkWorld();
    bumpMapNavVersion(mapId);
    if (out) out->push_back(ev::TilesChanged{mapId, std::move(changes)});
}

std::optional<map::MapCell> WorldSimulation::authoredCell(int mapId, int x, int y) const {
    auto mit = maps.find(mapId);
    if (mit == maps.end() || !mit->second.isInBounds(x, y)) return std::nullopt;
    const int idx = mit->second.cellIndex(x, y);
    if (auto oit = tileOriginals.find(mapId); oit != tileOriginals.end()) {
        if (auto cit = oit->second.find(idx); cit != oit->second.end()) return cit->second;
    }
    return mit->second.cells[static_cast<size_t>(idx)];
}

bool WorldSimulation::isTileEdited(int mapId, int x, int y) const {
    auto mit = maps.find(mapId);
    if (mit == maps.end() || !mit->second.isInBounds(x, y)) return false;
    auto oit = tileOriginals.find(mapId);
    return oit != tileOriginals.end() && oit->second.contains(mit->second.cellIndex(x, y));
}

std::optional<map::MapDefinition> WorldSimulation::authoredMap(int mapId) const {
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return std::nullopt;
    auto copy = mit->second;
    if (auto oit = tileOriginals.find(mapId); oit != tileOriginals.end()) {
        for (const auto& [idx, cell] : oit->second) {
            copy.cells[static_cast<size_t>(idx)] = cell;
        }
    }
    return copy;
}

std::map<int, std::map<int, map::MapCell>> WorldSimulation::tileEditsSnapshot() const {
    std::map<int, std::map<int, map::MapCell>> out;
    for (const auto& [mapId, originals] : tileOriginals) {
        auto mit = maps.find(mapId);
        auto& dst = out[mapId];
        for (const auto& [idx, _] : originals) {
            dst[idx] = (mit != maps.end() && idx >= 0 && static_cast<size_t>(idx) < mit->second.cells.size())
                ? mit->second.cells[static_cast<size_t>(idx)]
                : map::MapCell{};
        }
    }
    return out;
}

void WorldSimulation::relinkWorld() {
    std::vector<map::MapDefinition> allMaps;
    allMaps.reserve(maps.size());
    for (const auto& [_, m] : maps) allMaps.push_back(m);
    layout = map::WorldLayout(allMaps);
    if (layout.isEmpty()) return;
    for (auto& [id, m] : maps) {
        if (!layout.isPlaced(id)) continue;
        const auto links = layout.linksOf(m);
        if (!(links == m.neighbors)) m.neighbors = links;
    }
}

std::optional<game::EnemyVariantDefinition> WorldSimulation::rolledVariant(const entity::MapNpcInstance& npc) const {
    if (!npc.variantId.has_value()) return std::nullopt;
    for (const auto& v : game.definition().combat.enemyVariants) {
        if (v.id == *npc.variantId) return v;
    }
    return std::nullopt;
}

std::optional<game::EnemyVariantDefinition> WorldSimulation::npcVariant(const entity::MapNpcInstance& npc) const {
    auto v = rolledVariant(npc);
    if (!npc.scale.has_value()) return v;
    game::EnemyVariantDefinition base = v.has_value() ? *v : game::EnemyVariantDefinition{.id = "scaled", .label = ""};
    const auto& s = *npc.scale;
    base.attackPercent = base.attackPercent * s.attackPercent / 100;
    base.xpPercent = base.xpPercent * s.xpPercent / 100;
    base.dropRatePercent = base.dropRatePercent * s.dropRatePercent / 100;
    return base;
}

int WorldSimulation::npcLevelShift(const entity::MapNpcInstance& npc) const {
    return npc.scale.has_value() ? npc.scale->levelBonus : 0;
}

std::optional<game::EnemyVariantDefinition> WorldSimulation::rollVariantForNpc(const content::NpcDefinition* npcDef) {
    if (!npcDef) return std::nullopt;
    const auto& variants = game.definition().combat.enemyVariants;
    if (variants.empty()) return std::nullopt;
    if (npcDef->behavior != content::NpcBehavior::PASSIVE && npcDef->behavior != content::NpcBehavior::ATTACK_ON_SIGHT) {
        return std::nullopt;
    }
    if (npcDef->xpReward <= 0 || containsIgnoreCase(npcDef->title, "Boss")) return std::nullopt;
    if (!monsterMayBeElite(*npcDef)) return std::nullopt;
    const int roll = rng->nextInt(10000);
    int acc = 0;
    for (const auto& v : variants) {
        if (v.spawnBasisPoints <= 0) continue;
        acc += v.spawnBasisPoints;
        if (roll < acc) return v;
    }
    return std::nullopt;
}

std::map<std::string, stats::VitalState> WorldSimulation::spawnVitalsForNpc(
    const content::NpcDefinition* npcDef,
    const std::optional<game::EnemyVariantDefinition>& variant,
    const std::optional<entity::NpcScale>& scale
) const {
    std::map<std::string, stats::VitalState> out;
    for (const auto& v : game.definition().vitals) {
        int baseMax = (v.role == game::VitalRole::Life) ? 50 : 20;
        if (npcDef) {
            if (auto it = npcDef->vitals.find(v.id); it != npcDef->vitals.end()) baseMax = it->second;
        }
        int variantMax = baseMax;
        if (v.role == game::VitalRole::Life && variant.has_value()) {
            variantMax = std::max(1, static_cast<int>((static_cast<int64_t>(baseMax) * variant->hpPercent) / 100));
        }
        int maxVal = variantMax;
        if (v.role == game::VitalRole::Life && scale.has_value()) {
            maxVal = std::max(1, static_cast<int>((static_cast<int64_t>(variantMax) * scale->hpPercent) / 100));
        }
        out[v.id] = stats::VitalState{maxVal, maxVal};
    }
    return out;
}

void WorldSimulation::syncMapNpcSpawns(const map::MapDefinition& map) {
    auto& list = mapNpcs[map.id];
    const auto previous = list;
    list.clear();
    for (const auto& slot : map.npcSpawns) {
        const int homeX = std::clamp(slot.spawnX, 0, map.width - 1);
        const int homeY = std::clamp(slot.spawnY, 0, map.height - 1);
        bool keptFound = false;
        for (const auto& prev : previous) {
            if (prev.spawnSlotIndex == slot.slotIndex && prev.npcId == slot.npcId &&
                prev.homeX == homeX && prev.homeY == homeY) {
                list.push_back(prev);
                keptFound = true;
                break;
            }
        }
        if (keptFound) continue;
        auto dit = npcs.find(slot.npcId);
        const content::NpcDefinition* npcDef = dit != npcs.end() ? &dit->second : nullptr;
        const auto variant = rollVariantForNpc(npcDef);
        entity::MapNpcInstance inst;
        inst.instanceId = "npc-" + std::to_string(map.id) + "-" + std::to_string(slot.slotIndex);
        inst.spawnSlotIndex = slot.slotIndex;
        inst.npcId = slot.npcId;
        inst.mapId = map.id;
        inst.tileX = homeX;
        inst.tileY = homeY;
        inst.homeX = homeX;
        inst.homeY = homeY;
        inst.vitals = spawnVitalsForNpc(npcDef, variant);
        if (variant.has_value()) inst.variantId = variant->id;
        list.push_back(std::move(inst));
    }
}

void WorldSimulation::syncMapResourceNodes(const map::MapDefinition& map) {
    auto& nodeMap = mapResources[map.id];
    const auto previous = nodeMap;
    nodeMap.clear();
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            const auto* cell = map.getCell(x, y);
            if (!cell) continue;
            const auto* attr = cell->find<map::tile_attr::ResourceNode>();
            if (!attr) continue;
            const spatial::TileCoord coord{x, y};
            if (auto pit = previous.find(coord); pit != previous.end() && pit->second.resourceId == attr->resourceId) {
                nodeMap[coord] = pit->second;
                continue;
            }
            auto rit = resources.find(attr->resourceId);
            const int maxHealth = rit != resources.end() ? rit->second.maxHealth : 3;
            entity::MapResourceState st;
            st.mapId = map.id;
            st.tileX = x;
            st.tileY = y;
            st.resourceId = attr->resourceId;
            st.currentHealth = maxHealth;
            st.depleted = false;
            st.respawnAtTick = 0;
            nodeMap[coord] = std::move(st);
        }
    }
}

entity::CharacterState WorldSimulation::withTimersFromThisClock(const entity::CharacterState& character) const {
    auto out = character;
    bool changed = false;
    for (auto it = out.spellCooldowns.begin(); it != out.spellCooldowns.end();) {
        auto sit = spells.find(it->first);
        const bool keep = it->second <= currentTick ||
                          (sit != spells.end() && (it->second - currentTick) <= sit->second.cooldownTicks);
        if (!keep) { it = out.spellCooldowns.erase(it); changed = true; }
        else ++it;
    }
    if (out.lastMoveTick > currentTick) { out.lastMoveTick = 0; changed = true; }
    if (out.lastAttackTick > currentTick) { out.lastAttackTick = 0; changed = true; }
    return changed ? out : character;
}

std::vector<WorldSimulationEvent> WorldSimulation::spawnOrUpdatePlayer(const entity::CharacterState& character) {
    const bool isNewSpawn = !players.contains(character.id);
    entity::CharacterState cur = isNewSpawn ? positionAfterLogin(withTimersFromThisClock(character)) : character;
    if (isNewSpawn) {
        cur.inventory = cur.inventory.grownTo(game.definition().inventorySlots);
        std::vector<int> keptSpells;
        keptSpells.reserve(cur.knownSpellIds.size());
        for (int sid : cur.knownSpellIds) {
            auto sit = spells.find(sid);
            if (sit == spells.end() || sit->second.classReqIds.empty() ||
                std::find(sit->second.classReqIds.begin(), sit->second.classReqIds.end(), cur.classId) != sit->second.classReqIds.end()) {
                keptSpells.push_back(sid);
            }
        }
        cur.knownSpellIds = std::move(keptSpells);
        if (delegates.withRestedPoolFromAbsence) cur = delegates.withRestedPoolFromAbsence(*this, cur);
    }
    std::vector<WorldSimulationEvent> loginOut;
    if (isNewSpawn && delegates.resolveOfflineTrainingOnLogin) {
        cur = delegates.resolveOfflineTrainingOnLogin(*this, cur, loginOut);
    }
    cur = cur.recalculateVitals(game.toCore(), items, false);
    players[cur.id] = cur;
    if (isNewSpawn && cur.isGhost && delegates.releaseGhost) {
        delegates.releaseGhost(*this, cur.id);
        cur = players.at(cur.id);
    }
    std::vector<WorldSimulationEvent> out;
    out.push_back(ev::CharacterUpdated{cur});
    out.push_back(ev::PlayerMoved{cur, cur.position.mapId, cur.position.mapId});
    out.insert(out.end(), loginOut.begin(), loginOut.end());
    if (isNewSpawn) {
        if (game.definition().rested.has_value() && game.definition().rested->enabled && cur.restedXp > 0) {
            out.push_back(tellPlayer(cur, "You feel rested: kills pay bonus XP for a while.", "GOOD"));
        }
        if (delegates.fireCommonEvents) {
            delegates.fireCommonEvents(*this, cur.id, event::CommonEventTrigger::ON_LOGIN, out, [](std::string_view) { return true; });
        }
        if (delegates.fireMapEntryEvents) delegates.fireMapEntryEvents(*this, cur.id, out);
    }
    return out;
}

std::vector<WorldSimulationEvent> WorldSimulation::removePlayer(std::string_view characterId) {
    const std::string id(characterId);
    auto pit = players.find(id);
    if (pit == players.end()) return {};
    std::vector<WorldSimulationEvent> out;
    if (delegates.finishPendingEventsOnDisconnect) delegates.finishPendingEventsOnDisconnect(*this, id, out);
    stalls.erase(id);
    auto removed = std::move(pit->second);
    players.erase(pit);
    if (delegates.stampTrainingLogout) removed = delegates.stampTrainingLogout(*this, removed);
    if (game.definition().training.has_value() && game.definition().training->enabled) {
        out.push_back(ev::CharacterUpdated{removed});
    }
    lastPvpCombatTick.erase(id);
    craftingAnchors.erase(id);
    shopSessions.erase(id);
    shopBuybacks.erase(id);
    pendingDialogues.erase(id);
    pendingEventWaits.erase(id);
    pendingTextInputs.erase(id);
    lastHarvestTick.erase(id);
    for (auto it = tradeSessions.begin(); it != tradeSessions.end(); ++it) {
        if (it->second.initiatorId == id || it->second.partnerId == id) {
            out.push_back(ev::TradeUpdated{{it->second.initiatorId, it->second.partnerId}, std::nullopt});
            tradeSessions.erase(it);
            break;
        }
    }
    return out;
}

} // namespace morgana::domain::sim
