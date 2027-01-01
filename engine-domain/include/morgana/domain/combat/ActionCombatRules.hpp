#pragma once

#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::combat {

struct ActionState {
    int setId = 0;
    int skillId = 0;
    int64_t start = 0;
    int done = -1;
    bool hit = false;
    std::set<std::string> hits;
    std::map<int, int> groupCounts;
    int freeze = 0;
    double fx = 0.0;
    double fy = 1.0;
    std::optional<std::string> bufferedToken = std::nullopt;
    int64_t bufferedAt = 0;
    double bufferedAimX = 0.0;
    double bufferedAimY = 0.0;
    bool bufferedAimSet = false;
    std::map<int, int64_t> cooldowns;
    int64_t holdUntil = 0;
    int movedTo = -1;
    double aimX = 0.0;
    double aimY = 0.0;
    bool aimSet = false;
    double leapX = 0.0;
    double leapY = 0.0;
    bool leapSet = false;
    int momentum = 0;
    int64_t momentumExpires = 0;
    int64_t momentumFrom = -1;
    int64_t empoweredUntil = 0;
    bool electrified = false;
    int64_t armRolledFor = -1;
    int64_t armReadyAt = 0;

    bool idle() const noexcept { return skillId == 0; }
    bool operator==(const ActionState&) const = default;
};

struct ActionCombatRules {
    static constexpr int kTargetRadius = game::GameplayTuning::kDefaultActionTargetRadiusPixels;
    static constexpr int kDefaultWindow = 8;
    static constexpr int kComboGrace = 20;

    static const content::WeaponSetDefinition* chooseSet(const std::map<int, content::WeaponSetDefinition>& sets,
                                                         int classId,
                                                         int level,
                                                         std::string_view equippedWeaponType = "");

    static std::vector<std::string> tokenFallbacks(std::string_view token);

    static const content::ComboEdge* findEdge(const content::WeaponSetDefinition& set,
                                              int fromSkillId,
                                              std::string_view token,
                                              std::optional<bool> hit);

    static const content::ComboEntry* findEntry(const content::WeaponSetDefinition& set,
                                                std::string_view token);

    static int skillLength(const content::ActionSkillDefinition& skill) noexcept {
        return skill.startupTicks + skill.activeTicks + skill.recoveryTicks;
    }

    static int cancelTick(const content::ActionSkillDefinition& skill) noexcept {
        return skill.cancelFromTick.value_or(skill.startupTicks + skill.activeTicks);
    }

    static std::vector<item::ItemDefinition> itemsGrantingSkill(const std::map<int, item::ItemDefinition>& items,
                                                                const entity::CharacterState& player,
                                                                int skillId);

    static std::pair<double, double> facingVector(spatial::Direction direction) noexcept;
    static std::optional<std::pair<double, double>> aimVector(double fromX, double fromY, double toX, double toY) noexcept;
    static spatial::Direction nearestDirection(double fx, double fy) noexcept;

    static bool inShape(const content::SkillHitbox& hb,
                        double cx, double cy,
                        double fx, double fy,
                        double tx, double ty,
                        int targetRadius = kTargetRadius) noexcept;

    static int reachTiles(const content::SkillHitbox& hb,
                          int tileSize,
                          int targetRadius = kTargetRadius) noexcept;

    static bool hasArmor(const content::ActionSkillDefinition& skill,
                         int tick,
                         content::SkillArmorType type) noexcept;

    static bool inGuardArc(int arcDegrees,
                           double cx, double cy,
                           double fx, double fy,
                           double sx, double sy) noexcept;
};

} // namespace morgana::domain::combat
