#include "state/WorldState.hpp"
#include "ui/TipText.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::state {

static void pushToast(std::deque<ToastEntry>& toasts, ToastEntry entry) {
    for (auto& existing : toasts) {
        if (existing.title == entry.title && existing.text == entry.text && existing.kind == entry.kind) {
            existing.ageSec = 0.0f;
            existing.durationSec = std::max(existing.durationSec, entry.durationSec);
            return;
        }
    }
    toasts.push_back(std::move(entry));
    while (toasts.size() > 3) toasts.pop_front();
}

static float posToTileX(const protocol::WorldPosition& p) {
    return p.subPixel ? (p.pixelX / 32.0f) : static_cast<float>(p.tileX);
}

static float posToTileY(const protocol::WorldPosition& p) {
    return p.subPixel ? (p.pixelY / 32.0f) : static_cast<float>(p.tileY);
}

bool WorldState::apply(const protocol::ServerPacket& pkt, std::uint64_t nowMs) {
    bool mapChanged = false;

    std::visit([&](const auto& msg) {
        using T = std::decay_t<decltype(msg)>;
        if constexpr (std::is_same_v<T, protocol::AuthResultPacket>) {
            if (msg.success && !msg.characterId.empty()) {
                localCharacterId = msg.characterId;
            }
        } else if constexpr (std::is_same_v<T, protocol::MapStateSnapshotPacket>) {
            const int prevMapId = activeMapId;
            const bool seamlessTransition =
                (prevMapId > 0 && msg.activeMapId > 0 && msg.activeMapId != prevMapId &&
                 msg.neighborOffsets.count(prevMapId) > 0);
            if (msg.activeMapId > 0 && msg.activeMapId != activeMapId) {
                activeMapId = msg.activeMapId;
                mapChanged = true;
                floatingTexts.clear();
                spectateTargetId.clear(); // a new map: the camera is yours again
                particles.clear();
                bossTelegraphs.clear();
                skillEffects.clear();
                activeAnimations.clear();
                healthOrbs.clear();
                if (!seamlessTransition) {
                    seamMaps.clear();
                    seamMotion.clear();
                } else {
                    seamMaps.erase(
                        std::remove_if(seamMaps.begin(), seamMaps.end(), [&](const protocol::NeighborMapEntities& sm) {
                            return sm.mapId == msg.activeMapId || msg.neighborOffsets.count(sm.mapId) == 0;
                        }),
                        seamMaps.end()
                    );
                    protocol::NeighborMapEntities prevSeam;
                    prevSeam.mapId = prevMapId;
                    for (const auto& [_, ne] : npcs) {
                        if (!ne.alive) continue;
                        protocol::MapNpcInstance sn;
                        sn.instanceId = ne.instanceId;
                        sn.npcId = ne.npcId;
                        sn.name = ne.name;
                        sn.spriteId = ne.spriteId;
                        sn.direction = ne.direction;
                        sn.tileX = static_cast<int>(std::floor(ne.targetX + 0.5f));
                        sn.tileY = static_cast<int>(std::floor(ne.targetY + 0.5f));
                        sn.subPixel = true;
                        sn.pixelX = ne.targetX * 32.0f;
                        sn.pixelY = ne.targetY * 32.0f;
                        sn.hp = ne.hp;
                        sn.maxHp = ne.maxHp;
                        sn.alive = ne.alive;
                        prevSeam.npcs.push_back(std::move(sn));
                        seamMotion["n:" + ne.instanceId] = SeamEntityMotion{ne.visX, ne.visY, ne.targetX, ne.targetY, ne.moving};
                    }
                    for (const auto& [pid, pe] : players) {
                        if (pid == localCharacterId) continue;
                        protocol::PublicPlayerSnapshot sp;
                        sp.characterId = pe.characterId;
                        sp.name = pe.name;
                        sp.level = pe.level;
                        sp.spriteId = pe.spriteId;
                        sp.position.mapId = prevMapId;
                        sp.position.direction = pe.direction;
                        sp.position.tileX = static_cast<int>(std::floor(pe.targetX + 0.5f));
                        sp.position.tileY = static_cast<int>(std::floor(pe.targetY + 0.5f));
                        sp.position.subPixel = true;
                        sp.position.pixelX = pe.targetX * 32.0f;
                        sp.position.pixelY = pe.targetY * 32.0f;
                        sp.hp = pe.hp;
                        sp.maxHp = pe.maxHp;
                        sp.isGhost = pe.isGhost;
                        sp.paperdollLayers = pe.paperdollLayers;
                        prevSeam.players.push_back(std::move(sp));
                        seamMotion["p:" + pe.characterId] = SeamEntityMotion{pe.visX, pe.visY, pe.targetX, pe.targetY, pe.moving};
                    }
                    for (const auto& [_, res] : resources) {
                        prevSeam.resources.push_back(res);
                    }
                    prevSeam.groundItems = groundItems;
                    if (!prevSeam.npcs.empty() || !prevSeam.players.empty() ||
                        !prevSeam.resources.empty() || !prevSeam.groundItems.empty()) {
                        seamMaps.push_back(std::move(prevSeam));
                    }
                }
            }
            neighborOffsets = msg.neighborOffsets;
            serverTick = msg.serverTick;
            groundItems = msg.groundItems;
            resources.clear();
            for (const auto& r : msg.resources) {
                resources[std::to_string(r.tileX) + "," + std::to_string(r.tileY)] = r;
            }
            worldObjects.clear();
            for (const auto& wo : msg.worldObjects) {
                worldObjects[wo.id] = wo;
            }
            projectiles.clear();
            for (const auto& pr : msg.projectiles) {
                projectiles[pr.projectileId] = pr;
            }
            players.clear();
            for (const auto& sp : msg.players) {
                PlayerEntity pe;
                pe.characterId = sp.characterId;
                pe.name = sp.name;
                pe.level = sp.level;
                pe.spriteId = sp.spriteId;
                pe.direction = sp.position.direction;
                pe.zLevel = sp.position.zLevel;
                pe.targetX = posToTileX(sp.position);
                pe.targetY = posToTileY(sp.position);
                if (seamlessTransition) {
                    if (auto mit = seamMotion.find("p:" + sp.characterId); mit != seamMotion.end()) {
                        pe.visX = mit->second.visX;
                        pe.visY = mit->second.visY;
                        pe.moving = mit->second.moving;
                    } else {
                        pe.visX = pe.targetX;
                        pe.visY = pe.targetY;
                    }
                } else {
                    pe.visX = pe.targetX;
                    pe.visY = pe.targetY;
                }
                pe.hp = sp.hp;
                pe.maxHp = sp.maxHp;
                pe.isGhost = sp.isGhost;
                pe.castingSpellId = sp.castingSpellId;
                pe.castTotalTicks = sp.castTotalTicks;
                pe.castRemainingTicks = sp.castRemainingTicks;
                pe.paperdollLayers = sp.paperdollLayers;
                players[pe.characterId] = std::move(pe);
            }
            npcs.clear();
            for (const auto& sn : msg.npcs) {
                NpcEntity ne;
                ne.instanceId = sn.instanceId;
                ne.npcId = sn.npcId;
                ne.name = sn.name;
                ne.spriteId = sn.spriteId;
                ne.direction = sn.direction;
                ne.targetX = sn.subPixel ? (sn.pixelX / 32.0f) : static_cast<float>(sn.tileX);
                ne.targetY = sn.subPixel ? (sn.pixelY / 32.0f) : static_cast<float>(sn.tileY);
                if (seamlessTransition) {
                    if (auto mit = seamMotion.find("n:" + sn.instanceId); mit != seamMotion.end()) {
                        ne.visX = mit->second.visX;
                        ne.visY = mit->second.visY;
                        ne.moving = mit->second.moving;
                    } else {
                        ne.visX = ne.targetX;
                        ne.visY = ne.targetY;
                    }
                } else {
                    ne.visX = ne.targetX;
                    ne.visY = ne.targetY;
                }
                ne.hp = sn.hp;
                ne.maxHp = sn.maxHp;
                ne.alive = sn.alive;
                ne.levelBonus = sn.levelBonus;
                ne.ownerId = sn.ownerId;
                npcs[ne.instanceId] = std::move(ne);
            }
        } else if constexpr (std::is_same_v<T, protocol::CharacterSyncPacket>) {
            const bool hadSelf = (players.find(msg.characterId) != players.end());
            const int prevHp = localHp;
            const int prevLevel = localLevel;
            localCharacterId = msg.characterId;
            localBaseLayers = msg.paperdollBaseLayers;
            if (!msg.inventorySlots.empty()) {
                inventorySlots = msg.inventorySlots;
            }
            if (!msg.bankSlots.empty()) {
                bankSlots = msg.bankSlots;
            }
            lastAckMoveSeq = msg.ackMoveSeq;
            localHp = msg.hp;
            localMaxHp = msg.maxHp;
            localMp = msg.mp;
            localMaxMp = msg.maxMp;
            localStamina = msg.stamina;
            localMaxStamina = msg.maxStamina;
            localLevel = msg.level;
            localClassId = msg.classId;
            localXp = msg.xp;
            localXpToNext = msg.xpToNext;
            unspentStatPoints = msg.unspentStatPoints;
            variables = msg.variables;
            switches = msg.switches;
            stringVariables = msg.stringVariables;
            attributes = msg.attributes;
            vitals = msg.vitals;
            equipped = msg.equipped;
            if (!msg.hotbar.empty()) {
                hotbar = msg.hotbar;
            }
            knownSpellIds = msg.knownSpellIds;
            weaponProficiencyLevels = msg.weaponProficiencyLevels;
            equipmentProficiencyLevels = msg.equipmentProficiencyLevels;
            learnedUltimateSkillIds = msg.learnedUltimateSkillIds;
            learnedItemSkillIds = msg.learnedItemSkillIds;
            equippedUltimateSkillId = msg.equippedUltimateSkillId;
            quests = msg.quests;
            localIsGhost = msg.isGhost;
            localCastingSpellId = msg.castingSpellId;
            localCastTotalTicks = msg.castTotalTicks;
            localCastFinishTick = msg.castFinishTick;
            if (msg.position.mapId > 0 && msg.position.mapId != activeMapId) {
                activeMapId = msg.position.mapId;
                mapChanged = true;
            }
            auto& pe = players[msg.characterId];
            pe.characterId = msg.characterId;
            pe.name = msg.name;
            pe.level = msg.level;
            pe.spriteId = msg.spriteId;
            pe.direction = msg.position.direction;
            pe.zLevel = msg.position.zLevel;
            pe.targetX = posToTileX(msg.position);
            pe.targetY = posToTileY(msg.position);
            pe.visX = pe.targetX;
            pe.visY = pe.targetY;
            pe.hp = msg.hp;
            pe.maxHp = msg.maxHp;
            pe.isGhost = msg.isGhost;
            pe.castingSpellId = msg.castingSpellId;
            pe.castTotalTicks = msg.castTotalTicks;
            if (pe.paperdollLayers.empty() && !msg.paperdollBaseLayers.empty()) {
                pe.paperdollLayers = msg.paperdollBaseLayers;
            }
            if (hadSelf && prevLevel > 0 && msg.level > prevLevel) {
                spawnBurst(pe.visX + 0.5f, pe.visY + 0.4f, 24, 255, 224, 96, 2.2f, 0.95f, 3.5f, -1.6f);
                pendingShake = std::max(pendingShake, 3.5f);
                triggerFlash(0.18f, 255, 232, 130);
            } else if (hadSelf && msg.hp < prevHp && !msg.isGhost) {
                pe.hitFlashSec = 0.16f;
                pe.hitRecoilY = 2.5f;
                spawnBurst(pe.visX + 0.5f, pe.visY + 0.45f, 6, 245, 72, 72, 2.0f, 0.36f, 3.0f, 3.5f, true, true);
                pendingShake = std::max(pendingShake, 4.5f);
                if (prevHp - msg.hp >= std::max(15, pe.maxHp / 5)) {
                    triggerFlash(0.22f, 255, 58, 58);
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::PlayerUpdatedPacket>) {
            const auto& sp = msg.player;
            auto& pe = players[sp.characterId];
            const bool isNew = pe.characterId.empty();
            const int prevHp = pe.hp;
            pe.characterId = sp.characterId;
            pe.name = sp.name;
            pe.level = sp.level;
            pe.spriteId = sp.spriteId;
            pe.direction = sp.position.direction;
            pe.zLevel = sp.position.zLevel;
            pe.targetX = posToTileX(sp.position);
            pe.targetY = posToTileY(sp.position);
            if (isNew || std::hypot(pe.targetX - pe.visX, pe.targetY - pe.visY) > 3.0f) {
                pe.visX = pe.targetX;
                pe.visY = pe.targetY;
            }
            pe.hp = sp.hp;
            pe.maxHp = sp.maxHp;
            pe.isGhost = sp.isGhost;
            pe.castingSpellId = sp.castingSpellId;
            pe.castTotalTicks = sp.castTotalTicks;
            pe.castRemainingTicks = sp.castRemainingTicks;
            pe.paperdollLayers = sp.paperdollLayers;
            if (!isNew && sp.hp < prevHp && !sp.isGhost) {
                pe.hitFlashSec = 0.16f;
                pe.hitRecoilY = 2.5f;
                if (sp.characterId == localCharacterId) {
                    spawnBurst(pe.visX + 0.5f, pe.visY + 0.45f, 6, 245, 72, 72, 2.0f, 0.36f, 3.0f, 3.5f, true, true);
                    pendingShake = std::max(pendingShake, 4.5f);
                    if (prevHp - sp.hp >= std::max(15, pe.maxHp / 5)) {
                        triggerFlash(0.22f, 255, 58, 58);
                    }
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::SpectateTargetPacket>) {
            spectateTargetId = msg.characterId;
        } else if constexpr (std::is_same_v<T, protocol::PlayerLeftMapPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                players.erase(msg.characterId);
            }
        } else if constexpr (std::is_same_v<T, protocol::NpcUpdatedPacket>) {
            const auto& sn = msg.npc;
            auto& ne = npcs[sn.instanceId];
            const bool isNew = ne.instanceId.empty();
            const bool wasDead = !ne.alive;
            const bool wasAlive = ne.alive;
            const int prevHp = ne.hp;
            ne.instanceId = sn.instanceId;
            ne.npcId = sn.npcId;
            ne.name = sn.name;
            ne.spriteId = sn.spriteId;
            ne.direction = sn.direction;
            const float newTx = sn.subPixel ? (sn.pixelX / 32.0f) : static_cast<float>(sn.tileX);
            const float newTy = sn.subPixel ? (sn.pixelY / 32.0f) : static_cast<float>(sn.tileY);
            const float stepDelta = std::hypot(newTx - ne.targetX, newTy - ne.targetY);
            if (!isNew && stepDelta > 0.01f && stepDelta <= 3.0f) {
                const float dtStep = std::clamp(ne.sinceStepSec, 0.14f, 0.90f);
                const float measured = std::clamp(stepDelta / dtStep, 1.8f, 6.2f);
                ne.estSpeed = (ne.estSpeed > 0.1f) ? (ne.estSpeed * 0.5f + measured * 0.5f) : measured;
                ne.sinceStepSec = 0.0f;
            }
            ne.targetX = newTx;
            ne.targetY = newTy;
            if (isNew || (wasDead && sn.alive) || !sn.alive || std::hypot(ne.targetX - ne.visX, ne.targetY - ne.visY) > 3.0f) {
                ne.visX = ne.targetX;
                ne.visY = ne.targetY;
                ne.moving = false;
                ne.moveHoldSec = 0.0f;
                ne.sinceStepSec = 0.0f;
            }
            ne.hp = sn.hp;
            ne.maxHp = sn.maxHp;
            ne.alive = sn.alive;
            ne.levelBonus = sn.levelBonus;
            ne.ownerId = sn.ownerId;
            if (!isNew && wasAlive) {
                if (sn.alive && sn.hp < prevHp) {
                    ne.hitFlashSec = 0.14f;
                    if (const PlayerEntity* lp = localPlayer()) {
                        const float dx = ne.visX - lp->visX, dy = ne.visY - lp->visY;
                        const float d = std::hypot(dx, dy);
                        if (d > 0.05f) {
                            ne.hitRecoilX = (dx / d) * 3.5f;
                            ne.hitRecoilY = (dy / d) * 3.5f;
                        } else {
                            ne.hitRecoilY = -3.0f;
                        }
                    }
                    spawnBurst(ne.visX + 0.5f, ne.visY + 0.45f, 7, 255, 212, 118, 2.4f, 0.34f, 3.0f, 4.0f, true, true);
                    if (prevHp - sn.hp >= std::max(15, ne.maxHp / 4)) {
                        pendingShake = std::max(pendingShake, 3.0f);
                    }
                } else if (!sn.alive) {
                    spawnBurst(ne.visX + 0.5f, ne.visY + 0.5f, 16, 235, 195, 130, 2.8f, 0.55f, 3.5f, 2.2f, true, true);
                    spawnBurst(ne.visX + 0.5f, ne.visY + 0.4f, 10, 120, 238, 255, 3.2f, 0.45f, 2.8f, -1.4f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.035f);
                    pendingShake = std::max(pendingShake, 4.0f);
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::NpcMovedPacket>) {
            if (auto it = npcs.find(msg.move.instanceId); it != npcs.end()) {
                it->second.direction = msg.move.direction;
                const float newTx = msg.move.subPixel ? (msg.move.pixelX / 32.0f) : static_cast<float>(msg.move.tileX);
                const float newTy = msg.move.subPixel ? (msg.move.pixelY / 32.0f) : static_cast<float>(msg.move.tileY);
                const float stepDelta = std::hypot(newTx - it->second.targetX, newTy - it->second.targetY);
                if (stepDelta > 0.01f && stepDelta <= 3.0f) {
                    const float dtStep = std::clamp(it->second.sinceStepSec, 0.14f, 0.90f);
                    const float measured = std::clamp(stepDelta / dtStep, 1.8f, 6.2f);
                    it->second.estSpeed = (it->second.estSpeed > 0.1f) ? (it->second.estSpeed * 0.5f + measured * 0.5f) : measured;
                    it->second.sinceStepSec = 0.0f;
                }
                it->second.targetX = newTx;
                it->second.targetY = newTy;
                if (!it->second.alive) {
                    it->second.visX = it->second.targetX;
                    it->second.visY = it->second.targetY;
                    it->second.moving = false;
                    it->second.moveHoldSec = 0.0f;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::PlayerMovedPacket>) {
            if (auto it = players.find(msg.move.characterId); it != players.end()) {
                it->second.direction = msg.move.position.direction;
                it->second.zLevel = msg.move.position.zLevel;
                it->second.targetX = posToTileX(msg.move.position);
                it->second.targetY = posToTileY(msg.move.position);
            }
        } else if constexpr (std::is_same_v<T, protocol::EntityMovesPacket>) {
            for (const auto& nm : msg.npcs) {
                if (auto it = npcs.find(nm.instanceId); it != npcs.end()) {
                    it->second.direction = nm.direction;
                    const float newTx = nm.subPixel ? (nm.pixelX / 32.0f) : static_cast<float>(nm.tileX);
                    const float newTy = nm.subPixel ? (nm.pixelY / 32.0f) : static_cast<float>(nm.tileY);
                    const float stepDelta = std::hypot(newTx - it->second.targetX, newTy - it->second.targetY);
                    if (stepDelta > 0.01f && stepDelta <= 3.0f) {
                        const float dtStep = std::clamp(it->second.sinceStepSec, 0.14f, 0.90f);
                        const float measured = std::clamp(stepDelta / dtStep, 1.8f, 6.2f);
                        it->second.estSpeed = (it->second.estSpeed > 0.1f) ? (it->second.estSpeed * 0.5f + measured * 0.5f) : measured;
                        it->second.sinceStepSec = 0.0f;
                    }
                    it->second.targetX = newTx;
                    it->second.targetY = newTy;
                    if (!it->second.alive) {
                        it->second.visX = it->second.targetX;
                        it->second.visY = it->second.targetY;
                        it->second.moving = false;
                        it->second.moveHoldSec = 0.0f;
                    }
                }
            }
            for (const auto& pm : msg.players) {
                if (auto it = players.find(pm.characterId); it != players.end()) {
                    it->second.direction = pm.position.direction;
                    it->second.zLevel = pm.position.zLevel;
                    it->second.targetX = posToTileX(pm.position);
                    it->second.targetY = posToTileY(pm.position);
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::FloatingTextPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                auto isItemLootText = [](const std::string& s) -> bool {
                    if (s.size() < 4 || s[0] != '+') return false;
                    std::size_t i = 1;
                    while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
                    if (i == 1 || i >= s.size() || s[i] != ' ') return false;
                    std::string rest = s.substr(i + 1);
                    for (char& ch : rest) {
                        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                    }
                    if (rest.empty()) return false;
                    for (const char* kw : {"xp", "gold", "g", "hp", "mp", "stm", "sp", "link", "static"}) {
                        if (rest == kw) return false;
                    }
                    return true;
                };
                if (isItemLootText(msg.text)) {
                    pushToast(toasts, ToastEntry{"Loot", msg.text, "loot", 0.0f, 3.2f});
                } else {
                    fxSeed = fxSeed * 1664525u + 1013904223u;
                    const float drift = (static_cast<float>(fxSeed & 0xFFu) / 255.0f - 0.5f) * 0.9f;
                    const bool crit = (msg.text.find('!') != std::string::npos || msg.text.find("CRIT") != std::string::npos);
                    if (!msg.text.empty() && msg.text[0] == '-') {
                        pendingSounds.push_back(PendingSoundCue{crit ? "crit" : "hit", true, msg.tileX, msg.tileY});
                        if (crit) {
                            pendingHitStopSec = std::max(pendingHitStopSec, 0.025f);
                            pendingShake = std::max(pendingShake, 3.5f);
                            triggerFlash(0.12f, 255, 242, 175);
                            spawnBurst(static_cast<float>(msg.tileX) + 0.5f, static_cast<float>(msg.tileY) + 0.45f,
                                       10, 255, 238, 135, 3.2f, 0.36f, 3.2f, 2.0f, true, true);
                        }
                    }
                    floatingTexts.push_back(FloatingTextEntry{
                        static_cast<float>(msg.tileX),
                        static_cast<float>(msg.tileY),
                        msg.text,
                        msg.colorHex,
                        0.0f,
                        crit ? 1.35f : 1.15f,
                        drift,
                        crit
                    });
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::GroundItemsUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                groundItems = msg.items;
            }
        } else if constexpr (std::is_same_v<T, protocol::ProjectilesUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                projectiles.clear();
                for (const auto& pr : msg.projectiles) {
                    projectiles[pr.projectileId] = pr;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::ProjectilesDeltaPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                for (const auto& rid : msg.removedIds) {
                    if (auto it = projectiles.find(rid); it != projectiles.end()) {
                        const auto& pr = it->second;
                        const float ptx = pr.free ? (pr.px / 32.0f) : (static_cast<float>(pr.tileX) + 0.5f);
                        const float pty = pr.free ? (pr.py / 32.0f) : (static_cast<float>(pr.tileY) + 0.5f);
                        spawnBurst(ptx, pty, 6, 255, 224, 130, 2.2f, 0.24f, 2.6f, 1.0f, true, true);
                        projectiles.erase(it);
                    }
                }
                for (const auto& pr : msg.upserted) {
                    projectiles[pr.projectileId] = pr;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::OpenUiWindowPacket>) {
            if (!msg.windowType.empty() && msg.windowType != "CLOSE") {
                pendingSounds.push_back(PendingSoundCue{"ui_click", false, 0, 0});
            }
            if (msg.windowType == "DIALOGUE") {
                activeDialogue = msg;
                activeShopId = 0;
                activeCraftingStation.clear();
                bankOpen = false;
            } else if (msg.windowType == "SHOP") {
                activeShopId = msg.shopId;
                activeDialogue.reset();
                activeCraftingStation.clear();
                bankOpen = false;
            } else if (msg.windowType == "CRAFTING") {
                activeCraftingStation = msg.stationType.empty() ? "ANYWHERE" : msg.stationType;
                activeDialogue.reset();
                activeShopId = 0;
                bankOpen = false;
            } else if (msg.windowType == "BANK") {
                bankOpen = true;
                guildBankOpen = false;
                activeDialogue.reset();
                activeShopId = 0;
                activeCraftingStation.clear();
            } else if (msg.windowType == "GUILD_BANK") {
                guildBankOpen = true;
                bankOpen = false;
                activeDialogue.reset();
                activeShopId = 0;
                activeCraftingStation.clear();
            }
        } else if constexpr (std::is_same_v<T, protocol::MomentumPacket>) {
            momentum = msg.momentum;
            empoweredTicks = msg.empoweredTicks;
        } else if constexpr (std::is_same_v<T, protocol::HealthOrbsUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                healthOrbs = msg.orbs;
            }
        } else if constexpr (std::is_same_v<T, protocol::ResourceNodeUpdatedPacket>) {
            if (msg.resource.mapId == 0 || msg.resource.mapId == activeMapId) {
                resources[std::to_string(msg.resource.tileX) + "," + std::to_string(msg.resource.tileY)] = msg.resource;
            }
        } else if constexpr (std::is_same_v<T, protocol::TipPacket>) {
            pushToast(toasts, ToastEntry{msg.title, msg.text, "TIP", 0.0f, ui::tipSeconds(msg.title, msg.text)});
        } else if constexpr (std::is_same_v<T, protocol::WorldObjectsUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                const bool hadObjects = !worldObjects.empty();
                for (const auto& rid : msg.removedIds) {
                    const auto it = worldObjects.find(rid);
                    if (hadObjects && it != worldObjects.end() && it->second.data.count("crop")) {
                        spawnBurst(static_cast<float>(it->second.tileX) + 0.5f,
                                   static_cast<float>(it->second.tileY) + 0.45f,
                                   9, 250, 216, 84, 1.8f, 0.55f, 3.0f, -0.6f, true, false);
                    }
                    worldObjects.erase(rid);
                }
                for (const auto& wo : msg.upserted) {
                    const auto prevIt = worldObjects.find(wo.id);
                    const bool isNew = prevIt == worldObjects.end();
                    const auto newCrop = wo.data.find("crop");
                    const auto oldCrop = isNew ? decltype(newCrop){} : prevIt->second.data.find("crop");
                    const bool hadCrop = !isNew && oldCrop != prevIt->second.data.end() && !oldCrop->second.empty();
                    const bool hasCrop = newCrop != wo.data.end() && !newCrop->second.empty();
                    const auto newWater = wo.data.find("wateredUntil");
                    const auto oldWater = isNew ? decltype(newWater){} : prevIt->second.data.find("wateredUntil");
                    const bool waterChanged =
                        newWater != wo.data.end() && !newWater->second.empty() &&
                        (isNew || oldWater == prevIt->second.data.end() || oldWater->second != newWater->second);
                    if (hadObjects) {
                        const float cx = static_cast<float>(wo.tileX) + 0.5f;
                        const float cy = static_cast<float>(wo.tileY) + 0.5f;
                        if (isNew && wo.kind == "soil") {
                            spawnBurst(cx, cy, 6, 148, 102, 62, 1.3f, 0.35f, 2.8f, 2.6f, false, false);
                        }
                        if (waterChanged) {
                            spawnBurst(cx, cy - 0.05f, 7, 96, 190, 255, 1.5f, 0.38f, 2.6f, 3.0f, false, false);
                        }
                        if (hadCrop && !hasCrop) {
                            spawnBurst(cx, cy - 0.05f, 9, 250, 216, 84, 1.8f, 0.55f, 3.0f, -0.6f, true, false);
                        } else if (!hadCrop && hasCrop) {
                            spawnBurst(cx, cy - 0.05f, 5, 110, 224, 116, 1.15f, 0.42f, 2.6f, -0.8f, false, false);
                        }
                    }
                    worldObjects[wo.id] = wo;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::ShopBuybackUpdatedPacket>) {
            buybackShopId = msg.shopId;
            shopBuybacks = msg.entries;
        } else if constexpr (std::is_same_v<T, protocol::MapTilesChangedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                pendingTileChanges.insert(pendingTileChanges.end(), msg.changes.begin(), msg.changes.end());
            }
        } else if constexpr (std::is_same_v<T, protocol::QuestGuidesPacket>) {
            questGuides = msg.guides;
            npcQuestMarkers = msg.npcMarkers;
        } else if constexpr (std::is_same_v<T, protocol::WorldMapDetailPacket>) {
            worldMapOverview = msg.overview;
            for (int mid : msg.exploredMapIds) exploredMapIds.insert(mid);
        } else if constexpr (std::is_same_v<T, protocol::ExplorationPacket>) {
            for (int mid : msg.exploredMapIds) exploredMapIds.insert(mid);
        } else if constexpr (std::is_same_v<T, protocol::ExplorationUpdatePacket>) {
            if (msg.mapId > 0) exploredMapIds.insert(msg.mapId);
        } else if constexpr (std::is_same_v<T, protocol::ActionSkillCooldownPacket>) {
            skillCooldownUntilMs[msg.skillId] = nowMs + static_cast<std::uint64_t>(std::max(0, msg.durationTicks)) * 50ULL;
        } else if constexpr (std::is_same_v<T, protocol::SeamViewPacket>) {
            seamMaps = msg.maps;
            std::unordered_set<std::string> seen;
            for (const auto& sm : seamMaps) {
                for (const auto& sp : sm.players) {
                    const std::string key = "p:" + sp.characterId;
                    seen.insert(key);
                    const float tx = posToTileX(sp.position);
                    const float ty = posToTileY(sp.position);
                    auto& m = seamMotion[key];
                    if (m.visX == 0.0f && m.visY == 0.0f && m.targetX == 0.0f && m.targetY == 0.0f) {
                        m.visX = tx;
                        m.visY = ty;
                    } else if (std::hypot(tx - m.visX, ty - m.visY) > 4.0f) {
                        m.visX = tx;
                        m.visY = ty;
                    }
                    m.targetX = tx;
                    m.targetY = ty;
                }
                for (const auto& sn : sm.npcs) {
                    if (!sn.alive) continue;
                    const std::string key = "n:" + sn.instanceId;
                    seen.insert(key);
                    const float tx = sn.subPixel ? (sn.pixelX / 32.0f) : static_cast<float>(sn.tileX);
                    const float ty = sn.subPixel ? (sn.pixelY / 32.0f) : static_cast<float>(sn.tileY);
                    auto& m = seamMotion[key];
                    if (m.visX == 0.0f && m.visY == 0.0f && m.targetX == 0.0f && m.targetY == 0.0f) {
                        m.visX = tx;
                        m.visY = ty;
                    } else if (std::hypot(tx - m.visX, ty - m.visY) > 4.0f) {
                        m.visX = tx;
                        m.visY = ty;
                    }
                    m.targetX = tx;
                    m.targetY = ty;
                }
            }
            for (auto it = seamMotion.begin(); it != seamMotion.end();) {
                if (!seen.contains(it->first)) it = seamMotion.erase(it);
                else ++it;
            }
        } else if constexpr (std::is_same_v<T, protocol::SpellCooldownPacket>) {
            spellCooldownUntilMs[msg.spellId] = nowMs + static_cast<std::uint64_t>(std::max(0, msg.durationTicks)) * 50ULL;
        } else if constexpr (std::is_same_v<T, protocol::PlaySoundPacket>) {
            if (!msg.soundId.empty()) pendingSounds.push_back(PendingSoundCue{msg.soundId, false, 0, 0});
        } else if constexpr (std::is_same_v<T, protocol::PlayMusicPacket>) {
            pendingMusicCue = PendingTrackCue{msg.trackId, msg.fadeMs, msg.restoreDefault};
        } else if constexpr (std::is_same_v<T, protocol::PlayAmbientPacket>) {
            pendingAmbientCue = PendingTrackCue{msg.trackId, msg.fadeMs, msg.restoreDefault};
        } else if constexpr (std::is_same_v<T, protocol::TriggerAnimationPacket>) {
            if (!msg.soundId.empty()) pendingSounds.push_back(PendingSoundCue{msg.soundId, true, msg.tileX, msg.tileY});
            if (!msg.casterEntityId.empty()) {
                if (auto nit = npcs.find(msg.casterEntityId); nit != npcs.end()) {
                    nit->second.attackStartMs = nowMs;
                    nit->second.attackUntilMs = nowMs + 380ULL;
                    const float dx = static_cast<float>(msg.tileX) - nit->second.visX;
                    const float dy = static_cast<float>(msg.tileY) - nit->second.visY;
                    if (std::abs(dx) > 0.1f || std::abs(dy) > 0.1f) {
                        if (std::abs(dx) >= std::abs(dy)) {
                            nit->second.direction = (dx >= 0.0f) ? protocol::Direction::RIGHT : protocol::Direction::LEFT;
                        } else {
                            nit->second.direction = (dy >= 0.0f) ? protocol::Direction::DOWN : protocol::Direction::UP;
                        }
                    }
                    spawnBurst(nit->second.visX + 0.5f, nit->second.visY + 0.45f, 5, 165, 243, 252, 2.0f, 0.25f, 2.5f, 2.5f, true, true);
                    if (std::hypot(dx, dy) > 1.35f && (msg.mapId == 0 || msg.mapId == activeMapId) && msg.animationId != 15) {
                        skillEffects.push_back(SkillEffectEntry{
                            "BOLT",
                            (nit->second.visX + 0.5f) * 32.0f,
                            (nit->second.visY + 0.35f) * 32.0f,
                            (static_cast<float>(msg.tileX) + 0.5f) * 32.0f,
                            (static_cast<float>(msg.tileY) + 0.35f) * 32.0f,
                            20.0f,
                            0.0f,
                            0.28f
                        });
                    }
                }
            }
            if ((msg.mapId == 0 || msg.mapId == activeMapId) && msg.animationId > 0) {
                float angleDeg = 0.0f;
                const PlayerEntity* bestAttacker = nullptr;
                float bestDist = 4.5f;
                if (auto lit = players.find(localCharacterId); lit != players.end()) {
                    const float d = std::hypot(static_cast<float>(msg.tileX) - lit->second.visX,
                                               static_cast<float>(msg.tileY) - lit->second.visY);
                    if (d < bestDist && lit->second.attackUntilMs >= nowMs) {
                        bestAttacker = &lit->second;
                        bestDist = d;
                    }
                }
                if (!bestAttacker) {
                    for (const auto& [_, pe] : players) {
                        if (pe.attackUntilMs < nowMs) continue;
                        const float d = std::hypot(static_cast<float>(msg.tileX) - pe.visX,
                                                   static_cast<float>(msg.tileY) - pe.visY);
                        if (d < bestDist) {
                            bestDist = d;
                            bestAttacker = &pe;
                        }
                    }
                }
                if (bestAttacker) {
                    const float dx = static_cast<float>(msg.tileX) - bestAttacker->visX;
                    const float dy = static_cast<float>(msg.tileY) - bestAttacker->visY;
                    if (std::hypot(dx, dy) > 0.25f) {
                        angleDeg = std::atan2(dy, dx) * (180.0f / 3.14159265f);
                    } else {
                        switch (protocol::primaryCardinal(bestAttacker->direction)) {
                            case protocol::Direction::RIGHT: angleDeg = 0.0f; break;
                            case protocol::Direction::DOWN: angleDeg = 90.0f; break;
                            case protocol::Direction::LEFT: angleDeg = 180.0f; break;
                            case protocol::Direction::UP: angleDeg = 270.0f; break;
                            default: angleDeg = 0.0f; break;
                        }
                    }
                } else if (!msg.casterEntityId.empty()) {
                    if (auto nit = npcs.find(msg.casterEntityId); nit != npcs.end()) {
                        const float dx = static_cast<float>(msg.tileX) - nit->second.visX;
                        const float dy = static_cast<float>(msg.tileY) - nit->second.visY;
                        if (std::hypot(dx, dy) > 0.25f) {
                            angleDeg = std::atan2(dy, dx) * (180.0f / 3.14159265f);
                        } else {
                            switch (protocol::primaryCardinal(nit->second.direction)) {
                                case protocol::Direction::RIGHT: angleDeg = 0.0f; break;
                                case protocol::Direction::DOWN: angleDeg = 90.0f; break;
                                case protocol::Direction::LEFT: angleDeg = 180.0f; break;
                                case protocol::Direction::UP: angleDeg = 270.0f; break;
                                default: angleDeg = 0.0f; break;
                            }
                        }
                    }
                }
                activeAnimations.push_back(ActiveAnimationEntry{
                    msg.tileX, msg.tileY, msg.animationId, 0.0f, 0.6f, angleDeg, true
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::BossTelegraphPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                bossTelegraphs.push_back(BossTelegraphEntry{
                    msg.centerX,
                    msg.centerY,
                    std::max(0, msg.radius),
                    msg.label,
                    0.0f,
                    std::max(0.25f, static_cast<float>(msg.windUpTicks) * 0.05f)
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::SkillEffectPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                std::string ef = msg.effect;
                for (char& ch : ef) {
                    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                }
                const float minDur = (ef == "FROST_NOVA") ? 0.45f : 0.2f;
                skillEffects.push_back(SkillEffectEntry{
                    msg.effect,
                    msg.fromX,
                    msg.fromY,
                    msg.toX,
                    msg.toY,
                    msg.radius,
                    0.0f,
                    std::max(minDur, static_cast<float>(msg.spanTicks) * 0.05f)
                });
                const float toTileX = msg.toX / 32.0f;
                const float toTileY = msg.toY / 32.0f;
                if (ef == "TETHER") {
                    spawnBurst(toTileX, toTileY, 12, 34, 211, 238, 2.6f, 0.42f, 3.6f, -1.2f, true, true);
                    spawnBurst(toTileX, toTileY, 8, 232, 121, 249, 2.4f, 0.38f, 3.0f, -1.0f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.045f);
                    pendingShake = std::max(pendingShake, 4.5f);
                    pendingGlitchBurst = true;
                } else if (ef == "LINK_RING") {
                    spawnBurst(toTileX, toTileY, 10, 34, 211, 238, 2.8f, 0.40f, 3.2f, -0.6f, true, true);
                    spawnBurst(toTileX, toTileY, 6, 253, 224, 71, 2.4f, 0.36f, 2.8f, -0.4f, true, true);
                    pendingShake = std::max(pendingShake, 2.5f);
                } else if (ef == "FINISHER_BURST") {
                    spawnBurst(toTileX, toTileY, 24, 232, 121, 249, 3.4f, 0.55f, 5.5f, -0.8f, true, true);
                    spawnBurst(toTileX, toTileY, 18, 34, 211, 238, 3.1f, 0.50f, 4.8f, -0.8f, true, true);
                    spawnBurst(toTileX, toTileY, 10, 255, 248, 200, 3.6f, 0.42f, 3.8f, -1.0f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.065f);
                    pendingShake = std::max(pendingShake, 6.5f);
                    pendingGlitchBurst = true;
                    triggerFlash(0.22f, 220, 245, 255);
                } else if (ef == "PULSE_RING") {
                    spawnBurst(toTileX, toTileY, 8, 232, 121, 249, 2.4f, 0.35f, 3.2f, -0.5f, true, true);
                } else if (ef == "RADIAL_BURST") {
                    spawnBurst(toTileX, toTileY, 20, 232, 121, 249, 3.0f, 0.52f, 5.5f, -0.8f, true, true);
                    spawnBurst(toTileX, toTileY, 14, 34, 211, 238, 2.8f, 0.48f, 4.8f, -0.8f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.06f);
                    pendingShake = std::max(pendingShake, 6.0f);
                    pendingGlitchBurst = true;
                    triggerFlash(0.16f, 232, 180, 255);
                } else if (ef == "HEAL_PULSE") {
                    spawnBurst(toTileX, toTileY, 16, 74, 222, 128, 2.0f, 0.65f, 3.2f, -2.2f, true, true);
                    spawnBurst(toTileX, toTileY, 12, 56, 189, 248, 1.8f, 0.65f, 2.8f, -2.2f, true, true);
                    triggerFlash(0.14f, 100, 235, 210);
                } else if (ef == "SHATTER") {
                    spawnBurst(toTileX, toTileY, 14, 251, 191, 36, 3.6f, 0.45f, 3.2f, 7.5f, true, true);
                    spawnBurst(toTileX, toTileY, 8, 214, 178, 132, 3.6f, 0.45f, 3.0f, 7.5f, false, false);
                    pendingShake = std::max(pendingShake, 2.8f);
                } else if (ef == "SCAN_WAVE") {
                    spawnBurst(toTileX, toTileY, 12, 34, 211, 238, 4.6f, 0.45f, 3.0f, 0.0f, true, true);
                } else if (ef == "FROST_NOVA") {
                    spawnBurst(toTileX, toTileY, 16, 115, 228, 255, 3.8f, 0.48f, 3.2f, 0.4f, true, true);
                    spawnBurst(toTileX, toTileY, 10, 232, 248, 255, 3.8f, 0.48f, 2.8f, 0.4f, true, true);
                    pendingShake = std::max(pendingShake, 2.8f);
                } else if (ef == "TRAP_BLAST") {
                    spawnBurst(toTileX, toTileY, 22, 255, 92, 56, 4.8f, 0.52f, 4.4f, 2.0f, true, true);
                    spawnBurst(toTileX, toTileY, 14, 255, 210, 90, 4.8f, 0.48f, 3.6f, 2.0f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.05f);
                    pendingShake = std::max(pendingShake, 6.5f);
                    triggerFlash(0.24f, 255, 68, 56);
                } else {
                    spawnBurst(toTileX, toTileY, 8, 175, 225, 255, 2.2f, 0.38f, 3.0f, 1.5f, true, true);
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::ChatBroadcastPacket>) {
            addChatLine(msg.senderName, msg.message, msg.colorHex, nowMs);
            if (msg.showOverheadBubble && !msg.senderEntityId.empty() && !msg.message.empty()) {
                speechBubbles[msg.senderEntityId] = SpeechBubble{msg.message, nowMs + 4500};
            }
            if (!msg.notice.empty()) {
                pushToast(toasts, ToastEntry{"", msg.message, msg.notice, 0.0f, 4.0f});
            }
        } else if constexpr (std::is_same_v<T, protocol::PartyUpdatedPacket>) {
            party = msg.party;
        } else if constexpr (std::is_same_v<T, protocol::GuildUpdatedPacket>) {
            guild = msg.guild;
            if (!guild.has_value()) guildRoster.clear();
        } else if constexpr (std::is_same_v<T, protocol::GuildRosterPacket>) {
            guildRoster = msg.members;
        } else if constexpr (std::is_same_v<T, protocol::FriendListPacket>) {
            friends = msg.friends;
        } else if constexpr (std::is_same_v<T, protocol::IgnoreListPacket>) {
            ignoredNames = msg.names;
        } else if constexpr (std::is_same_v<T, protocol::MailInboxPacket>) {
            mailInbox = msg.messages;
        } else if constexpr (std::is_same_v<T, protocol::TradeUpdatedPacket>) {
            tradeSession = msg.session;
        } else if constexpr (std::is_same_v<T, protocol::MarketListingsPacket>) {
            marketListings = msg.listings;
        } else if constexpr (std::is_same_v<T, protocol::StallViewedPacket>) {
            activeStall = msg.view;
        } else if constexpr (std::is_same_v<T, protocol::TextInputPromptPacket>) {
            activeTextInput = msg;
            textInputDraft = msg.defaultValue;
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowPacket>) {
            activePluginWindow = msg.window;
            ++pluginWindowSerial;
            pluginInputValues.clear();
            for (const auto& inp : msg.window.inputs) {
                pluginInputValues[inp.id] = inp.initial;
            }
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowClosePacket>) {
            if (activePluginWindow.has_value() && activePluginWindow->id == msg.windowId) {
                activePluginWindow.reset();
                pluginInputValues.clear();
            }
        } else if constexpr (std::is_same_v<T, protocol::ShowPicturePacket>) {
            if (msg.pictureId.empty()) {
                activePicture.reset();
            } else {
                const float dur = msg.durationTicks > 0 ? static_cast<float>(msg.durationTicks) * 0.05f : 0.0f;
                activePicture = ActivePictureOverlay{msg.pictureId, msg.title, 0.0f, dur};
            }
        } else if constexpr (std::is_same_v<T, protocol::OfflineTrainingReportPacket>) {
            offlineTrainingReport = msg;
            const std::string tMsg = msg.focusName + " Lv." + std::to_string(msg.startLevel) + "->" + std::to_string(msg.endLevel) + " (" + std::to_string(msg.minutesTrained) + "m)";
            pushToast(toasts, ToastEntry{"Offline Training", tMsg, "GOOD", 0.0f, 5.0f});
        }
    }, pkt);

    return mapChanged;
}

void WorldState::stepInterpolation(float dt) {
    auto advanceLinear = [dt](float& visX, float& visY, float targetX, float targetY, bool& moving) {
        const float dx = targetX - visX;
        const float dy = targetY - visY;
        const float dist = std::hypot(dx, dy);
        moving = dist > 0.04f;
        if (dist > 3.0f) {
            visX = targetX;
            visY = targetY;
        } else if (dist > 0.001f) {
            const float speed = 5.0f + (dist > 0.35f ? (dist - 0.35f) * 8.0f : 0.0f);
            const float step = std::min(dist, speed * dt);
            visX += (dx / dist) * step;
            visY += (dy / dist) * step;
        }
    };

    for (auto& [id, pe] : players) {
        if (pe.hitFlashSec > 0.0f) pe.hitFlashSec = std::max(0.0f, pe.hitFlashSec - dt);
        if (std::abs(pe.hitRecoilX) > 0.01f || std::abs(pe.hitRecoilY) > 0.01f) {
            const float decay = std::max(0.0f, 1.0f - dt * 18.0f);
            pe.hitRecoilX *= decay;
            pe.hitRecoilY *= decay;
        } else {
            pe.hitRecoilX = 0.0f;
            pe.hitRecoilY = 0.0f;
        }
        if (pe.moving) {
            pe.dustTimerSec += dt;
            if (pe.dustTimerSec >= 0.26f) {
                pe.dustTimerSec = 0.0f;
                spawnBurst(pe.visX + 0.5f, pe.visY + 0.92f, 2, 185, 172, 148, 0.55f, 0.28f, 2.2f, -0.4f);
            }
        } else {
            pe.dustTimerSec = 0.18f;
        }
        if (id == localCharacterId) continue;
        advanceLinear(pe.visX, pe.visY, pe.targetX, pe.targetY, pe.moving);
    }
    for (auto& [_, ne] : npcs) {
        if (ne.hitFlashSec > 0.0f) ne.hitFlashSec = std::max(0.0f, ne.hitFlashSec - dt);
        if (std::abs(ne.hitRecoilX) > 0.01f || std::abs(ne.hitRecoilY) > 0.01f) {
            const float decay = std::max(0.0f, 1.0f - dt * 18.0f);
            ne.hitRecoilX *= decay;
            ne.hitRecoilY *= decay;
        } else {
            ne.hitRecoilX = 0.0f;
            ne.hitRecoilY = 0.0f;
        }
        ne.sinceStepSec = std::min(ne.sinceStepSec + dt, 2.0f);
        const float dx = ne.targetX - ne.visX;
        const float dy = ne.targetY - ne.visY;
        const float dist = std::hypot(dx, dy);
        if (dist > 3.0f) {
            ne.visX = ne.targetX;
            ne.visY = ne.targetY;
            ne.moveHoldSec = 0.0f;
            ne.moving = false;
        } else {
            if (dist > 0.001f) {
                const float baseSpeed = (ne.estSpeed > 0.1f) ? ne.estSpeed : (!ne.ownerId.empty() ? 4.8f : 2.4f);
                const float catchUp = (dist > 1.25f) ? (dist - 1.25f) * 4.0f : 0.0f;
                const float step = std::min(dist, (baseSpeed + catchUp) * dt);
                ne.visX += (dx / dist) * step;
                ne.visY += (dy / dist) * step;
            }
            if (dist > 0.02f) {
                ne.moveHoldSec = 0.22f;
            } else {
                ne.moveHoldSec = std::max(0.0f, ne.moveHoldSec - dt);
            }
            ne.moving = (dist > 0.02f) || (ne.moveHoldSec > 0.0f);
        }
    }
    for (auto& [_, sm] : seamMotion) {
        advanceLinear(sm.visX, sm.visY, sm.targetX, sm.targetY, sm.moving);
    }
    for (auto& pt : particles) {
        pt.tileX += pt.vx * dt;
        pt.tileY += pt.vy * dt;
        pt.vy += pt.gravity * dt;
        pt.ageSec += dt;
    }
    particles.erase(
        std::remove_if(particles.begin(), particles.end(), [](const ParticleEntry& pt) {
            return pt.ageSec >= pt.durationSec;
        }),
        particles.end()
    );
    for (auto& ft : floatingTexts) {
        ft.ageSec += dt;
    }
    floatingTexts.erase(
        std::remove_if(floatingTexts.begin(), floatingTexts.end(), [](const FloatingTextEntry& ft) {
            return ft.ageSec >= ft.durationSec;
        }),
        floatingTexts.end()
    );
    for (auto& bt : bossTelegraphs) {
        bt.ageSec += dt;
    }
    bossTelegraphs.erase(
        std::remove_if(bossTelegraphs.begin(), bossTelegraphs.end(), [](const BossTelegraphEntry& bt) {
            return bt.ageSec >= bt.durationSec;
        }),
        bossTelegraphs.end()
    );
    for (auto it = projectiles.begin(); it != projectiles.end();) {
        auto& pr = it->second;
        if (pr.free) {
            const float ticks = dt * 20.0f;
            pr.px += pr.vx * ticks;
            pr.py += pr.vy * ticks;
            if (pr.remainingPixels > 0.0f) {
                const float speed = std::hypot(pr.vx, pr.vy);
                pr.remainingPixels -= speed * ticks;
                if (pr.remainingPixels <= 0.0f) {
                    it = projectiles.erase(it);
                    continue;
                }
            }
        }
        ++it;
    }
    for (auto& fx : skillEffects) {
        fx.ageSec += dt;
    }
    skillEffects.erase(
        std::remove_if(skillEffects.begin(), skillEffects.end(), [](const SkillEffectEntry& fx) {
            return fx.ageSec >= fx.durationSec;
        }),
        skillEffects.end()
    );
    for (auto& aa : activeAnimations) {
        aa.ageSec += dt;
    }
    activeAnimations.erase(
        std::remove_if(activeAnimations.begin(), activeAnimations.end(), [](const ActiveAnimationEntry& aa) {
            return aa.ageSec >= aa.durationSec;
        }),
        activeAnimations.end()
    );
    for (auto& t : toasts) {
        t.ageSec += dt;
    }
    // Any that has run its time, not only the oldest: toasts last different times (a long tip outlives a notice after it).
    std::erase_if(toasts, [](const ToastEntry& t) { return t.ageSec >= t.durationSec; });
    if (activePicture.has_value() && activePicture->durationSec > 0.0f) {
        activePicture->ageSec += dt;
        if (activePicture->ageSec >= activePicture->durationSec) {
            activePicture.reset();
        }
    }
}

const PlayerEntity* WorldState::localPlayer() const {
    auto it = players.find(localCharacterId);
    return it == players.end() ? nullptr : &it->second;
}

PlayerEntity* WorldState::localPlayerMut() {
    auto it = players.find(localCharacterId);
    return it == players.end() ? nullptr : &it->second;
}

int WorldState::countItem(int itemId) const {
    int total = 0;
    for (const auto& slotOpt : inventorySlots) {
        if (slotOpt.has_value() && slotOpt->itemId == itemId) {
            total += slotOpt->amount;
        }
    }
    return total;
}

void WorldState::spawnBurst(
    float tx,
    float ty,
    int count,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    float speed,
    float duration,
    float size,
    float gravity,
    bool additive,
    bool streak
) {
    for (int i = 0; i < count; ++i) {
        if (particles.size() >= 220) {
            particles.erase(particles.begin());
        }
        fxSeed = fxSeed * 1664525u + 1013904223u;
        const float angle = (static_cast<float>(fxSeed & 0xFFFFu) / 65535.0f) * 6.2831853f;
        fxSeed = fxSeed * 1664525u + 1013904223u;
        const float spd = speed * (0.45f + 0.75f * (static_cast<float>(fxSeed & 0xFFFFu) / 65535.0f));
        particles.push_back(ParticleEntry{
            tx,
            ty,
            std::cos(angle) * spd,
            std::sin(angle) * spd - speed * 0.2f,
            size,
            r,
            g,
            b,
            0.0f,
            duration,
            gravity,
            additive,
            streak
        });
    }
}

void WorldState::triggerFlash(float alpha, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    if (alpha > pendingFlashAlpha) {
        pendingFlashAlpha = alpha;
        pendingFlashR = r;
        pendingFlashG = g;
        pendingFlashB = b;
    }
}

std::vector<PartyRow> WorldState::partyRows(std::size_t limit) const {
    std::vector<PartyRow> rows;
    if (party.has_value()) {
        for (const auto& cid : party->memberCharacterIds) {
            if (cid == localCharacterId) continue;
            PartyRow r;
            r.id = cid;
            r.name = cid.substr(0, 10);
            r.leader = cid == party->leaderCharacterId;
            if (auto pit = players.find(cid); pit != players.end()) {
                r.name = pit->second.name;
                r.hp = pit->second.hp;
                r.maxHp = pit->second.maxHp;
                r.spriteId = pit->second.spriteId;
                r.here = true;
            }
            rows.push_back(std::move(r));
        }
    }
    if (!localCharacterId.empty()) {
        std::vector<const NpcEntity*> followers;
        for (const auto& [_, ne] : npcs) {
            if (ne.ownerId == localCharacterId) followers.push_back(&ne);
        }
        std::sort(followers.begin(), followers.end(), [](const NpcEntity* a, const NpcEntity* b) { return a->instanceId < b->instanceId; });
        for (const auto* ne : followers) {
            PartyRow r;
            r.id = ne->instanceId;
            r.name = ne->name;
            r.hp = ne->alive ? ne->hp : 0;
            r.maxHp = ne->maxHp;
            r.here = true;
            r.companion = true;
            r.npcId = ne->npcId;
            r.spriteId = ne->spriteId;
            rows.push_back(std::move(r));
        }
    }
    if (rows.size() > limit) rows.resize(limit);
    return rows;
}

void WorldState::addChatLine(const std::string& sender, const std::string& message, const std::string& colorHex, std::uint64_t nowMs) {
    lastChatLine = sender.empty() ? message : (sender + ": " + message);
    constexpr std::size_t kMaxMergedLine = 72;
    if (message.size() > 1 && message[0] == '+' && !chatLog.empty()) {
        auto& last = chatLog.back();
        if (last.sender == sender && last.message.size() > 1 && last.message[0] == '+' && nowMs >= last.receivedMs &&
            nowMs - last.receivedMs <= kLootMergeMs && last.message.size() + message.size() + 1 <= kMaxMergedLine) {
            last.message += ", " + message.substr(1);
            last.receivedMs = nowMs;
            return;
        }
    }
    chatLog.push_back(ChatLogEntry{sender, message, colorHex, nowMs});
    while (chatLog.size() > 8) chatLog.pop_front();
}

} // namespace morgana::state
