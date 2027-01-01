#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace morgana::domain::game::detail {

namespace {

bool containsStr(const std::vector<std::string>& v, std::string_view s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

std::string joinStr(const std::vector<std::string>& v, const char* sep = ", ") {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i > 0) out += sep;
        out += v[i];
    }
    return out;
}

std::string spriteStateLower(SpriteState st) {
    for (const auto& e : schema::EnumTraits<SpriteState>::entries()) {
        if (e.value == st) return e.name;
    }
    return "unknown";
}

void checkFarming(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.farming.has_value()) return;
    const auto& f = *definition.farming;
    const auto* soil = definition.worldObjects.has_value() ? definition.worldObjects->kind(f.soilKind) : nullptr;
    if (!soil) {
        error("/farming/soilKind", "'" + f.soilKind + "' is not one of worldObjects.kinds");
    } else {
        if (soil->blocksMovement) error("/farming/soilKind", "'" + f.soilKind + "' blocks movement; soil must be walked over");
        if (soil->widthTiles != 1 || soil->heightTiles != 1) error("/farming/soilKind", "'" + f.soilKind + "' must be 1x1 tiles for farming");
    }
    if (definition.territory.has_value() && definition.territory->claimKind(f.soilKind) != nullptr) {
        error("/farming/soilKind", "'" + f.soilKind + "' is a claim kind");
    }
    auto checkTools = [&](const char* field, const std::vector<int>& ids) {
        bool bad = ids.size() > static_cast<size_t>(FarmingDefinition::kMaxToolItems);
        for (int id : ids) if (id <= 0) bad = true;
        if (bad) error(std::string("/farming/") + field, "at most " + std::to_string(FarmingDefinition::kMaxToolItems) + " item ids of 1 or more");
    };
    checkTools("tillToolItemIds", f.tillToolItemIds);
    checkTools("waterToolItemIds", f.waterToolItemIds);
    for (int id : f.tillableMapIds) {
        if (id <= 0) { error("/farming/tillableMapIds", "map ids are 1 or more"); break; }
    }
    auto checkTags = [&](const char* field, const std::vector<std::string>& tags) {
        bool bad = tags.size() > static_cast<size_t>(FarmingDefinition::kMaxTags);
        for (const auto& t : tags) if (!matchesTileTagPattern(t)) bad = true;
        if (bad) error(std::string("/farming/") + field, "at most " + std::to_string(FarmingDefinition::kMaxTags) + " tags of lower-case letters, digits or _");
    };
    checkTags("tillableTileTags", f.tillableTileTags);
    for (int id : f.greenhouseMapIds) {
        if (id <= 0) { error("/farming/greenhouseMapIds", "map ids are 1 or more"); break; }
    }
    checkTags("greenhouseTileTags", f.greenhouseTileTags);
    if (f.rainWaterCheckIntervalTicks < 1) error("/farming/rainWaterCheckIntervalTicks", "must be 1 or more");
    if (f.wateringCanCapacity < 0 || f.wateringCanCapacity > FarmingDefinition::kMaxCanCapacity) {
        error("/farming/wateringCanCapacity", "must be 0 to " + std::to_string(FarmingDefinition::kMaxCanCapacity));
    }
    checkTags("waterRefillTileTags", f.waterRefillTileTags);
    if (f.fertilizers.size() > static_cast<size_t>(FarmingDefinition::kMaxFertilizers)) {
        error("/farming/fertilizers", "at most " + std::to_string(FarmingDefinition::kMaxFertilizers) + " fertilizers");
    }
    for (size_t i = 0; i < f.fertilizers.size(); ++i) {
        const auto& fert = f.fertilizers[i];
        const std::string at = "/farming/fertilizers/" + std::to_string(i);
        if (!matchesTileTagPattern(fert.id)) error(at + "/id", "must be 1 to 32 characters: lower-case letters, digits or _");
        for (size_t j = 0; j < i; ++j) {
            if (f.fertilizers[j].id == fert.id) { error(at + "/id", "fertilizer id '" + fert.id + "' is used twice"); break; }
        }
        if (fert.itemId <= 0) error(at + "/itemId", "must be an item id of 1 or more");
        if (fert.speedBonusPercent < 0 || fert.speedBonusPercent > 300) error(at + "/speedBonusPercent", "must be 0 to 300");
        if (fert.qualityBonusPercent < 0 || fert.qualityBonusPercent > 100) error(at + "/qualityBonusPercent", "must be 0 to 100");
        if (fert.yieldBonus < 0 || fert.yieldBonus > 10) error(at + "/yieldBonus", "must be 0 to 10");
    }
    if (f.wateredForTicks < 0 || f.wateredForTicks > FarmingDefinition::kMaxTicks) {
        error("/farming/wateredForTicks", "must be 0 to " + std::to_string(FarmingDefinition::kMaxTicks) + " (got " + std::to_string(f.wateredForTicks) + ")");
    }
    if (!isBlank(f.lifeskillId) && !matchesTileTagPattern(f.lifeskillId)) {
        error("/farming/lifeskillId", "must be 1 to 32 characters: lower-case letters, digits or _");
    }
    if (f.crops.size() > static_cast<size_t>(FarmingDefinition::kMaxCrops)) {
        error("/farming/crops", "has " + std::to_string(f.crops.size()) + " crops; the limit is " + std::to_string(FarmingDefinition::kMaxCrops));
    }
    std::set<std::string> seasonNames;
    const bool hasClock = definition.clock.has_value();
    if (hasClock) for (const auto& s : definition.clock->seasons) seasonNames.insert(s);

    for (size_t i = 0; i < f.crops.size(); ++i) {
        const auto& c = f.crops[i];
        const std::string at = "/farming/crops/" + std::to_string(i);
        if (!matchesTileTagPattern(c.id)) error(at + "/id", "must be 1 to 32 characters: lower-case letters, digits or _");
        for (size_t j = 0; j < i; ++j) {
            if (f.crops[j].id == c.id) { error(at + "/id", "crop id '" + c.id + "' is used twice"); break; }
        }
        if (c.name.size() > 40) error(at + "/name", "must be at most 40 characters");
        if (c.seedItemId <= 0) {
            error(at + "/seedItemId", "must be an item id of 1 or more");
        } else {
            for (size_t j = 0; j < i; ++j) {
                if (f.crops[j].seedItemId == c.seedItemId) {
                    error(at + "/seedItemId", "item " + std::to_string(c.seedItemId) + " already plants another crop");
                    break;
                }
            }
        }
        if (c.produceItemId <= 0) error(at + "/produceItemId", "must be an item id of 1 or more");
        if (c.silverProduceItemId < 0) error(at + "/silverProduceItemId", "must be 0 or more");
        if (c.goldProduceItemId < 0) error(at + "/goldProduceItemId", "must be 0 or more");
        if (c.silverChancePercent < 0 || c.silverChancePercent > 100) error(at + "/silverChancePercent", "must be 0 to 100");
        if (c.goldChancePercent < 0 || c.goldChancePercent > 100) error(at + "/goldChancePercent", "must be 0 to 100");
        if (c.minYield < 0 || c.minYield > FarmingDefinition::kMaxYield || c.maxYield < c.minYield || c.maxYield > FarmingDefinition::kMaxYield) {
            error(at + "/minYield", "0 <= minYield <= maxYield <= " + std::to_string(FarmingDefinition::kMaxYield) + " must hold");
        }
        if (c.stages.size() < 2 || c.stages.size() > static_cast<size_t>(FarmingDefinition::kMaxStages)) {
            error(at + "/stages", "must list 2 to " + std::to_string(FarmingDefinition::kMaxStages) + " stages; the last is ripe");
        }
        for (size_t j = 0; j < c.stages.size(); ++j) {
            const auto& st = c.stages[j];
            const bool last = (j + 1 == c.stages.size());
            if (!last && (st.durationTicks < 1 || st.durationTicks > FarmingDefinition::kMaxTicks)) {
                error(at + "/stages/" + std::to_string(j) + "/durationTicks",
                      "must be 1 to " + std::to_string(FarmingDefinition::kMaxTicks) + " (got " + std::to_string(st.durationTicks) + ")");
            }
            if (st.name.size() > 40) error(at + "/stages/" + std::to_string(j) + "/name", "must be at most 40 characters");
            if (st.tilesetId < 0 || st.tileX < 0 || st.tileY < 0) {
                error(at + "/stages/" + std::to_string(j), "tilesetId, tileX and tileY are 0 or more");
            }
        }
        if (!c.seasons.empty()) {
            if (!hasClock) {
                error(at + "/seasons", "needs a clock in game.json to have seasons");
            } else {
                for (const auto& s : c.seasons) {
                    if (!seasonNames.contains(s)) error(at + "/seasons", "'" + s + "' is not one of clock.seasons");
                }
            }
        }
        if (c.waterGrowthPercent < 1 || c.waterGrowthPercent > FarmingDefinition::kMaxWaterPercent) {
            error(at + "/waterGrowthPercent", "must be 1 to " + std::to_string(FarmingDefinition::kMaxWaterPercent) +
                  " (got " + std::to_string(c.waterGrowthPercent) + ")");
        }
        if (c.witherAfterTicks < 0 || c.witherAfterTicks > FarmingDefinition::kMaxTicks) {
            error(at + "/witherAfterTicks", "must be 0 to " + std::to_string(FarmingDefinition::kMaxTicks) +
                  " (got " + std::to_string(c.witherAfterTicks) + ")");
        }
        if (c.regrowToStage < -1 || c.regrowToStage >= static_cast<int>(c.stages.size()) - 1) {
            error(at + "/regrowToStage", "must be -1 (no regrowth) or a stage before the ripe one");
        }
        if (c.xpReward < 0) error(at + "/xpReward", "must be 0 or more");
        if (c.witheredSprite.has_value()) {
            const auto& ws = *c.witheredSprite;
            if (ws.tilesetId < 0 || ws.tileX < 0 || ws.tileY < 0) {
                error(at + "/witheredSprite", "tilesetId, tileX and tileY are 0 or more");
            }
        }
    }
}

void checkHousing(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.housing.has_value()) return;
    const auto& h = *definition.housing;
    if (h.tiers.size() > static_cast<size_t>(HousingDefinition::kMaxTiers)) {
        error("/housing/tiers", "has " + std::to_string(h.tiers.size()) + " tiers; the limit is " + std::to_string(HousingDefinition::kMaxTiers));
    }
    std::set<int> seenTiers;
    for (size_t i = 0; i < h.tiers.size(); ++i) {
        const auto& t = h.tiers[i];
        const std::string at = "/housing/tiers/" + std::to_string(i);
        if (t.tier < 1) error(at + "/tier", "must be 1 or more (got " + std::to_string(t.tier) + ")");
        if (!seenTiers.insert(t.tier).second) error(at + "/tier", "tier " + std::to_string(t.tier) + " is declared twice");
        if (isBlank(t.name) || t.name.size() > 40) error(at + "/name", "must be 1 to 40 characters");
        if (t.templateMapId <= 0) error(at + "/templateMapId", "must be a map id of 1 or more");
        if (t.entryX < 0 || t.entryY < 0) error(at + "/entryX", "entry coordinates must be 0 or more");
        if (t.maxObjects < 0 || t.maxObjects > HousingDefinition::kMaxObjects) {
            error(at + "/maxObjects", "must be 0 to " + std::to_string(HousingDefinition::kMaxObjects) + " (got " + std::to_string(t.maxObjects) + ")");
        }
    }
    for (size_t i = 0; i < h.furnitureKinds.size(); ++i) {
        if (!definition.worldObjects.has_value() || definition.worldObjects->kind(h.furnitureKinds[i]) == nullptr) {
            error("/housing/furnitureKinds/" + std::to_string(i), "'" + h.furnitureKinds[i] + "' is not one of worldObjects.kinds");
        }
    }
}

void checkWorldObjects(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.worldObjects.has_value()) return;
    const auto& w = *definition.worldObjects;
    if (w.maxPerMap < 1 || w.maxPerMap > WorldObjectsDefinition::kMaxPerMap) {
        error("/worldObjects/maxPerMap", "must be 1 to " + std::to_string(WorldObjectsDefinition::kMaxPerMap) + " (got " + std::to_string(w.maxPerMap) + ")");
    }
    if (w.kinds.size() > static_cast<size_t>(WorldObjectsDefinition::kMaxKinds)) {
        error("/worldObjects/kinds", "has " + std::to_string(w.kinds.size()) + " kinds; the limit is " + std::to_string(WorldObjectsDefinition::kMaxKinds));
    }
    bool badSiege = w.siegeWeaponTypes.size() > 16;
    for (const auto& sw : w.siegeWeaponTypes) if (isBlank(sw) || sw.size() > 32) badSiege = true;
    if (badSiege) error("/worldObjects/siegeWeaponTypes", "at most 16 weapon types of 1 to 32 characters");

    static const std::vector<std::string> kBehaviorKinds = {"aura", "decay", "producer", "turret"};
    static const std::vector<std::string> kBehaviorTargets = {"allies", "enemies", "owner", "players"};

    for (size_t i = 0; i < w.kinds.size(); ++i) {
        const auto& k = w.kinds[i];
        const std::string at = "/worldObjects/kinds/" + std::to_string(i);
        if (!matchesTileTagPattern(k.id)) error(at + "/id", "must be 1 to 32 characters: lower-case letters, digits or _");
        for (size_t j = 0; j < i; ++j) {
            if (w.kinds[j].id == k.id) { error(at + "/id", "kind id '" + k.id + "' is used twice"); break; }
        }
        if (k.name.size() > 40) error(at + "/name", "must be at most 40 characters");
        if (k.maxHp < 1 || k.maxHp > WorldObjectKind::kMaxHp) {
            error(at + "/maxHp", "must be 1 to " + std::to_string(WorldObjectKind::kMaxHp) + " (got " + std::to_string(k.maxHp) + ")");
        }
        if (k.weaponDamagePercent < 1 || k.weaponDamagePercent > WorldObjectKind::kMaxDamagePercent) {
            error(at + "/weaponDamagePercent", "must be 1 to " + std::to_string(WorldObjectKind::kMaxDamagePercent) + " (got " + std::to_string(k.weaponDamagePercent) + ")");
        }
        if (k.siegeDamagePercent < 1 || k.siegeDamagePercent > WorldObjectKind::kMaxDamagePercent) {
            error(at + "/siegeDamagePercent", "must be 1 to " + std::to_string(WorldObjectKind::kMaxDamagePercent) + " (got " + std::to_string(k.siegeDamagePercent) + ")");
        }
        bool badTags = k.tags.size() > 16;
        for (const auto& t : k.tags) if (isBlank(t) || t.size() > 24) badTags = true;
        if (badTags) error(at + "/tags", "at most 16 tags of 1 to 24 characters");
        if (k.looks.size() > static_cast<size_t>(WorldObjectKind::kMaxLooks)) {
            error(at + "/looks", "has " + std::to_string(k.looks.size()) + " looks; the limit is " + std::to_string(WorldObjectKind::kMaxLooks));
        }
        for (size_t j = 0; j < k.looks.size(); ++j) {
            const auto& look = k.looks[j];
            const std::string lookAt = at + "/looks/" + std::to_string(j);
            if (!matchesTileTagPattern(look.id)) error(lookAt + "/id", "must be 1 to 32 characters: lower-case letters, digits or _");
            for (size_t p = 0; p < j; ++p) {
                if (k.looks[p].id == look.id) { error(lookAt + "/id", "look id '" + look.id + "' is used twice in kind '" + k.id + "'"); break; }
            }
            if (look.spriteTilesetId < 0 || look.spriteTileX < 0 || look.spriteTileY < 0) error(lookAt, "the tileset and tile must be 0 or more");
        }
        if (k.widthTiles < 1 || k.widthTiles > WorldObjectKind::kMaxFootprintTiles) {
            error(at + "/widthTiles", "must be 1 to " + std::to_string(WorldObjectKind::kMaxFootprintTiles) + " (got " + std::to_string(k.widthTiles) + ")");
        }
        if (k.heightTiles < 1 || k.heightTiles > WorldObjectKind::kMaxFootprintTiles) {
            error(at + "/heightTiles", "must be 1 to " + std::to_string(WorldObjectKind::kMaxFootprintTiles) + " (got " + std::to_string(k.heightTiles) + ")");
        }
        if (k.tickIntervalTicks < 0 || k.tickIntervalTicks > WorldObjectKind::kMaxTickInterval) {
            error(at + "/tickIntervalTicks", "must be 0 to " + std::to_string(WorldObjectKind::kMaxTickInterval) + " (got " + std::to_string(k.tickIntervalTicks) + ")");
        }
        if (k.behavior.has_value()) {
            const auto& b = *k.behavior;
            const std::string ba = at + "/behavior";
            if (!containsStr(kBehaviorKinds, b.kind)) error(ba + "/kind", "'" + b.kind + "' must be one of " + joinStr(kBehaviorKinds));
            if (b.rangeTiles < 1 || b.rangeTiles > 32) error(ba + "/rangeTiles", "must be 1 to 32 (got " + std::to_string(b.rangeTiles) + ")");
            if (b.damage < 1 || b.damage > 100'000) error(ba + "/damage", "must be 1 to 100000 (got " + std::to_string(b.damage) + ")");
            if (b.amount < -100'000 || b.amount > 100'000) error(ba + "/amount", "must be -100000 to 100000 (got " + std::to_string(b.amount) + ")");
            if (!containsStr(kBehaviorTargets, b.target)) error(ba + "/target", "'" + b.target + "' must be one of " + joinStr(kBehaviorTargets));
            if (b.animationId < 0) error(ba + "/animationId", "must be 0 or more");
            if (isBlank(b.outputKey) || b.outputKey.size() > 32) error(ba + "/outputKey", "must be 1 to 32 characters");
            if (b.outputAmount < 1 || b.outputAmount > 100'000) error(ba + "/outputAmount", "must be 1 to 100000 (got " + std::to_string(b.outputAmount) + ")");
            if (b.outputCap < 1 || b.outputCap > 1'000'000) error(ba + "/outputCap", "must be 1 to 1000000 (got " + std::to_string(b.outputCap) + ")");
        }
    }
}

void checkClassPassives(const GameDefinition& definition, const IssueFn& error) {
    std::set<std::string> vitalIds;
    for (const auto& v : definition.vitals) vitalIds.insert(v.id);
    for (const auto& [classId, p] : definition.classPassives) {
        const std::string at = "/classPassives/" + std::to_string(classId);
        if (classId <= 0) error(at, "class ids are 1 or more");
        auto pct = [&](const std::string& field, int val) {
            if (val < ClassPassive::kMinPercent || val > ClassPassive::kMaxPercent) {
                error(at + "/" + field, "must be " + std::to_string(ClassPassive::kMinPercent) + " to " +
                      std::to_string(ClassPassive::kMaxPercent) + " (got " + std::to_string(val) + ")");
            }
        };
        pct("damagePercent", p.damagePercent);
        pct("armorPercent", p.armorPercent);
        pct("healingPercent", p.healingPercent);
        pct("moveSpeedPercent", p.moveSpeedPercent);
        for (const auto& [vital, val] : p.vitalMaxPercent) {
            if (!vitalIds.contains(vital)) error(at + "/vitalMaxPercent/" + vital, "is not a vital of this game");
            pct("vitalMaxPercent/" + vital, val);
        }
    }
}

void checkTuning(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.tuning.has_value()) return;
    const auto& t = *definition.tuning;
    auto range = [&](const char* field, int val, int lo, int hi) {
        if (val < lo || val > hi) {
            error(std::string("/tuning/") + field, "must be " + std::to_string(lo) + " to " + std::to_string(hi) + " (got " + std::to_string(val) + ")");
        }
    };
    range("harvestCooldownTicks", t.harvestCooldownTicks, 0, GameplayTuning::kMaxHarvestCooldownTicks);
    range("shopRangeTiles", t.shopRangeTiles, 1, GameplayTuning::kMaxRangeTiles);
    range("pickupRangeTiles", t.pickupRangeTiles, 1, GameplayTuning::kMaxRangeTiles);
    range("unarmedDamage", t.unarmedDamage, 0, GameplayTuning::kMaxDamage);
    range("plusWeaponDamage", t.plusWeaponDamage, 0, GameplayTuning::kMaxDamage);
    range("plusArmorDefense", t.plusArmorDefense, 0, GameplayTuning::kMaxDamage);
    range("plusRingHp", t.plusRingHp, 0, GameplayTuning::kMaxDamage);
    range("plusPercentPerLevel", t.plusPercentPerLevel, 0, GameplayTuning::kMaxPlusPercent);
    range("plusMinPerLevel", t.plusMinPerLevel, 0, GameplayTuning::kMaxPlusPercent);
    range("gatherSweetSpotTicks", t.gatherSweetSpotTicks, 0, GameplayTuning::kMaxGatherSweetSpotTicks);
    range("gatherSweetSpotPowerBonus", t.gatherSweetSpotPowerBonus, 0, GameplayTuning::kMaxGatherSweetSpotPowerBonus);
    range("gatherSweetSpotXpPercent", t.gatherSweetSpotXpPercent, 100, GameplayTuning::kMaxGatherSweetSpotXpPercent);
    range("maxGuildMembers", t.maxGuildMembers, 1, GameplayTuning::kMaxGuildMembers);
    range("maxPartySize", t.maxPartySize, 0, GameplayTuning::kMaxPartySize);
    range("actionTargetRadiusPixels", t.actionTargetRadiusPixels, 0, GameplayTuning::kMaxTargetRadiusPixels);
    range("actionComboGraceTicks", t.actionComboGraceTicks, 0, GameplayTuning::kMaxActionComboGraceTicks);
    range("maxFriends", t.maxFriends, 1, GameplayTuning::kMaxFriendsLimit);
    range("maxIgnored", t.maxIgnored, 1, GameplayTuning::kMaxIgnoredLimit);
    range("maxMailboxSize", t.maxMailboxSize, 1, GameplayTuning::kMaxMailboxSizeLimit);
}

void checkSchedules(const GameDefinition& definition, const IssueFn& error) {
    const auto& schedules = definition.schedules;
    if (schedules.size() > static_cast<size_t>(ScheduleDefinition::kMaxSchedules)) {
        error("/schedules", "has " + std::to_string(schedules.size()) + " schedules; the limit is " + std::to_string(ScheduleDefinition::kMaxSchedules));
    }
    for (size_t i = 0; i < schedules.size(); ++i) {
        const auto& def = schedules[i];
        for (size_t j = 0; j < i; ++j) {
            if (schedules[j].id == def.id) {
                error("/schedules/" + std::to_string(i) + "/id", "schedule id '" + def.id + "' is used twice");
                break;
            }
        }
        for (const auto& [field, msg] : ScheduleRules::structureProblems(def)) {
            error("/schedules/" + std::to_string(i) + "/" + field, msg);
        }
    }
}

void checkWeather(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.weather.has_value()) return;
    const auto& weather = *definition.weather;
    if (weather.zones.size() > static_cast<size_t>(WeatherDefinition::kMaxZones)) {
        error("/weather/zones", "has " + std::to_string(weather.zones.size()) + " zones; the limit is " + std::to_string(WeatherDefinition::kMaxZones));
    }
    for (size_t i = 0; i < weather.zones.size(); ++i) {
        const auto& z = weather.zones[i];
        const std::string at = "/weather/zones/" + std::to_string(i);
        if (z.id < 0) error(at + "/id", "must be 0 or more");
        for (size_t j = 0; j < i; ++j) {
            if (weather.zones[j].id == z.id) { error(at + "/id", "zone id " + std::to_string(z.id) + " is used twice"); break; }
        }
        if (isBlank(z.name) || z.name.size() > 40) error(at + "/name", "must be 1 to 40 characters");
        if (z.periodTicks < WeatherZone::kMinPeriodTicks || z.periodTicks > WeatherZone::kMaxPeriodTicks) {
            error(at + "/periodTicks", "must be between " + std::to_string(WeatherZone::kMinPeriodTicks) + " and " + std::to_string(WeatherZone::kMaxPeriodTicks));
        }
        if (z.states.empty() || z.states.size() > static_cast<size_t>(WeatherZone::kMaxStates)) {
            error(at + "/states", "must list 1 to " + std::to_string(WeatherZone::kMaxStates) + " weather states");
        }
        for (size_t j = 0; j < z.states.size(); ++j) {
            const auto& s = z.states[j];
            if (s.weight < 1 || s.weight > WeatherZone::kMaxWeight) {
                error(at + "/states/" + std::to_string(j) + "/weight", "must be between 1 and " + std::to_string(WeatherZone::kMaxWeight));
            }
            if (!(s.intensity >= 0.0f && s.intensity <= 1.0f)) {
                error(at + "/states/" + std::to_string(j) + "/intensity", "must be between 0 and 1");
            }
        }
    }
}

void checkOnboarding(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.onboarding.has_value()) return;
    const auto& config = *definition.onboarding;
    if (config.tips.size() > static_cast<size_t>(onboarding::OnboardingConfig::kMaxTips)) {
        error("/onboarding/tips", "has " + std::to_string(config.tips.size()) + " tips; the limit is " +
              std::to_string(onboarding::OnboardingConfig::kMaxTips));
    }
    std::set<std::string> builtIn;
    for (const auto& t : onboarding::OnboardingDefaults::tips(definition)) builtIn.insert(t.id);
    std::set<std::string> seen;
    for (size_t i = 0; i < config.tips.size(); ++i) {
        const auto& tip = config.tips[i];
        const std::string at = "/onboarding/tips/" + std::to_string(i);
        if (!matchesTipIdPattern(tip.id)) {
            error(at + "/id", "must be 1 to 40 letters, digits or underscores");
        } else if (!seen.insert(tip.id).second) {
            error(at + "/id", "'" + tip.id + "' is used twice");
        }
        if (tip.title.size() > static_cast<size_t>(onboarding::TipDefinition::kMaxTitle)) {
            error(at + "/title", "must be at most " + std::to_string(onboarding::TipDefinition::kMaxTitle) + " characters");
        }
        if (tip.text.size() > static_cast<size_t>(onboarding::TipDefinition::kMaxText)) {
            error(at + "/text", "must be at most " + std::to_string(onboarding::TipDefinition::kMaxText) + " characters");
        }
        if (isBlank(tip.text) && !builtIn.contains(tip.id)) {
            error(at + "/text", "is blank; blank text only removes a built-in tip, and '" + tip.id + "' is not one");
        }
        if (tip.trigger == onboarding::TipTrigger::LEVEL && (tip.level < 1 || tip.level > 100'000)) {
            error(at + "/level", "a LEVEL tip needs a level of 1 or more");
        }
    }
}

void checkHud(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.hud.has_value()) return;
    const auto& hud = *definition.hud;
    for (const auto& name : hud.hide) {
        if (!containsStr(HudBuiltin::names(), name)) {
            error("/hud/hide", "unknown HUD piece '" + name + "'; valid: " + joinStr(HudBuiltin::names()));
        }
    }
    auto oneOf = [&](const std::string& p, const std::string& val, const std::vector<std::string>& allowed) {
        if (!containsStr(allowed, val)) error(p, "'" + val + "' must be one of " + joinStr(allowed));
    };
    auto sizeRange = [&](const std::string& p, int val, int lo, int hi) {
        if (val < lo || val > hi) error(p, "must be " + std::to_string(lo) + " to " + std::to_string(hi) + " (got " + std::to_string(val) + ")");
    };
    auto color = [&](const std::string& p, const std::string& val) {
        if (!val.empty() && !matchesColorPattern(val)) error(p, "must look like #rrggbb");
    };
    auto source = [&](const std::string& p, const std::string& val, bool required = false) {
        if (val.empty() && !required) return;
        const auto parsed = HudSource::parse(val);
        if (!parsed.has_value()) {
            std::vector<std::string> namedDesc;
            for (const auto& n : HudSource::named()) namedDesc.push_back(n + ":<name>");
            error(p, "'" + val + "' is not a data source; use " + joinStr(HudSource::plain()) + " or " + joinStr(namedDesc));
        } else if (parsed->kind == "vital") {
            bool ok = false;
            for (const auto& v : definition.vitals) if (v.id == parsed->name) ok = true;
            if (!ok) error(p, "no vital '" + parsed->name + "'");
        } else if (parsed->kind == "attribute") {
            bool ok = false;
            for (const auto& a : definition.attributes) if (a.id == parsed->name) ok = true;
            if (!ok) error(p, "no attribute '" + parsed->name + "'");
        } else if (parsed->kind == "clock" && !definition.clock.has_value()) {
            error(p, "'" + val + "' needs a clock section in game.json");
        }
    };
    auto condition = [&](const std::string& p, const std::string& val) {
        if (val.empty()) return;
        const auto parsed = HudCondition::parse(val);
        if (!parsed.has_value()) {
            error(p, "'" + val + "' is not a condition; use a source (such as var:ready) or a source compared with a number (such as var:link>=100, with " +
                  joinStr(HudCondition::operators(), " ") + ")");
            return;
        }
        const std::string name = parsed->source.name.empty() ? parsed->source.kind : (parsed->source.kind + ":" + parsed->source.name);
        source(p, name);
    };
    auto checkIds = [&](const char* list, const std::vector<std::string>& vals) {
        for (size_t i = 0; i < vals.size(); ++i) {
            const std::string& id = vals[i];
            if (!matchesIdPattern(id)) error(std::string("/hud/") + list + "/" + std::to_string(i) + "/id", "'" + id + "' must be lowercase letters, digits and '_' and start with a letter");
            for (size_t j = 0; j < i; ++j) {
                if (vals[j] == id) { error(std::string("/hud/") + list + "/" + std::to_string(i) + "/id", "'" + id + "' is used twice"); break; }
            }
        }
    };
    std::vector<std::string> pIds, rIds, bIds;
    std::set<std::string> panelSet;
    for (const auto& p : hud.panels) { pIds.push_back(p.id); panelSet.insert(p.id); }
    for (const auto& r : hud.readouts) rIds.push_back(r.id);
    for (const auto& b : hud.buttons) bIds.push_back(b.id);
    checkIds("panels", pIds);
    checkIds("readouts", rIds);
    checkIds("buttons", bIds);

    for (size_t i = 0; i < hud.panels.size(); ++i) {
        const auto& p = hud.panels[i];
        const std::string at = "/hud/panels/" + std::to_string(i);
        oneOf(at + "/anchor", p.anchor, HudAnchor::all());
        oneOf(at + "/direction", p.direction, HudFlow::all());
        oneOf(at + "/showOn", p.showOn, HudPlatform::names());
        sizeRange(at + "/x", p.x, -4000, 4000);
        sizeRange(at + "/y", p.y, -4000, 4000);
        sizeRange(at + "/wrap", p.wrap, 0, 1000);
        sizeRange(at + "/spacing", p.spacing, 0, 100);
    }
    for (size_t i = 0; i < hud.readouts.size(); ++i) {
        const auto& r = hud.readouts[i];
        const std::string at = "/hud/readouts/" + std::to_string(i);
        if (!panelSet.contains(r.panel)) error(at + "/panel", "no panel '" + r.panel + "'");
        source(at + "/source", r.source, true);
        source(at + "/maxSource", r.maxSource);
        condition(at + "/showWhen", r.showWhen);
        oneOf(at + "/style", r.style, HudStyleName::all());
        const bool ownMax = r.source.starts_with("vital:") || r.source == "xp";
        if (r.style != HudStyleName::kText && !ownMax && !r.max.has_value() && r.maxSource.empty()) {
            error(at + "/max", "a " + r.style + " of '" + r.source + "' needs 'max' or 'maxSource'");
        }
        if (r.max.has_value()) sizeRange(at + "/max", *r.max, 1, 1'000'000'000);
        if (r.label.size() > 60) error(at + "/label", "must be at most 60 characters");
        color(at + "/color", r.color);
        sizeRange(at + "/width", r.width, 8, 2000);
        sizeRange(at + "/height", r.height, 4, 400);
        if (!r.valueNames.empty() && r.style != HudStyleName::kText) error(at + "/valueNames", "only a text readout can show words for its value");
        if (r.valueNames.size() > 50) error(at + "/valueNames", "must have at most 50 entries");
        for (size_t n = 0; n < r.valueNames.size(); ++n) {
            if (r.valueNames[n].size() > 40) error(at + "/valueNames/" + std::to_string(n), "must be at most 40 characters");
        }
    }
    std::set<std::string> keys;
    for (size_t i = 0; i < hud.buttons.size(); ++i) {
        const auto& b = hud.buttons[i];
        const std::string at = "/hud/buttons/" + std::to_string(i);
        if (!panelSet.contains(b.panel)) error(at + "/panel", "no panel '" + b.panel + "'");
        if (!HudAction::parse(b.action).has_value()) {
            error(at + "/action", "'" + b.action + "' is not an action; use command:/..., do:" +
                  joinStr(HudAction::doVerbs(), "|") + ", open:" + joinStr(HudAction::openWindows(), "|") +
                  ", spell:<id>, item:<id>, hotbar:1-10 or input:" + joinStr(HudAction::inputs(), "|"));
        }
        if (!b.key.empty()) {
            const auto key = HudKeys::canonical(b.key);
            if (!key.has_value()) error(at + "/key", "'" + b.key + "' is not a usable key (F1 and Esc belong to the engine)");
            else if (!keys.insert(*key).second) error(at + "/key", "'" + *key + "' is already used by another button");
        }
        if (b.label.size() > 40) error(at + "/label", "must be at most 40 characters");
        if (b.icon < 0) error(at + "/icon", "must be 0 or an item icon id");
        source(at + "/badge", b.badge);
        condition(at + "/showWhen", b.showWhen);
        condition(at + "/enableWhen", b.enableWhen);
        oneOf(at + "/shape", b.shape, HudButtonShape::all());
        color(at + "/color", b.color);
        sizeRange(at + "/width", b.width, 24, 2000);
        sizeRange(at + "/height", b.height, 24, 400);
    }
    bool hidesMenu = false;
    for (const auto& mp : HudBuiltin::menuPieces()) if (hud.hides(mp)) hidesMenu = true;
    if (hidesMenu) {
        std::set<std::string> everywhere;
        for (const auto& p : hud.panels) if (p.showOn == HudPlatform::kAll) everywhere.insert(p.id);
        bool hasEscape = false;
        for (const auto& b : hud.buttons) {
            if (b.action == "open:menu" && everywhere.contains(b.panel) && b.showWhen.empty() && b.enableWhen.empty()) {
                hasEscape = true;
                break;
            }
        }
        if (!hasEscape) {
            error("/hud/hide", "hiding " + joinStr(HudBuiltin::menuPieces(), " or ") +
                  " needs a button with action 'open:menu' on a panel shown on all platforms, with no showWhen or enableWhen");
        }
    }
}

void checkSprites(const GameDefinition& definition, const IssueFn& error) {
    if (!definition.sprites.has_value()) return;
    const auto& sprites = *definition.sprites;
    if (sprites.cellWidth < SpriteProfile::kMinCell || sprites.cellWidth > SpriteProfile::kMaxCell) {
        error("/sprites/cellWidth", "must be between " + std::to_string(SpriteProfile::kMinCell) + " and " + std::to_string(SpriteProfile::kMaxCell));
    }
    if (sprites.cellHeight < SpriteProfile::kMinCell || sprites.cellHeight > SpriteProfile::kMaxCell) {
        error("/sprites/cellHeight", "must be between " + std::to_string(SpriteProfile::kMinCell) + " and " + std::to_string(SpriteProfile::kMaxCell));
    }
    auto walkIt = sprites.stateFrames.find(SpriteState::WALK);
    if (walkIt == sprites.stateFrames.end() || walkIt->second < 1) {
        error("/sprites/stateFrames/walk", "walk state must declare at least 1 frame");
    }
    for (const auto& [state, frames] : sprites.stateFrames) {
        if (frames < 0 || frames > SpriteProfile::kMaxFramesPerState) {
            error("/sprites/stateFrames/" + spriteStateLower(state),
                  "must be between 0 and " + std::to_string(SpriteProfile::kMaxFramesPerState));
        }
    }
    if (static_cast<int64_t>(sprites.cellWidth) * sprites.totalFrames() > SpriteProfile::kMaxSheetEdge) {
        error("/sprites/stateFrames", "total sheet width (" + std::to_string(sprites.sheetWidth()) +
              "px) exceeds " + std::to_string(SpriteProfile::kMaxSheetEdge) + "px limit");
    }
    for (const auto& [id, scale] : sprites.scales) {
        if (id <= 0) error("/sprites/scales/" + std::to_string(id), "sprite ids start at 1");
        if (std::isnan(scale) || scale < SpriteProfile::kMinScale || scale > SpriteProfile::kMaxScale) {
            std::ostringstream oss;
            oss << "must be between " << SpriteProfile::kMinScale << " and " << SpriteProfile::kMaxScale;
            error("/sprites/scales/" + std::to_string(id), oss.str());
        }
    }
    for (const auto& [id, h] : sprites.uiHeights) {
        if (id <= 0) error("/sprites/uiHeights/" + std::to_string(id), "sprite ids start at 1");
        if (h < 1 || h > sprites.cellHeight) {
            error("/sprites/uiHeights/" + std::to_string(id), "must be between 1 and the cell height (" + std::to_string(sprites.cellHeight) + ")");
        }
    }
    for (int id : sprites.bakedGear) {
        if (id <= 0) error("/sprites/bakedGear", "sprite ids start at 1 (found " + std::to_string(id) + ")");
    }
    if (sprites.directions != SpriteProfile::kDirections && sprites.directions != SpriteProfile::kDirections8) {
        error("/sprites/directions", "directions must be 4 or 8 (got " + std::to_string(sprites.directions) + ")");
    }
    if (static_cast<int64_t>(sprites.cellHeight) * sprites.directions > SpriteProfile::kMaxSheetEdge) {
        error("/sprites/cellHeight", "total sheet height (" + std::to_string(sprites.sheetHeight()) +
              "px) exceeds " + std::to_string(SpriteProfile::kMaxSheetEdge) + "px limit");
    }
}

} // namespace

void checkContentSections(const GameDefinition& definition, const IssueFn& error) {
    checkFarming(definition, error);
    checkHousing(definition, error);
    checkWorldObjects(definition, error);
    checkClassPassives(definition, error);
    checkTuning(definition, error);
    checkSchedules(definition, error);
    checkWeather(definition, error);
    checkOnboarding(definition, error);
    checkHud(definition, error);
    checkSprites(definition, error);
}

} // namespace morgana::domain::game::detail
