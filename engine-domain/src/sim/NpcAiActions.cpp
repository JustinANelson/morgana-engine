#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {
constexpr float kNpcBodyRadius = 11.0f;
} // namespace

entity::MapNpcInstance stepNpcPixels(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const map::MapDefinition& map,
    float goalX,
    float goalY,
    float speed
) {
    const int ts = map.tileSize;
    const float px = npc.bodyX(ts);
    const float py = npc.bodyY(ts);
    const float dx = goalX - (px + ts / 2.0f);
    const float dy = goalY - (py + ts / 2.0f);
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 1.0f) return npc;
    const float step = std::min(speed, dist);
    const float gap = kNpcBodyRadius * 2.0f;
    const float sepRadius = gap * 1.45f;
    float sepX = 0.0f;
    float sepY = 0.0f;
    const float selfCx = px + ts / 2.0f;
    const float selfCy = py + ts / 2.0f;

    auto nit = sim.mapNpcs.find(map.id);
    if (nit != sim.mapNpcs.end()) {
        for (const auto& other : nit->second) {
            if (!other.isAlive() || other.instanceId == npc.instanceId) continue;
            const float ox = other.bodyX(ts) + ts / 2.0f;
            const float oy = other.bodyY(ts) + ts / 2.0f;
            const float sdx = selfCx - ox;
            const float sdy = selfCy - oy;
            const float sd = std::sqrt(sdx * sdx + sdy * sdy);
            if (sd > 0.5f && sd < sepRadius) {
                const float w = (1.0f - sd / sepRadius) * 0.65f;
                sepX += (sdx / sd) * w;
                sepY += (sdy / sd) * w;
            }
        }
    }
    const float steerX = dx / dist + sepX;
    const float steerY = dy / dist + sepY;
    const float steerLen = std::sqrt(steerX * steerX + steerY * steerY);
    const float vx = (steerLen > 0.01f ? steerX / steerLen : dx / dist) * step;
    const float vy = (steerLen > 0.01f ? steerY / steerLen : dy / dist) * step;

    const bool seamless = sim.layout.isPlaced(map.id);
    const auto nearbyPlayers = sim.playersOnOrNear(map.id);
    const auto& lifeId = sim.game.lifeVitalId();

    auto attempt = [&](float mx, float my) -> std::optional<entity::MapNpcInstance> {
        if (mx == 0.0f && my == 0.0f) return std::nullopt;
        const float nx = px + mx;
        const float ny = py + my;
        if (!seamless && (nx + ts / 2.0f < 0.0f || ny + ts / 2.0f < 0.0f)) return std::nullopt;
        const spatial::TileCoord tile{
            static_cast<int>(std::floor((nx + ts / 2.0f) / ts)),
            static_cast<int>(std::floor((ny + ts / 2.0f) / ts))
        };
        if (!(tile == npc.tileCoord())) {
            if (!seamless && !map.isInBounds(tile)) return std::nullopt;
            const auto d = spatial::directionFromDelta(std::clamp(tile.x - npc.tileX, -1, 1), std::clamp(tile.y - npc.tileY, -1, 1));
            if (!d.has_value() || !canNpcStepTo(sim, map, npc.tileCoord(), tile, *d)) return std::nullopt;
        }
        const float ncx = nx + ts / 2.0f;
        const float ncy = ny + ts / 2.0f;
        auto crowds = [&](float ox, float oy) {
            const double before = std::hypot(static_cast<double>(ox - selfCx), static_cast<double>(oy - selfCy));
            const double after = std::hypot(static_cast<double>(ox - ncx), static_cast<double>(oy - ncy));
            return after < gap && after < before;
        };
        if (nit != sim.mapNpcs.end()) {
            for (const auto& other : nit->second) {
                if (other.instanceId != npc.instanceId && other.isAlive() &&
                    crowds(other.bodyX(ts) + ts / 2.0f, other.bodyY(ts) + ts / 2.0f)) {
                    return std::nullopt;
                }
            }
        }
        for (const auto& p : nearbyPlayers) {
            if (p.isAlive(lifeId) && crowds(p.position.pixelX + ts / 2.0f, p.position.pixelY + ts / 2.0f)) {
                return std::nullopt;
            }
        }
        auto next = npc;
        next.subPixel = true;
        next.pixelX = nx;
        next.pixelY = ny;
        next.tileX = tile.x;
        next.tileY = tile.y;
        next.direction = std::abs(mx) >= std::abs(my)
            ? (mx >= 0.0f ? spatial::Direction::RIGHT : spatial::Direction::LEFT)
            : (my >= 0.0f ? spatial::Direction::DOWN : spatial::Direction::UP);
        return next;
    };

    if (auto r = attempt(vx, vy); r.has_value()) return *r;
    if (auto r = attempt(vx, 0.0f); r.has_value()) return *r;
    if (auto r = attempt(0.0f, vy); r.has_value()) return *r;
    return npc;
}

entity::MapNpcInstance npcStrike(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& npcDef,
    const entity::CharacterState& target,
    int attackDamage,
    const map::MapDefinition& map,
    std::vector<WorldSimulationEvent>& out
) {
    auto cur = npc;
    const auto playerAttrs = target.effectiveAttributes(sim.game.toCore(), sim.items);
    const int playerArmor = armorOf(sim, target);
    std::map<std::string, int> npcAttrs;
    for (const auto& a : sim.game.definition().attributes) {
        auto ait = npcDef.attributes.find(a.id);
        npcAttrs[a.id] = ait != npcDef.attributes.end() ? ait->second : a.base;
    }
    const int baseHit = std::max(1, static_cast<int>(sim.game.meleeDamage(npcAttrs, playerAttrs, attackDamage, playerArmor, false)));
    const int scaledHit = sim.game.definition().combat.levelGapDamageScaling
        ? LevelOffsetRules::scaleNpcDamageToPlayer(
              baseHit, target.level,
              (sim.rolledVariant(cur).has_value() ? sim.rolledVariant(cur)->effectiveLevel(npcDef.level) : npcDef.level) + sim.npcLevelShift(cur)
          )
        : baseHit;
    const int dodgeBp = std::clamp(target.equipment.totalDodgeBonusBp(sim.items, sim.game.definition().gearRules()), 0, kMaxGearDodgeBp);
    if (dodgeBp > 0 && sim.rng->rollBasisPoints(dodgeBp)) {
        out.push_back(ev::FloatingTextEmitted{map.id, target.position.tileX, target.position.tileY, "Dodge", "MISS_DODGE", "#A3E635"});
        return cur;
    }
    const int dmg = actionDefence(sim, target, cur.tileX, cur.tileY, scaledHit, out);
    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = target.vitals.find(lifeId);
    const int curLife = vit != target.vitals.end() ? vit->second.cur : 0;
    const int maxLife = vit != target.vitals.end() ? vit->second.max : 0;
    auto updatedTarget = target;
    updatedTarget.vitals[lifeId] = stats::VitalState{std::max(0, curLife - dmg), maxLife};
    out.push_back(ev::FloatingTextEmitted{
        map.id, updatedTarget.position.tileX, updatedTarget.position.tileY,
        "-" + std::to_string(dmg), "DAMAGE", "#EF4444"
    });
    updatedTarget = sim.afterStruck(updatedTarget, out);
    if (!updatedTarget.isAlive(lifeId)) {
        updatedTarget = handlePlayerDeath(sim, updatedTarget, &map, out);
        cur.targetEntityId.reset();
    } else if (characterReflectPercent(updatedTarget) > 0) {
        cur = reflectOntoNpc(sim, cur, npcDef, updatedTarget, dmg, out);
    }
    sim.players[updatedTarget.id] = updatedTarget;
    out.push_back(ev::CharacterUpdated{updatedTarget});
    return cur;
}

entity::MapNpcInstance beginTelegraph(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& def,
    const entity::CharacterState& target,
    int ts,
    std::vector<WorldSimulationEvent>& out
) {
    const float cx = npc.bodyX(ts) + ts / 2.0f;
    const float cy = npc.bodyY(ts) + ts / 2.0f;
    const float tx = target.position.pixelX + ts / 2.0f;
    const float ty = target.position.pixelY + ts / 2.0f;
    float ex = tx;
    float ey = ty;
    if (def.telegraphKind == "lunge") {
        const float d = std::max(1.0f, static_cast<float>(std::hypot(static_cast<double>(tx - cx), static_cast<double>(ty - cy))));
        const float len = static_cast<float>(std::max(ts, def.telegraphLengthPixels));
        ex = cx + (tx - cx) / d * len;
        ey = cy + (ty - cy) / d * len;
    } else if (def.telegraphKind == "slam") {
        ex = cx; ey = cy;
    }
    const std::string effect = def.telegraphKind == "lunge" ? "telegraph_line" : "telegraph_circle";
    out.push_back(ev::SkillEffect{
        npc.mapId, npc.tileX, npc.tileY, effect,
        cx, cy, ex, ey, static_cast<float>(def.telegraphRadiusPixels), 0, def.telegraphTicks, npc.instanceId
    });
    auto next = npc;
    next.direction = std::abs(tx - cx) >= std::abs(ty - cy)
        ? (tx >= cx ? spatial::Direction::RIGHT : spatial::Direction::LEFT)
        : (ty >= cy ? spatial::Direction::DOWN : spatial::Direction::UP);
    next.windUpUntil = sim.currentTick + def.telegraphTicks;
    next.windUpX = ex;
    next.windUpY = ey;
    return next;
}

entity::MapNpcInstance resolveTelegraph(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& def,
    const map::MapDefinition& map,
    int attackDamage,
    std::vector<WorldSimulationEvent>& out
) {
    const int ts = map.tileSize;
    const float sx = npc.bodyX(ts) + ts / 2.0f;
    const float sy = npc.bodyY(ts) + ts / 2.0f;
    auto cur = npc;
    if (def.telegraphKind == "lunge") {
        for (int i = 0; i < 10; ++i) {
            const auto moved = stepNpcPixels(sim, cur, map, npc.windUpX, npc.windUpY, 18.0f);
            if (moved.pixelX == cur.pixelX && moved.pixelY == cur.pixelY && moved.tileX == cur.tileX && moved.tileY == cur.tileY) {
                break;
            }
            cur = moved;
        }
    }
    const float ex = cur.bodyX(ts) + ts / 2.0f;
    const float ey = cur.bodyY(ts) + ts / 2.0f;
    const float reach = static_cast<float>(def.telegraphRadiusPixels) + 12.0f;
    const auto& lifeId = sim.game.lifeVitalId();
    for (const auto& p : sim.playersOnOrNear(map.id)) {
        if (!p.isAlive(lifeId) || characterIsFlying(p)) continue;
        const float px = p.position.pixelX + ts / 2.0f;
        const float py = p.position.pixelY + ts / 2.0f;
        bool hit = false;
        if (def.telegraphKind == "lunge") {
            hit = segmentDistance2(sx, sy, ex, ey, px, py) <= reach * reach;
        } else if (def.telegraphKind == "slam") {
            hit = std::hypot(static_cast<double>(px - ex), static_cast<double>(py - ey)) <= reach;
        } else {
            hit = std::hypot(static_cast<double>(px - npc.windUpX), static_cast<double>(py - npc.windUpY)) <= reach;
        }
        if (hit) cur = npcStrike(sim, cur, def, p, attackDamage, map, out);
    }
    cur.windUpUntil = 0;
    cur.lastAttackTick = sim.currentTick;
    return cur;
}

bool canNpcStepTo(
    const WorldSimulation& sim,
    const map::MapDefinition& map,
    spatial::TileCoord from,
    spatial::TileCoord to,
    spatial::Direction dir
) {
    if (!map.isInBounds(to) || !map.isInBounds(from)) {
        return sim.walkableThrough(map, from, to, dir, true) && !sim.bodyAtTileThrough(map, to.x, to.y);
    }
    std::set<spatial::TileCoord> unlocked;
    if (auto dit = sim.unlockedDoors.find(map.id); dit != sim.unlockedDoors.end()) {
        for (const auto& [k, _] : dit->second) unlocked.insert(k);
    }
    std::set<spatial::TileCoord> depleted;
    if (auto rit = sim.mapResources.find(map.id); rit != sim.mapResources.end()) {
        for (const auto& [k, v] : rit->second) if (v.depleted) depleted.insert(k);
    }
    if (!map.canTraverse(from, to, dir, true, unlocked, depleted)) return false;
    if (sim.isTileBlockedByObject(map.id, to.x, to.y)) return false;
    const auto& lifeId = sim.game.lifeVitalId();
    for (const auto& [_, p] : sim.players) {
        if (p.isAlive(lifeId) && p.position.mapId == map.id && p.position.tileX == to.x && p.position.tileY == to.y) {
            return false;
        }
    }
    if (auto nit = sim.mapNpcs.find(map.id); nit != sim.mapNpcs.end()) {
        for (const auto& n : nit->second) {
            if (n.isAlive() && sim.npcOccupiesTile(n, to.x, to.y)) return false;
        }
    }
    return true;
}

} // namespace morgana::domain::sim
