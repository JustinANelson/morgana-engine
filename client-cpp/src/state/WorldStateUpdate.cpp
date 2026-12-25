#include "state/WorldState.hpp"
#include "state/WorldStateHelpers.hpp"
#include "state/ProjectileKinematics.hpp"
#include "world/MapData.hpp"

namespace morgana::state {

using namespace detail;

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
        {
            const float ad = pe.targetAltitudePx - pe.visAltitudePx;
            pe.visAltitudePx = (std::abs(ad) > 96.0f) ? pe.targetAltitudePx : (pe.visAltitudePx + ad * std::min(1.0f, dt * 24.0f));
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
        const float ad = ne.targetAltitudePx - ne.visAltitudePx;
        ne.visAltitudePx = (std::abs(ad) > 96.0f) ? ne.targetAltitudePx : (ne.visAltitudePx + ad * std::min(1.0f, dt * 24.0f));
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
        if (pr.free && !stepFreeProjectileLocal(pr, dt, tickRateHz)) {
            it = projectiles.erase(it);
            continue;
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

void WorldState::pruneBlockedProjectiles(const world::MapDefinition& map) {
    if (map.width <= 0 || map.height <= 0 || projectiles.empty()) return;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    for (auto it = projectiles.begin(); it != projectiles.end();) {
        const auto& pr = it->second;
        if (pr.free) {
            const int tx = static_cast<int>(std::floor(pr.px / ts));
            const int ty = static_cast<int>(std::floor(pr.py / ts));
            if (tx < 0 || ty < 0 || tx >= map.width || ty >= map.height) {
                it = projectiles.erase(it);
                continue;
            }
            if (const auto* cell = map.cellAt(tx, ty); cell && cell->blocked) {
                it = projectiles.erase(it);
                continue;
            }
        }
        ++it;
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
