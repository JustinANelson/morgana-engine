#include "morgana/domain/sim/CombatOps.hpp"

#include "morgana/domain/item/ItemRolls.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace morgana::domain::sim {

void applyDamageToNpc(
    WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::MapNpcInstance& npc,
    int rawDamage,
    bool isCrit,
    std::vector<WorldSimulationEvent>& out
) {
    auto dit = sim.npcs.find(npc.npcId);
    if (dit == sim.npcs.end() || !sim.isHostileNpc(npc)) return;
    const auto& npcDef = dit->second;
    const int baseDamage = withClassDamage(sim, attacker, rawDamage);
    const int damage = sim.game.definition().combat.levelGapDamageScaling
        ? LevelOffsetRules::scalePlayerDamageToNpc(
              baseDamage, attacker.level,
              (sim.rolledVariant(npc).has_value() ? sim.rolledVariant(npc)->effectiveLevel(npcDef.level) : npcDef.level) + sim.npcLevelShift(npc)
          )
        : baseDamage;
    auto mit = sim.mapNpcs.find(npc.mapId);
    if (mit == sim.mapNpcs.end()) return;
    auto& list = mit->second;
    int idx = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].instanceId == npc.instanceId) { idx = static_cast<int>(i); break; }
    }
    if (idx < 0) return;
    if (sim.hitOnNpcTakenOver(attacker, npc, npcDef, damage, out)) return;

    const auto& lifeId = sim.game.lifeVitalId();
    if (damage > 0) {
        const int leechPct = attacker.equipment.totalLifeLeechPercent(sim.items, sim.game.definition().gearRules()) +
                             game::BuildBonuses::lifeLeechPercentBonus(attacker, sim.game.definition());
        if (leechPct > 0) {
            auto ait = sim.players.find(attacker.id);
            const auto& liveAttacker = ait != sim.players.end() ? ait->second : attacker;
            auto vit = liveAttacker.vitals.find(lifeId);
            if (vit != liveAttacker.vitals.end() && vit->second.cur > 0 && vit->second.cur < vit->second.max) {
                const int heal = std::max(1, damage * leechPct / 100);
                auto healed = liveAttacker;
                healed.vitals[lifeId] = vit->second.heal(heal);
                sim.players[healed.id] = healed;
                out.push_back(ev::CharacterUpdated{healed});
                out.push_back(ev::FloatingTextEmitted{
                    healed.position.mapId, healed.position.tileX, healed.position.tileY,
                    "+" + std::to_string(heal), "HEAL", "#22C55E"
                });
            }
        }
    }

    auto vit = npc.vitals.find(lifeId);
    const int curLife = vit != npc.vitals.end() ? vit->second.cur : 0;
    const int maxLife = vit != npc.vitals.end() ? vit->second.max : 0;
    const int newLife = std::max(0, curLife - damage);
    auto damaged = npc;
    damaged.vitals[lifeId] = stats::VitalState{newLife, maxLife};
    entity::MapNpcInstance updatedNpc;
    if (auto hit = sim.monsterHit(damaged, attacker, damage); hit.has_value()) {
        updatedNpc = *hit;
    } else {
        updatedNpc = damaged;
        updatedNpc.targetEntityId = attacker.id;
    }

    out.push_back(ev::FloatingTextEmitted{
        npc.mapId, npc.tileX, npc.tileY,
        isCrit ? ("-" + std::to_string(damage) + "!") : ("-" + std::to_string(damage)),
        isCrit ? "CRIT_DAMAGE" : "DAMAGE",
        isCrit ? "#F97316" : "#EF4444"
    });

    if (!updatedNpc.isAlive(lifeId)) {
        updatedNpc = handleNpcKilled(sim, updatedNpc, npcDef, &attacker, out);
    }
    list[static_cast<size_t>(idx)] = updatedNpc;
    out.push_back(ev::NpcUpdated{updatedNpc});
}

void dropHealthOrbs(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    bool special,
    std::vector<WorldSimulationEvent>& out
) {
    const auto t = sim.game.definition().gameplayTuning();
    if (t.healthOrbChancePercent <= 0 || t.healthOrbHealPercent <= 0) return;
    const int count = special ? 3 : (sim.rng->nextInt(100) < t.healthOrbChancePercent ? 1 : 0);
    if (count == 0) return;
    auto mit = sim.maps.find(npc.mapId);
    const int ts = mit != sim.maps.end() ? mit->second.tileSize : 32;
    auto& list = sim.healthOrbs[npc.mapId];
    for (int i = 0; i < count; ++i) {
        entity::HealthOrb orb;
        orb.id = sim.nextId("orb");
        orb.x = npc.bodyX(ts) + ts / 2.0f + static_cast<float>(sim.rng->nextInt(41) - 20);
        orb.y = npc.bodyY(ts) + ts / 2.0f + static_cast<float>(sim.rng->nextInt(41) - 20);
        orb.expiresAt = sim.currentTick + t.healthOrbLifeTicks;
        orb.healPercent = t.healthOrbHealPercent;
        list.push_back(std::move(orb));
    }
    out.push_back(ev::OrbsChanged{npc.mapId, list});
}

void tickHealthOrbs(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    const auto& lifeId = sim.game.lifeVitalId();
    for (auto& [mapId, list] : sim.healthOrbs) {
        if (list.empty()) continue;
        bool changed = false;
        auto mit = sim.maps.find(mapId);
        const int ts = mit != sim.maps.end() ? mit->second.tileSize : 32;
        auto shifted = [&](const entity::CharacterState& p) -> std::pair<float, float> {
            auto s = sim.pixelShiftToMap(p, mapId);
            const float sx = s.has_value() ? s->first : 0.0f;
            const float sy = s.has_value() ? s->second : 0.0f;
            return {p.position.pixelX + sx + ts / 2.0f, p.position.pixelY + sy + ts / 2.0f};
        };

        for (size_t i = 0; i < list.size();) {
            auto& orb = list[i];
            if (sim.currentTick >= orb.expiresAt) {
                list.erase(list.begin() + static_cast<ptrdiff_t>(i));
                changed = true;
                continue;
            }
            const entity::CharacterState* hurt = nullptr;
            double bestDist = 1e30;
            for (const auto& [_, p] : sim.players) {
                if (!sim.isOnOrNearMap(p, mapId) || !p.isAlive(lifeId)) continue;
                auto vit = p.vitals.find(lifeId);
                if (vit == p.vitals.end() || vit->second.cur >= vit->second.max) continue;
                const auto [px, py] = shifted(p);
                const double d = std::hypot(static_cast<double>(px - orb.x), static_cast<double>(py - orb.y));
                if (!hurt || d < bestDist) {
                    bestDist = d;
                    hurt = &p;
                }
            }
            if (!hurt) { ++i; continue; }
            const auto [px, py] = shifted(*hurt);
            const float dx = px - orb.x;
            const float dy = py - orb.y;
            const float dist = static_cast<float>(std::hypot(static_cast<double>(dx), static_cast<double>(dy)));
            if (dist <= 24.0f) {
                auto vit = hurt->vitals.find(lifeId);
                if (vit != hurt->vitals.end()) {
                    const int amount = std::max(1, vit->second.max * orb.healPercent / 100);
                    auto healed = *hurt;
                    healed.vitals[lifeId] = vit->second.heal(amount);
                    sim.players[healed.id] = healed;
                    out.push_back(ev::FloatingTextEmitted{
                        mapId, hurt->position.tileX, hurt->position.tileY,
                        "+" + std::to_string(amount), "HEAL", "#22C55E"
                    });
                    out.push_back(ev::CharacterUpdated{healed});
                }
                list.erase(list.begin() + static_cast<ptrdiff_t>(i));
                changed = true;
                continue;
            }
            if (dist <= 110.0f) {
                orb.x += dx / dist * 6.0f;
                orb.y += dy / dist * 6.0f;
                changed = true;
            }
            ++i;
        }
        if (changed) out.push_back(ev::OrbsChanged{mapId, list});
    }
}

entity::MapNpcInstance handleNpcKilled(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& npcDef,
    const entity::CharacterState* killedBy,
    std::vector<WorldSimulationEvent>& out
) {
    auto mit = sim.maps.find(npc.mapId);
    const map::MapDefinition* map = mit != sim.maps.end() ? &mit->second : nullptr;
    const int64_t lockout = sim.monsterKillLockout(npcDef);
    const int64_t worldNow = sim.effectiveWorldTick();

    std::vector<std::string> unsavedIds;
    std::vector<std::string> fighterIds;
    if (lockout > 0) {
        for (const auto& [pid, p] : sim.players) {
            if (!sim.isOnOrNearMap(p, npc.mapId)) continue;
            fighterIds.push_back(pid);
            auto lit = p.encounterLockouts.find(npcDef.id);
            if (lit == p.encounterLockouts.end() || lit->second <= worldNow) {
                unsavedIds.push_back(pid);
            }
        }
    }
    const entity::CharacterState* killer = killedBy;
    if (lockout > 0) {
        bool kbUnsaved = killedBy && std::find(unsavedIds.begin(), unsavedIds.end(), killedBy->id) != unsavedIds.end();
        if (!kbUnsaved) {
            killer = !unsavedIds.empty() ? &sim.players.at(unsavedIds.front()) : nullptr;
        }
    }

    int slotRespawn = sim.game.definition().combat.defaultNpcRespawnTicks;
    if (map) {
        for (const auto& s : map->npcSpawns) {
            if (s.slotIndex == npc.spawnSlotIndex) { slotRespawn = s.respawnTicks; break; }
        }
    }
    const auto& lifeId = sim.game.lifeVitalId();
    auto deadNpc = npc;
    auto vit = deadNpc.vitals.find(lifeId);
    deadNpc.vitals[lifeId] = stats::VitalState{0, vit != deadNpc.vitals.end() ? vit->second.max : 0};
    deadNpc.targetEntityId.reset();
    deadNpc.threat.clear();
    deadNpc.statusEffects.clear();
    deadNpc.respawnAtTick = (slotRespawn <= 0 || npc.spawnSlotIndex < 0 || npcDef.guildWarRole == "GATE")
        ? 0
        : sim.currentTick + std::max(1, slotRespawn);

    const auto variant = sim.npcVariant(npc);
    const auto rolled = sim.rolledVariant(npc);
    const int effectiveNpcLevel = (rolled.has_value() ? rolled->effectiveLevel(npcDef.level) : npcDef.level) + sim.npcLevelShift(npc);
    dropHealthOrbs(sim, npc, rolled.has_value(), out);

    auto& groundList = sim.mapGroundItems[npc.mapId];
    bool droppedAny = false;
    std::set<std::string> playedDropSounds;
    std::set<int> broadcastDropIds;
    const int dropPasses = (lockout > 0 && !killer) ? 0 : (1 + std::max(0, variant.has_value() ? variant->bonusDropRolls : 0));
    const int magicFind = killer ? killer->equipment.totalMagicFindPercent(sim.items, sim.game.definition().gearRules()) : 0;
    const int dropRateMult = std::max(1, (variant.has_value() ? variant->dropRatePercent : 100) * (100 + magicFind) / 100);

    for (int pass = 0; pass < dropPasses; ++pass) {
        for (const auto& drop : npcDef.drops) {
            const bool hit = drop.chancePerMillion > 0
                ? sim.rng->rollPerMillion(static_cast<int64_t>(drop.chancePerMillion) * dropRateMult / 100)
                : sim.rng->rollBasisPoints(static_cast<int>(std::clamp<int64_t>(static_cast<int64_t>(drop.chanceBasisPoints) * dropRateMult / 100, 0, 10'000)));
            if (!hit) continue;
            const int qty = sim.rng->nextIntInclusive(drop.minAmount, drop.maxAmount);
            if (qty <= 0) continue;

            auto lay = [&](item::ItemStack stack) {
                entity::MapGroundItem g;
                g.instanceId = sim.nextId("item");
                g.mapId = npc.mapId;
                g.tileX = npc.tileX;
                g.tileY = npc.tileY;
                g.stack = std::move(stack);
                if (killer) g.ownerCharacterId = killer->id;
                g.ownerProtectedUntilTick = sim.currentTick + sim.game.definition().combat.lootOwnerProtectionTicks;
                g.despawnAtTick = sim.currentTick + sim.game.definition().combat.groundItemDespawnTicks;
                groundList.push_back(std::move(g));
            };

            auto iit = sim.items.find(drop.itemId);
            const item::ItemDefinition* dropDef = iit != sim.items.end() ? &iit->second : nullptr;
            const auto& loot = sim.game.definition().loot;
            if (dropDef && loot.has_value() && item::ItemRoller::canRoll(*dropDef)) {
                const int maxSockets = (sim.game.definition().gearUpgrade.has_value() && sim.game.definition().gearUpgrade->enabled)
                    ? sim.game.definition().gearUpgrade->maxSockets : 0;
                for (int q = 0; q < qty; ++q) {
                    const auto r = item::ItemRoller::roll(*dropDef, effectiveNpcLevel, &(*loot), *sim.rng);
                    const auto rs = item::ItemRoller::rollDropSockets(r.has_value() ? &(*r) : nullptr, &(*loot), maxSockets, *sim.rng);
                    auto sockets = dropDef->freshSockets();
                    if (sockets.empty()) sockets = rs;
                    item::ItemStack st;
                    st.itemId = drop.itemId;
                    st.amount = 1;
                    st.rolls = r;
                    st.sockets = std::move(sockets);
                    lay(std::move(st));
                }
            } else {
                item::ItemStack st;
                st.itemId = drop.itemId;
                st.amount = qty;
                if (qty == 1 && dropDef) st.sockets = dropDef->freshSockets();
                lay(std::move(st));
            }
            if (dropDef) {
                if (!dropDef->dropSoundId.empty() && playedDropSounds.insert(dropDef->dropSoundId).second) {
                    out.push_back(ev::SoundPlayed{killer ? killer->id : std::string{}, npc.mapId, dropDef->dropSoundId});
                }
                if (dropDef->broadcastOnDrop && broadcastDropIds.insert(dropDef->id).second) {
                    const std::string finder = killer ? killer->name : std::string("An adventurer");
                    const std::string mapLabel = map ? map->name : ("Map #" + std::to_string(npc.mapId));
                    out.push_back(ev::ChatEmitted{
                        "BROADCAST", 0, "SYSTEM", "SYSTEM", std::nullopt,
                        finder + " found a " + dropDef->name + " in " + mapLabel + " (" + std::to_string(npc.tileX) + ", " + std::to_string(npc.tileY) + ")!",
                        false, "#FBBF24", std::nullopt
                    });
                }
            }
            droppedAny = true;
        }
    }
    if (droppedAny) out.push_back(ev::GroundItemsChanged{npc.mapId, groundList});

    std::optional<std::string> killerId;
    if (killer) {
        killerId = killer->id;
        const int64_t xpReward = std::max<int64_t>(1, npcDef.xpReward * (variant.has_value() ? variant->xpPercent : 100) / 100);
        awardPartyOrSoloExperience(sim, *killer, xpReward, out, effectiveNpcLevel);
        sim.notifyKillReward(*killer, xpReward, out);
        chargeXpGauge(sim, killer->id);
        if (sim.delegates.advanceQuestProgress) {
            sim.delegates.advanceQuestProgress(sim, killer->id, event::QuestObjectiveType::KILL_NPC, npcDef.id, 1, out);
        }
        if (sim.game.definition().bestiary.has_value() && sim.game.definition().bestiary->enabled) {
            if (auto kit = sim.players.find(killer->id); kit != sim.players.end()) {
                kit->second.bestiary[npcDef.id] += 1;
                out.push_back(ev::CharacterUpdated{kit->second});
            }
        }
    }

    if (lockout > 0) {
        std::set<std::string> unsavedSet(unsavedIds.begin(), unsavedIds.end());
        for (const auto& pid : unsavedIds) {
            auto pit = sim.players.find(pid);
            if (pit == sim.players.end()) continue;
            pit->second.encounterLockouts[npcDef.id] = worldNow + lockout;
            out.push_back(ev::CharacterUpdated{pit->second});
            out.push_back(sim.tellPlayer(pit->second, "You are now saved to " + npcDef.name + " and cannot be rewarded by it again until the lockout ends.", "INFO"));
        }
        for (const auto& pid : fighterIds) {
            if (unsavedSet.count(pid)) continue;
            auto pit = sim.players.find(pid);
            if (pit != sim.players.end()) {
                out.push_back(sim.tellPlayer(pit->second, "You are saved to " + npcDef.name + ": no rewards this time.", "WARNING"));
            }
        }
    }
    out.push_back(ev::NpcKilled{npc.instanceId, npc.npcId, npc.mapId, killerId});
    if (killerId.has_value() && sim.delegates.fireCommonEvents) {
        const std::string idStr = std::to_string(npcDef.id);
        sim.delegates.fireCommonEvents(sim, *killerId, event::CommonEventTrigger::ON_KILL_NPC, out,
            [&](std::string_view f) { return f == idStr; });
    }
    return deadNpc;
}

void awardPartyOrSoloExperience(
    WorldSimulation& sim,
    const entity::CharacterState& earner,
    int64_t baseXp,
    std::vector<WorldSimulationEvent>& out,
    std::optional<int> npcLevel
) {
    if (baseXp <= 0) return;
    const bool scaleByLevel = sim.game.definition().combat.levelOffsetXpScaling && npcLevel.has_value();
    const entity::PartyState* party = nullptr;
    if (sim.modules.isEnabled(OptionalModule::PARTIES) && earner.partyId.has_value()) {
        auto pit = sim.parties.find(*earner.partyId);
        if (pit != sim.parties.end()) party = &pit->second;
    }
    std::vector<entity::CharacterState> sameMap;
    if (party) {
        const auto& lifeId = sim.game.lifeVitalId();
        for (const auto& mid : party->memberCharacterIds) {
            auto cit = sim.players.find(mid);
            if (cit != sim.players.end() && cit->second.isAlive(lifeId) && sim.isOnOrNearMap(cit->second, earner.position.mapId)) {
                sameMap.push_back(cit->second);
            }
        }
    }
    if (party && party->shareXp && sameMap.size() > 1) {
        const int64_t bonusTotal = baseXp * (100 + sim.game.definition().combat.partyXpBonusPercent) / 100;
        const int64_t splitXp = std::max<int64_t>(1, bonusTotal / static_cast<int64_t>(sameMap.size()));
        for (const auto& member : sameMap) {
            const int64_t xp = scaleByLevel ? LevelOffsetRules::scaleXp(splitXp, member.level, *npcLevel) : splitXp;
            grantXpToCharacter(sim, member.id, withRestedXp(sim, member.id, withGemXpBonus(sim, member, xp), out), out);
        }
    } else {
        const int64_t xp = scaleByLevel ? LevelOffsetRules::scaleXp(baseXp, earner.level, *npcLevel) : baseXp;
        grantXpToCharacter(sim, earner.id, withRestedXp(sim, earner.id, withGemXpBonus(sim, earner, xp), out), out);
    }
}

int64_t withGemXpBonus(const WorldSimulation& sim, const entity::CharacterState& player, int64_t xp) {
    auto pit = sim.players.find(player.id);
    const auto& live = pit != sim.players.end() ? pit->second : player;
    const auto* perks = sim.guildLevelPerks(live);
    const int pct = live.equipment.totalGemXpPercent(sim.items, sim.game.definition().gearRules()) + (perks ? perks->xpPercent : 0);
    return pct <= 0 ? xp : (xp * (100 + pct) / 100);
}

int64_t withRestedXp(WorldSimulation& sim, std::string_view characterId, int64_t xp, std::vector<WorldSimulationEvent>& out) {
    const auto& cfg = sim.game.definition().rested;
    if (!cfg.has_value() || !cfg->enabled) return xp;
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end() || pit->second.level >= sim.game.definition().progression.maxLevel) return xp;
    auto& player = pit->second;
    int64_t bonus = 0;
    if (cfg->catchUpBelowLevel > 0 && cfg->catchUpPercent > 0 && player.level < cfg->catchUpBelowLevel) {
        bonus += xp * cfg->catchUpPercent / 100;
    }
    if (player.restedXp > 0 && cfg->bonusPercent > 0) {
        const int64_t rested = std::min(player.restedXp, xp * cfg->bonusPercent / 100);
        bonus += rested;
        player.restedXp -= rested;
        if (player.restedXp == 0) {
            out.push_back(sim.tellPlayer(player, "You are no longer rested.", "INFO"));
        }
    }
    return xp + bonus;
}

entity::CharacterState withRestedPoolFromAbsence(const WorldSimulation& sim, const entity::CharacterState& character) {
    const auto& cfg = sim.game.definition().rested;
    if (!cfg.has_value() || !cfg->enabled) return character;
    const int64_t now = sim.effectiveWorldTick();
    auto out = character;
    if (character.lastSeenWorldTick <= 0 || now <= character.lastSeenWorldTick) {
        out.lastSeenWorldTick = now;
        return out;
    }
    const auto needed = sim.game.xpToNext(character);
    if (!needed.has_value()) {
        out.lastSeenWorldTick = now;
        return out;
    }
    const int64_t cap = *needed * cfg->poolCapPercent / 100;
    const int64_t earned = *needed * cfg->poolPercentPerOfflineHour * (now - character.lastSeenWorldTick) / (100LL * kTicksPerHour);
    out.restedXp = std::min(cap, character.restedXp + earned);
    out.lastSeenWorldTick = now;
    return out;
}

void grantXpToCharacter(
    WorldSimulation& sim,
    std::string_view characterId,
    int64_t amount,
    std::vector<WorldSimulationEvent>& out
) {
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) return;
    const auto current = pit->second;
    auto cit = sim.classes.find(current.classId);
    const int statPointsPerLv = cit != sim.classes.end() ? cit->second.statPointsPerLevel : 3;
    const std::map<std::string, int> autoGrowth = cit != sim.classes.end() ? cit->second.autoStatGrowthPerLevel : std::map<std::string, int>{};
    const auto [leveled, levelsGained] = current.gainExperience(sim.game.toCore(), amount, statPointsPerLv, sim.items, autoGrowth);
    pit->second = leveled;

    out.push_back(ev::FloatingTextEmitted{
        leveled.position.mapId, leveled.position.tileX, leveled.position.tileY,
        "+" + std::to_string(amount) + " XP", "XP_GAIN", "#38BDF8", leveled.id
    });

    if (levelsGained > 0) {
        std::string attrParts;
        for (const auto& ad : sim.game.definition().attributes) {
            auto bit = current.attributes.find(ad.id);
            auto ait = leveled.attributes.find(ad.id);
            const int before = bit != current.attributes.end() ? bit->second : ad.base;
            const int after = ait != leveled.attributes.end() ? ait->second : ad.base;
            if (after > before) {
                if (!attrParts.empty()) attrParts += ", ";
                attrParts += "+" + std::to_string(after - before) + " " + ad.shortName;
            }
        }
        std::string vitalParts;
        for (const auto& vd : sim.game.definition().vitals) {
            auto bit = current.vitals.find(vd.id);
            auto ait = leveled.vitals.find(vd.id);
            const int before = bit != current.vitals.end() ? bit->second.max : 0;
            const int after = ait != leveled.vitals.end() ? ait->second.max : 0;
            if (after > before) {
                if (!vitalParts.empty()) vitalParts += ", ";
                vitalParts += "+" + std::to_string(after - before) + " " + vd.shortName;
            }
        }
        std::string statSummary = attrParts;
        if (!vitalParts.empty()) {
            if (!statSummary.empty()) statSummary += " | ";
            statSummary += vitalParts;
        }
        const std::string levelMsg = statSummary.empty()
            ? ("Level up! You are now level " + std::to_string(leveled.level) + ".")
            : ("Level up! You are now level " + std::to_string(leveled.level) + ". (" + statSummary + ")");
        out.push_back(ev::ChatEmitted{
            "SYSTEM", leveled.position.mapId, "system", "System",
            leveled.id, levelMsg, false, "#E2E8F0", "LEVEL"
        });
        out.push_back(ev::FloatingTextEmitted{
            leveled.position.mapId, leveled.position.tileX, leveled.position.tileY,
            "LEVEL UP! (" + std::to_string(leveled.level) + ")", "LEVEL_UP", "#FACC15"
        });
        if (!statSummary.empty()) {
            out.push_back(ev::FloatingTextEmitted{
                leveled.position.mapId, leveled.position.tileX, leveled.position.tileY + 1,
                statSummary, "LEVEL_UP_STATS", "#86EFAC", leveled.id
            });
        }

        std::set<int> unlockedIds;
        for (const auto& [_, ws] : sim.weaponSets) {
            if (ws.slot != content::WeaponSetSlot::MAIN) continue;
            if (!ws.classIds.empty() && std::find(ws.classIds.begin(), ws.classIds.end(), leveled.classId) == ws.classIds.end()) continue;
            if (ws.levelReq > leveled.level) continue;
            for (int sid : ws.skillIds) unlockedIds.insert(sid);
        }
        for (int skillId : unlockedIds) {
            auto sit = sim.actionSkills.find(skillId);
            if (sit == sim.actionSkills.end()) continue;
            if (sit->second.levelReq >= current.level + 1 && sit->second.levelReq <= leveled.level) {
                out.push_back(ev::ChatEmitted{
                    "SYSTEM", leveled.position.mapId, "system", "System",
                    leveled.id, "You learned " + sit->second.name + "!", false, "#E2E8F0", "LEVEL"
                });
                out.push_back(ev::FloatingTextEmitted{
                    leveled.position.mapId, leveled.position.tileX, leveled.position.tileY,
                    "LEARNED: " + sit->second.name + "!", "LEVEL_UP", "#34D399", leveled.id
                });
            }
        }
    }
    out.push_back(ev::CharacterUpdated{leveled});
    if (levelsGained > 0 && sim.delegates.fireCommonEvents) {
        sim.delegates.fireCommonEvents(sim, leveled.id, event::CommonEventTrigger::ON_LEVEL_UP, out, [](std::string_view) { return false; });
    }
}

} // namespace morgana::domain::sim
