#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace morgana::domain::game::detail {

namespace {

std::string joinSet(const std::set<std::string>& s) {
    std::string out;
    bool first = true;
    for (const auto& k : s) {
        if (!first) out += ", ";
        first = false;
        out += k;
    }
    return out;
}

void checkMasteryCurve(const std::string& at,
                       double exponent,
                       int softCapLevel,
                       int maxLevel,
                       int tailPermille,
                       const IssueFn& error) {
    if (std::isnan(exponent) || exponent < 0.5 || exponent > 3.0) {
        std::ostringstream oss;
        oss << "must be 0.5 to 3.0 (got " << exponent << ")";
        error(at + "/levelCurveExponent", oss.str());
    }
    if (softCapLevel < 0 || softCapLevel > maxLevel) {
        error(at + "/softCapLevel", "must be 0 (none) to maxLevel " + std::to_string(maxLevel) + " (got " + std::to_string(softCapLevel) + ")");
    }
    if (tailPermille < 0 || tailPermille > 1000) {
        error(at + "/tailDamagePermillePerLevel", "must be 0 to 1000 (got " + std::to_string(tailPermille) + ")");
    }
}

void checkNobilityAndBattlePower(const GameDefinition& definition, const IssueFn& error) {
    if (definition.nobility.has_value()) {
        const auto& n = *definition.nobility;
        if (!matchesIdPattern(n.donationVariable)) {
            error("/nobility/donationVariable", "must be lowercase letters, digits or '_' and start with a letter");
        }
        if (n.ranks.size() > 64) error("/nobility/ranks", "has " + std::to_string(n.ranks.size()) + " ranks; the limit is 64");
        for (size_t i = 0; i < n.ranks.size(); ++i) {
            const auto& r = n.ranks[i];
            const std::string at = "/nobility/ranks/" + std::to_string(i);
            if (!matchesIdPattern(r.id)) error(at + "/id", "must be lowercase letters, digits or '_' and start with a letter");
            for (size_t j = 0; j < i; ++j) if (n.ranks[j].id == r.id) { error(at + "/id", "rank '" + r.id + "' is defined twice"); break; }
            if (isBlank(r.name) || r.name.size() > 32) error(at + "/name", "must be 1 to 32 characters");
            if (r.minDonation < 1) error(at + "/minDonation", "must be at least 1 (got " + std::to_string(r.minDonation) + ")");
            for (size_t j = 0; j < i; ++j) {
                if (n.ranks[j].minDonation == r.minDonation) {
                    error(at + "/minDonation", "two ranks need " + std::to_string(r.minDonation) + " donated");
                    break;
                }
            }
            if (r.battlePower < 0 || r.battlePower > 1'000'000) error(at + "/battlePower", "must be 0 to 1000000 (got " + std::to_string(r.battlePower) + ")");
        }
    }
    if (definition.battlePower.has_value()) {
        const auto& bp = *definition.battlePower;
        auto checkPts = [&](const char* name, int v) {
            if (v < 0 || v > 100'000) error(std::string("/battlePower/") + name, "must be 0 to 100000 (got " + std::to_string(v) + ")");
        };
        checkPts("perLevel", bp.perLevel);
        checkPts("perItemLevel", bp.perItemLevel);
        checkPts("perPlus", bp.perPlus);
        checkPts("perGem", bp.perGem);
        for (const auto& [id, v] : bp.rarityPoints) {
            if (v < 0 || v > 100'000) error("/battlePower/rarityPoints/" + id, "must be 0 to 100000 (got " + std::to_string(v) + ")");
            if (definition.loot.has_value()) {
                bool found = false;
                for (const auto& r : definition.loot->rarities) if (r.id == id) found = true;
                if (!found) error("/battlePower/rarityPoints/" + id, "no rarity '" + id + "' in /loot/rarities");
            }
        }
    }
}

void checkWeaponProficiency(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.weaponProficiency.has_value()) return;
    const auto& wp = *definition.weaponProficiency;
    if (wp.maxLevel < 1 || wp.maxLevel > 100) error("/weaponProficiency/maxLevel", "must be 1 to 100 (got " + std::to_string(wp.maxLevel) + ")");
    if (wp.hitsPerLevel < 1 || wp.hitsPerLevel > 100'000) error("/weaponProficiency/hitsPerLevel", "must be 1 to 100000 (got " + std::to_string(wp.hitsPerLevel) + ")");
    if (wp.damageBonusPercentPerLevel < 0 || wp.damageBonusPercentPerLevel > 100) {
        error("/weaponProficiency/damageBonusPercentPerLevel", "must be 0 to 100 (got " + std::to_string(wp.damageBonusPercentPerLevel) + ")");
    }
    checkMasteryCurve("/weaponProficiency", wp.levelCurveExponent, wp.softCapLevel, wp.maxLevel, wp.tailDamagePermillePerLevel, error);
    if (wp.weaponTypes.size() > 32) error("/weaponProficiency/weaponTypes", "has " + std::to_string(wp.weaponTypes.size()) + " types; the limit is 32");
    for (size_t i = 0; i < wp.weaponTypes.size(); ++i) {
        const auto& wt = wp.weaponTypes[i];
        const std::string at = "/weaponProficiency/weaponTypes/" + std::to_string(i);
        if (!matchesIdPattern(wt.id)) error(at + "/id", "must be lowercase letters, digits or '_' and start with a letter");
        for (size_t j = 0; j < i; ++j) if (wp.weaponTypes[j].id == wt.id) { error(at + "/id", "weapon type '" + wt.id + "' is defined twice"); break; }
        if (isBlank(wt.name) || wt.name.size() > 32) error(at + "/name", "must be 1 to 32 characters");
    }
}

void checkGuildDonations(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.guildDonations.has_value()) return;
    const auto& gd = *definition.guildDonations;
    if (gd.materialPricePercent < 0 || gd.materialPricePercent > 10'000) {
        error("/guildDonations/materialPricePercent", "must be 0 to 10000 (got " + std::to_string(gd.materialPricePercent) + ")");
    }
    for (const auto& [id, pts] : gd.itemPoints) {
        if (pts < 0 || pts > 1'000'000) error("/guildDonations/itemPoints/" + std::to_string(id), "must be 0 to 1000000 (got " + std::to_string(pts) + ")");
    }
    if (gd.pointsPerReward < 0) error("/guildDonations/pointsPerReward", "must be 0 or more");
    if (gd.rewardItemId > 0 && gd.pointsPerReward <= 0) error("/guildDonations/pointsPerReward", "must be above 0 when rewardItemId is set");
    if (gd.leaderboardSize < 1 || gd.leaderboardSize > 50) error("/guildDonations/leaderboardSize", "must be 1 to 50");
    if (gd.levels.size() > 100) error("/guildDonations/levels", "has " + std::to_string(gd.levels.size()) + " levels; the limit is 100");
    for (size_t i = 0; i < gd.levels.size(); ++i) {
        const auto& lv = gd.levels[i];
        const std::string at = "/guildDonations/levels/" + std::to_string(i);
        if (lv.points < 0) error(at + "/points", "must be 0 or more");
        if (i > 0 && lv.points <= gd.levels[i - 1].points) error(at + "/points", "must be above the previous level's points");
        if (lv.xpPercent < 0 || lv.xpPercent > 500) error(at + "/xpPercent", "must be 0 to 500");
        if (lv.masteryPercent < 0 || lv.masteryPercent > 100) error(at + "/masteryPercent", "must be 0 to 100");
        if (lv.name.size() > 32) error(at + "/name", "must be at most 32 characters");
    }
}

void checkSkillMastery(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.skillMastery.has_value()) return;
    const auto& sm = *definition.skillMastery;
    if (sm.maxLevel < 1 || sm.maxLevel > 100) error("/skillMastery/maxLevel", "must be 1 to 100 (got " + std::to_string(sm.maxLevel) + ")");
    if (sm.usesPerLevel < 1 || sm.usesPerLevel > 1'000'000) error("/skillMastery/usesPerLevel", "must be 1 to 1000000 (got " + std::to_string(sm.usesPerLevel) + ")");
    if (sm.damagePercentPerLevel < 0 || sm.damagePercentPerLevel > 100) error("/skillMastery/damagePercentPerLevel", "must be 0 to 100 (got " + std::to_string(sm.damagePercentPerLevel) + ")");
    checkMasteryCurve("/skillMastery", sm.levelCurveExponent, sm.softCapLevel, sm.maxLevel, sm.tailDamagePermillePerLevel, error);
    if (sm.progressMode != SkillMasteryProgressMode::kUses && sm.progressMode != SkillMasteryProgressMode::kDamage) {
        error("/skillMastery/progressMode", "must be USES or DAMAGE (got '" + sm.progressMode + "')");
    }
    if (sm.progressPerTargetLife < 1 || sm.progressPerTargetLife > 1'000'000) error("/skillMastery/progressPerTargetLife", "must be 1 to 1000000 (got " + std::to_string(sm.progressPerTargetLife) + ")");
    if (sm.levelGapBonusPercentPerLevel < 0 || sm.levelGapBonusPercentPerLevel > 100) error("/skillMastery/levelGapBonusPercentPerLevel", "must be 0 to 100");
    if (sm.maxLevelGapBonusPercent < 0 || sm.maxLevelGapBonusPercent > 1000) error("/skillMastery/maxLevelGapBonusPercent", "must be 0 to 1000");
    if (sm.levelGapPenaltyPercentPerLevel < 0 || sm.levelGapPenaltyPercentPerLevel > 100) error("/skillMastery/levelGapPenaltyPercentPerLevel", "must be 0 to 100");
    if (sm.trivialLevelGap < 0 || sm.trivialLevelGap > 100) error("/skillMastery/trivialLevelGap", "must be 0 (never trivial) to 100");
    if (sm.trainingProgressPerHit < 1 || sm.trainingProgressPerHit > 1'000'000) error("/skillMastery/trainingProgressPerHit", "must be 1 to 1000000");
}

void checkLoot(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.loot.has_value()) return;
    const auto& loot = *definition.loot;
    constexpr int maxLv = item::LootRules::kMaxItemLevel;
    if (loot.rarities.size() > static_cast<size_t>(item::LootRules::kMaxRarities)) {
        error("/loot/rarities", "has " + std::to_string(loot.rarities.size()) + " rarities; the limit is " + std::to_string(item::LootRules::kMaxRarities));
    }
    if (loot.affixes.size() > static_cast<size_t>(item::LootRules::kMaxAffixes)) {
        error("/loot/affixes", "has " + std::to_string(loot.affixes.size()) + " affixes; the limit is " + std::to_string(item::LootRules::kMaxAffixes));
    }
    bool anyLv1 = false;
    for (size_t i = 0; i < loot.rarities.size(); ++i) {
        const auto& r = loot.rarities[i];
        const std::string at = "/loot/rarities/" + std::to_string(i);
        if (!matchesIdPattern(r.id)) error(at + "/id", "must be lowercase letters, digits or '_' and start with a letter");
        for (size_t j = 0; j < i; ++j) if (loot.rarities[j].id == r.id) { error(at + "/id", "rarity '" + r.id + "' is defined twice"); break; }
        if (isBlank(r.name) || r.name.size() > 24) error(at + "/name", "must be 1 to 24 characters");
        if (!matchesColorPattern(r.color)) error(at + "/color", "must be a #rrggbb colour");
        if (r.weight < 0 || r.weight > item::LootRules::kMaxWeight) error(at + "/weight", "must be 0 to " + std::to_string(item::LootRules::kMaxWeight) + " (0 never drops)");
        if (r.minItemLevel < 1 || r.minItemLevel > maxLv) error(at + "/minItemLevel", "must be 1 to " + std::to_string(maxLv));
        if (r.minItemLevel <= 1) anyLv1 = true;
        if (r.affixesMin < 0 || r.affixesMin > item::LootRules::kMaxAffixesPerItem) error(at + "/affixesMin", "must be 0 to " + std::to_string(item::LootRules::kMaxAffixesPerItem));
        if (r.affixesMax < 0 || r.affixesMax > item::LootRules::kMaxAffixesPerItem) error(at + "/affixesMax", "must be 0 to " + std::to_string(item::LootRules::kMaxAffixesPerItem));
        if (r.affixesMin > r.affixesMax) error(at + "/affixesMin", "must not be more than affixesMax");
        if (r.priceMultiplierPercent < 0 || r.priceMultiplierPercent > item::LootRules::kMaxPriceMultiplierPercent) {
            error(at + "/priceMultiplierPercent", "must be 0 to " + std::to_string(item::LootRules::kMaxPriceMultiplierPercent));
        }
        if (r.socketChanceBasisPoints < 0 || r.socketChanceBasisPoints > 10'000) error(at + "/socketChanceBasisPoints", "must be 0 to 10000");
        if (r.statPercent < 0 || r.statPercent > 1000) error(at + "/statPercent", "must be 0 to 1000 (got " + std::to_string(r.statPercent) + ")");
        if (r.affixesMax > 0 && loot.affixes.empty()) error(at + "/affixesMax", "rolls affixes, but the game defines none in /loot/affixes");
    }
    if (!loot.rarities.empty() && !anyLv1) {
        error("/loot/rarities", "no rarity can roll at item level 1; give one of them minItemLevel 1");
    }
    std::set<std::string> attrIds, vitalIds;
    for (const auto& a : definition.attributes) attrIds.insert(a.id);
    for (const auto& v : definition.vitals) vitalIds.insert(v.id);
    for (size_t i = 0; i < loot.affixes.size(); ++i) {
        const auto& a = loot.affixes[i];
        const std::string at = "/loot/affixes/" + std::to_string(i);
        if (!matchesIdPattern(a.id)) error(at + "/id", "must be lowercase letters, digits or '_' and start with a letter");
        for (size_t j = 0; j < i; ++j) if (loot.affixes[j].id == a.id) { error(at + "/id", "affix '" + a.id + "' is defined twice"); break; }
        if (isBlank(a.name) || a.name.size() > 32) error(at + "/name", "must be 1 to 32 characters");
        if (a.stat == item::AffixStat::ATTRIBUTE) {
            if (!attrIds.contains(a.statId)) error(at + "/statId", "must name an attribute (one of " + joinSet(attrIds) + ")");
        } else if (a.stat == item::AffixStat::VITAL_MAX) {
            if (!vitalIds.contains(a.statId)) error(at + "/statId", "must name a vital (one of " + joinSet(vitalIds) + ")");
        } else if (!a.statId.empty()) {
            error(at + "/statId", "must be empty for this affix stat");
        }
        constexpr int lim = item::LootRules::kMaxAffixValue;
        if (a.min < -lim || a.min > lim || a.max < -lim || a.max > lim) error(at + "/min", "min and max must be within +/-" + std::to_string(lim));
        if (a.min > a.max) error(at + "/min", "must not be more than max");
        if (a.weight < 1 || a.weight > item::LootRules::kMaxWeight) error(at + "/weight", "must be 1 to " + std::to_string(item::LootRules::kMaxWeight));
        if (a.minItemLevel < 1 || a.minItemLevel > maxLv || a.maxItemLevel < 1 || a.maxItemLevel > maxLv) {
            error(at + "/minItemLevel", "item levels must be 1 to " + std::to_string(maxLv));
        }
        if (a.minItemLevel > a.maxItemLevel) error(at + "/minItemLevel", "must not be more than maxItemLevel");
        if (a.slots.contains(item::EquipmentSlot{"AMMO"})) error(at + "/slots", "ammunition never rolls affixes");
    }
}

void checkBoonsAndSkillTree(const GameDefinition& definition, const IssueFn& error) {
    std::set<std::string> attrIds;
    for (const auto& a : definition.attributes) attrIds.insert(a.id);
    for (size_t i = 0; i < definition.boons.size(); ++i) {
        const auto& b = definition.boons[i];
        const std::string at = "/boons/" + std::to_string(i);
        if (!matchesIdPattern(b.id)) error(at + "/id", "must be lowercase letters, digits or '_' and start with a letter");
        for (size_t j = 0; j < i; ++j) if (definition.boons[j].id == b.id) { error(at + "/id", "boon '" + b.id + "' is defined twice"); break; }
        if (isBlank(b.name) || b.name.size() > 40) error(at + "/name", "must be 1 to 40 characters");
        if (b.maxStacks < 1 || b.maxStacks > 20) error(at + "/maxStacks", "must be 1 to 20 (got " + std::to_string(b.maxStacks) + ")");
        if (b.weight < 1 || b.weight > item::LootRules::kMaxWeight) error(at + "/weight", "must be 1 to " + std::to_string(item::LootRules::kMaxWeight));
        for (const auto& [k, v] : b.attributeBonuses) {
            (void)v;
            if (!attrIds.contains(k)) error(at + "/attributeBonuses/" + k, "unknown attribute '" + k + "'");
        }
    }
    if (definition.skillTree.has_value()) {
        const auto& tree = *definition.skillTree;
        if (tree.pointsPerLevel < 0 || tree.pointsPerLevel > 20) error("/skillTree/pointsPerLevel", "must be 0 to 20 (got " + std::to_string(tree.pointsPerLevel) + ")");
        std::set<std::string> nodeIds;
        for (const auto& n : tree.nodes) nodeIds.insert(n.id);
        for (size_t i = 0; i < tree.nodes.size(); ++i) {
            const auto& n = tree.nodes[i];
            const std::string at = "/skillTree/nodes/" + std::to_string(i);
            if (!matchesIdPattern(n.id)) error(at + "/id", "must be lowercase letters, digits or '_' and start with a letter");
            for (size_t j = 0; j < i; ++j) if (tree.nodes[j].id == n.id) { error(at + "/id", "skill node '" + n.id + "' is defined twice"); break; }
            if (isBlank(n.name) || n.name.size() > 40) error(at + "/name", "must be 1 to 40 characters");
            if (n.maxRank < 1 || n.maxRank > 20) error(at + "/maxRank", "must be 1 to 20 (got " + std::to_string(n.maxRank) + ")");
            if (n.minLevel < 1) error(at + "/minLevel", "must be >= 1");
            for (const auto& req : n.requiresNodes) {
                if (req == n.id) error(at + "/requires", "node '" + n.id + "' cannot require itself");
                else if (!nodeIds.contains(req)) error(at + "/requires", "unknown prerequisite node '" + req + "'");
            }
            for (const auto& [k, v] : n.attributeBonuses) {
                (void)v;
                if (!attrIds.contains(k)) error(at + "/attributeBonuses/" + k, "unknown attribute '" + k + "'");
            }
        }
    }
}

void checkClock(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.clock.has_value()) return;
    const auto& c = *definition.clock;
    if (c.dayLengthTicks < ClockDefinition::kMinDayLengthTicks || c.dayLengthTicks > ClockDefinition::kMaxDayLengthTicks) {
        error("/clock/dayLengthTicks", "must be between " + std::to_string(ClockDefinition::kMinDayLengthTicks) + " and " + std::to_string(ClockDefinition::kMaxDayLengthTicks));
    }
    if (c.daysPerSeason < 1 || c.daysPerSeason > ClockDefinition::kMaxDaysPerSeason) {
        error("/clock/daysPerSeason", "must be between 1 and " + std::to_string(ClockDefinition::kMaxDaysPerSeason));
    }
    if (c.seasons.empty() || c.seasons.size() > static_cast<size_t>(ClockDefinition::kMaxSeasons)) {
        error("/clock/seasons", "must list 1 to " + std::to_string(ClockDefinition::kMaxSeasons) + " season names");
    }
    std::set<std::string> uniqSeasons;
    for (size_t i = 0; i < c.seasons.size(); ++i) {
        if (isBlank(c.seasons[i]) || c.seasons[i].size() > 24) error("/clock/seasons/" + std::to_string(i), "must be 1 to 24 characters");
        uniqSeasons.insert(c.seasons[i]);
    }
    if (uniqSeasons.size() != c.seasons.size()) error("/clock/seasons", "season names must be unique");
    if (c.startTimePermille < 0 || c.startTimePermille > 999) error("/clock/startTimePermille", "must be between 0 and 999");
    auto bound = [&](const char* name, int v) {
        if (v < 0 || v > 1000) error(std::string("/clock/") + name, "must be between 0 and 1000");
    };
    bound("dawnStartPermille", c.dawnStartPermille);
    bound("dayStartPermille", c.dayStartPermille);
    bound("duskStartPermille", c.duskStartPermille);
    bound("nightStartPermille", c.nightStartPermille);
    if (c.dawnStartPermille > c.dayStartPermille || c.dayStartPermille > c.duskStartPermille || c.duskStartPermille > c.nightStartPermille) {
        error("/clock", "dawnStartPermille <= dayStartPermille <= duskStartPermille <= nightStartPermille must hold (the day runs midnight, dawn, day, dusk, night)");
    }
    if (c.nightLight < 0 || c.nightLight > 1000) error("/clock/nightLight", "must be between 0 and 1000");
}

void checkTerritory(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.territory.has_value()) return;
    const auto& t = *definition.territory;
    if (t.noBuildRadiusTiles < 0 || t.noBuildRadiusTiles > TerritoryDefinition::kMaxNoBuildRadius) {
        error("/territory/noBuildRadiusTiles", "must be 0 to " + std::to_string(TerritoryDefinition::kMaxNoBuildRadius) + " (got " + std::to_string(t.noBuildRadiusTiles) + ")");
    }
    if (t.minClaimSpacingTiles < 0 || t.minClaimSpacingTiles > TerritoryDefinition::kMaxSpacing) {
        error("/territory/minClaimSpacingTiles", "must be 0 to " + std::to_string(TerritoryDefinition::kMaxSpacing) + " (got " + std::to_string(t.minClaimSpacingTiles) + ")");
    }
    std::set<std::string> kinds;
    if (definition.worldObjects.has_value()) for (const auto& k : definition.worldObjects->kinds) kinds.insert(k.id);
    for (size_t i = 0; i < t.claimKinds.size(); ++i) {
        const auto& c = t.claimKinds[i];
        const std::string at = "/territory/claimKinds/" + std::to_string(i);
        if (!kinds.contains(c.kind)) error(at + "/kind", "'" + c.kind + "' is not one of worldObjects.kinds");
        for (size_t j = 0; j < i; ++j) if (t.claimKinds[j].kind == c.kind) { error(at + "/kind", "'" + c.kind + "' is listed twice"); break; }
        if (c.levels.empty() || c.levels.size() > static_cast<size_t>(TerritoryDefinition::kMaxLevels)) {
            error(at + "/levels", "must list 1 to " + std::to_string(TerritoryDefinition::kMaxLevels) + " levels");
        }
        for (size_t j = 0; j < c.levels.size(); ++j) {
            const auto& l = c.levels[j];
            if (l.radiusTiles < 1 || l.radiusTiles > TerritoryDefinition::kMaxRadius) {
                error(at + "/levels/" + std::to_string(j) + "/radiusTiles", "must be 1 to " + std::to_string(TerritoryDefinition::kMaxRadius) + " (got " + std::to_string(l.radiusTiles) + ")");
            }
            if (l.maxPieces < 1 || l.maxPieces > TerritoryDefinition::kMaxPieces) {
                error(at + "/levels/" + std::to_string(j) + "/maxPieces", "must be 1 to " + std::to_string(TerritoryDefinition::kMaxPieces) + " (got " + std::to_string(l.maxPieces) + ")");
            }
        }
        if (c.maxPerOwner < 1 || c.maxPerOwner > TerritoryDefinition::kMaxPerOwner) {
            error(at + "/maxPerOwner", "must be 1 to " + std::to_string(TerritoryDefinition::kMaxPerOwner) + " (got " + std::to_string(c.maxPerOwner) + ")");
        }
    }
}

void checkPopulationScaling(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.populationScaling.has_value()) return;
    const auto& p = *definition.populationScaling;
    if (p.playersForFull < 1 || p.playersForFull > PopulationScalingDefinition::kMaxPlayersForFull) {
        error("/populationScaling/playersForFull", "must be 1 to " + std::to_string(PopulationScalingDefinition::kMaxPlayersForFull) + " (got " + std::to_string(p.playersForFull) + ")");
    }
    if (p.floorPercent < 1 || p.floorPercent > 100) error("/populationScaling/floorPercent", "must be 1 to 100 (got " + std::to_string(p.floorPercent) + ")");
    for (int id : p.exemptMapIds) if (id <= 0) { error("/populationScaling/exemptMapIds", "map ids are 1 or more"); break; }
    for (int id : p.exemptNpcIds) if (id <= 0) { error("/populationScaling/exemptNpcIds", "npc ids are 1 or more"); break; }
}

void checkCombatStance(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.combatStance.has_value()) return;
    const auto& c = *definition.combatStance;
    auto checkTick = [&](const char* f, int v) {
        if (v < 0 || v > CombatStanceDefinition::kMaxTicks) error(std::string("/combatStance/") + f, "must be 0 to " + std::to_string(CombatStanceDefinition::kMaxTicks) + " (got " + std::to_string(v) + ")");
    };
    checkTick("armTicks", c.armTicks);
    checkTick("disarmTicks", c.disarmTicks);
    checkTick("switchTicks", c.switchTicks);
    if (c.defaultStance == entity::Stance::PVP) error("/combatStance/defaultStance", "cannot be PVP: a character arms it by choice");
    std::set<int> seen;
    for (size_t i = 0; i < c.maps.size(); ++i) {
        const auto& rule = c.maps[i];
        if (rule.mapIds.empty()) error("/combatStance/maps/" + std::to_string(i) + "/mapIds", "list at least one map id");
        for (int id : rule.mapIds) {
            if (!seen.insert(id).second) error("/combatStance/maps/" + std::to_string(i) + "/mapIds", "map " + std::to_string(id) + " is in more than one rule");
        }
    }
}

void checkWorldFlags(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.worldFlags.has_value()) return;
    const auto& wf = *definition.worldFlags;
    if (wf.flags.size() > static_cast<size_t>(WorldFlagsDefinition::kMaxFlags)) error("/worldFlags/flags", "at most " + std::to_string(WorldFlagsDefinition::kMaxFlags) + " flags");
    if (wf.areas.size() > static_cast<size_t>(WorldFlagsDefinition::kMaxAreas)) error("/worldFlags/areas", "at most " + std::to_string(WorldFlagsDefinition::kMaxAreas) + " areas");
    std::set<std::string> seen;
    for (size_t i = 0; i < wf.flags.size(); ++i) {
        const auto& f = wf.flags[i];
        if (!matchesWorldFlagIdPattern(f.id)) error("/worldFlags/flags/" + std::to_string(i) + "/id", "use 1 to 64 of a-z, 0-9, _ . : - (got '" + f.id + "')");
        if (!seen.insert(f.id).second) error("/worldFlags/flags/" + std::to_string(i) + "/id", "flag '" + f.id + "' is declared twice");
    }
    for (size_t i = 0; i < wf.areas.size(); ++i) {
        const auto& a = wf.areas[i];
        const std::string at = "/worldFlags/areas/" + std::to_string(i);
        if (!seen.contains(a.flag)) error(at + "/flag", "flag '" + a.flag + "' is not declared in worldFlags.flags");
        if (a.width < 1 || a.height < 1) error(at, "width and height must be at least 1");
        else if (static_cast<int64_t>(a.width) * a.height > WorldFlagsDefinition::kMaxAreaTiles) error(at, "at most " + std::to_string(WorldFlagsDefinition::kMaxAreaTiles) + " tiles");
        if (a.x < 0 || a.y < 0) error(at, "x and y must be 0 or more");
        if (!a.blocked && !a.cover.has_value() && a.hideLayers.empty() && a.hideTilesets.empty()) {
            error(at, "the area changes nothing while locked: set blocked, cover, hideLayers or hideTilesets");
        }
    }
}

void checkVillagers(const GameDefinition& definition, const IssueFn& error) {
    std::set<std::string> seasons;
    const bool hasClock = definition.clock.has_value();
    if (hasClock) for (const auto& s : definition.clock->seasons) seasons.insert(s);

    if (definition.npcSchedules.has_value()) {
        const auto& s = *definition.npcSchedules;
        if (!hasClock && !s.routines.empty()) error("/npcSchedules", "needs a clock: routines follow the time of day");
        if (s.routines.size() > static_cast<size_t>(NpcSchedulesDefinition::kMaxRoutines)) error("/npcSchedules/routines", "at most " + std::to_string(NpcSchedulesDefinition::kMaxRoutines) + " routines");
        if (s.stuckTicks < 0 || s.stuckTicks > NpcSchedulesDefinition::kMaxStuckTicks) error("/npcSchedules/stuckTicks", "must be 0 to " + std::to_string(NpcSchedulesDefinition::kMaxStuckTicks) + " (got " + std::to_string(s.stuckTicks) + ")");
        if (s.maxPathNodes < 1 || s.maxPathNodes > NpcSchedulesDefinition::kMaxPathNodes) error("/npcSchedules/maxPathNodes", "must be 1 to " + std::to_string(NpcSchedulesDefinition::kMaxPathNodes) + " (got " + std::to_string(s.maxPathNodes) + ")");
        for (size_t i = 0; i < s.routines.size(); ++i) {
            const auto& r = s.routines[i];
            const std::string at = "/npcSchedules/routines/" + std::to_string(i);
            if (r.npcId <= 0) error(at + "/npcId", "NPC ids are 1 or more");
            if (r.stops.empty() || r.stops.size() > static_cast<size_t>(NpcSchedulesDefinition::kMaxStops)) error(at + "/stops", "needs 1 to " + std::to_string(NpcSchedulesDefinition::kMaxStops) + " stops");
            std::set<int> mins;
            for (size_t j = 0; j < r.stops.size(); ++j) {
                const auto& st = r.stops[j];
                const int m = st.minuteOfDay();
                if (m < 0) error(at + "/stops/" + std::to_string(j) + "/at", "'" + st.at + "' is not a 24-hour time such as 07:30");
                if (st.mapId <= 0) error(at + "/stops/" + std::to_string(j) + "/mapId", "map ids are 1 or more");
                if (st.x < 0 || st.y < 0) error(at + "/stops/" + std::to_string(j), "tile coordinates are 0 or more");
                mins.insert(m);
            }
            if (mins.size() != r.stops.size()) error(at + "/stops", "two stops start at the same time");
            if (hasClock) for (const auto& sn : r.seasons) if (!seasons.contains(sn)) error(at + "/seasons", "'" + sn + "' is not one of clock.seasons");
            for (int wd : r.weekdays) if (wd < 1 || wd > 7) { error(at + "/weekdays", "weekdays are 1 to 7"); break; }
            if (!isBlank(r.requiresFlag) && (!definition.worldFlags.has_value() || definition.worldFlags->flag(r.requiresFlag) == nullptr)) {
                error(at + "/requiresFlag", "flag '" + r.requiresFlag + "' is not declared in worldFlags.flags");
            }
        }
    }
    if (definition.relationships.has_value()) {
        const auto& r = *definition.relationships;
        const std::string at = "/relationships";
        if (r.pointsPerHeart < 1 || r.pointsPerHeart > RelationshipsDefinition::kMaxPointsPerHeart) error(at + "/pointsPerHeart", "must be 1 to " + std::to_string(RelationshipsDefinition::kMaxPointsPerHeart));
        if (r.maxHearts < 1 || r.maxHearts > RelationshipsDefinition::kMaxHearts) error(at + "/maxHearts", "must be 1 to " + std::to_string(RelationshipsDefinition::kMaxHearts));
        if (r.talkPoints < 0 || r.talkPoints > RelationshipsDefinition::kMaxTastePoints) error(at + "/talkPoints", "must be 0 to " + std::to_string(RelationshipsDefinition::kMaxTastePoints));
        if (r.giftsPerDay < 0 || r.giftsPerDay > RelationshipsDefinition::kMaxGifts) error(at + "/giftsPerDay", "must be 0 to " + std::to_string(RelationshipsDefinition::kMaxGifts));
        if (r.giftsPerWeek < 0 || r.giftsPerWeek > RelationshipsDefinition::kMaxGifts) error(at + "/giftsPerWeek", "must be 0 to " + std::to_string(RelationshipsDefinition::kMaxGifts));
        if (r.birthdayPercent < 0 || r.birthdayPercent > RelationshipsDefinition::kMaxBirthdayPercent) error(at + "/birthdayPercent", "must be 0 to " + std::to_string(RelationshipsDefinition::kMaxBirthdayPercent));
        auto tp = [&](const char* nm, int v) {
            if (v < -RelationshipsDefinition::kMaxTastePoints || v > RelationshipsDefinition::kMaxTastePoints) {
                error(at + "/tastePoints/" + nm, "must be within +/-" + std::to_string(RelationshipsDefinition::kMaxTastePoints));
            }
        };
        tp("loved", r.tastePoints.loved);
        tp("liked", r.tastePoints.liked);
        tp("neutral", r.tastePoints.neutral);
        tp("disliked", r.tastePoints.disliked);
        tp("hated", r.tastePoints.hated);
        if (r.villagers.size() > static_cast<size_t>(RelationshipsDefinition::kMaxVillagers)) error(at + "/villagers", "at most " + std::to_string(RelationshipsDefinition::kMaxVillagers) + " villagers");
        std::set<int> npcIds;
        for (size_t i = 0; i < r.villagers.size(); ++i) {
            const auto& v = r.villagers[i];
            const std::string vat = at + "/villagers/" + std::to_string(i);
            if (!npcIds.insert(v.npcId).second) error(at + "/villagers", "an NPC is listed twice");
            if (v.npcId <= 0) error(vat + "/npcId", "NPC ids are 1 or more");
            const size_t total = v.loved.size() + v.liked.size() + v.disliked.size() + v.hated.size();
            if (total > static_cast<size_t>(RelationshipsDefinition::kMaxTasteItems)) error(vat, "at most " + std::to_string(RelationshipsDefinition::kMaxTasteItems) + " items across its tastes");
            std::set<int> seenItems;
            for (const auto* lst : {&v.loved, &v.liked, &v.disliked, &v.hated}) {
                for (int itemId : *lst) seenItems.insert(itemId);
            }
            if (seenItems.size() != total) error(vat, "an item appears in more than one taste (or twice)");
            if (v.birthdayDay != 0 || !v.birthdaySeason.empty()) {
                if (!hasClock) error(vat + "/birthdaySeason", "a birthday needs a clock");
                else if (!seasons.contains(v.birthdaySeason)) error(vat + "/birthdaySeason", "'" + v.birthdaySeason + "' is not one of clock.seasons");
                const int days = hasClock ? definition.clock->daysPerSeason : 0;
                if (v.birthdayDay < 1 || v.birthdayDay > std::max(1, days)) error(vat + "/birthdayDay", "must be a day of the season, 1 to " + std::to_string(days));
            }
        }
    }
}

} // namespace

void checkSystemSections(const GameDefinition& definition, const IssueFn& error) {
    checkClock(definition, error);
    checkTerritory(definition, error);
    checkVillagers(definition, error);
    checkWorldFlags(definition, error);
    checkCombatStance(definition, error);
    checkPopulationScaling(definition, error);
    checkLoot(definition, error);
    checkWeaponProficiency(definition, error);
    checkSkillMastery(definition, error);
    checkGuildDonations(definition, error);
    checkNobilityAndBattlePower(definition, error);
    checkBoonsAndSkillTree(definition, error);
}

} // namespace morgana::domain::game::detail
