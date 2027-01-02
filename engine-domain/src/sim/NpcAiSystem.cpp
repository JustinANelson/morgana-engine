#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/spatial/GridVisibility.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

int32_t javaStringHashCode(std::string_view s) noexcept {
    uint32_t h = 0;
    for (unsigned char c : s) {
        h = h * 31u + c;
    }
    return static_cast<int32_t>(h);
}

void tickNpcsInner(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    const auto& npcRules = sim.game.definition().combat.npcs;
    const bool freeNpcMovement = sim.modules.isEnabled(OptionalModule::SUB_TILE_MOVEMENT);
    const auto& lifeId = sim.game.lifeVitalId();

    std::map<std::string, int> hunters;
    if (npcRules.maxAttackersPerTarget > 0) {
        for (const auto& [_, list] : sim.mapNpcs) {
            for (const auto& n : list) {
                if (n.targetEntityId.has_value() && n.isAlive()) hunters[*n.targetEntityId] += 1;
            }
        }
    }

    for (auto& [mapId, npcList] : sim.mapNpcs) {
        auto mit = sim.maps.find(mapId);
        if (mit == sim.maps.end()) continue;
        const auto& map = mit->second;
        sim.beforeMonstersOf(mapId, npcList, out);

        for (size_t idx = 0; idx < npcList.size(); ++idx) {
            sim.restoreBorderGhosts();
            auto npc = npcList[idx];
            auto dit = sim.npcs.find(npc.npcId);
            if (dit == sim.npcs.end()) continue;
            const auto& npcDef = dit->second;
            if (npc.ownerId.has_value()) continue;

            if (!npc.isAlive()) {
                if (npc.respawnAtTick > 0 && sim.currentTick >= npc.respawnAtTick) {
                    if (!slotIsSupplied(sim, map, npc)) continue;
                    const auto newVariant = sim.rollVariantForNpc(&npcDef);
                    const auto vMap = sim.spawnVitalsForNpc(&npcDef, newVariant, npc.scale);
                    npc.tileX = npc.homeX;
                    npc.tileY = npc.homeY;
                    npc.direction = spatial::Direction::DOWN;
                    npc.vitals = vMap;
                    npc.targetEntityId.reset();
                    npc.statusEffects.clear();
                    npc.castingSpellId.reset();
                    npc.castFinishTick = 0;
                    npc.strikeReadyTick = 0;
                    npc.respawnAtTick = 0;
                    npc.variantId = newVariant.has_value() ? std::optional<std::string>(newVariant->id) : std::nullopt;
                    npc.phaseIndex = 0;
                    npc.zone.reset();
                    npc.abilityReadyTicks.clear();
                    npc.fightStartTick = -1;
                    npc.enraged = false;
                    npcList[idx] = npc;
                    out.push_back(ev::NpcUpdated{npc});
                }
                continue;
            }

            if (sim.monsterHoldsStill(npc, npcDef)) continue;
            auto stepped = sim.stepMonster(npc, npcDef, map, out);
            if (!(stepped == npc)) {
                npc = stepped;
                npcList[idx] = npc;
            }
            if (!npc.isAlive(lifeId)) continue;

            if (!npc.statusEffects.empty()) {
                std::vector<stats::ActiveStatusEffect> nextEffects;
                nextEffects.reserve(npc.statusEffects.size());
                for (const auto& eff : npc.statusEffects) {
                    const int pulse = eff.ticksUntilNextPulse - 1;
                    const int rem = eff.remainingTicks - 1;
                    if (pulse <= 0 && (eff.type == stats::StatusEffectType::DOT_POISON ||
                                       eff.type == stats::StatusEffectType::DOT_BURN ||
                                       eff.type == stats::StatusEffectType::DOT_BLEED)) {
                        const int dmg = std::max(1, eff.magnitude);
                        auto vit = npc.vitals.find(lifeId);
                        const int curLife = vit != npc.vitals.end() ? vit->second.cur : 0;
                        const int maxLife = vit != npc.vitals.end() ? vit->second.max : 0;
                        npc.vitals[lifeId] = stats::VitalState{std::max(0, curLife - dmg), maxLife};
                        out.push_back(ev::FloatingTextEmitted{mapId, npc.tileX, npc.tileY, "-" + std::to_string(dmg), "STATUS", "#C084FC"});
                    }
                    if (rem > 0) {
                        auto ne = eff;
                        ne.remainingTicks = rem;
                        ne.ticksUntilNextPulse = pulse <= 0 ? eff.tickInterval : pulse;
                        nextEffects.push_back(std::move(ne));
                    }
                }
                npc.statusEffects = std::move(nextEffects);
                if (!npc.isAlive(lifeId)) {
                    const entity::CharacterState* killer = nullptr;
                    if (npc.targetEntityId.has_value()) {
                        if (auto kit = sim.players.find(*npc.targetEntityId); kit != sim.players.end()) killer = &kit->second;
                    }
                    npc = handleNpcKilled(sim, npc, npcDef, killer, out);
                    npcList[idx] = npc;
                    out.push_back(ev::NpcUpdated{npc});
                    continue;
                }
            }

            bool prevented = false;
            for (const auto& eff : npc.statusEffects) if (eff.preventsActions()) { prevented = true; break; }
            if (prevented) {
                if (npc.windUpUntil > 0) {
                    npc.windUpUntil = 0;
                    out.push_back(ev::SkillEffect{mapId, npc.tileX, npc.tileY, "telegraph_cancel", 0, 0, 0, 0, 0, 0, 1, npc.instanceId});
                    out.push_back(ev::NpcUpdated{npc});
                }
                if (npc.castingSpellId.has_value()) {
                    npc.castingSpellId.reset();
                    npc.castFinishTick = 0;
                }
                npcList[idx] = npc;
                continue;
            }

            const auto variant = sim.adjustedVariant(npc, sim.npcVariant(npc));
            const auto effectiveBehavior = (variant.has_value() && variant->forceAggro)
                ? content::NpcBehavior::ATTACK_ON_SIGHT
                : npcDef.behavior;
            int slowPercent = 0;
            for (const auto& eff : npc.statusEffects) {
                if (eff.type == stats::StatusEffectType::SLOW) {
                    slowPercent = std::max(slowPercent, std::clamp(eff.magnitude, 0, 300));
                }
            }
            const bool canMove = npcDef.moveSpeedTicks > 0;
            const bool canAttack = npcDef.attackDamage > 0;
            const int effectiveMoveSpeedTicks = canMove
                ? std::max(4, (npcDef.moveSpeedTicks * (variant.has_value() ? variant->moveSpeedPercent : 100) / 100) * (100 + slowPercent) / 100)
                : 0;
            const int effectiveAttackSpeedTicks = npcDef.attackSpeedTicks * (100 + slowPercent) / 100;
            const int effectiveAttackDamage = canAttack
                ? std::max(1, (npcDef.attackDamage * (variant.has_value() ? variant->attackPercent : 100)) / 100)
                : 0;

            std::optional<entity::CharacterState> targetPlayer;
            if (npc.targetEntityId.has_value()) {
                auto tp = sim.playerOnOrNear(mapId, *npc.targetEntityId);
                if (tp.has_value() && tp->isAlive(lifeId)) targetPlayer = tp;
            }
            if (!targetPlayer.has_value() &&
                (effectiveBehavior == content::NpcBehavior::ATTACK_ON_SIGHT || effectiveBehavior == content::NpcBehavior::GUARD)) {
                const int huntCap = npcRules.maxAttackersPerTarget;
                const int redThresh = sim.game.definition().combat.pk.has_value()
                    ? sim.game.definition().combat.pk->redNameThreshold
                    : INT_MAX;
                for (const auto& p : sim.playersOnOrNear(mapId)) {
                    if (!p.isAlive(lifeId)) continue;
                    if (huntCap > 0 && hunters[p.id] >= huntCap) continue;
                    if (effectiveBehavior != content::NpcBehavior::ATTACK_ON_SIGHT &&
                        !(p.isRoguePk || p.pkPoints >= redThresh)) {
                        continue;
                    }
                    if (p.position.tileCoord().manhattanDistanceTo(npc.tileCoord()) > npcDef.aggroRangeTiles) continue;
                    if (npcRules.requireLineOfSightAggro &&
                        !spatial::GridVisibility::hasLineOfSight(
                            map.width, map.height, npc.tileX, npc.tileY, p.position.tileX, p.position.tileY,
                            [&](int ox, int oy) {
                                const auto* c = map.getCell(ox, oy);
                                return (c && c->isBlocked()) || sim.isTileBlockedByObject(mapId, ox, oy);
                            })) {
                        continue;
                    }
                    targetPlayer = p;
                    break;
                }
                if (targetPlayer.has_value()) {
                    npc.targetEntityId = targetPlayer->id;
                    if (npcRules.firstStrikeDelayTicks > 0) npc.strikeReadyTick = sim.currentTick + npcRules.firstStrikeDelayTicks;
                    hunters[targetPlayer->id] += 1;
                    npcList[idx] = npc;
                }
            }

            const auto prevTarget = npc.targetEntityId;
            const auto retargeted = sim.retargetMonster(npc);
            if (!(retargeted == npc)) {
                npc = retargeted;
                npcList[idx] = npc;
                if (npc.targetEntityId != prevTarget) {
                    targetPlayer = npc.targetEntityId.has_value() ? sim.playerOnOrNear(mapId, *npc.targetEntityId) : std::nullopt;
                }
            }
            for (const auto& eff : npc.statusEffects) {
                if (eff.type != stats::StatusEffectType::TAUNT) continue;
                auto tit = sim.players.find(eff.sourceEntityId);
                if (tit != sim.players.end() && tit->second.isAlive(lifeId) && tit->second.position.mapId == mapId) {
                    const auto lifted = sim.tauntedMonster(npc, tit->second);
                    if (!(lifted == npc)) { npc = lifted; npcList[idx] = npc; }
                    targetPlayer = tit->second;
                    if (npc.targetEntityId != tit->second.id) {
                        npc.targetEntityId = tit->second.id;
                        npcList[idx] = npc;
                    }
                }
                break;
            }
            if (!targetPlayer.has_value() && npc.castingSpellId.has_value()) {
                npc.castingSpellId.reset();
                npc.castFinishTick = 0;
                npcList[idx] = npc;
            }

            const int distFromHome = std::max(std::abs(npc.tileX - npc.homeX), std::abs(npc.tileY - npc.homeY));
            if (distFromHome > npcDef.leashRangeTiles) {
                npc.tileX = npc.homeX;
                npc.tileY = npc.homeY;
                npc.subPixel = false;
                npc.pixelX = 0.0f;
                npc.pixelY = 0.0f;
                npc.targetEntityId.reset();
                npc.threat.clear();
                for (auto& [_, v] : npc.vitals) v.cur = v.max;
                npc.phaseIndex = 0;
                npc.zone.reset();
                npc.abilityReadyTicks.clear();
                npc.fightStartTick = -1;
                npc.enraged = false;
                npcList[idx] = npc;
                out.push_back(ev::NpcUpdated{npc});
                continue;
            }

            if (targetPlayer.has_value()) {
                const int dist = npc.tileCoord().manhattanDistanceTo(targetPlayer->position.tileCoord());
                bool castSpellThisTick = false;
                const content::SpellDefinition* npcAttackSpell = nullptr;
                for (int sid : npcDef.spellIds) {
                    auto sit = sim.spells.find(sid);
                    if (sit != sim.spells.end() && !sit->second.isHealing && sit->second.targetType != content::SpellTargetType::SELF) {
                        npcAttackSpell = &sit->second;
                        break;
                    }
                }
                const content::SpellDefinition* finishingSpell = nullptr;
                if (npc.castingSpellId.has_value()) {
                    auto sit = sim.spells.find(*npc.castingSpellId);
                    if (sit == sim.spells.end()) {
                        npc.castingSpellId.reset();
                        npc.castFinishTick = 0;
                        npcList[idx] = npc;
                    } else if (sim.currentTick < npc.castFinishTick) {
                        castSpellThisTick = true;
                    } else if (dist <= sit->second.rangeTiles + 1) {
                        finishingSpell = &sit->second;
                    } else {
                        out.push_back(ev::FloatingTextEmitted{
                            mapId, npc.tileX, npc.tileY, sit->second.name + " fizzles", "CAST", "#9CA3AF"
                        });
                        npc.castingSpellId.reset();
                        npc.castFinishTick = 0;
                        npcList[idx] = npc;
                        out.push_back(ev::NpcUpdated{npc});
                        castSpellThisTick = true;
                    }
                }
                if (!castSpellThisTick && !npcDef.spellIds.empty() && sim.currentTick >= npc.strikeReadyTick) {
                    auto vit = npc.vitals.find(lifeId);
                    const int curNpcLife = vit != npc.vitals.end() ? vit->second.cur : 0;
                    auto defVit = npcDef.vitals.find(lifeId);
                    const int maxNpcLife = vit != npc.vitals.end() ? vit->second.max : (defVit != npcDef.vitals.end() ? defVit->second : 50);

                    const content::SpellDefinition* healSpell = nullptr;
                    const content::SpellDefinition* attackSpell = nullptr;
                    for (int sid : npcDef.spellIds) {
                        auto sit = sim.spells.find(sid);
                        if (sit == sim.spells.end()) continue;
                        if (!healSpell && (sit->second.isHealing || sit->second.targetType == content::SpellTargetType::SELF)) healSpell = &sit->second;
                        if (!attackSpell && !sit->second.isHealing && sit->second.targetType != content::SpellTargetType::SELF) attackSpell = &sit->second;
                    }
                    const content::SpellDefinition* spellToCast = finishingSpell ? finishingSpell
                        : (healSpell && curNpcLife < static_cast<int>(maxNpcLife * 0.6)) ? healSpell
                        : (attackSpell && dist <= attackSpell->rangeTiles && dist > 0) ? attackSpell : nullptr;

                    if (spellToCast && (finishingSpell || npc.lastSpellCastTick == 0 ||
                                        sim.currentTick - npc.lastSpellCastTick >= std::max(20, spellToCast->cooldownTicks))) {
                        std::map<std::string, int> npcAttrs;
                        for (const auto& a : sim.game.definition().attributes) {
                            auto ait = npcDef.attributes.find(a.id);
                            npcAttrs[a.id] = ait != npcDef.attributes.end() ? ait->second : a.base;
                        }
                        if (spellToCast->isHealing || spellToCast->targetType == content::SpellTargetType::SELF) {
                            const int rawHeal = std::max(1, static_cast<int>(sim.game.spellOutput(npcAttrs, npcAttrs, spellToCast->basePower, spellToCast->scales, true)));
                            const int healAmount = std::max(1, rawHeal * (variant.has_value() ? variant->attackPercent : 100) / 100);
                            npc.vitals[lifeId] = stats::VitalState{std::min(maxNpcLife, curNpcLife + healAmount), maxNpcLife};
                            npc.lastSpellCastTick = sim.currentTick;
                            npcList[idx] = npc;
                            out.push_back(ev::FloatingTextEmitted{mapId, npc.tileX, npc.tileY, "+" + std::to_string(healAmount), "HEAL", "#22C55E"});
                            if (spellToCast->animationId > 0) {
                                out.push_back(ev::AnimationTriggered{mapId, npc.tileX, npc.tileY, spellToCast->animationId, "", npc.instanceId, spellToCast->id});
                            }
                            out.push_back(ev::SpellCast{npc.instanceId, spellToCast->id, mapId});
                            out.push_back(ev::NpcUpdated{npc});
                            castSpellThisTick = true;
                        } else if (!finishingSpell && (spellToCast->castTimeTicks > 0 ? spellToCast->castTimeTicks : npcRules.spellWindUpTicks) > 0) {
                            const int windUp = spellToCast->castTimeTicks > 0 ? spellToCast->castTimeTicks : npcRules.spellWindUpTicks;
                            npc.direction = spatial::directionFromDelta(targetPlayer->position.tileX - npc.tileX, targetPlayer->position.tileY - npc.tileY).value_or(npc.direction);
                            npc.lastSpellCastTick = sim.currentTick;
                            npc.castingSpellId = spellToCast->id;
                            npc.castFinishTick = sim.currentTick + windUp;
                            npcList[idx] = npc;
                            out.push_back(ev::FloatingTextEmitted{mapId, npc.tileX, npc.tileY, "Casting " + spellToCast->name + "...", "CAST", "#FBBF24"});
                            out.push_back(ev::NpcUpdated{npc});
                            castSpellThisTick = true;
                        } else {
                            const auto dir = spatial::directionFromDelta(targetPlayer->position.tileX - npc.tileX, targetPlayer->position.tileY - npc.tileY).value_or(npc.direction);
                            npc.direction = dir;
                            npc.lastSpellCastTick = sim.currentTick;
                            npc.castingSpellId.reset();
                            npc.castFinishTick = 0;
                            npcList[idx] = npc;

                            const auto playerAttrs = targetPlayer->effectiveAttributes(sim.game.toCore(), sim.items);
                            const int rawSpellDmg = std::max(1, static_cast<int>(sim.game.spellOutput(npcAttrs, playerAttrs, spellToCast->basePower, spellToCast->scales, false)));
                            const int scaledSpellDmg = std::max(1, rawSpellDmg * (variant.has_value() ? variant->attackPercent : 100) / 100);
                            const int spellDmg = actionDefence(sim, *targetPlayer, npc.tileX, npc.tileY, scaledSpellDmg, out);

                            if (spellToCast->targetType == content::SpellTargetType::DIRECTIONAL_PROJECTILE && sim.modules.isEnabled(OptionalModule::PROJECTILES)) {
                                entity::MapProjectile proj;
                                proj.projectileId = sim.nextId("npcproj");
                                proj.sourceEntityId = npc.instanceId;
                                proj.isFromPlayer = false;
                                proj.mapId = mapId;
                                proj.currentTileX = npc.tileX;
                                proj.currentTileY = npc.tileY;
                                proj.direction = dir;
                                proj.remainingTiles = spellToCast->rangeTiles;
                                proj.spriteId = spellToCast->projectileSpriteId;
                                proj.damage = spellDmg;
                                proj.ticksPerTile = 2;
                                proj.nextStepTick = sim.currentTick + 2;
                                auto& projList = sim.mapProjectiles[mapId];
                                projList.push_back(std::move(proj));
                                out.push_back(ev::ProjectilesChanged{mapId, projList});
                            } else {
                                auto updatedTarget = *targetPlayer;
                                auto pvit = updatedTarget.vitals.find(lifeId);
                                const int curPLife = pvit != updatedTarget.vitals.end() ? pvit->second.cur : 0;
                                const int maxPLife = pvit != updatedTarget.vitals.end() ? pvit->second.max : 0;
                                updatedTarget.vitals[lifeId] = stats::VitalState{std::max(0, curPLife - spellDmg), maxPLife};
                                out.push_back(ev::FloatingTextEmitted{
                                    mapId, updatedTarget.position.tileX, updatedTarget.position.tileY,
                                    "-" + std::to_string(spellDmg), "DAMAGE", "#EF4444"
                                });
                                if (spellToCast->statusEffectType.has_value() && spellToCast->statusDurationTicks > 0) {
                                    updatedTarget.statusEffects.push_back(stats::ActiveStatusEffect{
                                        sim.nextId("status"), *spellToCast->statusEffectType, npc.instanceId,
                                        spellToCast->statusMagnitude, {}, spellToCast->statusDurationTicks, 20, 20
                                    });
                                }
                                if (spellToCast->animationId > 0) {
                                    out.push_back(ev::AnimationTriggered{
                                        mapId, updatedTarget.position.tileX, updatedTarget.position.tileY,
                                        spellToCast->animationId, "", npc.instanceId, spellToCast->id
                                    });
                                }
                                updatedTarget = sim.afterStruck(updatedTarget, out);
                                if (!updatedTarget.isAlive(lifeId)) {
                                    updatedTarget = handlePlayerDeath(sim, updatedTarget, &map, out);
                                    npc.targetEntityId.reset();
                                    npcList[idx] = npc;
                                }
                                sim.players[updatedTarget.id] = updatedTarget;
                                out.push_back(ev::CharacterUpdated{updatedTarget});
                            }
                            out.push_back(ev::SpellCast{npc.instanceId, spellToCast->id, mapId});
                            out.push_back(ev::NpcUpdated{npc});
                            castSpellThisTick = true;
                        }
                    }
                }

                if (!castSpellThisTick) {
                    bool rooted = false;
                    for (const auto& eff : npc.statusEffects) if (eff.preventsMovement()) { rooted = true; break; }
                    const bool strikeReady = canAttack && sim.currentTick - npc.lastAttackTick >= effectiveAttackSpeedTicks &&
                                             sim.currentTick >= npc.strikeReadyTick && !characterIsFlying(*targetPlayer);
                    if (npc.windUpUntil > 0) {
                        if (sim.currentTick >= npc.windUpUntil) {
                            npc = resolveTelegraph(sim, npc, npcDef, map, std::max(1, effectiveAttackDamage * npcDef.telegraphDamagePercent / 100), out);
                            npcList[idx] = npc;
                            out.push_back(ev::NpcUpdated{npc});
                        }
                    } else if (npcDef.telegraphTicks > 0 && dist <= std::max(1, npcDef.telegraphRangeTiles) && strikeReady) {
                        npc = beginTelegraph(sim, npc, npcDef, *targetPlayer, map.tileSize, out);
                        npcList[idx] = npc;
                        out.push_back(ev::NpcUpdated{npc});
                    } else if (dist == 1) {
                        if (strikeReady) {
                            npc.direction = spatial::directionFromDelta(targetPlayer->position.tileX - npc.tileX, targetPlayer->position.tileY - npc.tileY).value_or(npc.direction);
                            npc.lastAttackTick = sim.currentTick;
                            npcList[idx] = npc;
                            npc = npcStrike(sim, npc, npcDef, *targetPlayer, effectiveAttackDamage, map, out);
                            npcList[idx] = npc;
                        }
                    } else if (npcRules.casterKeepsDistance && npcAttackSpell && dist <= npcAttackSpell->rangeTiles) {
                        if (dist <= 2 && canMove && freeNpcMovement && !rooted) {
                            const int ts = map.tileSize;
                            const float cx = npc.bodyX(ts) + ts / 2.0f;
                            const float cy = npc.bodyY(ts) + ts / 2.0f;
                            const float tx = targetPlayer->position.pixelX + ts / 2.0f;
                            const float ty = targetPlayer->position.pixelY + ts / 2.0f;
                            const auto kite = stepNpcPixels(sim, npc, map, cx + (cx - tx), cy + (cy - ty), (static_cast<float>(ts) / effectiveMoveSpeedTicks) * 0.75f);
                            if (!(kite == npc)) {
                                npc = kite; npc.lastMoveTick = sim.currentTick; npcList[idx] = npc;
                                out.push_back(ev::NpcUpdated{npc});
                            }
                        }
                    } else if (canMove && freeNpcMovement && !rooted) {
                        const int ts = map.tileSize;
                        const auto pathStep = (npcRules.pathfinding && dist > 1)
                            ? sim.nextNpcPathStep(npc, map, targetPlayer->position.tileCoord(), npcRules.pathfindMaxNodes, npcRules.pathfindRepathTicks)
                            : std::nullopt;
                        float goalX = pathStep.has_value() ? pathStep->x * ts + ts / 2.0f : targetPlayer->position.pixelX + ts / 2.0f;
                        float goalY = pathStep.has_value() ? pathStep->y * ts + ts / 2.0f : targetPlayer->position.pixelY + ts / 2.0f;
                        if (!pathStep.has_value() && dist >= 2 && dist <= 4) {
                            const double slotAngle = (javaStringHashCode(npc.instanceId) & 3) * (3.14159265358979323846 / 2.0) + 0.35;
                            const float slotR = ts * 0.85f;
                            goalX += static_cast<float>(std::cos(slotAngle)) * slotR;
                            goalY += static_cast<float>(std::sin(slotAngle)) * slotR;
                        }
                        const auto moved = stepNpcPixels(sim, npc, map, goalX, goalY, static_cast<float>(ts) / effectiveMoveSpeedTicks);
                        if (!(moved == npc)) {
                            npc = moved; npc.lastMoveTick = sim.currentTick; npcList[idx] = npc;
                            out.push_back(ev::NpcUpdated{npc});
                        }
                    } else if (canMove && !freeNpcMovement && sim.currentTick - npc.lastMoveTick >= effectiveMoveSpeedTicks && !rooted) {
                        const auto pathStep = (npcRules.pathfinding && dist > 1)
                            ? sim.nextNpcPathStep(npc, map, targetPlayer->position.tileCoord(), npcRules.pathfindMaxNodes, npcRules.pathfindRepathTicks)
                            : std::nullopt;
                        spatial::Direction stepDir = spatial::Direction::DOWN;
                        if (pathStep.has_value()) {
                            stepDir = spatial::directionFromDelta(pathStep->x - npc.tileX, pathStep->y - npc.tileY).value_or(spatial::Direction::DOWN);
                        } else {
                            const int dx = std::clamp(targetPlayer->position.tileX - npc.tileX, -1, 1);
                            const int dy = std::clamp(targetPlayer->position.tileY - npc.tileY, -1, 1);
                            stepDir = std::abs(targetPlayer->position.tileX - npc.tileX) >= std::abs(targetPlayer->position.tileY - npc.tileY)
                                ? spatial::directionFromDelta(dx, 0).value_or(spatial::Direction::DOWN)
                                : spatial::directionFromDelta(0, dy).value_or(spatial::Direction::DOWN);
                        }
                        const spatial::TileCoord nextTile{npc.tileX + spatial::directionDx(stepDir), npc.tileY + spatial::directionDy(stepDir)};
                        const auto [fw, fh] = sim.npcFootprint(npc);
                        const bool canStep = (fw == 1 && fh == 1)
                            ? canNpcStepTo(sim, map, npc.tileCoord(), nextTile, stepDir)
                            : sim.canNpcOccupyFootprint(map, npc.tileCoord(), nextTile.x, nextTile.y, fw, fh, stepDir, npc.instanceId);
                        if (canStep) {
                            npc.tileX = nextTile.x; npc.tileY = nextTile.y; npc.direction = stepDir; npc.lastMoveTick = sim.currentTick;
                            npcList[idx] = npc;
                            out.push_back(ev::NpcUpdated{npc});
                        }
                    }
                }
            } else if (canMove && freeNpcMovement &&
                       (effectiveBehavior == content::NpcBehavior::PASSIVE ||
                        effectiveBehavior == content::NpcBehavior::ATTACK_ON_SIGHT ||
                        effectiveBehavior == content::NpcBehavior::FRIENDLY_ROAM)) {
                const int ts = map.tileSize;
                if (npc.wanderX >= 0) {
                    const float goalX = npc.wanderX * ts + ts / 2.0f;
                    const float goalY = npc.wanderY * ts + ts / 2.0f;
                    const auto moved = stepNpcPixels(sim, npc, map, goalX, goalY, static_cast<float>(ts) / effectiveMoveSpeedTicks * 0.6f);
                    const bool didMove = !(moved == npc);
                    const bool arrived = !didMove || std::hypot(static_cast<double>(moved.bodyX(ts) + ts / 2.0f - goalX), static_cast<double>(moved.bodyY(ts) + ts / 2.0f - goalY)) < 2.0;
                    auto next = didMove ? moved : npc;
                    if (didMove) next.lastMoveTick = sim.currentTick;
                    if (arrived) { next.wanderX = -1; next.wanderY = -1; }
                    if (!(next == npc)) { npc = next; npcList[idx] = npc; out.push_back(ev::NpcUpdated{npc}); }
                } else if (sim.currentTick - npc.lastMoveTick >= effectiveMoveSpeedTicks * 3LL && sim.rng->rollBasisPoints(2000)) {
                    const auto dir = spatial::kCardinalDirections[static_cast<size_t>(sim.rng->nextInt(4))];
                    const spatial::TileCoord nextTile{npc.tileX + spatial::directionDx(dir), npc.tileY + spatial::directionDy(dir)};
                    if (nextTile.manhattanDistanceTo(spatial::TileCoord{npc.homeX, npc.homeY}) <= 4 &&
                        canNpcStepTo(sim, map, npc.tileCoord(), nextTile, dir)) {
                        npc.wanderX = nextTile.x; npc.wanderY = nextTile.y; npc.lastMoveTick = sim.currentTick;
                        npcList[idx] = npc;
                    }
                }
            } else if (canMove &&
                       (effectiveBehavior == content::NpcBehavior::PASSIVE ||
                        effectiveBehavior == content::NpcBehavior::ATTACK_ON_SIGHT ||
                        effectiveBehavior == content::NpcBehavior::FRIENDLY_ROAM) &&
                       sim.currentTick - npc.lastMoveTick >= effectiveMoveSpeedTicks * 3LL &&
                       sim.rng->rollBasisPoints(2000)) {
                const auto dir = spatial::kCardinalDirections[static_cast<size_t>(sim.rng->nextInt(4))];
                const spatial::TileCoord nextTile{npc.tileX + spatial::directionDx(dir), npc.tileY + spatial::directionDy(dir)};
                const auto [fw, fh] = sim.npcFootprint(npc);
                const bool canStep = (fw == 1 && fh == 1)
                    ? canNpcStepTo(sim, map, npc.tileCoord(), nextTile, dir)
                    : sim.canNpcOccupyFootprint(map, npc.tileCoord(), nextTile.x, nextTile.y, fw, fh, dir, npc.instanceId);
                if (nextTile.manhattanDistanceTo(spatial::TileCoord{npc.homeX, npc.homeY}) <= 4 && canStep) {
                    npc.tileX = nextTile.x; npc.tileY = nextTile.y; npc.direction = dir; npc.lastMoveTick = sim.currentTick;
                    npcList[idx] = npc;
                    out.push_back(ev::NpcUpdated{npc});
                }
            }
        }
    }
}

} // namespace

bool slotIsSupplied(const WorldSimulation& sim, const map::MapDefinition& map, const entity::MapNpcInstance& npc) {
    const auto& scaling = sim.game.definition().populationScaling;
    if (!scaling.has_value() || !scaling->scaleMonsters || npc.spawnSlotIndex < 0) return true;
    if (std::find(scaling->exemptNpcIds.begin(), scaling->exemptNpcIds.end(), npc.npcId) != scaling->exemptNpcIds.end()) return true;
    const int percent = sim.populationPercent(map.id);
    if (percent >= 100) return true;
    std::vector<int> slots;
    slots.reserve(map.npcSpawns.size());
    for (const auto& s : map.npcSpawns) slots.push_back(s.slotIndex);
    std::sort(slots.begin(), slots.end());
    int ordinal = -1;
    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i] == npc.spawnSlotIndex) { ordinal = static_cast<int>(i); break; }
    }
    if (ordinal < 0) return true;
    const int supplied = (static_cast<int>(slots.size()) * percent + 99) / 100;
    return ordinal < supplied;
}

void tickNpcs(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    const size_t firstEvent = out.size();
    tickNpcsInner(sim, out);
    sim.restoreBorderGhosts();
    sim.fixBorderGhostEvents(out, firstEvent);
    sim.borderGhosts.clear();
}

} // namespace morgana::domain::sim
