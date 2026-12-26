#include "app/AppContext.hpp"

#include "core/SkillAim.hpp"

std::unordered_map<std::string, std::string> AppContext::computeAimParams(
    const std::string& token,
    int skillId,
    const float* explicitAimX,
    const float* explicitAimY
) {
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float px = (localTileX + 0.5f) * ts;
    const float py = (localTileY + 0.5f) * ts;
    float aimX = px;
    float aimY = py;
    bool aimed = false;
    if (explicitAimX != nullptr && explicitAimY != nullptr) {
        aimX = *explicitAimX;
        aimY = *explicitAimY;
        aimed = true;
    } else if (rightStickAimActive) {
        aimX = rightStickAimWx;
        aimY = rightStickAimWy;
        aimed = true;
    }

    struct AimCand {
        std::string id;
        float x;
        float y;
        float hpFrac;
    };
    std::vector<AimCand> cands;
    cands.reserve(worldState.npcs.size());
    for (const auto& [nid, ne] : worldState.npcs) {
        if (!isHostileNpc(ne)) continue;
        cands.push_back({
            nid,
            (ne.visX + 0.5f) * ts,
            (ne.visY + 0.5f) * ts,
            static_cast<float>(ne.hp) / static_cast<float>(std::max(1, ne.maxHp))
        });
    }

    const world::ActionSkillSummary* skillDef = nullptr;
    if (skillId > 0) {
        if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
            skillDef = &sit->second;
        }
    }

    // Twin-stick play: the attack goes exactly where the stick points, but a skill needs a spot, and a stick has no distance.
    const std::uint64_t aimNowMs = SDL_GetTicks();
    const bool ground = skillDef && skillDef->groundTarget;
    const bool isSkill = token != "SPACE" && skillId > 0 && explicitAimX == nullptr;
    if (game.ui.twinStickAim && isSkill && twinStick.hasRecentAim(aimNowMs)) {
        if (!touchControlsVisible && !gamepadActive && hasMousePos && twinStick.hasAimWorld) {
            aimX = twinStick.aimWorldX;
            aimY = twinStick.aimWorldY;
            aimed = true;
        } else {
            std::vector<core::AimPoint> enemies;
            for (const auto& c : cands) enemies.push_back({c.x, c.y});
            if (map.moral == "ARENA" || map.moral == "OPEN_PVP") {
                static const std::vector<std::string> kAlone;
                const auto& squad = worldState.party.has_value() ? worldState.party->memberCharacterIds : kAlone;
                for (const auto& [pid, pe] : worldState.players) {
                    if (pid == worldState.localCharacterId || pe.hp <= 0 || std::find(squad.begin(), squad.end(), pid) != squad.end()) continue;
                    enemies.push_back({(pe.visX + 0.5f) * ts, (pe.visY + 0.5f) * ts});
                }
            }
            const float reach = ground ? std::max(96.0f, skillDef->maxRangePixels) : 320.0f;
            const auto spot = core::aimAssist({px, py}, twinStick.lastAimDirX, twinStick.lastAimDirY, reach, ground ? 35.0f : 20.0f,
                                              ground ? skillDef->radiusPixels : 0.0f, enemies);
            if (spot) {
                aimX = spot->x;
                aimY = spot->y;
                aimed = true;
            }
        }
    }

    if (!aimed && skillDef && skillDef->groundTarget && !cands.empty()) {
        const float reach = std::max(96.0f, skillDef->maxRangePixels);
        const float rad = std::max(32.0f, skillDef->radiusPixels);
        float bestScore = -1e9f;
        for (const auto& seed : cands) {
            if (std::hypot(seed.x - px, seed.y - py) > reach + rad * 0.5f) continue;
            int count = 0;
            float sumX = 0.0f, sumY = 0.0f;
            for (const auto& m : cands) {
                if (std::hypot(m.x - seed.x, m.y - seed.y) <= rad) {
                    sumX += m.x;
                    sumY += m.y;
                    ++count;
                }
            }
            if (count > 0) {
                const float cx = sumX / static_cast<float>(count);
                const float cy = sumY / static_cast<float>(count);
                const float score = static_cast<float>(count) * 100.0f -
                    (std::hypot(cx - px, cy - py) / std::max(1.0f, reach)) * 20.0f;
                if (score > bestScore) {
                    bestScore = score;
                    aimX = cx;
                    aimY = cy;
                    aimed = true;
                }
            }
        }
    }

    if (!aimed && game.ui.twinStickAim && twinStick.hasRecentAim(aimNowMs)) {
        const float dist = ground ? std::max(96.0f, skillDef->maxRangePixels * 0.65f) : 180.0f;
        aimX = px + twinStick.lastAimDirX * dist;
        aimY = py + twinStick.lastAimDirY * dist;
        aimed = true;
    }
    if (!aimed && !cands.empty()) {
        constexpr float AUTO_RANGE = 224.0f;
        constexpr float LOCK_KEEP = 1.15f;
        float nearestDist = 1e9f;
        for (const auto& c : cands) {
            nearestDist = std::min(nearestDist, std::hypot(c.x - px, c.y - py));
        }
        if (!selectedTargetId.empty()) {
            for (const auto& c : cands) {
                if (c.id == selectedTargetId) {
                    const float selDist = std::hypot(c.x - px, c.y - py);
                    const bool closeOverride = (nearestDist <= 96.0f && selDist > nearestDist + 48.0f);
                    if (selDist <= AUTO_RANGE * LOCK_KEEP && !closeOverride) {
                        aimX = c.x;
                        aimY = c.y;
                        aimed = true;
                    }
                    break;
                }
            }
        }
        if (!aimed) {
            float bestVal = -1e9f;
            std::string bestId;
            for (const auto& c : cands) {
                const float dist = std::hypot(c.x - px, c.y - py);
                if (dist > AUTO_RANGE) continue;
                const float nearScore = 100.0f - std::clamp(dist / AUTO_RANGE, 0.0f, 1.0f) * 85.0f;
                const float val = nearScore + (c.hpFrac < 0.35f ? 6.0f : 0.0f);
                if (val > bestVal) {
                    bestVal = val;
                    bestId = c.id;
                    aimX = c.x;
                    aimY = c.y;
                    aimed = true;
                }
            }
            if (aimed) selectedTargetId = bestId;
        }
    }

    if (aimed) {
        const float adx = aimX - px;
        const float ady = aimY - py;
        if (game.ui.twinStickAim) {
            faceToward(aimX / ts - 0.5f, aimY / ts - 0.5f);
        } else if (std::abs(adx) > std::abs(ady)) {
            localDir = (adx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
        } else if (std::abs(ady) > 1.0f) {
            localDir = (ady < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
        }
    } else {
        float dx = 0.0f, dy = 0.0f;
        switch (localDir) {
            case protocol::Direction::UP: dy = -1.0f; break;
            case protocol::Direction::DOWN: dy = 1.0f; break;
            case protocol::Direction::LEFT: dx = -1.0f; break;
            case protocol::Direction::RIGHT: dx = 1.0f; break;
            case protocol::Direction::UP_LEFT: dx = -0.7071f; dy = -0.7071f; break;
            case protocol::Direction::UP_RIGHT: dx = 0.7071f; dy = -0.7071f; break;
            case protocol::Direction::DOWN_LEFT: dx = -0.7071f; dy = 0.7071f; break;
            case protocol::Direction::DOWN_RIGHT: dx = 0.7071f; dy = 0.7071f; break;
        }
        aimX += dx * 96.0f;
        aimY += dy * 96.0f;
    }
    return {
        {"token", token},
        {"aimX", std::to_string(static_cast<int>(std::round(aimX)))},
        {"aimY", std::to_string(static_cast<int>(std::round(aimY)))}
    };
}
