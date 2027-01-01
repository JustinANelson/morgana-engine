#include "morgana/domain/entity/RuntimeEntities.hpp"

#include <algorithm>

namespace morgana::domain::entity {

namespace {

int mapGetOr(const std::map<int, int>& m, int key, int defVal) {
    auto it = m.find(key);
    return it == m.end() ? defVal : it->second;
}

int mapGetOr(const std::map<std::string, int>& m, std::string_view key, int defVal) {
    auto it = m.find(std::string(key));
    return it == m.end() ? defVal : it->second;
}

bool inTileBody(bool subPixel, float pixelX, float pixelY, int tileX, int tileY, int tileSize) noexcept {
    if (!subPixel || tileSize <= 0) return false;
    const float half = static_cast<float>(tileSize) * 0.5f;
    const float ts = static_cast<float>(tileSize);
    return static_cast<int>((pixelX + half) / ts) == tileX &&
           static_cast<int>((pixelY + half) / ts) == tileY;
}

} // namespace

bool CharacterState::isAlive() const noexcept {
    auto it = vitals.find("hp");
    if (it != vitals.end()) return it->second.cur > 0;
    if (!vitals.empty()) return vitals.begin()->second.cur > 0;
    return false;
}

bool CharacterState::isAlive(std::string_view lifeVitalId) const {
    auto it = vitals.find(std::string(lifeVitalId));
    return it != vitals.end() && it->second.cur > 0;
}

int CharacterState::spellLevel(int spellId) const {
    return std::max(1, mapGetOr(spellLevels, spellId, 1));
}

int CharacterState::weaponProficiencyLevel(std::string_view weaponType) const {
    return std::max(1, mapGetOr(weaponProficiencyLevels, weaponType, 1));
}

int CharacterState::weaponProficiencyHitsFor(std::string_view weaponType) const {
    return std::max(0, mapGetOr(weaponProficiencyHits, weaponType, 0));
}

int CharacterState::equipmentProficiencyLevel(std::string_view categoryId) const {
    return std::max(1, mapGetOr(equipmentProficiencyLevels, categoryId, 1));
}

int CharacterState::equipmentProficiencyHitsFor(std::string_view categoryId) const {
    return std::max(0, mapGetOr(equipmentProficiencyHits, categoryId, 0));
}

int CharacterState::skillMasteryLevel(int skillId) const {
    return std::max(1, mapGetOr(skillMasteryLevels, skillId, 1));
}

int CharacterState::skillMasteryProgressFor(int skillId) const {
    return std::max(0, mapGetOr(skillMasteryProgress, skillId, 0));
}

std::map<std::string, int> CharacterState::effectiveAttributes(
    const game::CompiledGameCore& game,
    const std::map<int, item::ItemDefinition>& itemCatalog,
    const item::GearRules& gearRules,
    const std::map<std::string, int>& buildBonuses) const {
    const auto equipBonus = equipment.totalAttributeBonuses(itemCatalog, gearRules);
    std::map<std::string, int> statusBonus;
    for (const auto& effect : statusEffects) {
        for (const auto& [k, v] : effect.attributeModifiers) {
            statusBonus[k] += v;
        }
    }
    std::map<std::string, int> out;
    for (const auto& attr : game.definition().attributes) {
        const int base = mapGetOr(attributes, attr.id, attr.base);
        const int64_t raw = static_cast<int64_t>(base) +
                            static_cast<int64_t>(mapGetOr(equipBonus, attr.id, 0)) +
                            static_cast<int64_t>(mapGetOr(buildBonuses, attr.id, 0)) +
                            static_cast<int64_t>(mapGetOr(statusBonus, attr.id, 0));
        out[attr.id] = game.clampAttribute(attr.id, raw);
    }
    return out;
}

CharacterState CharacterState::recalculateVitals(
    const game::CompiledGameCore& game,
    const std::map<int, item::ItemDefinition>& itemCatalog,
    bool refill,
    const item::GearRules& gearRules,
    const std::map<std::string, int>& vitalMaxPercentBonuses) const {
    const auto eff = effectiveAttributes(game, itemCatalog, gearRules);
    std::map<std::string, stats::VitalState> newVitals;
    for (const auto& vDef : game.definition().vitals) {
        const int64_t bonus = equipment.totalVitalMaxBonuses(vDef.id, itemCatalog, gearRules);
        const int baseMax = static_cast<int>(game.vitalMax(vDef.id, level, eff, bonus));
        const int passivePct = mapGetOr(vitalMaxPercentBonuses, vDef.id, 0);
        const int minMax = (vDef.role.has_value() && *vDef.role == game::VitalRole::Life) ? 1 : 0;
        const int maxVal = std::max(minMax, scalePercentHalfUp(baseMax, passivePct));
        auto it = vitals.find(vDef.id);
        const int curVal = (refill || it == vitals.end()) ? maxVal : std::clamp(it->second.cur, 0, maxVal);
        newVitals[vDef.id] = stats::VitalState{curVal, maxVal};
    }
    CharacterState updated = *this;
    updated.vitals = std::move(newVitals);
    return updated;
}

std::pair<CharacterState, int> CharacterState::gainExperience(
    const game::CompiledGameCore& game,
    int64_t amount,
    int statPointsPerLevel,
    const std::map<int, item::ItemDefinition>& itemCatalog,
    const std::map<std::string, int>& autoStatGrowthPerLevel,
    const item::GearRules& gearRules) const {
    const int maxLevel = game.definition().progression.maxLevel;
    if (amount <= 0 || level >= maxLevel) return {*this, 0};

    int curLevel = level;
    int64_t curXp = xp + amount;
    int curStatPoints = unspentStatPoints;
    int levelsGained = 0;

    while (curLevel < maxLevel) {
        const auto needed = game.xpToNext(curLevel);
        if (!needed.has_value()) break;
        if (curXp >= *needed) {
            curXp -= *needed;
            curLevel += 1;
            if (autoStatGrowthPerLevel.empty()) {
                curStatPoints += statPointsPerLevel;
            }
            levelsGained += 1;
        } else {
            break;
        }
    }

    CharacterState updated = *this;
    updated.level = curLevel;
    updated.xp = curXp;
    updated.unspentStatPoints = curStatPoints;
    if (levelsGained > 0 && !autoStatGrowthPerLevel.empty()) {
        for (const auto& [attrId, perLv] : autoStatGrowthPerLevel) {
            if (perLv != 0) {
                updated.attributes[attrId] += perLv * levelsGained;
            }
        }
    }
    if (levelsGained > 0) {
        updated = updated.recalculateVitals(game, itemCatalog, true, gearRules);
    }
    return {std::move(updated), levelsGained};
}

bool MapNpcInstance::isAlive() const noexcept {
    auto it = vitals.find("hp");
    const int cur = (it != vitals.end()) ? it->second.cur
                                          : (vitals.empty() ? 0 : vitals.begin()->second.cur);
    return cur > 0 && respawnAtTick == 0;
}

bool MapNpcInstance::isAlive(std::string_view lifeVitalId) const {
    auto it = vitals.find(std::string(lifeVitalId));
    return it != vitals.end() && it->second.cur > 0;
}

float MapNpcInstance::bodyX(int tileSize) const noexcept {
    return inTileBody(subPixel, pixelX, pixelY, tileX, tileY, tileSize)
        ? pixelX
        : static_cast<float>(tileX * tileSize);
}

float MapNpcInstance::bodyY(int tileSize) const noexcept {
    return inTileBody(subPixel, pixelX, pixelY, tileX, tileY, tileSize)
        ? pixelY
        : static_cast<float>(tileY * tileSize);
}

} // namespace morgana::domain::entity
