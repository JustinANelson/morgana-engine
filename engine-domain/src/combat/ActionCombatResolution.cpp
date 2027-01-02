#include "morgana/domain/combat/ActionCombatModule.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdlib>
namespace morgana::domain::combat {
namespace {
constexpr double kPi = 3.14159265358979323846;
template <typename E>
std::string enumEntryName(E value) {
    for (const auto& e : schema::EnumTraits<E>::entries()) if (e.value == value) return e.name;
    return {};
}
bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

bool occupiedOnMap(const sim::WorldSimulation& sim, int mapId, std::string_view ignoreNpcId, int tx, int ty) {
    if (auto nit = sim.mapNpcs.find(mapId); nit != sim.mapNpcs.end()) {
        for (const auto& n : nit->second) {
            if (n.isAlive() && n.instanceId != ignoreNpcId && n.tileX == tx && n.tileY == ty) return true;
        }
    }
    for (const auto& [_, p] : sim.players) {
        if (p.position.mapId == mapId && p.position.tileX == tx && p.position.tileY == ty) return true;
    }
    return false;
}

spatial::WorldPosition shiftPosition(const spatial::WorldPosition& pos, int dxTiles, int dyTiles, int tileSize) {
    auto out = pos;
    out.tileX += dxTiles;
    out.tileY += dyTiles;
    out.pixelX += static_cast<float>(dxTiles * tileSize);
    out.pixelY += static_cast<float>(dyTiles * tileSize);
    return out;
}

} // namespace

ActionState ActionCombatModule::hitPlayersInArea(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const ActionState& state,
    const content::SkillHitbox& hb,
    const content::SkillHitbox& shape,
    double ox, double oy,
    int tileSize,
    std::vector<sim::WorldSimulationEvent>& out
) {
    ActionState st = state;
    const auto& life = sim.game.lifeVitalId();
    const int radius = sim.game.definition().gameplayTuning().actionTargetRadiusPixels;
    std::vector<std::string> ids;
    for (const auto& [k, _] : sim.players) ids.push_back(k);
    for (const auto& tid : ids) {
        auto ait = sim.players.find(player.id);
        auto tit = sim.players.find(tid);
        if (tit == sim.players.end()) continue;
        const auto attacker = ait != sim.players.end() ? ait->second : player;
        const auto target = tit->second;
        if (target.id == attacker.id || target.position.mapId != attacker.position.mapId || !target.isAlive(life) || target.isGhost) continue;
        const std::string key = std::to_string(hb.hitGroup) + ":" + target.id;
        const int count = st.groupCounts[hb.hitGroup];
        if (st.hits.count(key) || (hb.maxTargets > 0 && count >= hb.maxTargets) || !sim.canAttackPlayer(attacker, target)) continue;
        const double tx = target.position.pixelX + tileSize / 2.0;
        const double ty = target.position.pixelY + tileSize / 2.0;
        if (!ActionCombatRules::inShape(shape, ox, oy, st.fx, st.fy, tx, ty, radius)) continue;
        st.hits.insert(key);
        st.groupCounts[hb.hitGroup] = count + 1;
        st.hit = true;
        const auto [damage, crit] = damageOf(sim, attacker, target.effectiveAttributes(sim.game.toCore(), sim.items), hb.hit, st.skillId);
        const int dealt = sim::actionDefence(sim, target, attacker.position.tileX, attacker.position.tileY, sim::projectileDamageOn(sim, target, damage), out, false);
        if (damage > 0 && dealt > 0) {
            auto liveT = sim.players.find(target.id);
            if (liveT != sim.players.end()) sim::applyPvpDamage(sim, attacker, liveT->second, dealt, crit, out);
        }
    }
    return st;
}

ActionState ActionCombatModule::evalHitboxes(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const ActionState& state,
    const content::ActionSkillDefinition& skill,
    int u,
    std::vector<sim::WorldSimulationEvent>& out
) {
    ActionState st = state;
    auto mit = sim.maps.find(player.position.mapId);
    if (mit == sim.maps.end()) return st;
    const auto& map = mit->second;
    const int ts = map.tileSize;
    const double cx = player.position.pixelX + ts / 2.0;
    const double cy = player.position.pixelY + ts / 2.0;
    int bestStop = 0;

    for (size_t index = 0; index < skill.hitboxes.size(); ++index) {
        const auto& hb = skill.hitboxes[index];
        if (u < hb.fromTick || u > hb.toTick) continue;
        if (hb.projectile.has_value()) {
            const std::string key = "p" + std::to_string(index);
            if (!st.hits.count(key) && u == hb.fromTick) {
                spawnProjectile(sim, player, st, hb, out);
                st.hits.insert(key);
            }
            continue;
        }
        const int targetRadius = sim.game.definition().gameplayTuning().actionTargetRadiusPixels;
        const bool ground = hb.groundTarget;
        double ox = cx, oy = cy;
        content::SkillHitbox shape = hb;
        if (ground) {
            double gx = st.aimSet ? (st.aimX - cx) : (st.fx * hb.maxRangePixels * 0.6);
            double gy = st.aimSet ? (st.aimY - cy) : (st.fy * hb.maxRangePixels * 0.6);
            const double dist = std::sqrt(gx * gx + gy * gy);
            if (hb.maxRangePixels > 0 && dist > hb.maxRangePixels && dist > 1e-6) {
                gx = gx / dist * hb.maxRangePixels;
                gy = gy / dist * hb.maxRangePixels;
            }
            ox = cx + gx;
            oy = cy + gy;
            shape.forwardPixels = 0;
            shape.sidePixels = 0;
        }
        const int originTileX = ground ? static_cast<int>(ox / ts) : player.position.tileX;
        const int originTileY = ground ? static_cast<int>(oy / ts) : player.position.tileY;
        const int reach = ActionCombatRules::reachTiles(shape, ts, targetRadius);

        for (const auto& reachNpc : sim.hostileNpcsInReach(player.position.mapId, originTileX, originTileY, reach)) {
            const auto& npc = reachNpc.npc;
            const std::string key = std::to_string(hb.hitGroup) + ":" + npc.instanceId;
            const int count = st.groupCounts[hb.hitGroup];
            if (st.hits.count(key) || (hb.maxTargets > 0 && count >= hb.maxTargets)) continue;
            const auto [ncx, ncy] = sim.npcBodyCenterPixels(npc, ts);
            const int npcRadius = targetRadius + static_cast<int>(sim.npcHitRadiusBonus(npc, ts));
            if (!ActionCombatRules::inShape(shape, ox, oy, st.fx, st.fy,
                    ncx + static_cast<double>(reachNpc.shiftTilesX * ts),
                    ncy + static_cast<double>(reachNpc.shiftTilesY * ts), npcRadius)) {
                continue;
            }
            st.hits.insert(key);
            st.groupCounts[hb.hitGroup] = count + 1;
            st.hit = true;
            auto ait = sim.players.find(player.id);
            const auto attacker = ait != sim.players.end() ? ait->second : player;
            auto geometry = attacker;
            if (reachNpc.shiftTilesX != 0 || reachNpc.shiftTilesY != 0) {
                geometry.position = shiftPosition(attacker.position, -reachNpc.shiftTilesX, -reachNpc.shiftTilesY, ts);
            }
            const auto result = hitNpc(sim, attacker, npc, hb.hit, st, out, geometry);
            if (result.crit) st = armOnCrit(sim, player, st, out);
            if (result.crit && hb.hit.critElectrifies && !st.electrified) {
                st.electrified = true;
                out.push_back(sim::ev::SkillEffect{
                    player.position.mapId, player.position.tileX, player.position.tileY, "electrify",
                    static_cast<float>(ox), static_cast<float>(oy), static_cast<float>(ox), static_cast<float>(oy),
                    static_cast<float>(hb.radiusPixels), 0, 12, ""
                });
            }
            bestStop = std::max(bestStop, hb.hit.hitStopTicks);
        }

        if (sim.game.definition().combat.areaSkillsHitPlayers && map::mapMoralInfo(map.moral).pvpEnabled) {
            const auto struck = hitPlayersInArea(sim, player, st, hb, shape, ox, oy, ts, out);
            if (!(struck == st)) { st = struck; bestStop = std::max(bestStop, hb.hit.hitStopTicks); }
        }

        if (sim.game.definition().worldObjects.has_value() && sim.delegates.worldObjectStrike) {
            const auto& woDef = *sim.game.definition().worldObjects;
            for (const auto& obj : sim.worldObjectsOn(player.position.mapId)) {
                const auto* kind = woDef.kind(obj.kind);
                if (!kind || !kind->attackable) continue;
                const auto tiles = kind->footprintTiles(obj.tileX, obj.tileY);
                bool inReach = false;
                for (const auto& t : tiles) {
                    if (std::abs(t.x - originTileX) <= reach && std::abs(t.y - originTileY) <= reach) { inReach = true; break; }
                }
                if (!inReach) continue;
                const std::string key = std::to_string(hb.hitGroup) + ":" + obj.id;
                const int count = st.groupCounts[hb.hitGroup];
                if (st.hits.count(key) || (hb.maxTargets > 0 && count >= hb.maxTargets)) continue;
                bool hitTile = false;
                for (const auto& t : tiles) {
                    if (ActionCombatRules::inShape(shape, ox, oy, st.fx, st.fy, t.x * ts + ts / 2.0, t.y * ts + ts / 2.0, targetRadius)) {
                        hitTile = true; break;
                    }
                }
                if (!hitTile) continue;
                st.hits.insert(key);
                st.groupCounts[hb.hitGroup] = count + 1;
                st.hit = true;
                auto ait = sim.players.find(player.id);
                const auto attacker = ait != sim.players.end() ? ait->second : player;
                const auto [dmg, _] = damageOf(sim, attacker, nullptr, hb.hit, 0);
                sim.delegates.worldObjectStrike(sim, attacker, obj, dmg, out);
                bestStop = std::max(bestStop, hb.hit.hitStopTicks);
            }
        }
    }
    if (bestStop > 0) st.freeze += bestStop;
    return st;
}

int64_t ActionCombatModule::weaponDamage(const sim::WorldSimulation& sim, const entity::CharacterState& player) const {
    const auto rules = sim.game.definition().gearRules();
    const auto w = player.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
    return static_cast<int64_t>(
        player.equipment.weaponBaseDamage(w.has_value() ? &(*w) : nullptr, sim.items, rules) +
        player.equipment.rolledAttackDamage(sim.items, rules) +
        game::BuildBonuses::attackDamageBonus(player, sim.game.definition())
    );
}

std::map<std::string, int> ActionCombatModule::defenderAttributes(
    const sim::WorldSimulation& sim, const entity::MapNpcInstance* npc
) const {
    const content::NpcDefinition* def = nullptr;
    if (npc) {
        if (auto it = sim.npcs.find(npc->npcId); it != sim.npcs.end()) def = &it->second;
    }
    std::map<std::string, int> attrs;
    for (const auto& a : sim.game.definition().attributes) {
        if (def) {
            auto ait = def->attributes.find(a.id);
            attrs[a.id] = ait != def->attributes.end() ? ait->second : a.base;
        } else {
            attrs[a.id] = a.base;
        }
    }
    return attrs;
}

std::pair<int, bool> ActionCombatModule::damageOf(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const entity::MapNpcInstance* npc,
    const content::SkillHit& hit, int skillId
) const {
    return damageOf(sim, player, defenderAttributes(sim, npc), hit, skillId);
}

std::pair<int, bool> ActionCombatModule::damageOf(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const std::map<std::string, int>& defender,
    const content::SkillHit& hit, int skillId
) const {
    if (hit.damagePercent <= 0) return {0, false};
    const auto attrs = player.effectiveAttributes(sim.game.toCore(), sim.items);
    const auto eqPassives = game::EquipmentPassiveBonuses::resolve(player, sim.game.definition(), sim.items);
    const int critBp = std::clamp(
        static_cast<int>(sim.game.critChanceBp(attrs)) * hit.critScalePercent / 100 +
            player.equipment.totalCritBonusBp(sim.items, sim.game.definition().gearRules()) +
            game::BuildBonuses::critChanceBpBonus(player, sim.game.definition()) +
            eqPassives.critChanceBpBonus + hit.critBonusBp,
        0, 10'000
    );
    const bool crit = sim.rng->rollBasisPoints(critBp);
    return {skillHitDamage(sim, player, defender, hit, skillId, crit), crit};
}

int ActionCombatModule::skillHitDamage(
    const sim::WorldSimulation& sim, const entity::CharacterState& player, const std::map<std::string, int>& defender,
    const content::SkillHit& hit, int skillId, bool crit
) const {
    if (hit.damagePercent <= 0) return 0;
    const auto attrs = player.effectiveAttributes(sim.game.toCore(), sim.items);
    const int64_t weapon = weaponDamage(sim, player);
    int64_t raw = 0;
    switch (hit.damageKind) {
        case content::SkillDamageKind::MELEE: raw = sim.game.meleeDamage(attrs, defender, weapon, 0, crit); break;
        case content::SkillDamageKind::RANGED: raw = sim.game.rangedDamage(attrs, defender, weapon, 0, 0, crit); break;
        case content::SkillDamageKind::SPELL: raw = sim.game.spellOutput(attrs, defender, weapon, true, false); break;
    }
    const auto rules = sim.game.definition().gearRules();
    const auto w = player.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
    std::string wt;
    if (w.has_value()) {
        if (auto iit = sim.items.find(w->itemId); iit != sim.items.end()) wt = iit->second.weaponType;
    }
    const int profMult = sim::weaponProficiencyDamageMultiplierPercent(sim, player, wt);
    const int64_t skillMult = sim::skillMasteryDamageMultiplierPercent(sim, player, skillId);
    return std::max(1, static_cast<int>(raw * hit.damagePercent / 100 * profMult / 100 * skillMult / 100));
}

ActionState ActionCombatModule::armOnCrit(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const ActionState& st,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto wsIt = sim.weaponSets.find(st.setId);
    if (wsIt == sim.weaponSets.end()) return st;
    const auto& set = wsIt->second;
    const int64_t now = sim.currentTick;
    if (!set.empowerOnCrit || set.empowerSkillId == 0 || set.empoweredSkillId == 0 ||
        st.empoweredUntil > now || st.skillId == set.empoweredSkillId) return st;
    const int baseReq = sim.actionSkills.count(set.empowerSkillId) ? sim.actionSkills.at(set.empowerSkillId).levelReq : 1;
    const int upgReq = sim.actionSkills.count(set.empoweredSkillId) ? sim.actionSkills.at(set.empoweredSkillId).levelReq : 1;
    if (player.level < baseReq || player.level < upgReq) return st;
    if (now < st.armReadyAt || st.armRolledFor == st.start) return st;
    ActionState rolled = st;
    rolled.armRolledFor = st.start;
    if (set.empowerChancePercent < 100 && sim.rng->nextInt(100) >= set.empowerChancePercent) return rolled;
    auto mit = sim.maps.find(player.position.mapId);
    const int ts = mit != sim.maps.end() ? mit->second.tileSize : 32;
    const float cx = player.position.pixelX + ts / 2.0f;
    const float cy = player.position.pixelY + ts / 2.0f;
    out.push_back(sim::ev::SkillEffect{player.position.mapId, player.position.tileX, player.position.tileY, "empower_burst", cx, cy, cx, cy, 70.0f, 0, 10, player.id});
    const std::string name = sim.actionSkills.count(set.empoweredSkillId) ? sim.actionSkills.at(set.empoweredSkillId).name : "Upgrade";
    out.push_back(sim::ev::FloatingTextEmitted{player.position.mapId, player.position.tileX, player.position.tileY, name + " ready!", "SPELL", "#FBBF24"});
    out.push_back(sim::ev::MomentumChanged{player.id, 0, set.empowerTicks});
    rolled.empoweredUntil = now + set.empowerTicks;
    return rolled;
}

void ActionCombatModule::projectileCrit(
    sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out
) {
    auto it = sim.actionStates.find(player.id);
    if (it == sim.actionStates.end()) return;
    const auto armed = armOnCrit(sim, player, it->second, out);
    if (!(armed == it->second)) it->second = armed;
}

ActionHitResult ActionCombatModule::hitNpc(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const entity::MapNpcInstance& npc,
    const content::SkillHit& hit, const ActionState& st, std::vector<sim::WorldSimulationEvent>& out,
    const entity::CharacterState& geometry
) {
    const auto [damage, crit] = damageOf(sim, player, &npc, hit, st.skillId);
    const auto result = landHit(sim, player, npc, hit, st, out, geometry, damage, crit);
    if (damage > 0) {
        int ax = npc.tileX, ay = npc.tileY;
        bool killed = true;
        if (auto mit = sim.mapNpcs.find(npc.mapId); mit != sim.mapNpcs.end()) {
            for (const auto& n : mit->second) {
                if (n.instanceId == npc.instanceId) { ax = n.tileX; ay = n.tileY; killed = !n.isAlive(); break; }
            }
        }
        script::ScriptSkillHit sh;
        sh.skillId = st.skillId;
        sh.reaction = enumEntryName(hit.reaction);
        sh.mapId = npc.mapId;
        sh.instanceId = npc.instanceId;
        sh.npcId = npc.npcId;
        sh.tileX = ax;
        sh.tileY = ay;
        sh.damage = damage;
        sh.crit = crit;
        sh.killed = killed;
        sim.afterSkillHit(player.id, sh, out);
    }
    return result;
}

ActionHitResult ActionCombatModule::landHit(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const entity::MapNpcInstance& npc,
    const content::SkillHit& hit, const ActionState& st, std::vector<sim::WorldSimulationEvent>& out,
    const entity::CharacterState& geometry, int damage, bool crit
) {
    const bool electric = hit.electric || (hit.critElectrifies && (crit || st.electrified));
    const ActionHitResult result{crit, electric};
    if (damage > 0) {
        sim::applyDamageToNpc(sim, player, npc, damage, crit, out);
        if (sim.delegates.onActionCombatHitLanded) {
            sim.delegates.onActionCombatHitLanded(sim, player.id, st.skillId, out, &npc);
        }
    }
    if (damage > 0 && hit.chainTargets > 0 && hit.chainRadiusPixels > 0) {
        chainLightning(sim, player, npc, damage * hit.chainDamagePercent / 100, hit, out);
    }
    if (damage > 0 && hit.damageKind == content::SkillDamageKind::MELEE) {
        auto ait = sim.players.find(player.id);
        const auto attacker = ait != sim.players.end() ? ait->second : player;
        if (auto offDmg = sim::rollOffHandStrike(sim, player.id, attacker.effectiveAttributes(sim.game.toCore(), sim.items), defenderAttributes(sim, &npc), 0); offDmg.has_value()) {
            if (auto mit = sim.mapNpcs.find(npc.mapId); mit != sim.mapNpcs.end()) {
                for (const auto& n : mit->second) {
                    if (n.instanceId == npc.instanceId && n.isAlive()) {
                        sim::applyDamageToNpc(sim, sim.players.at(player.id), n, *offDmg, false, out);
                        break;
                    }
                }
            }
        }
    }
    auto mit = sim.mapNpcs.find(npc.mapId);
    if (mit == sim.mapNpcs.end()) return result;
    int idx = -1;
    for (size_t i = 0; i < mit->second.size(); ++i) if (mit->second[i].instanceId == npc.instanceId) { idx = static_cast<int>(i); break; }
    if (idx < 0) return result;
    auto live = mit->second[static_cast<size_t>(idx)];
    if (!live.isAlive()) return result;

    std::vector<stats::ActiveStatusEffect> effects;
    if (electric) {
        effects.push_back(stats::ActiveStatusEffect{"action-shock", stats::StatusEffectType::STUN, player.id, 0, {}, std::max(1, hit.stunTicks), 20, 20});
        auto mIt = sim.maps.find(npc.mapId);
        const int ts = mIt != sim.maps.end() ? mIt->second.tileSize : 32;
        const float sx = live.bodyX(ts) + ts / 2.0f;
        const float sy = live.bodyY(ts) + ts / 2.0f;
        out.push_back(sim::ev::SkillEffect{npc.mapId, live.tileX, live.tileY, "shock", sx, sy, sx, sy, 0.0f, 0, std::max(1, hit.stunTicks), ""});
    }
    if (hit.reaction != content::HitReaction::NONE && hit.reactionTicks > 0) {
        effects.push_back(stats::ActiveStatusEffect{"action-react", stats::StatusEffectType::STUN, player.id, 0, {}, hit.reactionTicks, 20, 20});
    }
    if (hit.statusEffectType.has_value() && hit.statusDurationTicks > 0) {
        const std::string sname = enumEntryName(*hit.statusEffectType);
        effects.push_back(stats::ActiveStatusEffect{"action-status-" + sname, *hit.statusEffectType, player.id, hit.statusMagnitude, {}, hit.statusDurationTicks, 20, 20});
    }
    if (!effects.empty()) {
        live.statusEffects.erase(
            std::remove_if(live.statusEffects.begin(), live.statusEffects.end(), [&](const stats::ActiveStatusEffect& e) {
                for (const auto& ne : effects) if (ne.id == e.id) return true;
                return false;
            }),
            live.statusEffects.end()
        );
        for (auto& ne : effects) live.statusEffects.push_back(std::move(ne));
    }
    auto dit = sim.npcs.find(live.npcId);
    const bool npcCanMove = dit == sim.npcs.end() || dit->second.moveSpeedTicks > 0;
    if (npcCanMove && hit.knockbackPixels > 0) live = knockedBack(sim, live, st, hit.knockbackPixels, hit.knockbackRadial ? &geometry : nullptr);
    if (npcCanMove && hit.pullPixels > 0) live = pulledToward(sim, live, geometry, hit.pullPixels);
    if (!(live == mit->second[static_cast<size_t>(idx)])) {
        mit->second[static_cast<size_t>(idx)] = live;
        out.push_back(sim::ev::NpcUpdated{live});
    }
    return result;
}

void ActionCombatModule::chainLightning(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const entity::MapNpcInstance& from,
    int damage, const content::SkillHit& hit, std::vector<sim::WorldSimulationEvent>& out
) {
    auto mIt = sim.maps.find(from.mapId);
    if (mIt == sim.maps.end()) return;
    const int ts = mIt->second.tileSize;
    const double fx = from.bodyX(ts) + ts / 2.0;
    const double fy = from.bodyY(ts) + ts / 2.0;
    const double reach = hit.chainRadiusPixels;
    std::vector<std::pair<double, entity::MapNpcInstance>> others;
    if (auto nit = sim.mapNpcs.find(from.mapId); nit != sim.mapNpcs.end()) {
        for (const auto& n : nit->second) {
            if (n.instanceId == from.instanceId || !n.isAlive() || !sim.isHostileNpc(n)) continue;
            const double d = std::hypot(n.bodyX(ts) + ts / 2.0 - fx, n.bodyY(ts) + ts / 2.0 - fy);
            if (d <= reach) others.emplace_back(d, n);
        }
    }
    std::sort(others.begin(), others.end(), [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : a.second.instanceId < b.second.instanceId;
    });
    if (static_cast<int>(others.size()) > hit.chainTargets) others.resize(static_cast<size_t>(hit.chainTargets));
    for (const auto& [_, other] : others) {
        auto nit = sim.mapNpcs.find(from.mapId);
        if (nit == sim.mapNpcs.end()) continue;
        bool alive = false;
        entity::MapNpcInstance liveCopy;
        for (const auto& n : nit->second) if (n.instanceId == other.instanceId && n.isAlive()) { liveCopy = n; alive = true; break; }
        if (!alive) continue;
        sim::applyDamageToNpc(sim, sim.players.at(player.id), liveCopy, std::max(1, damage), false, out);
        for (auto& v : nit->second) {
            if (v.instanceId == liveCopy.instanceId && v.isAlive()) {
                v.statusEffects.erase(
                    std::remove_if(v.statusEffects.begin(), v.statusEffects.end(), [](const stats::ActiveStatusEffect& e) { return e.id == "action-shock"; }),
                    v.statusEffects.end()
                );
                v.statusEffects.push_back(stats::ActiveStatusEffect{"action-shock", stats::StatusEffectType::STUN, player.id, 0, {}, std::max(1, hit.stunTicks), 20, 20});
                out.push_back(sim::ev::NpcUpdated{v});
                const float vx = v.bodyX(ts) + ts / 2.0f;
                const float vy = v.bodyY(ts) + ts / 2.0f;
                out.push_back(sim::ev::SkillEffect{from.mapId, v.tileX, v.tileY, "shock", vx, vy, vx, vy, 0.0f, 0, std::max(1, hit.stunTicks), ""});
                break;
            }
        }
        out.push_back(sim::ev::FloatingTextEmitted{from.mapId, liveCopy.tileX, liveCopy.tileY, "Shock!", "SPELL", "#FACC15"});
        out.push_back(sim::ev::SkillEffect{
            from.mapId, from.tileX, from.tileY, "bolt", static_cast<float>(fx), static_cast<float>(fy),
            liveCopy.bodyX(ts) + ts / 2.0f, liveCopy.bodyY(ts) + ts / 2.0f, 0.0f, 0, 6, ""
        });
    }
}

entity::MapNpcInstance ActionCombatModule::pulledToward(
    const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const entity::CharacterState& attacker, int pixels
) const {
    auto mIt = sim.maps.find(npc.mapId);
    if (mIt == sim.maps.end()) return npc;
    const auto& map = mIt->second;
    const int steps = std::max(1, pixels / map.tileSize);
    auto moved = npc;
    for (int i = 0; i < steps; ++i) {
        const int dx = attacker.position.tileX - moved.tileX;
        const int dy = attacker.position.tileY - moved.tileY;
        if (std::abs(dx) <= 1 && std::abs(dy) <= 1) return moved;
        const auto dir = ActionCombatRules::nearestDirection(dx, dy);
        const spatial::TileCoord to{moved.tileX + spatial::directionDx(dir), moved.tileY + spatial::directionDy(dir)};
        if (!occupiedOnMap(sim, npc.mapId, moved.instanceId, to.x, to.y) && map.isInBounds(to) &&
            map.canTraverse(moved.tileCoord(), to, dir, true)) {
            moved.tileX = to.x; moved.tileY = to.y;
        } else return moved;
    }
    return moved;
}

entity::MapNpcInstance ActionCombatModule::knockedBack(
    const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const ActionState& st, int pixels,
    const entity::CharacterState* awayFrom
) const {
    auto mIt = sim.maps.find(npc.mapId);
    if (mIt == sim.maps.end()) return npc;
    const auto& map = mIt->second;
    const int ts = map.tileSize;
    const auto dir = awayFrom
        ? ActionCombatRules::nearestDirection(npc.bodyX(ts) - awayFrom->position.pixelX, npc.bodyY(ts) - awayFrom->position.pixelY)
        : ActionCombatRules::nearestDirection(st.fx, st.fy);
    const int steps = std::max(1, pixels / ts);
    auto moved = npc;
    for (int i = 0; i < steps; ++i) {
        const spatial::TileCoord to{moved.tileX + spatial::directionDx(dir), moved.tileY + spatial::directionDy(dir)};
        if (!occupiedOnMap(sim, npc.mapId, moved.instanceId, to.x, to.y) && map.isInBounds(to) &&
            map.canTraverse(moved.tileCoord(), to, dir, true)) {
            moved.tileX = to.x; moved.tileY = to.y;
        } else return moved;
    }
    return moved;
}

void ActionCombatModule::spawnProjectile(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const ActionState& st,
    const content::SkillHitbox& hb, std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.modules.isEnabled(sim::OptionalModule::PROJECTILES) || !hb.projectile.has_value()) return;
    const auto& p = *hb.projectile;
    const auto dir = ActionCombatRules::nearestDirection(st.fx, st.fy);
    const auto [damage, projCrit] = damageOf(sim, player, nullptr, hb.hit, st.skillId);
    const int tiles = std::max(2, p.rangePixels / 32);
    auto& list = sim.mapProjectiles[player.position.mapId];
    if (p.freeAngle) {
        auto mIt = sim.maps.find(player.position.mapId);
        const int ts = mIt != sim.maps.end() ? mIt->second.tileSize : 32;
        const double speed = std::max(1, p.speedPixelsPerTick);
        const double rad = static_cast<double>(p.angleOffsetDegrees) * (kPi / 180.0);
        const double dirX = st.fx * std::cos(rad) - st.fy * std::sin(rad);
        const double dirY = st.fx * std::sin(rad) + st.fy * std::cos(rad);
        const double startX = player.position.pixelX + ts / 2.0 + dirX * 14.0;
        const double startY = player.position.pixelY + ts / 2.0 + dirY * 14.0;
        entity::MapProjectile free;
        free.projectileId = sim.nextId("aproj");
        free.sourceEntityId = player.id;
        free.isFromPlayer = true;
        free.mapId = player.position.mapId;
        free.currentTileX = static_cast<int>(startX / ts);
        free.currentTileY = static_cast<int>(startY / ts);
        free.direction = dir;
        free.remainingTiles = tiles;
        free.spriteId = std::max(1, p.spriteId);
        free.damage = std::max(1, damage);
        free.ticksPerTile = 1;
        free.nextStepTick = sim.currentTick + 1;
        free.pierce = p.pierce;
        free.free = true;
        free.px = static_cast<float>(startX);
        free.py = static_cast<float>(startY);
        free.vx = static_cast<float>(dirX * speed);
        free.vy = static_cast<float>(dirY * speed);
        free.remainingPixels = static_cast<float>(p.rangePixels);
        free.crit = projCrit;
        free.actionSkillId = st.skillId;
        if (sim.game.definition().combat.projectilesUseTargetDefence && hb.hit.damagePercent > 0) free.hit = hb.hit;
        list.push_back(std::move(free));
        out.push_back(sim::ev::ProjectilesChanged{player.position.mapId, list});
        return;
    }
    entity::MapProjectile proj;
    proj.projectileId = sim.nextId("aproj");
    proj.sourceEntityId = player.id;
    proj.isFromPlayer = true;
    proj.mapId = player.position.mapId;
    proj.currentTileX = player.position.tileX;
    proj.currentTileY = player.position.tileY;
    proj.direction = dir;
    proj.remainingTiles = tiles;
    proj.spriteId = std::max(1, p.spriteId);
    proj.damage = std::max(1, damage);
    proj.ticksPerTile = std::max(1, 32 / std::max(1, p.speedPixelsPerTick));
    proj.nextStepTick = sim.currentTick + 1;
    proj.pierce = p.pierce;
    list.push_back(std::move(proj));
    out.push_back(sim::ev::ProjectilesChanged{player.position.mapId, list});
}

void ActionCombatModule::applyMoves(
    sim::WorldSimulation& sim, std::string_view charId, const ActionState& st,
    const content::ActionSkillDefinition& skill, int last, std::vector<sim::WorldSimulationEvent>& out
) {
    if (skill.moves.empty()) return;
    if (auto wsIt = sim.weaponSets.find(st.setId); wsIt != sim.weaponSets.end()) {
        for (const auto& e : wsIt->second.entries) if (equalsIgnoreCase(e.input, "LMB") && e.skillId == skill.id) return;
        for (const auto& e : wsIt->second.edges) if (equalsIgnoreCase(e.input, "LMB") && e.toSkillId == skill.id) return;
    }
    const std::string cid(charId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    auto mIt = sim.maps.find(pit->second.position.mapId);
    const int moverTile = mIt != sim.maps.end() ? mIt->second.tileSize : 32;
    double dx = 0.0, dy = 0.0;
    bool hasLeap = false;
    for (const auto& m : skill.moves) {
        if (m.toAim) hasLeap = true;
        const int from = std::max(m.fromTick, st.movedTo + 1);
        const int to = std::min(m.toTick, last);
        if (to < from) continue;
        const double span = static_cast<double>(m.toTick - m.fromTick + 1);
        const double ticks = static_cast<double>(to - from + 1);
        if (m.toAim && st.leapSet) {
            const double frac = ticks / static_cast<double>(m.toTick - from + 1);
            dx += (st.leapX - (pit->second.position.pixelX + moverTile / 2.0)) * frac;
            dy += (st.leapY - (pit->second.position.pixelY + moverTile / 2.0)) * frac;
            continue;
        }
        const double forward = m.forwardPixels * ticks / span;
        const double side = m.sidePixels * ticks / span;
        dx += st.fx * forward + (-st.fy) * side;
        dy += st.fy * forward + st.fx * side;
    }
    if (dx == 0.0 && dy == 0.0) return;
    for (const auto& e : pit->second.statusEffects) if (e.type == stats::StatusEffectType::ROOT) return;
    if (mIt == sim.maps.end()) return;
    const auto& map = mIt->second;
    const double half = map.tileSize / 2.0;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy) / 20.0)));
    const auto dir = ActionCombatRules::nearestDirection(dx, dy);
    const bool seamless = sim.layout.isPlaced(map.id);
    auto cur = pit->second;
    bool moved = false;
    for (int k = 1; k <= steps; ++k) {
        const float newX = cur.position.pixelX + static_cast<float>(dx / steps);
        const float newY = cur.position.pixelY + static_cast<float>(dy / steps);
        const spatial::TileCoord toTile = seamless
            ? spatial::TileCoord{static_cast<int>(std::floor((newX + half) / map.tileSize)), static_cast<int>(std::floor((newY + half) / map.tileSize))}
            : spatial::TileCoord{std::max(0, static_cast<int>((newX + half) / map.tileSize)), std::max(0, static_cast<int>((newY + half) / map.tileSize))};
        if (!(toTile == cur.position.tileCoord())) {
            const bool blockedByBody = !hasLeap && sim.bodyAtTileThrough(map, toTile.x, toTile.y, false);
            if (blockedByBody || !sim.walkableThrough(map, cur.position.tileCoord(), toTile, dir, false)) break;
        }
        cur.position = cur.position.withPixels(newX, newY, map.tileSize, cur.position.direction);
        moved = true;
    }
    if (!moved) return;
    sim.players[cid] = cur;
    out.push_back(sim::ev::PlayerMoved{cur, map.id, map.id});
    out.push_back(sim::ev::CharacterUpdated{cur});
}

int ActionCombatModule::incomingDamage(
    sim::WorldSimulation& sim, const entity::CharacterState& player, int sourceTileX, int sourceTileY,
    int damage, std::vector<sim::WorldSimulationEvent>& out
) {
    auto sit = sim.actionStates.find(player.id);
    if (sit == sim.actionStates.end()) return damage;
    const auto st = sit->second;
    auto skIt = sim.actionSkills.find(st.skillId);
    if (skIt == sim.actionSkills.end()) return damage;
    const auto& skill = skIt->second;
    const int t = static_cast<int>(sim.currentTick - st.start);
    if (ActionCombatRules::hasArmor(skill, t, content::SkillArmorType::INVULNERABLE)) {
        out.push_back(sim::ev::FloatingTextEmitted{player.position.mapId, player.position.tileX, player.position.tileY, "Dodge!", "MISS_DODGE", "#38BDF8"});
        chargeMomentum(sim, player, st, out);
        return 0;
    }
    if (!skill.guard.has_value()) return damage;
    const auto& guard = *skill.guard;
    const bool active = t >= skill.startupTicks && (t < skill.startupTicks + skill.activeTicks || st.holdUntil > sim.currentTick);
    if (!active) return damage;
    auto mIt = sim.maps.find(player.position.mapId);
    const int ts = mIt != sim.maps.end() ? mIt->second.tileSize : 32;
    if (!ActionCombatRules::inGuardArc(guard.arcDegrees, player.position.pixelX + ts / 2.0, player.position.pixelY + ts / 2.0, st.fx, st.fy, sourceTileX * ts + ts / 2.0, sourceTileY * ts + ts / 2.0)) {
        return damage;
    }
    auto paid = player;
    bool changed = false;
    for (const auto& [vital, amount] : guard.blockCosts) {
        auto vit = paid.vitals.find(vital);
        if (vit == paid.vitals.end() || vit->second.cur < amount) {
            auto broken = st; broken.skillId = 0; broken.holdUntil = 0;
            sim.actionStates[player.id] = broken;
            out.push_back(sim::ev::FloatingTextEmitted{player.position.mapId, player.position.tileX, player.position.tileY, "Guard broken!", "MISS_DODGE", "#F97316"});
            return damage;
        }
        vit->second.cur -= amount;
        changed = true;
    }
    if (changed) { sim.players[paid.id] = paid; out.push_back(sim::ev::CharacterUpdated{paid}); }
    out.push_back(sim::ev::FloatingTextEmitted{player.position.mapId, player.position.tileX, player.position.tileY, "Blocked", "MISS_DODGE", "#94A3B8"});
    return static_cast<int>(static_cast<int64_t>(damage) * (100 - guard.damageReductionPercent) / 100);
}

void ActionCombatModule::chargeMomentum(
    sim::WorldSimulation& sim, const entity::CharacterState& player, const ActionState& st,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto wsIt = sim.weaponSets.find(st.setId);
    if (wsIt == sim.weaponSets.end()) return;
    const auto& set = wsIt->second;
    const int64_t now = sim.currentTick;
    if (set.empowerSkillId == 0 || set.empoweredSkillId == 0 || st.empoweredUntil > now || st.momentumFrom == st.start) return;
    const int baseReq = sim.actionSkills.count(set.empowerSkillId) ? sim.actionSkills.at(set.empowerSkillId).levelReq : 1;
    const int upgReq = sim.actionSkills.count(set.empoweredSkillId) ? sim.actionSkills.at(set.empoweredSkillId).levelReq : 1;
    if (player.level < baseReq || player.level < upgReq) return;
    auto mIt = sim.maps.find(player.position.mapId);
    const int ts = mIt != sim.maps.end() ? mIt->second.tileSize : 32;
    const float cx = player.position.pixelX + ts / 2.0f;
    const float cy = player.position.pixelY + ts / 2.0f;
    int meter = st.momentum + set.momentumPerDodge;
    int64_t until = 0;
    if (meter >= 100) {
        meter = 0;
        until = now + set.empowerTicks;
        out.push_back(sim::ev::SkillEffect{player.position.mapId, player.position.tileX, player.position.tileY, "empower_burst", cx, cy, cx, cy, 90.0f, 0, 14, ""});
        out.push_back(sim::ev::FloatingTextEmitted{player.position.mapId, player.position.tileX, player.position.tileY, "EMPOWERED!", "SPELL", "#FBBF24"});
    } else {
        out.push_back(sim::ev::SkillEffect{player.position.mapId, player.position.tileX, player.position.tileY, "empower_pulse", cx, cy, cx, cy, 36.0f, 0, 6, ""});
    }
    ActionState next = st;
    next.momentum = meter;
    next.momentumExpires = now + 240;
    next.momentumFrom = st.start;
    next.empoweredUntil = until;
    sim.actionStates[player.id] = std::move(next);
    out.push_back(sim::ev::MomentumChanged{player.id, meter, until > 0 ? set.empowerTicks : 0});
}

} // namespace morgana::domain::combat

namespace morgana::domain::sim {

void actionCrit(WorldSimulation& sim, const entity::CharacterState& player, std::vector<WorldSimulationEvent>& out) {
    if (auto* ac = dynamic_cast<combat::ActionCombatModule*>(sim.combat.get())) ac->projectileCrit(sim, player, out);
}

int shielded(const WorldSimulation& sim, const entity::CharacterState& player, int damage) {
    if (damage <= 0 || !sim.game.definition().gameplayTuning().shieldStatusBlocksPercent) return damage;
    int pct = 0;
    for (const auto& e : player.statusEffects) {
        if (e.type == stats::StatusEffectType::SHIELD) pct = std::max(pct, std::clamp(e.magnitude, 0, 90));
    }
    return std::max(1, static_cast<int>(static_cast<int64_t>(damage) * (100 - pct) / 100));
}

int actionDefence(
    WorldSimulation& sim, const entity::CharacterState& player, int sourceTileX, int sourceTileY,
    int damage, std::vector<WorldSimulationEvent>& out, bool fromMonster
) {
    int met = damage;
    if (fromMonster && damage > 0 && sim.game.hasDamageTaken()) {
        met = static_cast<int>(std::min<int64_t>(
            INT_MAX,
            sim.game.damageTaken(player.effectiveAttributes(sim.game.toCore(), sim.items), damage, armorOf(sim, player))
        ));
    }
    if (auto* ac = dynamic_cast<combat::ActionCombatModule*>(sim.combat.get()))
        met = ac->incomingDamage(sim, player, sourceTileX, sourceTileY, met, out);
    return shielded(sim, player, met);
}
int landedShotDamage(
    const WorldSimulation& sim, const entity::CharacterState& attacker, const entity::MapProjectile& proj,
    const std::map<std::string, int>& defender
) {
    if (!proj.hit.has_value()) return proj.damage;
    if (auto* ac = dynamic_cast<const combat::ActionCombatModule*>(sim.combat.get()))
        return std::max(1, ac->skillHitDamage(sim, attacker, defender, *proj.hit, proj.actionSkillId, proj.crit));
    return proj.damage;
}
int landedShotDamage(
    const WorldSimulation& sim, const entity::CharacterState& attacker, const entity::MapProjectile& proj,
    const entity::MapNpcInstance& npc
) {
    if (auto* ac = dynamic_cast<const combat::ActionCombatModule*>(sim.combat.get()))
        return landedShotDamage(sim, attacker, proj, ac->defenderAttributes(sim, &npc));
    return proj.damage;
}
} // namespace morgana::domain::sim
