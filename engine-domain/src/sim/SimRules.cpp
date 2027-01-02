#include "morgana/domain/sim/SimRules.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::domain::sim {

namespace {

constexpr double kPi = 3.14159265358979323846;

double normalizeAnglePi(double rad) noexcept {
    while (rad > kPi) rad -= 2.0 * kPi;
    while (rad < -kPi) rad += 2.0 * kPi;
    return rad;
}

} // namespace

EnemyLevelTier LevelOffsetRules::tier(int playerLevel, int npcLevel) noexcept {
    const int diff = npcLevel - playerLevel;
    if (diff <= -3) return EnemyLevelTier::GREEN;
    if (diff <= 2) return EnemyLevelTier::WHITE;
    if (diff <= 9) return EnemyLevelTier::RED;
    return EnemyLevelTier::BLACK;
}

int LevelOffsetRules::xpPercent(int playerLevel, int npcLevel) noexcept {
    if (npcLevel == playerLevel) return 200;
    return enemyLevelTierXpPercent(tier(playerLevel, npcLevel));
}

int64_t LevelOffsetRules::scaleXp(int64_t baseXp, int playerLevel, int npcLevel) noexcept {
    if (baseXp <= 0) return 0;
    const int pct = xpPercent(playerLevel, npcLevel);
    return std::max<int64_t>(1, (baseXp * pct) / 100);
}

int LevelOffsetRules::scalePlayerDamageToNpc(int baseDamage, int playerLevel, int npcLevel) noexcept {
    if (baseDamage <= 0) return 0;
    const int over = (npcLevel - playerLevel) - 3;
    if (over <= 0) return baseDamage;
    const int pct = std::max(15, 100 - over * 8);
    return std::max(1, (baseDamage * pct) / 100);
}

int LevelOffsetRules::scaleNpcDamageToPlayer(int baseDamage, int playerLevel, int npcLevel) noexcept {
    if (baseDamage <= 0) return 0;
    const int over = (npcLevel - playerLevel) - 3;
    if (over <= 0) return baseDamage;
    const int pct = std::min(300, 100 + over * 15);
    return std::max(1, (baseDamage * pct) / 100);
}

float MovementRules::normalStepPixels(int tickRateHz) noexcept {
    return kNormalStepPixels * 20.0f / static_cast<float>(std::max(1, tickRateHz));
}

float MovementRules::maxStepPixels(int tickRateHz) noexcept {
    return kSubTileMaxStepPixels * 20.0f / static_cast<float>(std::max(1, tickRateHz));
}

StepLimitResult MovementRules::limitStep(
    float dx,
    float dy,
    std::optional<int> sprintSpeedPercent,
    bool hasStamina,
    int baseStepPercent,
    int tickRateHz
) noexcept {
    const float maxStep = maxStepPixels(tickRateHz);
    if (!sprintSpeedPercent.has_value()) {
        return StepLimitResult{std::clamp(dx, -maxStep, maxStep), std::clamp(dy, -maxStep, maxStep), false};
    }
    const float magnitude = std::hypot(dx, dy);
    if (magnitude <= 0.0f) return StepLimitResult{dx, dy, false};
    const float normal = normalStepPixels(tickRateHz) * static_cast<float>(baseStepPercent) / 100.0f;
    const bool wantsSprint = magnitude > normal * kSprintDetectFactor;
    const bool sprinting = wantsSprint && hasStamina;
    const float allowed = sprinting ? (normal * static_cast<float>(*sprintSpeedPercent) / 100.0f) : normal;
    const float scale = magnitude > allowed ? (allowed / magnitude) : 1.0f;
    return StepLimitResult{dx * scale, dy * scale, sprinting};
}

int MovementRules::minStepTicks(spatial::MovementMode mode, int tickRateHz) noexcept {
    if (mode == spatial::MovementMode::SUB_TILE) {
        return kSubTileMinStepTicks;
    }
    const int hz = std::max(1, tickRateHz);
    return std::max(kGridMinStepTicks, (kGridMinStepTicks * hz + 19) / 20);
}

bool MovementRules::isTooSoon(int64_t lastMoveTick, int64_t currentTick, spatial::MovementMode mode, int tickRateHz) noexcept {
    return lastMoveTick > 0 && (currentTick - lastMoveTick) < minStepTicks(mode, tickRateHz);
}

FreeProjectileStep advanceFreeProjectileKinematics(
    const entity::MapProjectile& proj,
    std::optional<std::pair<float, float>> targetPos
) noexcept {
    if (proj.accel == 0.0f && proj.turnRateRad == 0.0f && proj.waveAmp == 0.0f && proj.homingTargetId.empty()) {
        return FreeProjectileStep{
            proj.px + proj.vx,
            proj.py + proj.vy,
            proj.vx,
            proj.vy,
            std::hypot(proj.vx, proj.vy),
            proj.ageTicks
        };
    }

    float speed = std::hypot(proj.vx, proj.vy);
    double heading = std::atan2(static_cast<double>(proj.vy), static_cast<double>(proj.vx));

    if (proj.accel != 0.0f) {
        speed = std::clamp(speed + proj.accel, 0.25f, 64.0f);
    }
    if (proj.turnRateRad != 0.0f) {
        heading += static_cast<double>(proj.turnRateRad);
    }
    if (!proj.homingTargetId.empty() && proj.homingTurnRad > 0.0f && targetPos.has_value()) {
        const double maxTurn = static_cast<double>(std::clamp(proj.homingTurnRad, 0.0f, 0.7854f));
        const double desired = std::atan2(
            static_cast<double>(targetPos->second - proj.py),
            static_cast<double>(targetPos->first - proj.px)
        );
        const double delta = normalizeAnglePi(desired - heading);
        heading += std::clamp(delta, -maxTurn, maxTurn);
    }

    const float nvx = static_cast<float>(std::cos(heading) * static_cast<double>(speed));
    const float nvy = static_cast<float>(std::sin(heading) * static_cast<double>(speed));
    const int nextAge = proj.ageTicks + 1;
    float stepDx = nvx;
    float stepDy = nvy;
    if (proj.waveAmp != 0.0f && proj.waveFreq != 0.0f) {
        const double waveVel = std::cos(static_cast<double>(nextAge) * static_cast<double>(proj.waveFreq)) *
                               static_cast<double>(proj.waveAmp);
        stepDx = static_cast<float>(static_cast<double>(nvx) + (-std::sin(heading)) * waveVel);
        stepDy = static_cast<float>(static_cast<double>(nvy) + std::cos(heading) * waveVel);
    }
    return FreeProjectileStep{
        proj.px + stepDx,
        proj.py + stepDy,
        nvx,
        nvy,
        std::hypot(stepDx, stepDy),
        nextAge
    };
}

bool characterIsFlying(const entity::CharacterState& ch) noexcept {
    for (const auto& st : ch.statusEffects) {
        if (st.type == stats::StatusEffectType::FLY) return true;
    }
    return false;
}

int characterReflectPercent(const entity::CharacterState& ch) noexcept {
    int best = 0;
    for (const auto& st : ch.statusEffects) {
        if (st.type == stats::StatusEffectType::REFLECT) {
            best = std::max(best, st.magnitude);
        }
    }
    return std::clamp(best, 0, 100);
}

} // namespace morgana::domain::sim
