#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <algorithm>
#include <set>
#include <string>

namespace morgana::domain::game::detail {

void checkTrailingRules(const GameDefinition& definition, const IssueFn& error) {
    if (definition.gearUpgrade.has_value()) {
        const auto& g = *definition.gearUpgrade;
        if (g.maxSockets < 1 || g.maxSockets > 6) error("/gearUpgrade/maxSockets", "must be 1 to 6 (got " + std::to_string(g.maxSockets) + ")");
        for (size_t i = 0; i < g.socketCosts.size(); ++i) {
            const auto& c = g.socketCosts[i];
            bool bad = c.materials.empty();
            for (const auto& [id, n] : c.materials) if (id < 1 || n < 1 || n > 9999) bad = true;
            if (bad) error("/gearUpgrade/socketCosts/" + std::to_string(i) + "/materials", "must name items with amounts of 1 to 9999");
        }
        if (g.quality.has_value()) {
            const auto& q = *g.quality;
            std::set<std::string> rarityIds;
            if (definition.loot.has_value()) for (const auto& r : definition.loot->rarities) rarityIds.insert(r.id);
            if (q.steps.empty()) error("/gearUpgrade/quality/steps", "needs at least one step");
            std::set<std::string> seen;
            for (size_t i = 0; i < q.steps.size(); ++i) {
                const auto& st = q.steps[i];
                const std::string sp = "/gearUpgrade/quality/steps/" + std::to_string(i);
                if (!rarityIds.contains(st.rarityId)) error(sp + "/rarityId", "must be a rarity of loot.rarities (got \"" + st.rarityId + "\")");
                if (st.chanceBasisPoints < 1 || st.chanceBasisPoints > 10'000) error(sp + "/chanceBasisPoints", "must be 1 to 10000 (got " + std::to_string(st.chanceBasisPoints) + ")");
                if (st.materialItemId < 0) error(sp + "/materialItemId", "must be 0 (the event's material) or an item id");
                if (st.materialAmount < 1 || st.materialAmount > 9999) error(sp + "/materialAmount", "must be 1 to 9999 (got " + std::to_string(st.materialAmount) + ")");
                seen.insert(st.rarityId);
            }
            if (seen.size() != q.steps.size()) error("/gearUpgrade/quality/steps", "each rarity may appear once");
            if (q.pityBonusBasisPointsPerStack < 0 || q.pityBonusBasisPointsPerStack > 10'000) error("/gearUpgrade/quality/pityBonusBasisPointsPerStack", "must be 0 to 10000");
            if (q.maxPityStacks < 0 || q.maxPityStacks > 1000) error("/gearUpgrade/quality/maxPityStacks", "must be 0 to 1000");
            if (q.pityGainPerFailure < 0 || q.pityGainPerFailure > 100) error("/gearUpgrade/quality/pityGainPerFailure", "must be 0 to 100");
            if (q.socketChanceBasisPoints < 0 || q.socketChanceBasisPoints > 10'000) error("/gearUpgrade/quality/socketChanceBasisPoints", "must be 0 to 10000");
        }
        if (g.enhancement.has_value()) {
            const auto& e = *g.enhancement;
            constexpr int maxPlus = item::ItemStack::kMaxPlus;
            if (e.tiers.empty() || static_cast<int>(e.tiers.size()) > maxPlus) error("/gearUpgrade/enhancement/tiers", "must hold 1 to " + std::to_string(maxPlus) + " tiers (got " + std::to_string(e.tiers.size()) + ")");
            for (size_t i = 0; i < e.tiers.size(); ++i) {
                const auto& t = e.tiers[i];
                const std::string tp = "/gearUpgrade/enhancement/tiers/" + std::to_string(i);
                if (t.plus != static_cast<int>(i) + 1) error(tp + "/plus", "must be " + std::to_string(i + 1) + ": tiers run +1, +2, +3 with no gaps (got " + std::to_string(t.plus) + ")");
                if (t.chanceBasisPoints < 1 || t.chanceBasisPoints > 10'000) error(tp + "/chanceBasisPoints", "must be 1 to 10000 (got " + std::to_string(t.chanceBasisPoints) + ")");
                if (t.materialItemId < 1) error(tp + "/materialItemId", "must name an item");
                if (t.materialAmount < 1 || t.materialAmount > 9999) error(tp + "/materialAmount", "must be 1 to 9999 (got " + std::to_string(t.materialAmount) + ")");
            }
            if (e.pityBonusBasisPointsPerStack < 0 || e.pityBonusBasisPointsPerStack > 10'000) error("/gearUpgrade/enhancement/pityBonusBasisPointsPerStack", "must be 0 to 10000");
            if (e.maxPityStacks < 0 || e.maxPityStacks > 1000) error("/gearUpgrade/enhancement/maxPityStacks", "must be 0 to 1000");
            if (e.pityGainPerFailure < 0 || e.pityGainPerFailure > 100) error("/gearUpgrade/enhancement/pityGainPerFailure", "must be 0 to 100");
            if (e.failDurabilityLoss < 0 || e.failDurabilityLoss > 100) error("/gearUpgrade/enhancement/failDurabilityLoss", "must be 0 to 100");
            if (e.dropPlusOnFailFrom < 0 || e.dropPlusOnFailFrom > maxPlus) error("/gearUpgrade/enhancement/dropPlusOnFailFrom", "must be 0 (never) or a + level up to " + std::to_string(maxPlus));
        }
    }
    if (definition.runs.has_value()) {
        const auto& runs = *definition.runs;
        if (runs.timeLimitTicks < 0 || runs.timeLimitTicks > 1'000'000) error("/runs/timeLimitTicks", "must be 0 to 1000000 (got " + std::to_string(runs.timeLimitTicks) + ")");
        if (runs.disconnectGraceTicks < 0 || runs.disconnectGraceTicks > 72'000) error("/runs/disconnectGraceTicks", "must be 0 to 72000 (got " + std::to_string(runs.disconnectGraceTicks) + ")");
        for (int id : runs.metaCurrencyItemIds) if (id < 1) error("/runs/metaCurrencyItemIds", "item ids must be >= 1 (got " + std::to_string(id) + ")");
    }
    if (definition.rebirth.has_value()) {
        const auto& r = *definition.rebirth;
        if (!matchesIdPattern(r.countVariable)) error("/rebirth/countVariable", "must be lowercase letters, digits or '_' and start with a letter");
        const int maxLv = definition.progression.maxLevel;
        if (r.minLevel < 2 || r.minLevel > maxLv) error("/rebirth/minLevel", "must be 2 to the maximum level " + std::to_string(maxLv) + " (got " + std::to_string(r.minLevel) + ")");
        if (r.resetLevel < 1 || r.resetLevel >= std::max(2, r.minLevel)) error("/rebirth/resetLevel", "must be 1 to below minLevel (got " + std::to_string(r.resetLevel) + ")");
        if (r.maxRebirths < 1 || r.maxRebirths > 20) error("/rebirth/maxRebirths", "must be 1 to 20 (got " + std::to_string(r.maxRebirths) + ")");
        if (r.bonusStatPointsPerRebirth < 0 || r.bonusStatPointsPerRebirth > 10'000) error("/rebirth/bonusStatPointsPerRebirth", "must be 0 to 10000 (got " + std::to_string(r.bonusStatPointsPerRebirth) + ")");
        for (const auto& [k, v] : r.grantSpellIds) {
            (void)v;
            if (k < 1 || k > r.maxRebirths) error("/rebirth/grantSpellIds/" + std::to_string(k), "rebirth number must be 1 to " + std::to_string(r.maxRebirths));
        }
    }
    if (definition.townGate.has_value()) {
        const auto& t = *definition.townGate;
        if (t.towns.empty()) error("/townGate/towns", "list at least one town");
        std::set<int> maps;
        for (size_t i = 0; i < t.towns.size(); ++i) {
            const auto& tw = t.towns[i];
            if (isBlank(tw.name)) error("/townGate/towns/" + std::to_string(i) + "/name", "must not be blank");
            if (tw.mapId < 1) error("/townGate/towns/" + std::to_string(i) + "/mapId", "must be a map id of 1 or more (got " + std::to_string(tw.mapId) + ")");
            if (tw.x < 0 || tw.y < 0) error("/townGate/towns/" + std::to_string(i) + "/x", "coordinates must be 0 or more");
            maps.insert(tw.mapId);
        }
        if (maps.size() != t.towns.size()) error("/townGate/towns", "two towns share a map");
    }
    if (definition.sprint.has_value()) {
        const auto& sp = *definition.sprint;
        if (sp.speedPercent < 100 || sp.speedPercent > 200) error("/sprint/speedPercent", "must be 100 to 200 (got " + std::to_string(sp.speedPercent) + ")");
        if (sp.stepsPerStamina < 1 || sp.stepsPerStamina > 100) error("/sprint/stepsPerStamina", "must be 1 to 100 (got " + std::to_string(sp.stepsPerStamina) + ")");
        bool ok = false;
        for (const auto& v : definition.vitals) if (v.id == sp.staminaVitalId) ok = true;
        if (!ok) error("/sprint/staminaVitalId", "no vital named '" + sp.staminaVitalId + "'");
    }
    if (definition.paragon.has_value()) {
        const auto& g = *definition.paragon;
        if (!matchesIdPattern(g.variable)) error("/paragon/variable", "must be lowercase letters, digits or '_' and start with a letter");
        if (g.xpBase < 1 || g.xpBase > 1'000'000'000LL) error("/paragon/xpBase", "must be 1 to 1000000000 (got " + std::to_string(g.xpBase) + ")");
        if (g.xpStep < 0 || g.xpStep > 1'000'000'000LL) error("/paragon/xpStep", "must be 0 to 1000000000 (got " + std::to_string(g.xpStep) + ")");
        if (g.statPointsPerLevel < 0 || g.statPointsPerLevel > 1000) error("/paragon/statPointsPerLevel", "must be 0 to 1000 (got " + std::to_string(g.statPointsPerLevel) + ")");
        if (g.maxLevels < 1 || g.maxLevels > 10'000) error("/paragon/maxLevels", "must be 1 to 10000 (got " + std::to_string(g.maxLevels) + ")");
    }
    if (definition.durability.has_value()) {
        const auto& d = *definition.durability;
        if (d.weaponWearChancePercent < 0 || d.weaponWearChancePercent > 100) error("/durability/weaponWearChancePercent", "must be 0 to 100 (got " + std::to_string(d.weaponWearChancePercent) + ")");
        if (d.armorWearChancePercent < 0 || d.armorWearChancePercent > 100) error("/durability/armorWearChancePercent", "must be 0 to 100 (got " + std::to_string(d.armorWearChancePercent) + ")");
        if (d.wearPerHit < 1 || d.wearPerHit > 100) error("/durability/wearPerHit", "must be 1 to 100 (got " + std::to_string(d.wearPerHit) + ")");
        if (d.repairPricePercent < 0 || d.repairPricePercent > 10'000) error("/durability/repairPricePercent", "must be 0 to 10000 (got " + std::to_string(d.repairPricePercent) + ")");
        if (d.brokenStatPercent < 0 || d.brokenStatPercent > 100) error("/durability/brokenStatPercent", "must be 0 to 100 (got " + std::to_string(d.brokenStatPercent) + ")");
    }
    if (definition.xpGauge.has_value()) {
        const auto& g = *definition.xpGauge;
        bool ok = false;
        for (const auto& v : definition.vitals) if (v.id == g.vitalId) ok = true;
        if (!ok) error("/xpGauge/vitalId", "no vital with id \"" + g.vitalId + "\"");
        if (g.gainPerKill < 0 || g.gainPerKill > 10'000) error("/xpGauge/gainPerKill", "must be 0 to 10000 (got " + std::to_string(g.gainPerKill) + ")");
    }
    if (definition.equipmentSlots.has_value()) {
        const auto& slots = *definition.equipmentSlots;
        if (slots.empty() || slots.size() > 32) error("/equipmentSlots", "needs 1 to 32 slots (got " + std::to_string(slots.size()) + ")");
        std::set<std::string> seen;
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto& sl = slots[i];
            if (!matchesSlotIdPattern(sl.id)) error("/equipmentSlots/" + std::to_string(i) + "/id", "must be upper-case letters, digits and underscores, starting with a letter (got \"" + sl.id + "\")");
            if (!seen.insert(sl.id).second) error("/equipmentSlots/" + std::to_string(i) + "/id", "duplicate slot id \"" + sl.id + "\"");
            if (isBlank(sl.name)) error("/equipmentSlots/" + std::to_string(i) + "/name", "must not be blank");
        }
        if (!seen.contains("WEAPON")) error("/equipmentSlots", "must include the WEAPON slot (combat reads it)");
    }
    if (definition.stall.has_value()) {
        const auto& s = *definition.stall;
        if (s.maxListings < 1 || s.maxListings > 100) error("/stall/maxListings", "must be 1 to 100 (got " + std::to_string(s.maxListings) + ")");
        if (s.rangeTiles < 1 || s.rangeTiles > 50) error("/stall/rangeTiles", "must be 1 to 50 (got " + std::to_string(s.rangeTiles) + ")");
        if (s.currencyItemId < 1) error("/stall/currencyItemId", "must be an item id (got " + std::to_string(s.currencyItemId) + ")");
    }
    if (definition.arena.has_value()) {
        const auto& a = *definition.arena;
        bool badSize = a.teamSizes.empty();
        int biggest = 1;
        for (int sz : a.teamSizes) { if (sz < 1 || sz > 10) badSize = true; biggest = std::max(biggest, sz); }
        if (badSize) error("/arena/teamSizes", "needs at least one size, each 1 to 10");
        if (static_cast<int>(a.teamASpawns.size()) < biggest) error("/arena/teamASpawns", "needs a spot for each member of the biggest team (" + std::to_string(biggest) + "), has " + std::to_string(a.teamASpawns.size()));
        if (static_cast<int>(a.teamBSpawns.size()) < biggest) error("/arena/teamBSpawns", "needs a spot for each member of the biggest team (" + std::to_string(biggest) + "), has " + std::to_string(a.teamBSpawns.size()));
        if (a.countdownTicks < 0 || a.countdownTicks > 6000) error("/arena/countdownTicks", "must be 0 to 6000 (got " + std::to_string(a.countdownTicks) + ")");
        if (a.matchTicks < 100 || a.matchTicks > 100'000) error("/arena/matchTicks", "must be 100 to 100000 (got " + std::to_string(a.matchTicks) + ")");
        if (a.ratingK < 1 || a.ratingK > 200) error("/arena/ratingK", "must be 1 to 200 (got " + std::to_string(a.ratingK) + ")");
        if (a.maxRatingGap < 0 || a.gapGrowth < 0 || a.gapGrowthTicks < 1) error("/arena/maxRatingGap", "the rating gap settings must not be negative, and gapGrowthTicks must be at least 1");
        bool badRew = false;
        for (const auto& [k, v] : a.winnerRewards) { (void)k; if (v < 1) badRew = true; }
        for (const auto& [k, v] : a.loserRewards) { (void)k; if (v < 1) badRew = true; }
        if (badRew) error("/arena/winnerRewards", "every reward amount must be at least 1");
    }
    {
        const auto& n = definition.combat.npcs;
        if (n.threatSwitchPercent != 0 && (n.threatSwitchPercent < 100 || n.threatSwitchPercent > 1000)) error("/combat/npcs/threatSwitchPercent", "must be 0 (off) or 100 to 1000 (got " + std::to_string(n.threatSwitchPercent) + ")");
        if (n.tauntThreatPercent < 100 || n.tauntThreatPercent > 1000) error("/combat/npcs/tauntThreatPercent", "must be 100 to 1000 (got " + std::to_string(n.tauntThreatPercent) + ")");
        if (n.healThreatPercent < 0 || n.healThreatPercent > 1000) error("/combat/npcs/healThreatPercent", "must be 0 to 1000 (got " + std::to_string(n.healThreatPercent) + ")");
    }
    if (definition.bestiary.has_value()) {
        const auto& b = *definition.bestiary;
        if (b.statsAfterKills < 1 || b.statsAfterKills > 10'000) error("/bestiary/statsAfterKills", "must be 1 to 10000 (got " + std::to_string(b.statsAfterKills) + ")");
        if (b.dropsAfterKills < 1 || b.dropsAfterKills > 10'000) error("/bestiary/dropsAfterKills", "must be 1 to 10000 (got " + std::to_string(b.dropsAfterKills) + ")");
    }
    if (definition.exploration.has_value()) {
        const auto& e = *definition.exploration;
        std::set<std::string> names;
        for (size_t i = 0; i < e.revealAreas.size(); ++i) {
            const auto& a = e.revealAreas[i];
            if (isBlank(a.name)) error("/exploration/revealAreas/" + std::to_string(i) + "/name", "must not be blank");
            if (a.mapId < 1) error("/exploration/revealAreas/" + std::to_string(i) + "/mapId", "must be a map id of 1 or more (got " + std::to_string(a.mapId) + ")");
            if (a.x < 0 || a.y < 0) error("/exploration/revealAreas/" + std::to_string(i) + "/x", "the top left corner must be 0 or more");
            if (a.width < 1 || a.height < 1) error("/exploration/revealAreas/" + std::to_string(i) + "/width", "must cover at least one tile");
            names.insert(a.name);
        }
        if (names.size() != e.revealAreas.size()) error("/exploration/revealAreas", "two areas share a name");
    }
    if (definition.guildWar.has_value()) {
        const auto& w = *definition.guildWar;
        if (w.durationTicks < 1 || w.durationTicks > 10'000'000) error("/guildWar/durationTicks", "must be 1 to 10000000 (got " + std::to_string(w.durationTicks) + ")");
        if (w.intervalTicks != 0 && w.intervalTicks <= w.durationTicks) error("/guildWar/intervalTicks", "must be 0 (staff start only) or longer than durationTicks (got " + std::to_string(w.intervalTicks) + ")");
        if (w.minDamage < 1) error("/guildWar/minDamage", "must be at least 1 (got " + std::to_string(w.minDamage) + ")");
        for (const auto& [k, v] : w.rewardItems) { (void)k; if (v < 1) { error("/guildWar/rewardItems", "every amount must be at least 1"); break; } }
    }
    if (definition.guildBank.has_value()) {
        const auto& b = *definition.guildBank;
        if (b.defaultWithdrawRank != "Founder" && b.defaultWithdrawRank != "Officer" && b.defaultWithdrawRank != "Member") {
            error("/guildBank/defaultWithdrawRank", "must be Founder, Officer or Member (got " + b.defaultWithdrawRank + ")");
        }
        if (b.logEntries < 1 || b.logEntries > 500) error("/guildBank/logEntries", "must be 1 to 500 (got " + std::to_string(b.logEntries) + ")");
        if (b.tabSlots < 1 || b.tabSlots > 200) error("/guildBank/tabSlots", "must be 1 to 200 (got " + std::to_string(b.tabSlots) + ")");
        if (b.limitDayTicks < 1 || b.limitDayTicks > 100'000'000LL) error("/guildBank/limitDayTicks", "must be 1 to 100000000 (got " + std::to_string(b.limitDayTicks) + ")");
        for (const auto& [rank, limit] : b.withdrawLimits) {
            if (rank != "Officer" && rank != "Member") error("/guildBank/withdrawLimits", "rank must be Officer or Member (got " + rank + "); the founder has no limit");
            if (limit < 1) error("/guildBank/withdrawLimits/" + rank, "must be at least 1 (got " + std::to_string(limit) + ")");
        }
        int64_t extra = 0;
        bool badUp = false;
        for (const auto& up : b.upgrades) { if (up.cost < 0 || up.extraSlots < 1) badUp = true; extra += up.extraSlots; }
        if (badUp) error("/guildBank/upgrades", "every upgrade needs a cost of 0 or more and at least 1 extra slot");
        if (item::Inventory::kDefaultBankSlots + extra > item::Inventory::kMaxSlotsLimit) {
            error("/guildBank/upgrades", "the vault cannot grow past " + std::to_string(item::Inventory::kMaxSlotsLimit) + " slots");
        }
        if (b.reachTiles < 1 || b.reachTiles > 20) error("/guildBank/reachTiles", "must be 1 to 20 (got " + std::to_string(b.reachTiles) + ")");
    }
    if (definition.ghost.has_value()) {
        const auto& g = *definition.ghost;
        if (g.autoReleaseTicks < 0 || g.autoReleaseTicks > 1'000'000) error("/ghost/autoReleaseTicks", "must be 0 to 1000000 (got " + std::to_string(g.autoReleaseTicks) + ")");
        if (g.deathWearPoints < 0 || g.deathWearPoints > 100) error("/ghost/deathWearPoints", "must be 0 to 100 (got " + std::to_string(g.deathWearPoints) + ")");
        if (g.selfReviveAfterTicks < 0 || g.selfReviveAfterTicks > 1'000'000) error("/ghost/selfReviveAfterTicks", "must be 0 to 1000000 (got " + std::to_string(g.selfReviveAfterTicks) + ")");
        if (g.selfRevivePercent < 1 || g.selfRevivePercent > 100) error("/ghost/selfRevivePercent", "must be 1 to 100 (got " + std::to_string(g.selfRevivePercent) + ")");
    }
    if (definition.rested.has_value()) {
        const auto& r = *definition.rested;
        if (r.poolPercentPerOfflineHour < 0 || r.poolPercentPerOfflineHour > 1000) error("/rested/poolPercentPerOfflineHour", "must be 0 to 1000 (got " + std::to_string(r.poolPercentPerOfflineHour) + ")");
        if (r.poolCapPercent < 0 || r.poolCapPercent > 10'000) error("/rested/poolCapPercent", "must be 0 to 10000 (got " + std::to_string(r.poolCapPercent) + ")");
        if (r.bonusPercent < 0 || r.bonusPercent > 1000) error("/rested/bonusPercent", "must be 0 to 1000 (got " + std::to_string(r.bonusPercent) + ")");
        if (r.catchUpPercent < 0 || r.catchUpPercent > 1000) error("/rested/catchUpPercent", "must be 0 to 1000 (got " + std::to_string(r.catchUpPercent) + ")");
        if (r.catchUpBelowLevel < 0 || r.catchUpBelowLevel > definition.progression.maxLevel) error("/rested/catchUpBelowLevel", "must be 0 to the level cap (got " + std::to_string(r.catchUpBelowLevel) + ")");
    }
    if (definition.dualWield.has_value()) {
        const auto& d = *definition.dualWield;
        if (d.strikeChancePercent < 0 || d.strikeChancePercent > 100) error("/dualWield/strikeChancePercent", "must be 0 to 100 (got " + std::to_string(d.strikeChancePercent) + ")");
        if (d.damagePercent < 1 || d.damagePercent > 300) error("/dualWield/damagePercent", "must be 1 to 300 (got " + std::to_string(d.damagePercent) + ")");
        if (d.enabled && !definition.hasSlot(item::EquipmentSlot{"SHIELD"})) error("/dualWield", "needs the SHIELD (off-hand) equipment slot");
    }
    if (definition.promotion.has_value()) {
        const auto& p = *definition.promotion;
        if (isBlank(p.variable)) error("/promotion/variable", "must not be blank");
        if (isBlank(p.startName)) error("/promotion/startName", "must not be blank");
        if (p.tiers.empty() || p.tiers.size() > 10) error("/promotion/tiers", "needs 1 to 10 tiers (got " + std::to_string(p.tiers.size()) + ")");
        int previous = 1;
        for (size_t i = 0; i < p.tiers.size(); ++i) {
            const auto& t = p.tiers[i];
            const std::string tp = "/promotion/tiers/" + std::to_string(i);
            if (isBlank(t.name)) error(tp + "/name", "must not be blank");
            if (t.minLevel < 2 || t.minLevel > definition.progression.maxLevel) error(tp + "/minLevel", "must be 2 to the maximum level " + std::to_string(definition.progression.maxLevel) + " (got " + std::to_string(t.minLevel) + ")");
            if (t.minLevel < previous) error(tp + "/minLevel", "must not be lower than the tier before it (" + std::to_string(previous) + ")");
            if (t.bonusStatPoints < 0 || t.bonusStatPoints > 10'000) error(tp + "/bonusStatPoints", "must be 0 to 10000 (got " + std::to_string(t.bonusStatPoints) + ")");
            previous = t.minLevel;
        }
    }
}

} // namespace morgana::domain::game::detail
