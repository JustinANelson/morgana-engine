#include "morgana/domain/game/GameProgressionRules.hpp"

#include <algorithm>
#include <climits>

namespace morgana::domain::game {

int SkillMasteryConfig::levelGapPercent(int playerLevel, int targetLevel) const noexcept {
    const int gap = targetLevel - playerLevel;
    if (gap >= 0) return 100 + std::min(gap * levelGapBonusPercentPerLevel, std::max(0, maxLevelGapBonusPercent));
    const int below = -gap;
    if (trivialLevelGap > 0 && below >= trivialLevelGap) return 0;
    return std::max(0, 100 - below * levelGapPenaltyPercentPerLevel);
}

int SkillMasteryConfig::damageProgress(int damageDealt, int targetMaxLife, int playerLevel, int targetLevel) const noexcept {
    if (damageDealt <= 0 || targetMaxLife <= 0) return 0;
    const int gapPct = levelGapPercent(playerLevel, targetLevel);
    if (gapPct <= 0) return 0;
    const int64_t num = static_cast<int64_t>(damageDealt) * static_cast<int64_t>(progressPerTargetLife) * static_cast<int64_t>(gapPct);
    const int64_t den = static_cast<int64_t>(targetMaxLife) * 100LL;
    return static_cast<int>(std::clamp(num / den, int64_t(1), static_cast<int64_t>(INT_MAX)));
}

const LifeskillDefinition* LifeskillMasteryConfig::findLifeskill(std::string_view id) const noexcept {
    for (const auto& ls : lifeskills) {
        if (ls.id == id) return &ls;
    }
    return nullptr;
}

std::optional<std::pair<const LifeskillDefinition*, const LifeskillBranchDefinition*>>
LifeskillMasteryConfig::findBranchWithParent(std::string_view branchId) const noexcept {
    for (const auto& ls : lifeskills) {
        for (const auto& b : ls.branches) {
            if (b.id == branchId) return std::make_pair(&ls, &b);
        }
    }
    return std::nullopt;
}

int EquipmentPassiveBonuses::vitalMaxPercent(std::string_view vitalId) const noexcept {
    if (vitalId == "hp") return maxHpPercent;
    if (vitalId == "mp") return maxMpPercent;
    return 0;
}

int BuildBonuses::boonStacks(const entity::CharacterState& ch, std::string_view boonId) {
    auto it = ch.variables.find(std::string(kBoonVarPrefix) + std::string(boonId));
    return it == ch.variables.end() ? 0 : std::max(0, it->second);
}

int BuildBonuses::skillRank(const entity::CharacterState& ch, std::string_view nodeId) {
    auto it = ch.variables.find(std::string(kSkillVarPrefix) + std::string(nodeId));
    return it == ch.variables.end() ? 0 : std::max(0, it->second);
}

int BuildBonuses::spentSkillPoints(const entity::CharacterState& ch, const SkillTreeDefinition& tree) {
    int sum = 0;
    for (const auto& n : tree.nodes) sum += std::min(skillRank(ch, n.id), n.maxRank);
    return sum;
}

int BuildBonuses::availableSkillPoints(const entity::CharacterState& ch, const SkillTreeDefinition& tree) {
    const int earned = std::max(0, ch.level - 1) * tree.pointsPerLevel;
    return std::max(0, earned - spentSkillPoints(ch, tree));
}

const NobilityRank* NobilityDefinition::rankFor(int donatedVal) const noexcept {
    const NobilityRank* best = nullptr;
    for (const auto& r : ranks) {
        if (r.minDonation <= donatedVal && (!best || r.minDonation > best->minDonation)) best = &r;
    }
    return best;
}

const NobilityRank* NobilityDefinition::nextRank(int donatedVal) const noexcept {
    const NobilityRank* best = nullptr;
    for (const auto& r : ranks) {
        if (r.minDonation > donatedVal && (!best || r.minDonation < best->minDonation)) best = &r;
    }
    return best;
}

int NobilityDefinition::donated(const entity::CharacterState& ch) const {
    auto it = ch.variables.find(donationVariable);
    return it == ch.variables.end() ? 0 : std::max(0, it->second);
}

const NobilityRank* NobilityDefinition::rankOf(const entity::CharacterState& ch) const {
    return enabled ? rankFor(donated(ch)) : nullptr;
}

int PromotionDefinition::tierOf(const entity::CharacterState& ch) const {
    auto it = ch.variables.find(variable);
    const int v = it == ch.variables.end() ? 0 : it->second;
    return std::clamp(v, 0, static_cast<int>(tiers.size()));
}

std::string PromotionDefinition::nameOf(int tier, int classId) const {
    if (tier <= 0 || static_cast<size_t>(tier - 1) >= tiers.size()) return startName;
    const auto& t = tiers[static_cast<size_t>(tier - 1)];
    auto it = t.classNames.find(classId);
    return it != t.classNames.end() ? it->second : t.name;
}

int RebirthDefinition::count(const entity::CharacterState& ch) const {
    auto it = ch.variables.find(countVariable);
    return it == ch.variables.end() ? 0 : std::max(0, it->second);
}

int ParagonDefinition::level(const entity::CharacterState& ch) const {
    auto it = ch.variables.find(variable);
    return it == ch.variables.end() ? 0 : std::max(0, it->second);
}

} // namespace morgana::domain::game
