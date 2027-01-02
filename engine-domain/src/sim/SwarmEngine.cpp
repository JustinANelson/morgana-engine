#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::sim {

namespace {

constexpr float kSwarmPlayerHitRadius = 0.45f;
constexpr float kSwarmProjHitPad = 0.55f;

int64_t swarmCellKey(int cx, int cy) noexcept {
    return (static_cast<int64_t>(cx) << 32) | (static_cast<int64_t>(cy) & 0xffffffffLL);
}

} // namespace

std::vector<SwarmEntity> spawnSwarm(
    WorldSimulation& sim,
    int mapId,
    std::string_view kind,
    int spriteId,
    float x,
    float y,
    int count,
    float spreadTiles,
    int hp,
    float speed,
    int damage,
    float radiusTiles,
    std::vector<WorldSimulationEvent>* out
) {
    if (!sim.systemOn(optionalModuleKey(OptionalModule::SWARM))) return {};
    game::SwarmRulesDefinition rules;
    if (sim.game.definition().swarm.has_value()) {
        rules = *sim.game.definition().swarm;
        if (!rules.enabled) return {};
    } else {
        rules.enabled = true;
    }
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) return {};
    const auto& map = mit->second;
    auto& list = sim.mapSwarms[mapId];
    const int room = rules.maxEntitiesPerMap - static_cast<int>(list.size());
    if (room <= 0 || count <= 0) return {};
    const int toSpawn = std::min(room, count);
    const float maxX = std::max(0.0f, static_cast<float>(map.width - 1));
    const float maxY = std::max(0.0f, static_cast<float>(map.height - 1));
    const int clampedHp = std::max(1, hp);
    const float resolvedSpeed = speed > 0.0f ? speed : rules.defaultSpeedTilesPerSec;
    const float clampedRadius = std::clamp(radiusTiles, 0.15f, 1.5f);
    std::string safeKind = kind.empty() ? "swarm" : std::string(kind);
    if (safeKind.size() > 32) safeKind.resize(32);

    std::vector<SwarmEntity> spawned;
    spawned.reserve(static_cast<size_t>(toSpawn));
    for (int i = 0; i < toSpawn; ++i) {
        const float ox = spreadTiles > 0.0f ? (static_cast<float>(sim.rng->nextInt(2001) - 1000) / 1000.0f) * spreadTiles : 0.0f;
        const float oy = spreadTiles > 0.0f ? (static_cast<float>(sim.rng->nextInt(2001) - 1000) / 1000.0f) * spreadTiles : 0.0f;
        SwarmEntity e;
        e.id = sim.nextSwarmId++;
        e.kind = safeKind;
        e.spriteId = spriteId;
        e.x = std::clamp(x + ox, 0.0f, maxX);
        e.y = std::clamp(y + oy, 0.0f, maxY);
        e.hp = clampedHp;
        e.maxHp = clampedHp;
        e.speedTilesPerSec = resolvedSpeed;
        e.damage = std::max(0, damage);
        e.radiusTiles = clampedRadius;
        e.nextContactTick = 0;
        list.push_back(e);
        spawned.push_back(e);
    }
    if (out) out->push_back(ev::SwarmSnapshotChanged{mapId, list});
    return spawned;
}

int clearSwarm(
    WorldSimulation& sim,
    int mapId,
    std::optional<std::string_view> kind,
    std::vector<WorldSimulationEvent>* out
) {
    if (!sim.systemOn(optionalModuleKey(OptionalModule::SWARM))) return 0;
    auto it = sim.mapSwarms.find(mapId);
    if (it == sim.mapSwarms.end()) return 0;
    auto& list = it->second;
    const size_t before = list.size();
    const bool hasFilter = kind.has_value() && !kind->empty();
    if (!hasFilter) {
        list.clear();
    } else {
        const std::string_view filter = *kind;
        list.erase(std::remove_if(list.begin(), list.end(), [&](const SwarmEntity& e) {
            return e.kind == filter;
        }), list.end());
    }
    const int removed = static_cast<int>(before - list.size());
    if (removed > 0) {
        std::vector<SwarmEntity> snapshot = list;
        if (list.empty()) sim.mapSwarms.erase(it);
        if (out) out->push_back(ev::SwarmSnapshotChanged{mapId, std::move(snapshot)});
    }
    return removed;
}

int swarmCount(const WorldSimulation& sim, int mapId, std::optional<std::string_view> kind) {
    auto it = sim.mapSwarms.find(mapId);
    if (it == sim.mapSwarms.end()) return 0;
    const auto& list = it->second;
    if (!kind.has_value() || kind->empty()) return static_cast<int>(list.size());
    int n = 0;
    for (const auto& e : list) {
        if (e.kind == *kind) ++n;
    }
    return n;
}

void tickSwarms(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    if (sim.mapSwarms.empty()) return;
    game::SwarmRulesDefinition rules;
    if (sim.game.definition().swarm.has_value()) {
        rules = *sim.game.definition().swarm;
    } else {
        rules.enabled = true;
    }
    const auto& lifeId = sim.game.lifeVitalId();
    const float sepRadius = std::clamp(rules.separationRadiusTiles, 0.1f, 4.0f);
    const float sepSq = sepRadius * sepRadius;
    const int64_t contactCooldown = std::max(1, rules.contactDamageCooldownTicks);
    const float tickDtSec = 1.0f / static_cast<float>(std::max(1, sim.game.definition().tickRateHz()));

    std::vector<int> mapIds;
    mapIds.reserve(sim.mapSwarms.size());
    for (const auto& [mid, _] : sim.mapSwarms) mapIds.push_back(mid);

    for (const int mapId : mapIds) {
        auto sit = sim.mapSwarms.find(mapId);
        if (sit == sim.mapSwarms.end()) continue;
        auto& list = sit->second;
        if (list.empty()) {
            sim.mapSwarms.erase(sit);
            continue;
        }
        auto mit = sim.maps.find(mapId);
        if (mit == sim.maps.end()) {
            sim.mapSwarms.erase(sit);
            continue;
        }
        const auto& map = mit->second;
        const float maxX = std::max(0.0f, static_cast<float>(map.width - 1));
        const float maxY = std::max(0.0f, static_cast<float>(map.height - 1));

        std::vector<const entity::CharacterState*> alivePlayers;
        for (const auto& [_, p] : sim.players) {
            if (p.position.mapId == mapId && p.isAlive(lifeId)) alivePlayers.push_back(&p);
        }

        std::map<int64_t, std::vector<size_t>> grid;
        for (size_t idx = 0; idx < list.size(); ++idx) {
            const auto& e = list[idx];
            grid[swarmCellKey(static_cast<int>(std::floor(e.x)), static_cast<int>(std::floor(e.y)))].push_back(idx);
        }

        std::vector<SwarmEntity> updated;
        updated.reserve(list.size());
        for (size_t idx = 0; idx < list.size(); ++idx) {
            const auto& e = list[idx];
            float nx = e.x;
            float ny = e.y;
            float vx = 0.0f;
            float vy = 0.0f;

            if (!alivePlayers.empty() && e.speedTilesPerSec > 0.0f) {
                float bestDist = std::numeric_limits<float>::max();
                float bestDx = 0.0f;
                float bestDy = 0.0f;
                for (const auto* p : alivePlayers) {
                    const float px = p->position.pixelX / 32.0f;
                    const float py = p->position.pixelY / 32.0f;
                    const float dx = px - e.x;
                    const float dy = py - e.y;
                    const float d = std::hypot(dx, dy);
                    if (d < bestDist) {
                        bestDist = d;
                        bestDx = dx;
                        bestDy = dy;
                    }
                }
                if (bestDist > 0.05f) {
                    const float step = std::min(bestDist, e.speedTilesPerSec * tickDtSec);
                    vx += (bestDx / bestDist) * step;
                    vy += (bestDy / bestDist) * step;
                }
            }

            const int cx = static_cast<int>(std::floor(e.x));
            const int cy = static_cast<int>(std::floor(e.y));
            float pushX = 0.0f;
            float pushY = 0.0f;
            int neighbors = 0;
            for (int dy = -1; dy <= 1 && neighbors < 8; ++dy) {
                for (int dx = -1; dx <= 1 && neighbors < 8; ++dx) {
                    auto git = grid.find(swarmCellKey(cx + dx, cy + dy));
                    if (git == grid.end()) continue;
                    for (const size_t otherIdx : git->second) {
                        if (otherIdx == idx) continue;
                        const auto& o = list[otherIdx];
                        const float sdx = e.x - o.x;
                        const float sdy = e.y - o.y;
                        const float dSq = sdx * sdx + sdy * sdy;
                        if (dSq > 0.0001f && dSq < sepSq) {
                            const float d = std::hypot(sdx, sdy);
                            const float weight = (sepRadius - d) / sepRadius;
                            pushX += (sdx / d) * weight * 0.12f;
                            pushY += (sdy / d) * weight * 0.12f;
                            ++neighbors;
                            if (neighbors >= 8) break;
                        }
                    }
                }
            }

            nx = std::clamp(nx + vx + pushX, 0.0f, maxX);
            ny = std::clamp(ny + vy + pushY, 0.0f, maxY);
            const int tx = static_cast<int>(std::floor(nx + 0.5f));
            const int ty = static_cast<int>(std::floor(ny + 0.5f));
            const auto* cell = map.getCell(tx, ty);
            if (cell && cell->isBlocked()) {
                nx = e.x;
                ny = e.y;
            }
            auto nextE = e;
            nextE.x = nx;
            nextE.y = ny;
            updated.push_back(std::move(nextE));
        }

        auto projIt = sim.mapProjectiles.find(mapId);
        std::set<std::string> consumedProjIds;
        if (projIt != sim.mapProjectiles.end() && !projIt->second.empty()) {
            auto& projectiles = projIt->second;
            for (auto& proj : projectiles) {
                if (!proj.isFromPlayer) continue;
                const float px = proj.free ? (proj.px / 32.0f) : static_cast<float>(proj.currentTileX);
                const float py = proj.free ? (proj.py / 32.0f) : static_cast<float>(proj.currentTileY);
                for (auto& se : updated) {
                    if (se.hp <= 0) continue;
                    const std::string hitKey = "swarm:" + std::to_string(se.id);
                    if (proj.hitEntityIds.contains(hitKey)) continue;
                    const float hitDist = se.radiusTiles + kSwarmProjHitPad;
                    if (std::abs(se.x - px) <= hitDist && std::abs(se.y - py) <= hitDist &&
                        std::hypot(se.x - px, se.y - py) <= hitDist) {
                        se.hp -= proj.damage;
                        if (proj.pierce) {
                            proj.hitEntityIds.insert(hitKey);
                        } else {
                            consumedProjIds.insert(proj.projectileId);
                            break;
                        }
                    }
                }
            }
            if (!consumedProjIds.empty()) {
                projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(), [&](const entity::MapProjectile& p) {
                    return consumedProjIds.contains(p.projectileId);
                }), projectiles.end());
                out.push_back(ev::ProjectilesChanged{mapId, projectiles});
            }
        }

        std::vector<SwarmEntity> survivors;
        survivors.reserve(updated.size());
        for (auto& e : updated) {
            if (e.hp <= 0) continue;
            if (e.damage > 0 && sim.currentTick >= e.nextContactTick && !alivePlayers.empty()) {
                for (const auto* p : alivePlayers) {
                    auto liveIt = sim.players.find(p->id);
                    if (liveIt == sim.players.end() || !liveIt->second.isAlive(lifeId)) continue;
                    auto& live = liveIt->second;
                    const float px = live.position.pixelX / 32.0f;
                    const float py = live.position.pixelY / 32.0f;
                    const float reach = e.radiusTiles + kSwarmPlayerHitRadius;
                    if (std::hypot(e.x - px, e.y - py) <= reach) {
                        auto vit = live.vitals.find(lifeId);
                        if (vit != live.vitals.end()) {
                            vit->second.cur = std::max(0, vit->second.cur - e.damage);
                            out.push_back(ev::CharacterUpdated{live});
                            out.push_back(ev::FloatingTextEmitted{
                                mapId, live.position.tileX, live.position.tileY,
                                "-" + std::to_string(e.damage), "DAMAGE", "#ef4444", std::nullopt
                            });
                        }
                        e.nextContactTick = sim.currentTick + contactCooldown;
                        break;
                    }
                }
            }
            survivors.push_back(std::move(e));
        }

        if (survivors.empty()) {
            sim.mapSwarms.erase(sit);
            out.push_back(ev::SwarmSnapshotChanged{mapId, {}});
        } else {
            list = std::move(survivors);
            out.push_back(ev::SwarmSnapshotChanged{mapId, list});
        }
    }
}

} // namespace morgana::domain::sim
