#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace morgana::domain::sim {

enum class EnemyLevelTier {
    GREEN,
    WHITE,
    RED,
    BLACK
};

constexpr std::string_view enemyLevelTierColorHex(EnemyLevelTier t) noexcept {
    switch (t) {
        case EnemyLevelTier::GREEN: return "86EFAC";
        case EnemyLevelTier::WHITE: return "FFFFFF";
        case EnemyLevelTier::RED: return "F87171";
        case EnemyLevelTier::BLACK: return "111827";
    }
    return "FFFFFF";
}

constexpr int enemyLevelTierXpPercent(EnemyLevelTier t) noexcept {
    switch (t) {
        case EnemyLevelTier::GREEN: return 20;
        case EnemyLevelTier::WHITE: return 100;
        case EnemyLevelTier::RED: return 150;
        case EnemyLevelTier::BLACK: return 200;
    }
    return 100;
}

struct LevelOffsetRules {
    static EnemyLevelTier tier(int playerLevel, int npcLevel) noexcept;
    static int xpPercent(int playerLevel, int npcLevel) noexcept;
    static int64_t scaleXp(int64_t baseXp, int playerLevel, int npcLevel) noexcept;
    static int scalePlayerDamageToNpc(int baseDamage, int playerLevel, int npcLevel) noexcept;
    static int scaleNpcDamageToPlayer(int baseDamage, int playerLevel, int npcLevel) noexcept;
};

struct StepLimitResult {
    float dx = 0.0f;
    float dy = 0.0f;
    bool sprinting = false;
};

struct MovementRules {
    static constexpr int kGridMinStepTicks = 2;
    static constexpr int kSubTileMinStepTicks = 1;
    static constexpr float kNormalStepPixels = 8.0f;
    static constexpr float kSprintDetectFactor = 1.05f;
    static constexpr float kSubTileMaxStepPixels = 16.0f;

    static float normalStepPixels(int tickRateHz = 20) noexcept;
    static float maxStepPixels(int tickRateHz = 20) noexcept;
    static StepLimitResult limitStep(
        float dx,
        float dy,
        std::optional<int> sprintSpeedPercent,
        bool hasStamina,
        int baseStepPercent = 100,
        int tickRateHz = 20
    ) noexcept;
    static int minStepTicks(spatial::MovementMode mode, int tickRateHz = 20) noexcept;
    static bool isTooSoon(int64_t lastMoveTick, int64_t currentTick, spatial::MovementMode mode, int tickRateHz = 20) noexcept;
};

struct FreeProjectileStep {
    float nx = 0.0f;
    float ny = 0.0f;
    float nvx = 0.0f;
    float nvy = 0.0f;
    float stepDist = 0.0f;
    int nextAgeTicks = 0;
};

FreeProjectileStep advanceFreeProjectileKinematics(
    const entity::MapProjectile& proj,
    std::optional<std::pair<float, float>> targetPos
) noexcept;

struct SwarmEntity {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.sim.SwarmEntity"; }

    int id = 0;
    std::string kind;
    int spriteId = 0;
    float x = 0.0f;
    float y = 0.0f;
    int hp = 0;
    int maxHp = 0;
    float speedTilesPerSec = 0.0f;
    int damage = 0;
    float radiusTiles = 0.35f;
    int64_t nextContactTick = 0;

    bool operator==(const SwarmEntity&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &SwarmEntity::id),
            schema::field("kind", &SwarmEntity::kind),
            schema::field("spriteId", &SwarmEntity::spriteId),
            schema::field("x", &SwarmEntity::x),
            schema::field("y", &SwarmEntity::y),
            schema::field("hp", &SwarmEntity::hp),
            schema::field("maxHp", &SwarmEntity::maxHp),
            schema::field("speedTilesPerSec", &SwarmEntity::speedTilesPerSec),
            schema::field("damage", &SwarmEntity::damage),
            schema::field("radiusTiles", &SwarmEntity::radiusTiles),
            schema::field("nextContactTick", &SwarmEntity::nextContactTick)
        );
    }
};

bool characterIsFlying(const entity::CharacterState& ch) noexcept;
int characterReflectPercent(const entity::CharacterState& ch) noexcept;

} // namespace morgana::domain::sim
