#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <limits>
#include <utility>

namespace morgana::domain::sim {

namespace {

constexpr double kPi = 3.14159265358979323846;

double toRad(double deg) noexcept { return deg * (kPi / 180.0); }
double toDeg(double rad) noexcept { return rad * (180.0 / kPi); }

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

spatial::Direction directionFromAngle(double rad) noexcept {
    double deg = std::fmod(std::fmod(toDeg(rad), 360.0) + 360.0, 360.0);
    if (deg < 45.0 || deg >= 315.0) return spatial::Direction::RIGHT;
    if (deg < 135.0) return spatial::Direction::DOWN;
    if (deg < 225.0) return spatial::Direction::LEFT;
    return spatial::Direction::UP;
}

std::optional<std::pair<float, float>> resolveAutoAimTargetCenter(
    const WorldSimulation& sim,
    int mapId,
    float originX,
    float originY,
    bool isFromPlayer,
    int tileSize
) {
    std::optional<std::string> bestId;
    float bestDist2 = std::numeric_limits<float>::max();
    std::optional<std::pair<float, float>> bestPos;
    if (!isFromPlayer) {
        const auto& lifeId = sim.game.lifeVitalId();
        for (const auto& [_, p] : sim.players) {
            if (!p.isAlive(lifeId) || p.position.mapId != mapId) continue;
            const float cx = p.position.pixelX + tileSize / 2.0f;
            const float cy = p.position.pixelY + tileSize / 2.0f;
            const float dx = cx - originX;
            const float dy = cy - originY;
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestDist2 || (d2 == bestDist2 && (!bestId.has_value() || p.id < *bestId))) {
                bestDist2 = d2;
                bestId = p.id;
                bestPos = std::make_pair(cx, cy);
            }
        }
    } else {
        auto mit = sim.mapNpcs.find(mapId);
        if (mit != sim.mapNpcs.end()) {
            for (const auto& npc : mit->second) {
                if (!npc.isAlive() || !sim.isHostileNpc(npc)) continue;
                const auto [cx, cy] = sim.npcBodyCenterPixels(npc, tileSize);
                const float dx = cx - originX;
                const float dy = cy - originY;
                const float d2 = dx * dx + dy * dy;
                if (d2 < bestDist2 || (d2 == bestDist2 && (!bestId.has_value() || npc.instanceId < *bestId))) {
                    bestDist2 = d2;
                    bestId = npc.instanceId;
                    bestPos = std::make_pair(cx, cy);
                }
            }
        }
    }
    return bestPos;
}

int scaledPatternDamage(WorldSimulation& sim, const script::effect::SpawnBulletPattern& effect) {
    const int base = std::max(1, effect.damage);
    if (!effect.scaleWithSource) return base;
    auto mit = sim.mapNpcs.find(effect.mapId);
    if (mit == sim.mapNpcs.end()) return base;
    const entity::MapNpcInstance* source = nullptr;
    for (const auto& n : mit->second) {
        if (n.instanceId == effect.sourceEntityId) { source = &n; break; }
    }
    if (!source) return base;
    const auto adj = sim.adjustedVariant(*source, sim.npcVariant(*source));
    const int percent = adj.has_value() ? adj->attackPercent : 100;
    const int64_t val = static_cast<int64_t>(base) * percent / 100;
    return static_cast<int>(std::clamp<int64_t>(val, 1, INT_MAX));
}

} // namespace

std::optional<std::pair<float, float>> resolveProjectileTargetCenter(
    const WorldSimulation& sim, int mapId, std::string_view targetId, int tileSize
) {
    if (targetId.empty()) return std::nullopt;
    if (auto pit = sim.players.find(std::string(targetId)); pit != sim.players.end()) {
        const auto& p = pit->second;
        if (p.isAlive(sim.game.lifeVitalId()) && p.position.mapId == mapId) {
            return std::make_pair(p.position.pixelX + tileSize / 2.0f, p.position.pixelY + tileSize / 2.0f);
        }
    }
    auto mit = sim.mapNpcs.find(mapId);
    if (mit == sim.mapNpcs.end()) return std::nullopt;
    for (const auto& npc : mit->second) {
        if (npc.instanceId == targetId && npc.isAlive()) {
            return sim.npcBodyCenterPixels(npc, tileSize);
        }
    }
    return std::nullopt;
}

void spawnBulletPattern(
    WorldSimulation& sim,
    const script::effect::SpawnBulletPattern& effect,
    std::vector<WorldSimulationEvent>& out
) {
    auto mit = sim.maps.find(effect.mapId);
    if (mit == sim.maps.end()) return;
    const int ts = mit->second.tileSize;
    auto& list = sim.mapProjectiles[effect.mapId];
    const int room = kMaxMapProjectiles - static_cast<int>(list.size());
    if (room <= 0) return;

    const float originX = (effect.originPx >= 0.0f && effect.originPy >= 0.0f)
        ? effect.originPx
        : (effect.tileX + 0.5f) * ts;
    const float originY = (effect.originPx >= 0.0f && effect.originPy >= 0.0f)
        ? effect.originPy
        : (effect.tileY + 0.5f) * ts;
    const int tileX = static_cast<int>(std::floor(originX / ts));
    const int tileY = static_cast<int>(std::floor(originY / ts));

    const int count = std::min(std::clamp(effect.count, 1, 64), room);
    const float baseSpeed = std::clamp(effect.speedPxPerTick, 0.5f, 32.0f);
    const float rangePx = std::clamp(effect.rangePx, 16.0f, 4096.0f);
    const int damage = scaledPatternDamage(sim, effect);
    const int spriteId = std::max(1, effect.spriteId);
    const int arms = std::clamp(effect.arms, 1, 16);
    const float homingTurnRad = static_cast<float>(toRad(std::clamp<double>(effect.homingTurnDegPerTick, 0.0, 45.0)));
    const float turnRateRad = static_cast<float>(toRad(std::clamp<double>(effect.turnRateDegPerTick, -45.0, 45.0)));
    const float accel = std::clamp(effect.accel, -4.0f, 4.0f);
    const float waveAmp = std::clamp(effect.waveAmp, -32.0f, 32.0f);
    const float waveFreq = std::clamp(effect.waveFreqRad, -static_cast<float>(kPi), static_cast<float>(kPi));
    const float hitRadiusPx = std::clamp(effect.hitRadiusPx, 0.0f, 128.0f);
    const int remainingTiles = std::max(1, static_cast<int>(rangePx / ts));

    std::vector<std::pair<double, float>> specs;
    specs.reserve(static_cast<size_t>(count));
    const std::string pat = toLowerAscii(effect.pattern);
    if (pat == "spread" || pat == "fan") {
        if (count == 1) {
            specs.emplace_back(toRad(effect.angleDeg), baseSpeed);
        } else {
            const float startDeg = effect.angleDeg - effect.spreadDeg / 2.0f;
            const float stepDeg = effect.spreadDeg / static_cast<float>(count - 1);
            for (int i = 0; i < count; ++i) {
                specs.emplace_back(toRad(startDeg + i * stepDeg), baseSpeed);
            }
        }
    } else if (pat == "spiral") {
        for (int i = 0; i < count; ++i) {
            const int arm = i % arms;
            const int stepIdx = i / arms;
            const float angleDeg = effect.angleDeg + arm * (360.0f / arms) + stepIdx * effect.spiralStepDeg;
            const float speed = std::clamp(baseSpeed + stepIdx * effect.speedStep, 0.5f, 32.0f);
            specs.emplace_back(toRad(angleDeg), speed);
        }
    } else if (pat == "aimed") {
        auto targetPos = resolveProjectileTargetCenter(sim, effect.mapId, effect.targetId, ts);
        if (!targetPos.has_value()) {
            targetPos = resolveAutoAimTargetCenter(sim, effect.mapId, originX, originY, effect.isFromPlayer, ts);
        }
        const float baseAngleDeg = targetPos.has_value()
            ? static_cast<float>(toDeg(std::atan2(static_cast<double>(targetPos->second - originY), static_cast<double>(targetPos->first - originX))))
            : effect.angleDeg;
        if (count == 1) {
            specs.emplace_back(toRad(baseAngleDeg), baseSpeed);
        } else {
            const float startDeg = baseAngleDeg - effect.spreadDeg / 2.0f;
            const float stepDeg = effect.spreadDeg / static_cast<float>(count - 1);
            for (int i = 0; i < count; ++i) {
                specs.emplace_back(toRad(startDeg + i * stepDeg), baseSpeed);
            }
        }
    } else if (pat == "line" || pat == "burst") {
        const double rad = toRad(effect.angleDeg);
        for (int i = 0; i < count; ++i) {
            const float speed = std::clamp(baseSpeed + i * effect.speedStep, 0.5f, 32.0f);
            specs.emplace_back(rad, speed);
        }
    } else {
        for (int i = 0; i < count; ++i) {
            const float angleDeg = effect.angleDeg + i * (360.0f / count);
            specs.emplace_back(toRad(angleDeg), baseSpeed);
        }
    }

    for (const auto& [rad, speed] : specs) {
        entity::MapProjectile proj;
        proj.projectileId = sim.nextId("proj");
        proj.sourceEntityId = effect.sourceEntityId;
        proj.isFromPlayer = effect.isFromPlayer;
        proj.mapId = effect.mapId;
        proj.currentTileX = tileX;
        proj.currentTileY = tileY;
        proj.direction = directionFromAngle(rad);
        proj.remainingTiles = remainingTiles;
        proj.spriteId = spriteId;
        proj.damage = damage;
        proj.ticksPerTile = 1;
        proj.nextStepTick = sim.currentTick + 1;
        proj.pierce = effect.pierce;
        proj.free = true;
        proj.px = originX;
        proj.py = originY;
        proj.vx = static_cast<float>(std::cos(rad) * speed);
        proj.vy = static_cast<float>(std::sin(rad) * speed);
        proj.remainingPixels = rangePx;
        proj.accel = accel;
        proj.turnRateRad = turnRateRad;
        proj.waveAmp = waveAmp;
        proj.waveFreq = waveFreq;
        proj.ageTicks = 0;
        proj.homingTargetId = effect.homingTargetId;
        proj.homingTurnRad = homingTurnRad;
        proj.hitRadiusPx = hitRadiusPx;
        list.push_back(std::move(proj));
    }
    out.push_back(ev::ProjectilesChanged{effect.mapId, list});
}

} // namespace morgana::domain::sim
