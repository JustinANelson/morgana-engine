#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::sim {

namespace {

constexpr float kBodyLeft = 6.0f;
constexpr float kBodyRight = 26.0f;
constexpr float kBodyTop = 4.0f;
constexpr float kBodyBottom = 32.0f;
constexpr float kOneWaySnapEps = 1.5f;
constexpr float kBounceMinSpeed = 60.0f;

std::optional<std::string> resolvePhysicsKey(const WorldSimulation& sim, std::string_view entityKey) {
    if (entityKey.starts_with("p:")) {
        const std::string raw(entityKey.substr(2));
        return sim.players.contains(raw) ? std::optional<std::string>(entityKey) : std::nullopt;
    }
    if (entityKey.starts_with("n:")) {
        const std::string_view raw = entityKey.substr(2);
        for (const auto& [_, list] : sim.mapNpcs) {
            for (const auto& npc : list) {
                if (npc.instanceId == raw && npc.isAlive()) return std::string(entityKey);
            }
        }
        return std::nullopt;
    }
    const std::string raw(entityKey);
    if (sim.players.contains(raw)) return "p:" + raw;
    for (const auto& [_, list] : sim.mapNpcs) {
        for (const auto& npc : list) {
            if (npc.instanceId == raw && npc.isAlive()) return "n:" + raw;
        }
    }
    return std::nullopt;
}

float approachZero(float v, float decel) noexcept {
    if (v > decel) return v - decel;
    if (v < -decel) return v + decel;
    return 0.0f;
}

bool overlapsLadder(const map::MapDefinition& map, float px, float py) {
    const float ts = static_cast<float>(map.tileSize);
    const int lx = static_cast<int>(std::floor((px + kBodyLeft) / ts));
    const int rx = static_cast<int>(std::floor((px + kBodyRight - 0.01f) / ts));
    const int ty = static_cast<int>(std::floor((py + kBodyTop) / ts));
    const int by = static_cast<int>(std::floor((py + kBodyBottom - 0.01f) / ts));
    for (int y = ty; y <= by; ++y) {
        for (int x = lx; x <= rx; ++x) {
            const auto* cell = map.getCell(x, y);
            if (cell && cell->isLadder()) return true;
        }
    }
    return false;
}

bool hitsSolidX(const map::MapDefinition& map, float px, float py) {
    const float ts = static_cast<float>(map.tileSize);
    const int lx = static_cast<int>(std::floor((px + kBodyLeft) / ts));
    const int rx = static_cast<int>(std::floor((px + kBodyRight - 0.01f) / ts));
    const int ty = static_cast<int>(std::floor((py + kBodyTop) / ts));
    const int by = static_cast<int>(std::floor((py + kBodyBottom - 0.01f) / ts));
    for (int y = ty; y <= by; ++y) {
        for (int x = lx; x <= rx; ++x) {
            const auto* cell = map.getCell(x, y);
            if (cell && cell->isBlocked()) return true;
        }
    }
    return false;
}

bool isGroundedSideView(const map::MapDefinition& map, float px, float py, int dropThroughTicks) {
    const float ts = static_cast<float>(map.tileSize);
    const float feetY = py + kBodyBottom;
    const int probeRow = static_cast<int>(std::floor((feetY + 1.0f) / ts));
    const int lx = static_cast<int>(std::floor((px + kBodyLeft) / ts));
    const int rx = static_cast<int>(std::floor((px + kBodyRight - 0.01f) / ts));
    for (int x = lx; x <= rx; ++x) {
        const auto* cell = map.getCell(x, probeRow);
        if (!cell) continue;
        if (cell->isBlocked()) return true;
        if (cell->isOneWayPlatform() && dropThroughTicks == 0 && feetY <= static_cast<float>(probeRow) * ts + kOneWaySnapEps) {
            return true;
        }
    }
    return false;
}

std::tuple<float, float, KinematicBody> stepSideViewBody(
    const map::MapDefinition& map,
    const game::PhysicsDefinition& phys,
    float dt,
    float startPx,
    float startPy,
    const KinematicBody& initial
) {
    float ix = initial.inputX;
    float iy = initial.inputY;
    int hold = initial.inputHoldTicks;
    if (hold > 0) {
        --hold;
    } else {
        ix = 0.0f;
        iy = 0.0f;
    }
    const int dropTicks = std::max(0, initial.dropThroughTicks - 1);
    int coyote = initial.grounded ? phys.coyoteTicks : std::max(0, initial.coyoteTicksLeft - 1);
    int jumpBuf = std::max(0, initial.jumpBufferTicksLeft - 1);
    int airJumps = initial.grounded ? 0 : initial.airJumpsUsed;

    const bool ladderHit = overlapsLadder(map, startPx, startPy);
    bool onLadder = ladderHit && (initial.onLadder || std::abs(iy) > 0.1f);
    float vx = initial.vx;
    float vy = initial.vy;
    bool grounded = initial.grounded;

    if (std::abs(ix) > 0.01f) {
        const float accel = (grounded || onLadder) ? phys.groundAccelPxPerSec2 : phys.airAccelPxPerSec2;
        vx = std::clamp(vx + ix * accel * dt, -phys.maxRunSpeedPxPerSec, phys.maxRunSpeedPxPerSec);
    } else {
        const float fric = (grounded || onLadder) ? phys.groundFrictionPxPerSec2 : phys.airAccelPxPerSec2 * 0.25f;
        vx = approachZero(vx, fric * dt);
    }

    if (jumpBuf > 0) {
        if (grounded || coyote > 0 || onLadder) {
            vy = -phys.jumpVelocityPxPerSec;
            grounded = false;
            onLadder = false;
            coyote = 0;
            jumpBuf = 0;
        } else if (airJumps < phys.maxAirJumps) {
            vy = -phys.jumpVelocityPxPerSec;
            grounded = false;
            ++airJumps;
            jumpBuf = 0;
        }
    }

    if (onLadder) {
        vy = iy * phys.ladderSpeedPxPerSec;
        grounded = false;
    } else {
        vy = std::min(vy + phys.gravityPxPerSec2 * dt, phys.maxFallSpeedPxPerSec);
    }

    const float ts = static_cast<float>(map.tileSize);
    const float maxPxX = std::max(0.0f, static_cast<float>(map.width * map.tileSize) - kBodyRight);
    const float maxPxY = std::max(0.0f, static_cast<float>(map.height * map.tileSize) - kBodyBottom);

    float px = std::clamp(startPx + vx * dt, -kBodyLeft, maxPxX);
    float py = startPy;
    if (hitsSolidX(map, px, py)) {
        px = startPx;
        vx = 0.0f;
    }

    const float prevBottom = py + kBodyBottom;
    float nextPy = py + vy * dt;
    grounded = false;
    if (vy >= 0.0f) {
        const float nextBottom = nextPy + kBodyBottom;
        const int startRow = static_cast<int>(std::floor((prevBottom - 0.01f) / ts));
        const int endRow = static_cast<int>(std::floor((nextBottom - 0.01f) / ts));
        const int lx = static_cast<int>(std::floor((px + kBodyLeft) / ts));
        const int rx = static_cast<int>(std::floor((px + kBodyRight - 0.01f) / ts));
        std::optional<float> landedY;
        for (int row = startRow; row <= endRow && !landedY.has_value(); ++row) {
            const float tileTop = static_cast<float>(row) * ts;
            for (int x = lx; x <= rx; ++x) {
                const auto* cell = map.getCell(x, row);
                if (!cell) continue;
                const bool solidFloor = cell->isBlocked();
                const bool oneWayFloor = cell->isOneWayPlatform() && dropTicks == 0 && prevBottom <= tileTop + kOneWaySnapEps;
                if ((solidFloor || oneWayFloor) && nextBottom >= tileTop && (solidFloor || prevBottom <= tileTop + kOneWaySnapEps)) {
                    landedY = tileTop - kBodyBottom;
                    break;
                }
            }
        }
        if (landedY.has_value()) {
            nextPy = *landedY;
            if (phys.bouncePercent > 0 && std::abs(vy) >= kBounceMinSpeed) {
                vy = -vy * (static_cast<float>(phys.bouncePercent) / 100.0f);
                grounded = false;
            } else {
                vy = 0.0f;
                grounded = true;
                airJumps = 0;
                coyote = phys.coyoteTicks;
            }
        }
    } else if (vy < 0.0f) {
        const int topRow = static_cast<int>(std::floor((nextPy + kBodyTop) / ts));
        const int lx = static_cast<int>(std::floor((px + kBodyLeft) / ts));
        const int rx = static_cast<int>(std::floor((px + kBodyRight - 0.01f) / ts));
        bool hitCeil = false;
        for (int x = lx; x <= rx; ++x) {
            const auto* cell = map.getCell(x, topRow);
            if (cell && cell->isBlocked()) {
                hitCeil = true;
                break;
            }
        }
        if (hitCeil) {
            nextPy = static_cast<float>(topRow + 1) * ts - kBodyTop;
            vy = 0.0f;
        }
    }

    py = std::clamp(nextPy, -kBodyTop, maxPxY);
    if (py >= maxPxY && vy >= 0.0f) {
        vy = 0.0f;
        grounded = true;
        airJumps = 0;
        coyote = phys.coyoteTicks;
    } else if (!grounded && !onLadder && vy >= 0.0f && isGroundedSideView(map, px, py, dropTicks)) {
        grounded = true;
        airJumps = 0;
        coyote = phys.coyoteTicks;
    }

    KinematicBody next;
    next.vx = vx;
    next.vy = vy;
    next.altitudePx = 0.0f;
    next.grounded = grounded;
    next.onLadder = onLadder;
    next.coyoteTicksLeft = coyote;
    next.jumpBufferTicksLeft = jumpBuf;
    next.airJumpsUsed = airJumps;
    next.dropThroughTicks = dropTicks;
    next.inputX = ix;
    next.inputY = iy;
    next.inputHoldTicks = hold;
    return {px, py, next};
}

KinematicBody stepBeltZBody(const game::PhysicsDefinition& phys, float dt, const KinematicBody& initial) {
    int coyote = initial.grounded ? phys.coyoteTicks : std::max(0, initial.coyoteTicksLeft - 1);
    int jumpBuf = std::max(0, initial.jumpBufferTicksLeft - 1);
    int airJumps = initial.grounded ? 0 : initial.airJumpsUsed;
    float vy = initial.vy;
    float alt = initial.altitudePx;
    bool grounded = initial.grounded;

    if (jumpBuf > 0) {
        if (grounded || coyote > 0) {
            vy = phys.jumpVelocityPxPerSec;
            grounded = false;
            coyote = 0;
            jumpBuf = 0;
        } else if (airJumps < phys.maxAirJumps) {
            vy = phys.jumpVelocityPxPerSec;
            grounded = false;
            ++airJumps;
            jumpBuf = 0;
        }
    }

    if (!grounded || vy > 0.0f) {
        vy = std::max(vy - phys.gravityPxPerSec2 * dt, -phys.maxFallSpeedPxPerSec);
        alt += vy * dt;
        if (alt <= 0.0f) {
            alt = 0.0f;
            if (phys.bouncePercent > 0 && std::abs(vy) >= kBounceMinSpeed) {
                vy = -vy * (static_cast<float>(phys.bouncePercent) / 100.0f);
                grounded = false;
            } else {
                vy = 0.0f;
                grounded = true;
                airJumps = 0;
                coyote = phys.coyoteTicks;
            }
        }
    }

    KinematicBody next = initial;
    next.vx = approachZero(initial.vx, phys.groundFrictionPxPerSec2 * dt);
    next.vy = vy;
    next.altitudePx = alt;
    next.grounded = grounded;
    next.coyoteTicksLeft = coyote;
    next.jumpBufferTicksLeft = jumpBuf;
    next.airJumpsUsed = airJumps;
    next.inputHoldTicks = std::max(0, initial.inputHoldTicks - 1);
    return next;
}

} // namespace

const game::PhysicsDefinition* activePhysics(const WorldSimulation& sim) {
    if (!sim.modules.isEnabled(OptionalModule::KINEMATIC_PHYSICS)) return nullptr;
    const auto& opt = sim.game.definition().physics;
    if (!opt.has_value() || opt->mode == game::PhysicsMode::TOP_DOWN) return nullptr;
    return &(*opt);
}

void setKinematicInput(WorldSimulation& sim, std::string_view characterId, float inputX, float inputY) {
    if (!activePhysics(sim)) return;
    const std::string key = "p:" + std::string(characterId);
    auto cur = sim.physicsBodies.contains(key) ? sim.physicsBodies[key] : KinematicBody{};
    const int hold = std::max(2, sim.game.definition().tickRateHz() / 10);
    cur.inputX = std::clamp(inputX, -1.0f, 1.0f);
    cur.inputY = std::clamp(inputY, -1.0f, 1.0f);
    cur.inputHoldTicks = hold;
    sim.physicsBodies[key] = cur;
}

void requestKinematicJump(WorldSimulation& sim, std::string_view characterId, bool dropThrough) {
    const auto* phys = activePhysics(sim);
    if (!phys) return;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    const auto& player = pit->second;
    const std::string key = "p:" + cid;
    KinematicBody cur;
    auto bit = sim.physicsBodies.find(key);
    if (bit != sim.physicsBodies.end()) {
        cur = bit->second;
    } else {
        cur.altitudePx = player.position.altitudePx;
    }

    if (dropThrough && phys->mode == game::PhysicsMode::SIDE_VIEW && cur.grounded) {
        auto mit = sim.maps.find(player.position.mapId);
        const map::MapDefinition* map = mit != sim.maps.end() ? &mit->second : nullptr;
        const int ts = map ? map->tileSize : 32;
        const int feetY = static_cast<int>(std::floor((player.position.pixelY + kBodyBottom + 1.0f) / static_cast<float>(ts)));
        const int lx = static_cast<int>(std::floor((player.position.pixelX + kBodyLeft) / static_cast<float>(ts)));
        const int rx = static_cast<int>(std::floor((player.position.pixelX + kBodyRight - 0.01f) / static_cast<float>(ts)));
        bool onOneWay = false;
        if (map) {
            for (int tx = lx; tx <= rx; ++tx) {
                const auto* cell = map->getCell(tx, feetY);
                if (cell && cell->isOneWayPlatform()) {
                    onOneWay = true;
                    break;
                }
            }
        }
        if (onOneWay) {
            cur.dropThroughTicks = std::max(3, sim.game.definition().tickRateHz() / 3);
            cur.grounded = false;
            cur.vy = 40.0f;
            cur.coyoteTicksLeft = 0;
            sim.physicsBodies[key] = cur;
            return;
        }
    }
    cur.jumpBufferTicksLeft = std::max(1, phys->jumpBufferTicks);
    sim.physicsBodies[key] = cur;
}

bool applyKinematicImpulse(WorldSimulation& sim, std::string_view entityKey, float vx, float vy) {
    const auto* phys = activePhysics(sim);
    if (!phys || !std::isfinite(vx) || !std::isfinite(vy)) return false;
    const auto key = resolvePhysicsKey(sim, entityKey);
    if (!key.has_value()) return false;
    auto cur = sim.physicsBodies.contains(*key) ? sim.physicsBodies[*key] : KinematicBody{};
    const bool launched = (phys->mode == game::PhysicsMode::SIDE_VIEW) ? (vy < 0.0f) : (vy > 0.0f);
    cur.vx += vx;
    cur.vy += vy;
    if (launched) {
        cur.grounded = false;
        cur.coyoteTicksLeft = 0;
    }
    sim.physicsBodies[*key] = cur;
    return true;
}

std::optional<KinematicBody> kinematicBodyOf(const WorldSimulation& sim, std::string_view entityKey) {
    const auto resolved = resolvePhysicsKey(sim, entityKey);
    const std::string key = resolved.has_value() ? *resolved : std::string(entityKey);
    auto it = sim.physicsBodies.find(key);
    if (it == sim.physicsBodies.end()) return std::nullopt;
    return it->second;
}

void stepKinematicPhysics(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    const auto* phys = activePhysics(sim);
    if (!phys) return;
    const float dt = 1.0f / static_cast<float>(std::max(1, sim.game.definition().tickRateHz()));
    const auto& lifeId = sim.game.lifeVitalId();

    std::vector<std::string> deadKeys;
    for (const auto& [key, _] : sim.physicsBodies) {
        if (key.starts_with("p:")) {
            auto pit = sim.players.find(key.substr(2));
            if (pit == sim.players.end() || !pit->second.isAlive(lifeId)) deadKeys.push_back(key);
        } else if (key.starts_with("n:")) {
            const std::string_view raw = std::string_view(key).substr(2);
            bool alive = false;
            for (const auto& [__, list] : sim.mapNpcs) {
                for (const auto& npc : list) {
                    if (npc.instanceId == raw && npc.isAlive()) { alive = true; break; }
                }
                if (alive) break;
            }
            if (!alive) deadKeys.push_back(key);
        } else {
            deadKeys.push_back(key);
        }
    }
    for (const auto& dk : deadKeys) sim.physicsBodies.erase(dk);

    if (phys->mode == game::PhysicsMode::SIDE_VIEW) {
        std::vector<std::string> playerIds;
        playerIds.reserve(sim.players.size());
        for (const auto& [pid, _] : sim.players) playerIds.push_back(pid);

        for (const auto& pid : playerIds) {
            auto pit = sim.players.find(pid);
            if (pit == sim.players.end() || !pit->second.isAlive(lifeId)) continue;
            auto player = pit->second;
            auto mit = sim.maps.find(player.position.mapId);
            if (mit == sim.maps.end()) continue;
            const auto& map = mit->second;
            const std::string key = "p:" + pid;
            KinematicBody body;
            auto bit = sim.physicsBodies.find(key);
            if (bit != sim.physicsBodies.end()) {
                body = bit->second;
            } else {
                body.grounded = isGroundedSideView(map, player.position.pixelX, player.position.pixelY, 0);
            }
            auto [nx, ny, nextBody] = stepSideViewBody(map, *phys, dt, player.position.pixelX, player.position.pixelY, body);
            sim.physicsBodies[key] = nextBody;
            if (nx != player.position.pixelX || ny != player.position.pixelY) {
                const int ts = map.tileSize;
                const int tx = std::clamp(static_cast<int>(std::floor((nx + static_cast<float>(ts) * 0.5f) / static_cast<float>(ts))), 0, map.width - 1);
                const int ty = std::clamp(static_cast<int>(std::floor((ny + static_cast<float>(ts) * 0.5f) / static_cast<float>(ts))), 0, map.height - 1);
                auto dir = player.position.direction;
                if (nextBody.inputX < -0.1f) dir = spatial::Direction::LEFT;
                else if (nextBody.inputX > 0.1f) dir = spatial::Direction::RIGHT;
                player.position.tileX = tx;
                player.position.tileY = ty;
                player.position.pixelX = nx;
                player.position.pixelY = ny;
                player.position.direction = dir;
                player.position.altitudePx = 0.0f;
                sim.players[pid] = player;
                out.push_back(ev::PlayerMoved{player, map.id, map.id});
                out.push_back(ev::CharacterUpdated{player});
            }
        }

        std::vector<std::string> npcKeys;
        for (const auto& [k, _] : sim.physicsBodies) {
            if (k.starts_with("n:")) npcKeys.push_back(k);
        }
        for (const auto& key : npcKeys) {
            const std::string_view rawId = std::string_view(key).substr(2);
            const auto body = sim.physicsBodies[key];
            for (auto& [mapId, list] : sim.mapNpcs) {
                auto mit = sim.maps.find(mapId);
                if (mit == sim.maps.end()) continue;
                const auto& map = mit->second;
                bool found = false;
                for (auto& npc : list) {
                    if (npc.instanceId != rawId || !npc.isAlive()) continue;
                    const float sx = npc.bodyX(map.tileSize);
                    const float sy = npc.bodyY(map.tileSize);
                    auto [nx, ny, nextBody] = stepSideViewBody(map, *phys, dt, sx, sy, body);
                    sim.physicsBodies[key] = nextBody;
                    if (nx != sx || ny != sy) {
                        const int ts = map.tileSize;
                        npc.tileX = std::clamp(static_cast<int>(std::floor((nx + static_cast<float>(ts) * 0.5f) / static_cast<float>(ts))), 0, map.width - 1);
                        npc.tileY = std::clamp(static_cast<int>(std::floor((ny + static_cast<float>(ts) * 0.5f) / static_cast<float>(ts))), 0, map.height - 1);
                        npc.subPixel = true;
                        npc.pixelX = nx;
                        npc.pixelY = ny;
                        npc.altitudePx = 0.0f;
                        out.push_back(ev::NpcUpdated{npc});
                    }
                    found = true;
                    break;
                }
                if (found) break;
            }
        }
    } else {
        std::vector<std::string> allKeys;
        allKeys.reserve(sim.physicsBodies.size());
        for (const auto& [k, _] : sim.physicsBodies) allKeys.push_back(k);
        for (const auto& key : allKeys) {
            auto bit = sim.physicsBodies.find(key);
            if (bit == sim.physicsBodies.end()) continue;
            const auto next = stepBeltZBody(*phys, dt, bit->second);
            if (key.starts_with("p:")) {
                const std::string pid = key.substr(2);
                auto pit = sim.players.find(pid);
                if (pit == sim.players.end()) continue;
                sim.physicsBodies[key] = next;
                if (next.altitudePx != pit->second.position.altitudePx) {
                    pit->second.position.altitudePx = next.altitudePx;
                    out.push_back(ev::PlayerMoved{pit->second, pit->second.position.mapId, pit->second.position.mapId});
                    out.push_back(ev::CharacterUpdated{pit->second});
                }
            } else if (key.starts_with("n:")) {
                const std::string_view rawId = std::string_view(key).substr(2);
                bool removed = false;
                for (auto& [_, list] : sim.mapNpcs) {
                    bool found = false;
                    for (auto& npc : list) {
                        if (npc.instanceId != rawId || !npc.isAlive()) continue;
                        if (next.altitudePx != npc.altitudePx) {
                            npc.altitudePx = next.altitudePx;
                            out.push_back(ev::NpcUpdated{npc});
                        }
                        if (next.grounded && next.altitudePx == 0.0f && next.vy == 0.0f && next.vx == 0.0f) {
                            sim.physicsBodies.erase(key);
                            removed = true;
                        }
                        found = true;
                        break;
                    }
                    if (found) break;
                }
                if (!removed) sim.physicsBodies[key] = next;
            }
        }
    }
}

} // namespace morgana::domain::sim
