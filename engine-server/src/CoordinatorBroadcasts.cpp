#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/spatial/GridVisibility.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"

#include <algorithm>
#include <cstdlib>

namespace morgana::server {

using namespace morgana::domain;
using namespace morgana::protocol;

void MorganaWorldCoordinator::sendSeamViews() {
    if (!sim_->modules.isEnabled(sim::OptionalModule::SOFT_SEAMS)) return;
    for (const auto& [charId, session] : sessionByCharacterId_) {
        if (!session) continue;
        auto cit = clientCapabilitiesBySession_.find(session->sessionId());
        if (cit != clientCapabilitiesBySession_.end() && !cit->second.contains(std::string(ProtocolCapabilities::kSoftSeams))) {
            continue;
        }
        auto pit = sim_->players.find(charId);
        if (pit == sim_->players.end()) continue;
        const auto views = seamViews_.compute(pit->second);
        if (seamViews_.changed(charId, views)) {
            session->send(server_pkt::SeamView{views});
        }
    }
}

void MorganaWorldCoordinator::resyncMaps(ClientSession* session) {
    if (!session) return;
    mapRevisionsSent_.erase(session->sessionId());
    const auto charId = session->characterId();
    if (!charId.has_value()) return;
    auto pit = sim_->players.find(*charId);
    if (pit == sim_->players.end()) return;
    sendFullMapSnapshotTo(session, pit->second.position.mapId);
}

void MorganaWorldCoordinator::sendFullMapSnapshotTo(ClientSession* session, int mapId) {
    if (!session) return;
    auto mit = sim_->maps.find(mapId);
    if (mit == sim_->maps.end()) return;
    const auto& map = mit->second;

    std::map<int, map::MapDefinition> neighborMaps;
    std::map<int, map::TileOffset> neighborOffsets;
    if (sim_->layout.isPlaced(mapId)) {
        const int margin = sim_->game.definition().worldLayout.has_value()
            ? sim_->game.definition().worldLayout->neighborMarginTiles
            : map::WorldLayoutDefinition::kDefaultMargin;
        for (const auto& [other, offset] : sim_->layout.around(mapId, margin)) {
            neighborMaps[other->id] = *other;
            neighborOffsets[other->id] = offset;
        }
    } else {
        for (int nId : {map.neighbors.northMapId, map.neighbors.southMapId, map.neighbors.eastMapId, map.neighbors.westMapId}) {
            if (nId <= 0) continue;
            if (auto nit = sim_->maps.find(nId); nit != sim_->maps.end()) {
                neighborMaps[nId] = nit->second;
            }
        }
    }

    const entity::CharacterState* viewerChar = nullptr;
    if (auto cid = session->characterId(); cid.has_value()) {
        if (auto pit = sim_->players.find(*cid); pit != sim_->players.end()) viewerChar = &pit->second;
    }

    std::vector<PublicPlayerSnapshot> playersOnMap;
    for (const auto& [_, p] : sim_->players) {
        if (p.position.mapId != mapId) continue;
        if (!viewerChar || p.id == viewerChar->id || viewerSeesTile(viewerChar, mapId, p.position.tileX, p.position.tileY)) {
            playersOnMap.push_back(toPublicSnapshot(p));
        }
    }

    std::vector<entity::MapNpcInstance> npcsOnMap;
    if (auto nit = sim_->mapNpcs.find(mapId); nit != sim_->mapNpcs.end()) {
        for (const auto& npc : nit->second) {
            if (!isHiddenForViewer(viewerChar, npc)) npcsOnMap.push_back(npc);
        }
    }

    if (viewerChar) {
        auto& revealed = revealedConditionalNpcs_[viewerChar->id];
        revealed.clear();
        for (const auto& npc : npcsOnMap) {
            if (auto dit = sim_->npcs.find(npc.npcId); dit != sim_->npcs.end() && !dit->second.visibleVariable.empty()) {
                revealed.insert(npc.instanceId);
            }
        }
        if (sim_->game.definition().exploration.has_value() && sim_->game.definition().exploration->hideEntitiesOutsideLos) {
            auto& visSet = losVisibleEntities_[viewerChar->id];
            visSet.clear();
            for (const auto& p : playersOnMap) {
                if (p.characterId != viewerChar->id) visSet.insert("p:" + p.characterId);
            }
            for (const auto& n : npcsOnMap) visSet.insert("n:" + n.instanceId);
        }
    }

    std::vector<entity::MapGroundItem> groundOnMap;
    if (auto git = sim_->mapGroundItems.find(mapId); git != sim_->mapGroundItems.end()) groundOnMap = git->second;
    std::vector<entity::MapProjectile> projOnMap;
    if (auto prit = sim_->mapProjectiles.find(mapId); prit != sim_->mapProjectiles.end()) projOnMap = prit->second;
    std::vector<entity::MapResourceState> resOnMap;
    if (auto rit = sim_->mapResources.find(mapId); rit != sim_->mapResources.end()) {
        resOnMap.reserve(rit->second.size());
        for (const auto& [_, r] : rit->second) resOnMap.push_back(r);
    }

    auto capsIt = clientCapabilitiesBySession_.find(session->sessionId());
    const bool hasCaps = (capsIt != clientCapabilitiesBySession_.end());
    const bool cached = hasCaps && capsIt->second.contains(std::string(ProtocolCapabilities::kMapCache));
    const bool wantsObjects = hasCaps && capsIt->second.contains(std::string(ProtocolCapabilities::kWorldObjects));

    std::map<int, int>* sent = cached ? &mapRevisionsSent_[session->sessionId()] : nullptr;
    auto needed = [sent](const map::MapDefinition& m) {
        if (!sent) return true;
        auto it = sent->find(m.id);
        return it == sent->end() || it->second != m.revision;
    };

    server_pkt::MapStateSnapshot snap;
    if (cached) {
        snap.mapRefs.push_back(MapRef{map.id, map.revision});
        for (const auto& [_, nm] : neighborMaps) snap.mapRefs.push_back(MapRef{nm.id, nm.revision});
    }
    if (needed(map)) {
        snap.activeMap = map;
        if (sent) (*sent)[map.id] = map.revision;
    }
    for (const auto& [nid, nm] : neighborMaps) {
        if (needed(nm)) {
            snap.neighborMaps[nid] = nm;
            if (sent) (*sent)[nid] = nm.revision;
        }
    }
    snap.neighborOffsets = std::move(neighborOffsets);
    snap.players = std::move(playersOnMap);
    snap.npcs = std::move(npcsOnMap);
    snap.groundItems = std::move(groundOnMap);
    snap.projectiles = std::move(projOnMap);
    snap.resources = std::move(resOnMap);
    if (wantsObjects) {
        auto objs = sim_->worldObjectsOn(mapId);
        std::sort(objs.begin(), objs.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        snap.worldObjects = std::move(objs);
    }
    snap.serverTick = sim_->effectiveWorldTick();
    session->send(snap);

    if (auto tit = sim_->turnStates.find(mapId); tit != sim_->turnStates.end()) {
        const auto& st = tit->second;
        session->send(server_pkt::TurnStateUpdate{mapId, true, st.round, st.phase, st.activeParticipantId, st.ticksRemaining});
    }
    if (auto swit = sim_->mapSwarms.find(mapId); swit != sim_->mapSwarms.end() && !swit->second.empty()) {
        server_pkt::SwarmSnapshotPacket swp;
        swp.mapId = mapId;
        swp.entities.reserve(swit->second.size());
        for (const auto& e : swit->second) {
            swp.entities.push_back(server_pkt::SwarmEntityDto{
                e.id, e.kind, e.spriteId, e.x, e.y, e.hp, e.maxHp, e.radiusTiles
            });
        }
        session->send(swp);
    }

    if (sim_->modules.isEnabled(sim::OptionalModule::SOFT_SEAMS) &&
        (!hasCaps || capsIt->second.contains(std::string(ProtocolCapabilities::kSoftSeams)))) {
        if (auto cid = session->characterId(); cid.has_value()) {
            seamViews_.forget(*cid);
            if (auto pit = sim_->players.find(*cid); pit != sim_->players.end()) {
                const auto views = seamViews_.compute(pit->second);
                if (seamViews_.changed(*cid, views)) session->send(server_pkt::SeamView{views});
            }
        }
    }
}

PublicPlayerSnapshot MorganaWorldCoordinator::toPublicSnapshot(const entity::CharacterState& player) const {
    PublicPlayerSnapshot snap;
    snap.characterId = player.id;
    snap.name = player.name;
    snap.level = player.level;
    snap.spriteId = player.spriteId;
    snap.accessRank = access::accessRank(player.accessLevel);
    snap.nameplateColorHex = std::string(access::accessNameplateColorHex(player.accessLevel));
    if (player.guildId.has_value()) {
        if (auto git = sim_->guilds.find(*player.guildId); git != sim_->guilds.end()) {
            snap.guildTag = git->second.tag;
        }
    }
    snap.isRoguePk = player.isRoguePk;
    snap.isGhost = player.isGhost;
    snap.isAfkTraining = player.trainingState.afkActive;
    if (auto sit = sim_->stalls.find(player.id); sit != sim_->stalls.end() && sit->second.open) {
        snap.stallTitle = sit->second.title;
    }
    snap.pkPoints = player.pkPoints;
    snap.vitals = player.vitals;
    snap.position = player.position;

    const auto& sprites = sim_->game.definition().sprites;
    const bool bakedGear = sprites.has_value() && sprites->hasBakedGear(player.spriteId);
    if (!bakedGear) {
        snap.paperdollSpriteIds = player.equipment.paperdollLayers(sim_->items);
    }
    if (sprites.has_value() && sprites->paperdollingV2) {
        const auto emptyEq = item::EquipmentLoadout{};
        const auto& eq = bakedGear ? emptyEq : player.equipment;
        const std::optional<std::string> topRarity = sim_->game.definition().loot.has_value()
            ? sim_->game.definition().loot->topRarityId()
            : std::nullopt;
        snap.paperdollLayers = item::resolveCharacterLayers(
            player.paperdollBaseLayers, eq, sim_->items, player.position.direction, player.classId, topRarity
        );
    }
    snap.castingSpellId = player.castingSpellId;
    snap.castFinishTick = player.castFinishTick;
    snap.castTotalTicks = player.castTotalTicks;
    snap.castRemainingTicks = player.isCasting()
        ? static_cast<int>(std::max<int64_t>(0, player.castFinishTick - sim_->currentTick))
        : 0;
    return snap;
}

WorldContentCatalogDto MorganaWorldCoordinator::buildCatalogDto() const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    WorldContentCatalogDto dto;
    for (const auto& [_, v] : sim_->classes) dto.classes.push_back(v);
    for (const auto& [_, v] : sim_->items) dto.items.push_back(v);
    for (const auto& [_, v] : sim_->npcs) dto.npcs.push_back(v);
    for (const auto& [_, v] : sim_->spells) dto.spells.push_back(v);
    for (const auto& [_, v] : sim_->shops) dto.shops.push_back(v);
    for (const auto& [_, v] : sim_->resources) dto.resources.push_back(v);
    for (const auto& [_, v] : sim_->recipes) dto.recipes.push_back(v);
    for (const auto& [_, v] : sim_->quests) dto.quests.push_back(v);
    for (const auto& [_, v] : sim_->events) dto.events.push_back(v);
    for (const auto& [_, v] : sim_->commonEvents) dto.commonEvents.push_back(v);
    for (const auto& [_, v] : sim_->animations) dto.animations.push_back(v);
    for (const auto& [_, v] : sim_->actionSkills) dto.actionSkills.push_back(v);
    for (const auto& [_, v] : sim_->weaponSets) dto.weaponSets.push_back(v);
    for (const auto& [_, v] : sim_->tilesets) dto.tilesets.push_back(v);
    for (const auto& [_, m] : sim_->contentMaps()) {
        dto.maps.push_back(MapSummary{m.id, m.name, m.width, m.height, m.revision});
    }
    return dto;
}

void MorganaWorldCoordinator::broadcastTileChanges(int mapId, const std::vector<map::TileChange>& changes) {
    if (changes.empty()) return;
    SharedFrame frame(server_pkt::MapTilesChanged{mapId, changes});
    std::optional<server_pkt::MapDefinitionUpdated> whole;
    for (const auto& [charId, session] : sessionByCharacterId_) {
        if (!session) continue;
        auto cit = clientCapabilitiesBySession_.find(session->sessionId());
        if (cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kTileEdits))) {
            session->sendFrame(frame);
        } else if (auto pit = sim_->players.find(charId); pit != sim_->players.end() && pit->second.position.mapId == mapId) {
            if (!whole.has_value()) {
                if (auto mit = sim_->maps.find(mapId); mit != sim_->maps.end()) {
                    whole = server_pkt::MapDefinitionUpdated{mit->second};
                }
            }
            if (whole.has_value()) session->send(*whole);
        }
    }
}

void MorganaWorldCoordinator::broadcastWorldObjects(int mapId, const ServerPacket& packet) {
    SharedFrame frame(packet);
    for (const auto& [id, p] : sim_->players) {
        if (p.position.mapId != mapId) continue;
        auto sit = sessionByCharacterId_.find(id);
        if (sit == sessionByCharacterId_.end() || !sit->second) continue;
        auto cit = clientCapabilitiesBySession_.find(sit->second->sessionId());
        if (cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kWorldObjects))) {
            sit->second->sendFrame(frame);
        }
    }
}

void MorganaWorldCoordinator::broadcastToMap(
    int mapId,
    const ServerPacket& packet,
    const std::function<bool(const entity::CharacterState&)>& exclude
) {
    SharedFrame frame(packet);
    for (const auto& [id, p] : sim_->players) {
        if (p.position.mapId != mapId) continue;
        if (exclude && exclude(p)) continue;
        if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
            sit->second->sendFrame(frame);
        }
    }
}

void MorganaWorldCoordinator::broadcastNear(
    int mapId, int tileX, int tileY, const ServerPacket& packet,
    int alsoX, int alsoY, const std::string& alwaysTo,
    const std::function<bool(const entity::CharacterState&)>& exclude
) {
    if (!areaOfInterest_.has_value()) {
        broadcastToMap(mapId, packet, exclude);
        return;
    }
    SharedFrame frame(packet);
    for (const auto& [id, p] : sim_->players) {
        if (p.position.mapId != mapId) continue;
        if (exclude && exclude(p)) continue;
        if (id == alwaysTo ||
            areaOfInterest_->sees(p.position.tileX, p.position.tileY, tileX, tileY) ||
            areaOfInterest_->sees(p.position.tileX, p.position.tileY, alsoX, alsoY)) {
            if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
                sit->second->sendFrame(frame);
            }
        }
    }
}

void MorganaWorldCoordinator::broadcastPlayerUpdate(const entity::CharacterState& character) {
    const auto snapshot = toPublicSnapshot(character);
    const server_pkt::PlayerUpdated pkt{snapshot};
    const int x = character.position.tileX;
    const int y = character.position.tileY;
    const std::string key = "p:" + character.id;
    std::pair<int, int> before{x, y};
    if (auto bt = lastEntityTile_.find(key); bt != lastEntityTile_.end()) before = bt->second;
    lastEntityTile_[key] = {x, y};

    auto pit = lastPlayerSent_.find(character.id);
    const bool onlyMoved = (pit != lastPlayerSent_.end() &&
                            pit->second.position.mapId == snapshot.position.mapId &&
                            lookOf(pit->second) == lookOf(snapshot));
    auto exclude = viewerExcludeFor(character.id, character.position.mapId, x, y);
    if (onlyMoved) {
        if (pit->second.position == snapshot.position) return;
        pit->second = snapshot;
        broadcastNearDelta(
            character.position.mapId, x, y, before.first, before.second,
            pkt, server_pkt::PlayerMoved{character.id, snapshot.position, 0}, character.id, exclude
        );
        const auto across = crossBorderViewers(character.position.mapId, x, y);
        if (!across.empty()) {
            const server_pkt::PlayerMoved movedAcross{character.id, snapshot.position, character.position.mapId};
            for (const auto& viewer : across) {
                if (viewer != character.id) queueMove(viewer, movedAcross);
            }
        }
    } else {
        lastPlayerSent_[character.id] = snapshot;
        broadcastNear(character.position.mapId, x, y, pkt, before.first, before.second, character.id, exclude);
        for (const auto& viewer : crossBorderViewers(character.position.mapId, x, y)) {
            if (viewer != character.id) {
                if (auto sit = sessionByCharacterId_.find(viewer); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(pkt);
                }
            }
        }
    }
}

std::function<bool(const entity::CharacterState&)> MorganaWorldCoordinator::viewerExcludeFor(
    const std::string& subjectId, int mapId, int x, int y
) const {
    auto base = capExclude(subjectId);
    const bool los = sim_->game.definition().exploration.has_value() &&
                     sim_->game.definition().exploration->hideEntitiesOutsideLos;
    if (!los) return base;
    return [this, base, subjectId, mapId, x, y](const entity::CharacterState& viewer) {
        if (base && base(viewer)) return true;
        return viewer.id != subjectId && !viewerSeesTile(&viewer, mapId, x, y);
    };
}

bool MorganaWorldCoordinator::viewerSeesTile(const entity::CharacterState* viewer, int mapId, int tx, int ty) const {
    if (!sim_->game.definition().exploration.has_value()) return true;
    const auto& exp = *sim_->game.definition().exploration;
    if (!exp.hideEntitiesOutsideLos || !viewer || viewer->position.mapId != mapId) return true;
    auto mit = sim_->maps.find(mapId);
    if (mit == sim_->maps.end()) return true;
    const auto& map = mit->second;
    if (exp.safeZonesFullVision && map.moral == map::MapMoral::SAFE_ZONE) return true;
    const int vx = viewer->position.tileX;
    const int vy = viewer->position.tileY;
    const int dx = tx - vx;
    const int dy = ty - vy;
    const int r = exp.visionRadiusTiles;
    if (dx * dx + dy * dy > r * r) return false;
    return spatial::GridVisibility::hasLineOfSight(map.width, map.height, vx, vy, tx, ty, [&](int ox, int oy) {
        const auto* c = map.getCell(ox, oy);
        return (c && c->isBlocked()) || sim_->isTileBlockedByObject(mapId, ox, oy);
    });
}

void MorganaWorldCoordinator::syncLosEntitiesForViewer(const entity::CharacterState& viewer) {
    if (!sim_->game.definition().exploration.has_value() ||
        !sim_->game.definition().exploration->hideEntitiesOutsideLos) {
        return;
    }
    auto sit = sessionByCharacterId_.find(viewer.id);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    auto* session = sit->second;
    const int mapId = viewer.position.mapId;
    auto& prev = losVisibleEntities_[viewer.id];
    std::set<std::string> next;
    for (const auto& [_, p] : sim_->players) {
        if (p.id == viewer.id || p.position.mapId != mapId) continue;
        if (!viewerSeesTile(&viewer, mapId, p.position.tileX, p.position.tileY)) continue;
        const std::string key = "p:" + p.id;
        next.insert(key);
        if (!prev.contains(key)) session->send(server_pkt::PlayerUpdated{toPublicSnapshot(p)});
    }
    for (const auto& key : prev) {
        if (key.rfind("p:", 0) == 0 && !next.contains(key)) {
            session->send(server_pkt::PlayerLeftMap{key.substr(2), mapId});
        }
    }
    if (auto nit = sim_->mapNpcs.find(mapId); nit != sim_->mapNpcs.end()) {
        for (const auto& npc : nit->second) {
            if (isHiddenForViewer(&viewer, npc)) continue;
            const std::string key = "n:" + npc.instanceId;
            next.insert(key);
            if (!prev.contains(key)) session->send(server_pkt::NpcUpdated{npc});
        }
    }
    prev = std::move(next);
}

std::function<bool(const entity::CharacterState&)> MorganaWorldCoordinator::capExclude(const std::string& characterId) const {
    if (visiblePlayers_.empty()) return {};
    return [this, characterId](const entity::CharacterState& viewer) {
        return !capAllows(viewer, characterId);
    };
}

PublicPlayerSnapshot MorganaWorldCoordinator::lookOf(const PublicPlayerSnapshot& s) {
    PublicPlayerSnapshot copy = s;
    copy.position = spatial::WorldPosition{0, 0, 0};
    copy.vitals.clear();
    if (auto it = s.vitals.find("hp"); it != s.vitals.end()) copy.vitals["hp"] = it->second;
    return copy;
}

bool MorganaWorldCoordinator::isHiddenForViewer(const entity::CharacterState* viewer, const entity::MapNpcInstance& npc) const {
    if (isShadowedByCompanion(viewer, npc)) return true;
    if (!npc.ownerId.has_value()) {
        if (auto dit = sim_->npcs.find(npc.npcId); dit != sim_->npcs.end() && !dit->second.visibleVariable.empty()) {
            int val = 0;
            if (viewer) {
                if (auto vit = viewer->variables.find(dit->second.visibleVariable); vit != viewer->variables.end()) {
                    val = vit->second;
                }
            }
            if (val <= 0) return true;
        }
        if (!viewerSeesTile(viewer, npc.mapId, npc.tileX, npc.tileY)) return true;
    }
    return false;
}

void MorganaWorldCoordinator::syncConditionalNpcsForViewer(const entity::CharacterState& character) {
    auto sit = sessionByCharacterId_.find(character.id);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    const int mapId = character.position.mapId;
    auto nit = sim_->mapNpcs.find(mapId);
    if (nit == sim_->mapNpcs.end()) return;
    auto& revealed = revealedConditionalNpcs_[character.id];
    for (const auto& npc : nit->second) {
        if (npc.ownerId.has_value()) continue;
        auto dit = sim_->npcs.find(npc.npcId);
        if (dit == sim_->npcs.end() || dit->second.visibleVariable.empty()) continue;
        if (!isHiddenForViewer(&character, npc) && revealed.insert(npc.instanceId).second) {
            sit->second->send(server_pkt::NpcUpdated{npc});
        }
    }
}

bool MorganaWorldCoordinator::isShadowedByCompanion(const entity::CharacterState* viewer, const entity::MapNpcInstance& npc) const {
    if (!sim_->modules.isEnabled(sim::OptionalModule::COMPANIONS)) return false;
    if (!viewer || npc.ownerId.has_value() || viewer->companionNpcIds.empty()) return false;
    const auto mit = sim_->maps.find(npc.mapId);
    const auto moral = (mit != sim_->maps.end()) ? std::optional<map::MapMoral>(mit->second.moral) : std::nullopt;
    const auto ndit = sim_->npcs.find(npc.npcId);
    const std::string* npcName = (ndit != sim_->npcs.end()) ? &ndit->second.name : nullptr;
    for (int cid : viewer->companionNpcIds) {
        auto cdit = sim_->npcs.find(cid);
        if (cdit == sim_->npcs.end()) continue;
        const auto& def = cdit->second;
        if (def.companion.has_value() && !def.companion->followInSafeZone && moral == map::MapMoral::SAFE_ZONE) continue;
        if (def.companion.has_value() && def.companion->hidesNpcId.has_value()) {
            if (*def.companion->hidesNpcId == npc.npcId) return true;
        } else if (npcName && def.name == *npcName) {
            return true;
        }
    }
    return false;
}

void MorganaWorldCoordinator::syncShadowedResidentForCompanion(
    const entity::MapNpcInstance& companion,
    const entity::MapNpcInstance* prev
) {
    if (!companion.ownerId.has_value()) return;
    auto oit = sim_->players.find(*companion.ownerId);
    if (oit == sim_->players.end() || oit->second.position.mapId != companion.mapId) return;
    const bool wasActive = prev && prev->isAlive(sim_->game.lifeVitalId()) && prev->mapId == companion.mapId;
    const bool isActive = companion.isAlive(sim_->game.lifeVitalId());
    if (wasActive == isActive) return;
    auto sit = sessionByCharacterId_.find(*companion.ownerId);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    auto cdit = sim_->npcs.find(companion.npcId);
    if (cdit == sim_->npcs.end()) return;
    const std::string& compName = cdit->second.name;
    const std::string& lifeId = sim_->game.lifeVitalId();
    auto nit = sim_->mapNpcs.find(companion.mapId);
    if (nit == sim_->mapNpcs.end()) return;
    for (const auto& worldNpc : nit->second) {
        if (worldNpc.ownerId.has_value()) continue;
        auto wdit = sim_->npcs.find(worldNpc.npcId);
        if (wdit == sim_->npcs.end() || wdit->second.name != compName) continue;
        if (isActive) {
            auto hidden = worldNpc;
            int maxV = 1;
            if (auto vit = hidden.vitals.find(lifeId); vit != hidden.vitals.end()) maxV = vit->second.max;
            hidden.vitals[lifeId] = stats::VitalState{0, maxV};
            hidden.respawnAtTick = 0;
            sit->second->send(server_pkt::NpcUpdated{hidden});
        } else {
            sit->second->send(server_pkt::NpcUpdated{worldNpc});
        }
    }
}

void MorganaWorldCoordinator::broadcastNpcUpdate(const entity::MapNpcInstance& npc) {
    const std::string key = "n:" + npc.instanceId;
    std::pair<int, int> before{npc.tileX, npc.tileY};
    if (auto bt = lastEntityTile_.find(key); bt != lastEntityTile_.end()) before = bt->second;
    lastEntityTile_[key] = {npc.tileX, npc.tileY};

    auto pit = lastNpcSent_.find(npc.instanceId);
    const entity::MapNpcInstance* prevPtr = (pit != lastNpcSent_.end()) ? &pit->second : nullptr;
    const server_pkt::NpcUpdated full{npc};

    std::function<bool(const entity::CharacterState&)> hideShadowed;
    if (!npc.ownerId.has_value()) {
        hideShadowed = [this, &npc](const entity::CharacterState& p) { return isHiddenForViewer(&p, npc); };
    } else {
        syncShadowedResidentForCompanion(npc, prevPtr);
    }

    const bool onlyMoved = (prevPtr != nullptr && prevPtr->mapId == npc.mapId && npcLook(*prevPtr) == npcLook(npc));
    if (onlyMoved) {
        if (prevPtr->tileX == npc.tileX && prevPtr->tileY == npc.tileY &&
            prevPtr->direction == npc.direction && prevPtr->subPixel == npc.subPixel &&
            prevPtr->pixelX == npc.pixelX && prevPtr->pixelY == npc.pixelY &&
            prevPtr->wanderX == npc.wanderX && prevPtr->wanderY == npc.wanderY &&
            prevPtr->altitudePx == npc.altitudePx) {
            return;
        }
        lastNpcSent_[npc.instanceId] = npc;
        server_pkt::NpcMoved moved{
            npc.instanceId, npc.tileX, npc.tileY, npc.direction, 0,
            npc.subPixel, npc.pixelX, npc.pixelY, npc.wanderX, npc.wanderY, 0, npc.altitudePx
        };
        broadcastNearDelta(npc.mapId, npc.tileX, npc.tileY, before.first, before.second, full, moved, "", hideShadowed);
        const auto across = crossBorderViewers(npc.mapId, npc.tileX, npc.tileY);
        if (!across.empty()) {
            moved.mapId = npc.mapId;
            for (const auto& viewer : across) {
                auto vit = sim_->players.find(viewer);
                if (!hideShadowed || vit == sim_->players.end() || !hideShadowed(vit->second)) {
                    queueMove(viewer, moved);
                }
            }
        }
    } else {
        lastNpcSent_[npc.instanceId] = npc;
        broadcastNear(npc.mapId, npc.tileX, npc.tileY, full, before.first, before.second, "", hideShadowed);
        crossBorderSend(npc.mapId, npc.tileX, npc.tileY, full);
    }
}

std::vector<std::string> MorganaWorldCoordinator::crossBorderViewers(int mapId, int tileX, int tileY) const {
    if (!sim_->layout.isPlaced(mapId) || !sim_->modules.isEnabled(sim::OptionalModule::SOFT_SEAMS)) return {};
    const int view = sim_->game.definition().worldLayout.has_value()
        ? sim_->game.definition().worldLayout->seamViewTiles
        : map::WorldLayoutDefinition::kDefaultSeamView;
    std::vector<std::string> out;
    for (const auto& [_, p] : sim_->players) {
        if (p.position.mapId == mapId) continue;
        const auto offset = sim_->layout.offsetBetween(mapId, p.position.mapId);
        if (!offset.has_value()) continue;
        if (std::abs(p.position.tileX + offset->x - tileX) > view ||
            std::abs(p.position.tileY + offset->y - tileY) > view) {
            continue;
        }
        auto sit = sessionByCharacterId_.find(p.id);
        if (sit == sessionByCharacterId_.end() || !sit->second) continue;
        auto cit = clientCapabilitiesBySession_.find(sit->second->sessionId());
        if (cit != clientCapabilitiesBySession_.end() && !cit->second.contains(std::string(ProtocolCapabilities::kSoftSeams))) {
            continue;
        }
        out.push_back(p.id);
    }
    return out;
}

void MorganaWorldCoordinator::crossBorderSend(int mapId, int tileX, int tileY, const ServerPacket& packet) {
    for (const auto& viewer : crossBorderViewers(mapId, tileX, tileY)) {
        if (auto sit = sessionByCharacterId_.find(viewer); sit != sessionByCharacterId_.end() && sit->second) {
            sit->second->send(packet);
        }
    }
}

entity::MapNpcInstance MorganaWorldCoordinator::npcLook(const entity::MapNpcInstance& n) {
    entity::MapNpcInstance c = n;
    c.tileX = 0; c.tileY = 0;
    c.direction = spatial::Direction::DOWN;
    c.lastMoveTick = 0; c.subPixel = false;
    c.pixelX = 0.0f; c.pixelY = 0.0f;
    c.wanderX = -1; c.wanderY = -1;
    c.lastAttackTick = 0; c.lastSpellCastTick = 0;
    c.strikeReadyTick = 0;
    c.threat.clear();
    c.abilityReadyTicks.clear();
    c.windUpUntil = 0; c.windUpX = 0.0f; c.windUpY = 0.0f;
    return c;
}

void MorganaWorldCoordinator::broadcastNearDelta(
    int mapId, int tileX, int tileY, int alsoX, int alsoY,
    const ServerPacket& full, const ServerPacket& compact,
    const std::string& alwaysTo,
    const std::function<bool(const entity::CharacterState&)>& exclude
) {
    SharedFrame fullFrame(full);
    for (const auto& [id, p] : sim_->players) {
        if (p.position.mapId != mapId) continue;
        if (exclude && exclude(p)) continue;
        auto sit = sessionByCharacterId_.find(id);
        if (sit == sessionByCharacterId_.end() || !sit->second) continue;
        if (!areaOfInterest_.has_value()) {
            queueMove(id, compact);
            continue;
        }
        const bool seesNew = areaOfInterest_->sees(p.position.tileX, p.position.tileY, tileX, tileY);
        const bool seesOld = areaOfInterest_->sees(p.position.tileX, p.position.tileY, alsoX, alsoY);
        if (seesNew && seesOld) queueMove(id, compact);
        else if (seesNew || seesOld || id == alwaysTo) sit->second->sendFrame(fullFrame);
    }
}

bool MorganaWorldCoordinator::freeFlightAdvanced(const entity::MapProjectile& a, const entity::MapProjectile& b) {
    if (!b.free) return false;
    if (!b.homingTargetId.empty() && (a.vx != b.vx || a.vy != b.vy)) return false;
    entity::MapProjectile c = a;
    c.px = b.px; c.py = b.py; c.vx = b.vx; c.vy = b.vy;
    c.ageTicks = b.ageTicks; c.remainingPixels = b.remainingPixels;
    c.currentTileX = b.currentTileX; c.currentTileY = b.currentTileY;
    c.remainingTiles = b.remainingTiles; c.nextStepTick = b.nextStepTick;
    c.hitEntityIds = b.hitEntityIds;
    return c == b;
}

void MorganaWorldCoordinator::syncViewerArea(const entity::CharacterState& character) {
    if (!areaOfInterest_.has_value()) return;
    auto sit = sessionByCharacterId_.find(character.id);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    auto* session = sit->second;
    const int mapId = character.position.mapId;
    const int x = character.position.tileX;
    const int y = character.position.tileY;
    auto oit = viewerAreas_.find(character.id);
    const std::optional<std::tuple<int, int, int>> old = (oit != viewerAreas_.end())
        ? std::optional<std::tuple<int, int, int>>(oit->second) : std::nullopt;
    viewerAreas_[character.id] = {mapId, x, y};
    if (!old.has_value() || std::get<0>(*old) != mapId ||
        !areaOfInterest_->cellChanged(std::get<1>(*old), std::get<2>(*old), x, y)) {
        return;
    }
    const int ox = std::get<1>(*old);
    const int oy = std::get<2>(*old);
    if (auto nit = sim_->mapNpcs.find(mapId); nit != sim_->mapNpcs.end()) {
        for (const auto& npc : nit->second) {
            if (areaOfInterest_->newlyCovered(ox, oy, x, y, npc.tileX, npc.tileY) && !isHiddenForViewer(&character, npc)) {
                session->send(server_pkt::NpcUpdated{npc});
            }
        }
    }
    for (const auto& [_, other] : sim_->players) {
        if (other.id != character.id && other.position.mapId == mapId && capAllows(character, other.id) &&
            areaOfInterest_->newlyCovered(ox, oy, x, y, other.position.tileX, other.position.tileY)) {
            session->send(server_pkt::PlayerUpdated{toPublicSnapshot(other)});
        }
    }
    if (auto rit = sim_->mapResources.find(mapId); rit != sim_->mapResources.end()) {
        for (const auto& [_, res] : rit->second) {
            if (areaOfInterest_->newlyCovered(ox, oy, x, y, res.tileX, res.tileY)) {
                session->send(server_pkt::ResourceNodeUpdated{res});
            }
        }
    }
}

void MorganaWorldCoordinator::broadcastToAll(const ServerPacket& packet) {
    SharedFrame frame(packet);
    for (const auto& [_, session] : sessionsById_) {
        if (session) session->sendFrame(frame);
    }
}

} // namespace morgana::server
