#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace morgana::domain::sim {

float segmentDistance2(float ax, float ay, float bx, float by, float qx, float qy) noexcept {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float len2 = dx * dx + dy * dy;
    const float t = len2 < 1e-6f ? 0.0f : std::clamp(((qx - ax) * dx + (qy - ay) * dy) / len2, 0.0f, 1.0f);
    const float cx = ax + t * dx - qx;
    const float cy = ay + t * dy - qy;
    return cx * cx + cy * cy;
}

namespace {

bool isTileBlockedThrough(const WorldSimulation& sim, int mapId, const map::MapDefinition& map, int tx, int ty) {
    const spatial::TileCoord c{tx, ty};
    if (map.isInBounds(c)) {
        const auto* cell = map.getCell(c);
        return cell && cell->isBlocked();
    }
    if (!sim.layout.isPlaced(mapId)) return true;
    const auto across = sim.layout.crossing(map, tx, ty);
    if (!across.has_value() || !across->map) return true;
    const auto* cell = across->map->getCell(across->tileX, across->tileY);
    return cell && cell->isBlocked();
}

std::optional<entity::MapProjectile> stepFreeProjectile(
    WorldSimulation& sim,
    const entity::MapProjectile& proj,
    int mapId,
    const map::MapDefinition& map,
    std::vector<WorldSimulationEvent>& out
) {
    const int ts = map.tileSize;
    const auto targetCenter = resolveProjectileTargetCenter(sim, mapId, proj.homingTargetId, ts);
    const auto step = advanceFreeProjectileKinematics(proj, targetCenter);
    const float nx = step.nx;
    const float ny = step.ny;
    const bool seamless = sim.layout.isPlaced(mapId);
    if (!seamless && (nx < 0.0f || ny < 0.0f)) return std::nullopt;

    const spatial::TileCoord prevTile{static_cast<int>(std::floor(proj.px / ts)), static_cast<int>(std::floor(proj.py / ts))};
    const spatial::TileCoord midTile{static_cast<int>(std::floor((proj.px + nx) * 0.5f / ts)), static_cast<int>(std::floor((proj.py + ny) * 0.5f / ts))};
    const spatial::TileCoord tile{static_cast<int>(std::floor(nx / ts)), static_cast<int>(std::floor(ny / ts))};
    if (isTileBlockedThrough(sim, mapId, map, midTile.x, midTile.y) || isTileBlockedThrough(sim, mapId, map, tile.x, tile.y)) {
        return std::nullopt;
    }
    if (tile.x != prevTile.x && tile.y != prevTile.y &&
        isTileBlockedThrough(sim, mapId, map, tile.x, prevTile.y) &&
        isTileBlockedThrough(sim, mapId, map, prevTile.x, tile.y)) {
        return std::nullopt;
    }

    const float reach = proj.hitRadiusPx > 0.0f
        ? proj.hitRadiusPx
        : static_cast<float>(sim.game.definition().gameplayTuning().actionTargetRadiusPixels + 6);
    const float reach2 = reach * reach;
    auto hitIds = proj.hitEntityIds;
    bool hitSomething = false;
    const auto& lifeId = sim.game.lifeVitalId();

    if (proj.isFromPlayer) {
        auto ait = sim.players.find(proj.sourceEntityId);
        if (ait != sim.players.end()) {
            const auto attacker = ait->second;
            for (const auto& reachNpc : sim.hostileNpcsInReach(mapId, tile.x, tile.y, 3)) {
                const auto& npc = reachNpc.npc;
                if (hitIds.count(npc.instanceId)) continue;
                const auto [ncx, ncy] = sim.npcBodyCenterPixels(npc, ts);
                const float npcReach = reach + sim.npcHitRadiusBonus(npc, ts);
                if (segmentDistance2(proj.px, proj.py, nx, ny, ncx + static_cast<float>(reachNpc.shiftTilesX * ts), ncy + static_cast<float>(reachNpc.shiftTilesY * ts)) > npcReach * npcReach) {
                    continue;
                }
                const int dealt = landedShotDamage(sim, attacker, proj, npc);
                applyDamageToNpc(sim, attacker, npc, dealt, proj.crit, out);
                if (proj.crit) actionCrit(sim, attacker, out);
                if (proj.actionSkillId > 0) {
                    if (sim.delegates.onActionCombatHitLanded) {
                        sim.delegates.onActionCombatHitLanded(sim, attacker.id, proj.actionSkillId, out, &npc);
                    }
                    int ax = npc.tileX;
                    int ay = npc.tileY;
                    bool killed = true;
                    auto mit = sim.mapNpcs.find(npc.mapId);
                    if (mit != sim.mapNpcs.end()) {
                        for (const auto& n : mit->second) {
                            if (n.instanceId == npc.instanceId) {
                                ax = n.tileX; ay = n.tileY; killed = !n.isAlive();
                                break;
                            }
                        }
                    }
                    script::ScriptSkillHit sh;
                    sh.skillId = proj.actionSkillId;
                    sh.reaction = "NONE";
                    sh.mapId = npc.mapId;
                    sh.instanceId = npc.instanceId;
                    sh.npcId = npc.npcId;
                    sh.tileX = ax;
                    sh.tileY = ay;
                    sh.damage = dealt;
                    sh.crit = proj.crit;
                    sh.killed = killed;
                    sim.afterSkillHit(attacker.id, sh, out);
                }
                hitSomething = true;
                hitIds.insert(npc.instanceId);
                if (!proj.pierce) break;
            }
            if (!hitSomething && map.isInBounds(tile) && sim.delegates.worldObjectStrike) {
                if (const auto* obj = sim.worldObjectAt(mapId, tile.x, tile.y)) {
                    if (sim.delegates.worldObjectStrike(sim, attacker, *obj, proj.damage, out)) hitSomething = true;
                }
            }
            if ((!hitSomething || proj.pierce) && map::mapMoralInfo(map.moral).pvpEnabled) {
                std::vector<std::string> pids;
                for (const auto& [pid, _] : sim.players) pids.push_back(pid);
                for (const auto& pid : pids) {
                    auto pit = sim.players.find(pid);
                    if (pit == sim.players.end()) continue;
                    const auto target = pit->second;
                    if (target.id == proj.sourceEntityId || hitIds.count(target.id) ||
                        !target.isAlive(lifeId) || target.position.mapId != mapId || !sim.canAttackPlayer(attacker, target)) {
                        continue;
                    }
                    if (segmentDistance2(proj.px, proj.py, nx, ny, target.position.pixelX + ts / 2.0f, target.position.pixelY + ts / 2.0f) > reach2) {
                        continue;
                    }
                    const int dealt = landedShotDamage(sim, attacker, proj, target.effectiveAttributes(sim.game.toCore(), sim.items));
                    applyPvpDamage(sim, attacker, target, shielded(sim, target, projectileDamageOn(sim, target, dealt)), proj.crit, out);
                    hitSomething = true;
                    hitIds.insert(target.id);
                    if (!proj.pierce) break;
                }
            }
        }
    } else {
        std::vector<std::string> pids;
        for (const auto& [pid, _] : sim.players) pids.push_back(pid);
        for (const auto& pid : pids) {
            auto pit = sim.players.find(pid);
            if (pit == sim.players.end()) continue;
            const auto target = pit->second;
            if (target.id == proj.sourceEntityId || hitIds.count(target.id) ||
                !target.isAlive(lifeId) || target.position.mapId != mapId) {
                continue;
            }
            if (segmentDistance2(proj.px, proj.py, nx, ny, target.position.pixelX + ts / 2.0f, target.position.pixelY + ts / 2.0f) > reach2) {
                continue;
            }
            applyEnemyProjectileHitToPlayer(sim, proj, mapId, map, target, out);
            hitSomething = true;
            hitIds.insert(target.id);
            if (!proj.pierce) break;
        }
    }

    if (hitSomething && !proj.pierce) return std::nullopt;
    const float left = proj.remainingPixels - step.stepDist;
    if (left <= 0.0f) return std::nullopt;
    auto next = proj;
    next.px = nx;
    next.py = ny;
    next.vx = step.nvx;
    next.vy = step.nvy;
    next.ageTicks = step.nextAgeTicks;
    next.currentTileX = tile.x;
    next.currentTileY = tile.y;
    next.remainingPixels = left;
    next.nextStepTick = sim.currentTick + 1;
    next.hitEntityIds = std::move(hitIds);
    return next;
}

} // namespace

void tickProjectiles(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    const auto& lifeId = sim.game.lifeVitalId();
    for (auto& [mapId, projList] : sim.mapProjectiles) {
        if (projList.empty()) continue;
        auto mit = sim.maps.find(mapId);
        if (mit == sim.maps.end()) continue;
        const auto& map = mit->second;
        std::vector<entity::MapProjectile> updatedList;
        bool changed = false;

        for (const auto& proj : projList) {
            if (proj.free) {
                changed = true;
                if (auto next = stepFreeProjectile(sim, proj, mapId, map, out); next.has_value()) {
                    updatedList.push_back(std::move(*next));
                }
                continue;
            }
            if (sim.currentTick < proj.nextStepTick) {
                updatedList.push_back(proj);
                continue;
            }
            changed = true;
            const spatial::TileCoord nextCoord{
                proj.currentTileX + spatial::directionDx(proj.direction),
                proj.currentTileY + spatial::directionDy(proj.direction)
            };
            if (!map.isInBounds(nextCoord)) continue;
            const auto* cell = map.getCell(nextCoord);
            if (cell && cell->isBlocked()) continue;

            bool hitSomething = false;
            auto hitIds = proj.hitEntityIds;
            if (proj.isFromPlayer) {
                auto ait = sim.players.find(proj.sourceEntityId);
                const entity::CharacterState* attacker = ait != sim.players.end() ? &ait->second : nullptr;
                std::vector<entity::MapNpcInstance> matchingNpcs;
                if (auto nit = sim.mapNpcs.find(mapId); nit != sim.mapNpcs.end()) {
                    for (const auto& npc : nit->second) {
                        if (npc.isAlive() && sim.npcOccupiesTile(npc, nextCoord.x, nextCoord.y) &&
                            !hitIds.count(npc.instanceId) && sim.isHostileNpc(npc)) {
                            matchingNpcs.push_back(npc);
                            if (!proj.pierce) break;
                        }
                    }
                }
                for (const auto& targetNpc : matchingNpcs) {
                    if (attacker) {
                        applyDamageToNpc(sim, *attacker, targetNpc, proj.damage, false, out);
                        if (!proj.weaponType.empty()) {
                            registerWeaponHit(sim, proj.sourceEntityId, proj.weaponType, out);
                        }
                    }
                    if (proj.pierce) hitIds.insert(targetNpc.instanceId);
                    hitSomething = true;
                }
                if (!hitSomething && attacker && sim.delegates.worldObjectStrike) {
                    if (const auto* obj = sim.worldObjectAt(mapId, nextCoord.x, nextCoord.y)) {
                        if (sim.delegates.worldObjectStrike(sim, *attacker, *obj, proj.damage, out)) hitSomething = true;
                    }
                }
                if ((!hitSomething || proj.pierce) && map::mapMoralInfo(map.moral).pvpEnabled && attacker) {
                    std::vector<entity::CharacterState> matchingPlayers;
                    for (const auto& [_, p] : sim.players) {
                        if (p.id != proj.sourceEntityId && !hitIds.count(p.id) &&
                            p.isAlive(lifeId) && p.position.mapId == mapId &&
                            p.position.tileX == nextCoord.x && p.position.tileY == nextCoord.y &&
                            sim.canAttackPlayer(*attacker, p)) {
                            matchingPlayers.push_back(p);
                            if (!proj.pierce) break;
                        }
                    }
                    for (const auto& targetPlayer : matchingPlayers) {
                        applyPvpDamage(sim, *attacker, targetPlayer,
                            shielded(sim, targetPlayer, projectileDamageOn(sim, targetPlayer, proj.damage)), false, out);
                        if (!proj.weaponType.empty()) {
                            registerWeaponHit(sim, proj.sourceEntityId, proj.weaponType, out);
                        }
                        if (proj.pierce) hitIds.insert(targetPlayer.id);
                        hitSomething = true;
                    }
                }
            } else {
                std::vector<entity::CharacterState> matchingPlayers;
                for (const auto& [_, p] : sim.players) {
                    if (!hitIds.count(p.id) && p.isAlive(lifeId) && p.position.mapId == mapId &&
                        p.position.tileX == nextCoord.x && p.position.tileY == nextCoord.y) {
                        matchingPlayers.push_back(p);
                        if (!proj.pierce) break;
                    }
                }
                for (const auto& targetPlayer : matchingPlayers) {
                    applyEnemyProjectileHitToPlayer(sim, proj, mapId, map, targetPlayer, out);
                    if (proj.pierce) hitIds.insert(targetPlayer.id);
                    hitSomething = true;
                }
            }

            if ((!hitSomething || proj.pierce) && proj.remainingTiles > 1) {
                auto next = proj;
                next.currentTileX = nextCoord.x;
                next.currentTileY = nextCoord.y;
                next.remainingTiles -= 1;
                next.nextStepTick = sim.currentTick + proj.ticksPerTile;
                next.hitEntityIds = std::move(hitIds);
                updatedList.push_back(std::move(next));
            }
        }

        if (changed) {
            projList = std::move(updatedList);
            out.push_back(ev::ProjectilesChanged{mapId, projList});
        }
    }
}

void applyEnemyProjectileHitToPlayer(
    WorldSimulation& sim,
    const entity::MapProjectile& proj,
    int mapId,
    const map::MapDefinition& map,
    const entity::CharacterState& targetPlayer,
    std::vector<WorldSimulationEvent>& out
) {
    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = targetPlayer.vitals.find(lifeId);
    const int curLife = vit != targetPlayer.vitals.end() ? vit->second.cur : 0;
    const int maxLife = vit != targetPlayer.vitals.end() ? vit->second.max : 0;
    const int projDamage = actionDefence(sim, targetPlayer, proj.currentTileX, proj.currentTileY, proj.damage, out, !proj.isFromPlayer);
    const int newLife = std::max(0, curLife - projDamage);
    auto updated = targetPlayer;
    updated.vitals[lifeId] = stats::VitalState{newLife, maxLife};
    out.push_back(ev::FloatingTextEmitted{
        mapId, updated.position.tileX, updated.position.tileY,
        "-" + std::to_string(projDamage), "DAMAGE", "#EF4444"
    });
    updated = sim.afterStruck(updated, out);
    if (!updated.isAlive(lifeId)) {
        updated = handlePlayerDeath(sim, updated, &map, out, proj.isFromPlayer ? std::optional<std::string_view>(proj.sourceEntityId) : std::nullopt);
    }
    sim.players[updated.id] = updated;
    out.push_back(ev::CharacterUpdated{updated});
}

void tickPlayers(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    std::vector<std::string> playerIds;
    playerIds.reserve(sim.players.size());
    for (const auto& [pid, _] : sim.players) playerIds.push_back(pid);
    const auto& lifeId = sim.game.lifeVitalId();

    for (const auto& charId : playerIds) {
        auto pit = sim.players.find(charId);
        if (pit == sim.players.end()) continue;
        auto player = pit->second;
        bool modified = false;

        if (sim.game.definition().rested.has_value() && sim.game.definition().rested->enabled &&
            sim.currentTick % kLastSeenStampTicks == 0) {
            player.lastSeenWorldTick = sim.effectiveWorldTick();
            sim.players[charId] = player;
        }

        if (player.isCasting() && sim.currentTick >= player.castFinishTick) {
            const int spellId = player.castingSpellId.value_or(0);
            auto sit = sim.spells.find(spellId);
            const content::SpellDefinition* spell = sit != sim.spells.end() ? &sit->second : nullptr;
            const auto targetEntityId = player.castTargetEntityId;
            const int targetTileX = player.castTargetTileX;
            const int targetTileY = player.castTargetTileY;
            player.castingSpellId.reset();
            player.castFinishTick = 0;
            player.castTotalTicks = 0;
            player.castTargetEntityId.reset();
            player.castTargetTileX = 0;
            player.castTargetTileY = 0;
            if (spell) player.spellCooldowns[spellId] = sim.currentTick + spell->cooldownTicks;
            sim.players[charId] = player;
            modified = true;

            if (spell && player.level >= spell->levelReq &&
                (spell->classReqIds.empty() || spell->classReqIds.count(player.classId) > 0)) {
                out.push_back(ev::SpellCooldownStarted{charId, spellId, spell->cooldownTicks});
                resolveSpellEffect(sim, player, *spell,
                    targetEntityId.has_value() ? std::optional<std::string_view>(*targetEntityId) : std::nullopt,
                    targetTileX, targetTileY, out);
                if (auto live = sim.players.find(charId); live != sim.players.end()) player = live->second;
            }
        }

        if (!player.statusEffects.empty()) {
            std::vector<stats::ActiveStatusEffect> remaining;
            remaining.reserve(player.statusEffects.size());
            for (const auto& eff : player.statusEffects) {
                const int nextPulse = eff.ticksUntilNextPulse - 1;
                const int nextRem = eff.remainingTicks - 1;
                if (nextPulse <= 0) {
                    if (eff.type == stats::StatusEffectType::DOT_POISON ||
                        eff.type == stats::StatusEffectType::DOT_BURN ||
                        eff.type == stats::StatusEffectType::DOT_BLEED) {
                        const int dmg = std::max(1, eff.magnitude);
                        auto vit = player.vitals.find(lifeId);
                        const int curLife = vit != player.vitals.end() ? vit->second.cur : 0;
                        const int maxLife = vit != player.vitals.end() ? vit->second.max : 0;
                        player.vitals[lifeId] = stats::VitalState{std::max(0, curLife - dmg), maxLife};
                        modified = true;
                        out.push_back(ev::FloatingTextEmitted{
                            player.position.mapId, player.position.tileX, player.position.tileY,
                            "-" + std::to_string(dmg), "STATUS", "#C084FC"
                        });
                    } else if (eff.type == stats::StatusEffectType::HOT_REGEN) {
                        const int heal = std::max(1, eff.magnitude);
                        if (auto vit = player.vitals.find(lifeId); vit != player.vitals.end()) {
                            vit->second = vit->second.heal(heal);
                            modified = true;
                        }
                        out.push_back(ev::FloatingTextEmitted{
                            player.position.mapId, player.position.tileX, player.position.tileY,
                            "+" + std::to_string(heal), "HEAL", "#22C55E"
                        });
                    }
                }
                if (nextRem > 0) {
                    auto nextEff = eff;
                    nextEff.remainingTicks = nextRem;
                    nextEff.ticksUntilNextPulse = nextPulse <= 0 ? eff.tickInterval : nextPulse;
                    remaining.push_back(std::move(nextEff));
                } else {
                    modified = true;
                }
            }
            if (remaining != player.statusEffects) {
                player.statusEffects = std::move(remaining);
                modified = true;
            }
        }

        if (player.isAlive(lifeId)) {
            const auto eff = player.effectiveAttributes(sim.game.toCore(), sim.items);
            bool healedAny = false;
            for (const auto& vDef : sim.game.definition().vitals) {
                const auto interval = sim.game.regenEveryTicks(vDef.id);
                if (!interval.has_value() || *interval <= 0) continue;
                if (sim.currentTick % static_cast<int64_t>(*interval) == 0) {
                    const int amount = static_cast<int>(sim.game.regenAmount(vDef.id, player.level, eff).value_or(0));
                    if (amount > 0) {
                        auto vit = player.vitals.find(vDef.id);
                        if (vit != player.vitals.end() && vit->second.cur < vit->second.max) {
                            vit->second = vit->second.heal(amount);
                            healedAny = true;
                        }
                    }
                }
            }
            if (healedAny) modified = true;
        }

        auto mit = sim.maps.find(player.position.mapId);
        const map::MapDefinition* map = mit != sim.maps.end() ? &mit->second : nullptr;
        if (map) {
            if (const auto* cell = map->getCell(player.position.tileX, player.position.tileY)) {
                if (const auto* ht = cell->find<map::tile_attr::HealTrap>()) {
                    if (sim.currentTick % std::max(1, ht->intervalTicks) == 0) {
                        std::string targetVitalId = lifeId;
                        if (ht->vitalType == map::VitalType::MP) targetVitalId = "mp";
                        else if (ht->vitalType == map::VitalType::SP) targetVitalId = "sp";
                        auto vit = player.vitals.find(targetVitalId);
                        if (vit != player.vitals.end()) {
                            if (ht->isTrapDamage) {
                                vit->second = vit->second.applyDamage(ht->amount);
                                out.push_back(ev::FloatingTextEmitted{
                                    player.position.mapId, player.position.tileX, player.position.tileY,
                                    "-" + std::to_string(ht->amount), "DAMAGE", "#EF4444"
                                });
                            } else {
                                vit->second = vit->second.heal(ht->amount);
                                out.push_back(ev::FloatingTextEmitted{
                                    player.position.mapId, player.position.tileX, player.position.tileY,
                                    "+" + std::to_string(ht->amount), "HEAL", "#22C55E"
                                });
                            }
                            modified = true;
                        }
                    }
                }
            }
        }

        if (sim.game.definition().combat.pk.has_value()) {
            const auto& pkRules = *sim.game.definition().combat.pk;
            if (pkRules.decayIntervalTicks > 0 && player.pkPoints > 0 &&
                sim.currentTick % pkRules.decayIntervalTicks == 0) {
                player.pkPoints = std::max(0, player.pkPoints - 1);
                player.isRoguePk = player.pkPoints > 0 && player.isRoguePk;
                modified = true;
            }
        }

        if (player.isGhost) {
            const auto& ghostOpt = sim.game.definition().ghost;
            const bool ghostEnabled = ghostOpt.has_value() && ghostOpt->enabled;
            const int wait = ghostOpt.has_value() ? ghostOpt->autoReleaseTicks : 0;
            if (!ghostEnabled || (wait > 0 && sim.currentTick - player.ghostSinceTick >= wait)) {
                if (modified) sim.players[charId] = player;
                auto rel = releaseGhostImpl(sim, charId);
                out.insert(out.end(), rel.begin(), rel.end());
                continue;
            }
        } else if (!player.isAlive(lifeId)) {
            player = handlePlayerDeath(sim, player, map, out);
            modified = true;
        }

        if (modified) {
            sim.players[charId] = player;
            out.push_back(ev::CharacterUpdated{player});
        }
    }
}

std::vector<WorldSimulationEvent> playerAttackImpl(WorldSimulation& sim, std::string_view characterId) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto player = pit->second;
    const auto& lifeId = sim.game.lifeVitalId();
    if (!player.isAlive(lifeId)) return {};
    for (const auto& eff : player.statusEffects) {
        if (eff.preventsActions()) return {};
    }
    if (sim.actionBlocked(characterId, PlayerActivity::ATTACK)) return {};

    const auto rules = sim.game.definition().gearRules();
    const auto weaponStack = player.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
    const item::ItemDefinition* weaponDef = nullptr;
    if (weaponStack.has_value()) {
        auto iit = sim.items.find(weaponStack->itemId);
        if (iit != sim.items.end()) weaponDef = &iit->second;
    }
    const int attackSpeed = weaponDef ? weaponDef->attackSpeedTicks : sim.game.definition().combat.defaultAttackSpeedTicks;
    if (sim.currentTick - player.lastAttackTick < attackSpeed) return {};
    if (weaponDef && weaponDef->weaponStyle == item::WeaponStyle::RANGED_BOW &&
        !sim.modules.isEnabled(OptionalModule::PROJECTILES)) {
        return {moduleDisabledNotice(player, OptionalModule::PROJECTILES)};
    }

    player.lastAttackTick = sim.currentTick;
    sim.players[cid] = player;

    std::vector<WorldSimulationEvent> out;
    const int mapId = player.position.mapId;
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) return {};
    const auto& map = mit->second;

    if (weaponDef && weaponDef->weaponStyle == item::WeaponStyle::RANGED_BOW) {
        const int requiredAmmoId = weaponDef->requiredAmmoItemId;
        int ammoBonusDmg = 0;
        if (requiredAmmoId > 0) {
            const item::EquipmentSlot ammoSlot{"AMMO"};
            const auto equippedAmmo = player.equipment.getEquipped(ammoSlot);
            if (equippedAmmo.has_value() && equippedAmmo->itemId == requiredAmmoId && equippedAmmo->amount > 0) {
                if (auto ait = sim.items.find(requiredAmmoId); ait != sim.items.end()) ammoBonusDmg = ait->second.attackDamage;
                if (equippedAmmo->amount > 1) {
                    auto nextStack = *equippedAmmo;
                    nextStack.amount -= 1;
                    player.equipment.equipped[ammoSlot] = nextStack;
                } else {
                    player.equipment.equipped.erase(ammoSlot);
                }
                sim.players[cid] = player;
                out.push_back(ev::CharacterUpdated{player});
            } else {
                const auto afterInv = player.inventory.removeByItemId(requiredAmmoId, 1);
                if (!afterInv.has_value()) {
                    out.push_back(ev::FloatingTextEmitted{
                        mapId, player.position.tileX, player.position.tileY,
                        "Out of Ammo!", "MISS_DODGE", "#94A3B8"
                    });
                    return out;
                }
                if (auto ait = sim.items.find(requiredAmmoId); ait != sim.items.end()) ammoBonusDmg = ait->second.attackDamage;
                player.inventory = *afterInv;
                sim.players[cid] = player;
                out.push_back(ev::CharacterUpdated{player});
            }
        }

        const auto attrs = player.effectiveAttributes(sim.game.toCore(), sim.items);
        const int critBp = std::clamp(
            static_cast<int>(sim.game.critChanceBp(attrs)) +
                player.equipment.totalCritBonusBp(sim.items, rules) +
                game::BuildBonuses::critChanceBpBonus(player, sim.game.definition()),
            0, 10'000
        );
        const bool isCrit = sim.rng->rollBasisPoints(critBp);
        std::map<std::string, int> defaultDefender;
        for (const auto& a : sim.game.definition().attributes) defaultDefender[a.id] = a.base;
        const int64_t weaponVal = static_cast<int64_t>(
            player.equipment.weaponBaseDamage(weaponStack.has_value() ? &(*weaponStack) : nullptr, sim.items, rules) +
            player.equipment.rolledAttackDamage(sim.items, rules) +
            game::BuildBonuses::attackDamageBonus(player, sim.game.definition())
        );
        const int64_t rawProjDamage = sim.game.rangedDamage(attrs, defaultDefender, weaponVal, ammoBonusDmg, 0, isCrit);
        const int profMult = weaponProficiencyDamageMultiplierPercent(sim, player, weaponDef->weaponType);
        const int projDamage = std::max(1, static_cast<int>(rawProjDamage * profMult / 100));

        entity::MapProjectile proj;
        proj.projectileId = sim.nextId("proj");
        proj.sourceEntityId = player.id;
        proj.isFromPlayer = true;
        proj.mapId = mapId;
        proj.currentTileX = player.position.tileX;
        proj.currentTileY = player.position.tileY;
        proj.direction = player.position.direction;
        proj.remainingTiles = std::max(2, weaponDef->rangeTiles);
        proj.spriteId = std::max(1, weaponDef->projectileSpriteId);
        proj.damage = projDamage;
        proj.weaponType = weaponDef->weaponType;
        proj.ticksPerTile = 1;
        proj.nextStepTick = sim.currentTick + 1;
        auto& list = sim.mapProjectiles[mapId];
        list.push_back(std::move(proj));
        out.push_back(ev::ProjectilesChanged{mapId, list});
        return out;
    }

    const int reach = std::max(1, weaponDef ? weaponDef->rangeTiles : 1);
    const auto attackerAttrs = player.effectiveAttributes(sim.game.toCore(), sim.items);
    const int weaponDamage = player.equipment.weaponBaseDamage(weaponStack.has_value() ? &(*weaponStack) : nullptr, sim.items, rules) +
                             player.equipment.rolledAttackDamage(sim.items, rules);

    for (int step = 1; step <= reach; ++step) {
        const spatial::TileCoord targetTile{
            player.position.tileX + spatial::directionDx(player.position.direction) * step,
            player.position.tileY + spatial::directionDy(player.position.direction) * step
        };
        if (auto nit = sim.mapNpcs.find(mapId); nit != sim.mapNpcs.end()) {
            const entity::MapNpcInstance* targetNpc = nullptr;
            for (const auto& n : nit->second) {
                if (n.isAlive() && sim.npcOccupiesTile(n, targetTile.x, targetTile.y)) { targetNpc = &n; break; }
            }
            if (targetNpc && sim.isHostileNpc(*targetNpc)) {
                auto dit = sim.npcs.find(targetNpc->npcId);
                if (dit != sim.npcs.end()) {
                    const int critBp = std::clamp(
                        static_cast<int>(sim.game.critChanceBp(attackerAttrs)) +
                            player.equipment.totalCritBonusBp(sim.items, rules) +
                            game::BuildBonuses::critChanceBpBonus(player, sim.game.definition()),
                        0, 10'000
                    );
                    const bool isCrit = sim.rng->rollBasisPoints(critBp);
                    std::map<std::string, int> npcAttrs;
                    for (const auto& a : sim.game.definition().attributes) {
                        auto ait = dit->second.attributes.find(a.id);
                        npcAttrs[a.id] = ait != dit->second.attributes.end() ? ait->second : a.base;
                    }
                    const int64_t rawDmg = sim.game.meleeDamage(
                        attackerAttrs, npcAttrs,
                        static_cast<int64_t>(weaponDamage + game::BuildBonuses::attackDamageBonus(player, sim.game.definition())),
                        0, isCrit
                    );
                    const int profMult = weaponProficiencyDamageMultiplierPercent(sim, player, weaponDef ? weaponDef->weaponType : "");
                    const int dmg = std::max(1, static_cast<int>(rawDmg * profMult / 100));
                    const auto savedNpc = *targetNpc;
                    applyDamageToNpc(sim, player, savedNpc, dmg, isCrit, out);
                    if (weaponDef) registerWeaponHit(sim, characterId, weaponDef->weaponType, out);
                    if (auto offDmg = rollOffHandStrike(sim, characterId, attackerAttrs, npcAttrs, 0); offDmg.has_value()) {
                        auto nit2 = sim.mapNpcs.find(mapId);
                        if (nit2 != sim.mapNpcs.end()) {
                            for (const auto& n2 : nit2->second) {
                                if (n2.instanceId == savedNpc.instanceId && n2.isAlive()) {
                                    applyDamageToNpc(sim, sim.players.at(cid), n2, *offDmg, false, out);
                                    break;
                                }
                            }
                        }
                    }
                    if (weaponDef && weaponDef->animationId > 0) {
                        out.push_back(ev::AnimationTriggered{mapId, targetTile.x, targetTile.y, weaponDef->animationId, "", "", 0});
                    }
                    return out;
                }
            }
        }

        const entity::CharacterState* targetPlayer = nullptr;
        for (const auto& [_, p] : sim.players) {
            if (p.id != player.id && p.isAlive(lifeId) && !characterIsFlying(p) &&
                p.position.mapId == mapId && p.position.tileX == targetTile.x && p.position.tileY == targetTile.y) {
                targetPlayer = &p;
                break;
            }
        }
        if (targetPlayer) {
            if (!map::mapMoralInfo(map.moral).pvpEnabled) {
                out.push_back(ev::FloatingTextEmitted{mapId, targetTile.x, targetTile.y, "Safe Zone", "MISS_DODGE", "#94A3B8"});
                return out;
            }
            if (!sim.canAttackPlayer(player, *targetPlayer)) {
                out.push_back(ev::FloatingTextEmitted{
                    mapId, targetTile.x, targetTile.y,
                    std::string(entity::pkModeLabel(player.pkMode)) + " Mode", "MISS_DODGE", "#94A3B8"
                });
                return out;
            }
            const bool isCrit = sim.rng->rollBasisPoints(static_cast<int>(sim.game.critChanceBp(attackerAttrs)));
            const auto defAttrs = targetPlayer->effectiveAttributes(sim.game.toCore(), sim.items);
            const int defArmor = armorOf(sim, *targetPlayer);
            const int64_t rawDmg = sim.game.meleeDamage(attackerAttrs, defAttrs, weaponDamage, defArmor, isCrit);
            const int profMult = weaponProficiencyDamageMultiplierPercent(sim, player, weaponDef ? weaponDef->weaponType : "");
            const int dmg = std::max(1, static_cast<int>(rawDmg * profMult / 100));
            const auto targetCopy = *targetPlayer;
            applyPvpDamage(sim, player, targetCopy, dmg, isCrit, out);
            if (weaponDef) registerWeaponHit(sim, characterId, weaponDef->weaponType, out);
            if (auto offDmg = rollOffHandStrike(sim, characterId, attackerAttrs, defAttrs, defArmor); offDmg.has_value()) {
                if (auto live = sim.players.find(targetCopy.id); live != sim.players.end() && live->second.isAlive(lifeId)) {
                    applyPvpDamage(sim, sim.players.at(cid), live->second, *offDmg, false, out);
                }
            }
            return out;
        }

        if (sim.delegates.worldObjectStrike && sim.delegates.worldObjectPlainHitDamage) {
            if (const auto* obj = sim.worldObjectAt(mapId, targetTile.x, targetTile.y)) {
                const int hitDmg = sim.delegates.worldObjectPlainHitDamage(sim, player);
                if (sim.delegates.worldObjectStrike(sim, player, *obj, hitDmg, out)) {
                    if (weaponDef) registerWeaponHit(sim, characterId, weaponDef->weaponType, out);
                    return out;
                }
            }
        }
    }

    const spatial::TileCoord facingTile{
        player.position.tileX + spatial::directionDx(player.position.direction),
        player.position.tileY + spatial::directionDy(player.position.direction)
    };
    if (const auto* cell = map.getCell(facingTile)) {
        if (const auto* rn = cell->find<map::tile_attr::ResourceNode>()) {
            if (sim.delegates.harvestResourceAt) {
                sim.delegates.harvestResourceAt(sim, player, facingTile, rn->resourceId, out, mapId);
            }
        }
    }
    return out;
}

void wireCombatDelegates(WorldSimulation& sim) {
    sim.delegates.tickNpcs = [](WorldSimulation& s, std::vector<WorldSimulationEvent>& o) { tickNpcs(s, o); };
    sim.delegates.tickHealthOrbs = [](WorldSimulation& s, std::vector<WorldSimulationEvent>& o) { tickHealthOrbs(s, o); };
    sim.delegates.withRestedPoolFromAbsence = [](WorldSimulation& s, const entity::CharacterState& c) {
        return withRestedPoolFromAbsence(s, c);
    };
    sim.delegates.releaseGhost = [](WorldSimulation& s, std::string_view cid) {
        return releaseGhostImpl(s, cid);
    };
}

} // namespace morgana::domain::sim
