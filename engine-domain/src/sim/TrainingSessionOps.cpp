#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace morgana::domain::sim {

namespace {

constexpr int64_t kMillisPerDay = 86'400'000LL;

std::string upperCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

std::string trimUpper(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return upperCopy(s.substr(a, b - a));
}

std::string trimCopy(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string capitalizeFirst(std::string_view s) {
    std::string out(s);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    bool neg = false;
    if (s[0] == '-') { neg = true; i = 1; }
    else if (s[0] == '+') { i = 1; }
    if (i >= s.size()) return std::nullopt;
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c < '0' || c > '9') return std::nullopt;
        val = val * 10 + (c - '0');
        if (val > static_cast<int64_t>(std::numeric_limits<int>::max()) + (neg ? 1LL : 0LL)) return std::nullopt;
    }
    return static_cast<int>(neg ? -val : val);
}

int trainingSkillPoints(const WorldSimulation& sim, int hits) {
    const auto& sm = sim.game.definition().skillMastery;
    if (!sm.has_value() || !sm->isDamageMode()) return hits;
    const int64_t pts = static_cast<int64_t>(hits) * static_cast<int64_t>(std::max(1, sm->trainingProgressPerHit));
    return static_cast<int>(std::min<int64_t>(pts, std::numeric_limits<int>::max()));
}

std::string trainingFocusDisplayName(const WorldSimulation& sim, std::string_view focusKind, std::string_view focusId) {
    if (focusKind == entity::TrainingFocusKind::kWeapon) {
        if (sim.game.definition().weaponProficiency.has_value()) {
            for (const auto& wt : sim.game.definition().weaponProficiency->weaponTypes) {
                if (wt.id == focusId) return wt.name;
            }
        }
        return capitalizeFirst(focusId);
    }
    if (focusKind == entity::TrainingFocusKind::kSkill) {
        const auto sid = parseIntStrict(focusId);
        if (sid.has_value()) {
            auto it = sim.actionSkills.find(*sid);
            if (it != sim.actionSkills.end()) return it->second.name;
        }
        return "Skill #" + std::string(focusId);
    }
    return std::string(focusId);
}

} // namespace

std::vector<WorldSimulationEvent> setTrainingFocus(
    WorldSimulation& sim, std::string_view characterId, std::string_view focusKind, std::string_view focusId
) {
    std::vector<WorldSimulationEvent> out;
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return out;
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return out;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return out;
    const auto& player = pit->second;
    const std::string kind = trimUpper(focusKind);
    const std::string cleanId = trimCopy(focusId);

    if (kind == entity::TrainingFocusKind::kWeapon) {
        if (cleanId.empty()) return out;
    } else if (kind == entity::TrainingFocusKind::kSkill) {
        const auto sid = parseIntStrict(cleanId);
        if (!sid.has_value() || !sim.actionSkills.contains(*sid)) {
            out.push_back(sim.tellPlayer(player, "Unknown skill selected for training.", "WARNING"));
            return out;
        }
    } else {
        out.push_back(sim.tellPlayer(player, "Invalid training focus.", "WARNING"));
        return out;
    }

    auto updated = player;
    updated.trainingState.focusKind = kind;
    updated.trainingState.focusId = cleanId;
    sim.players[cid] = updated;
    const std::string label = trainingFocusDisplayName(sim, kind, cleanId);
    out.push_back(sim.tellPlayer(updated, "Training focus set to " + label + ".", "GOOD"));
    out.push_back(ev::CharacterUpdated{updated});
    return out;
}

std::vector<WorldSimulationEvent> fuelOfflineTraining(
    WorldSimulation& sim, std::string_view characterId, int slotIndex, int amount
) {
    std::vector<WorldSimulationEvent> out;
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return out;
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return out;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return out;
    auto player = pit->second;
    const int requested = std::max(1, amount);
    if (slotIndex < 0 || static_cast<size_t>(slotIndex) >= player.inventory.slots.size()) return out;
    const auto stackOpt = player.inventory.slots[static_cast<size_t>(slotIndex)];
    if (!stackOpt.has_value()) return out;
    const auto& stack = *stackOpt;
    auto iit = sim.items.find(stack.itemId);
    if (iit == sim.items.end()) return out;
    const auto& itemDef = iit->second;
    if (itemDef.trainingTier <= 0 || itemDef.trainingMinutes <= 0 || itemDef.trainingCapMinutes <= 0) {
        out.push_back(sim.tellPlayer(player, itemDef.name + " cannot be used for offline training.", "WARNING"));
        return out;
    }
    const auto& st = player.trainingState;
    if (st.foodTier != 0 && st.foodTier != itemDef.trainingTier) {
        out.push_back(sim.tellPlayer(
            player,
            "Rations are locked to Tier " + std::to_string(st.foodTier) +
            " food. Clear rations first to switch to Tier " + std::to_string(itemDef.trainingTier) + ".",
            "WARNING"
        ));
        return out;
    }
    const int capSeconds = (st.foodTier == 0) ? (itemDef.trainingCapMinutes * 60) : st.capSeconds;
    const int spaceSeconds = std::max(0, capSeconds - st.fueledSeconds);
    if (spaceSeconds <= 0) {
        out.push_back(sim.tellPlayer(
            player,
            "Offline training rations are already at the Tier " + std::to_string(st.foodTier) +
            " cap (" + std::to_string(capSeconds / 60) + "m).",
            "INFO"
        ));
        return out;
    }
    const int perItemSeconds = itemDef.trainingMinutes * 60;
    const int maxUsefulUnits = std::max(1, (spaceSeconds + perItemSeconds - 1) / perItemSeconds);
    const int unitsToUse = std::min(std::min(requested, stack.amount), maxUsefulUnits);
    if (unitsToUse <= 0) return out;

    const int remainingStack = stack.amount - unitsToUse;
    if (remainingStack > 0) {
        auto nextStack = stack;
        nextStack.amount = remainingStack;
        player.inventory.slots[static_cast<size_t>(slotIndex)] = nextStack;
    } else {
        player.inventory.slots[static_cast<size_t>(slotIndex)] = std::nullopt;
    }
    const int addedSeconds = std::min(spaceSeconds, unitsToUse * perItemSeconds);
    player.trainingState.foodTier = itemDef.trainingTier;
    player.trainingState.fueledSeconds = st.fueledSeconds + addedSeconds;
    player.trainingState.capSeconds = capSeconds;
    sim.players[cid] = player;
    out.push_back(sim.tellPlayer(
        player,
        "Loaded " + std::to_string(unitsToUse) + "x " + itemDef.name +
        " (+" + std::to_string(addedSeconds / 60) + "m). Offline rations: " +
        std::to_string(player.trainingState.fueledSeconds / 60) + "m / " +
        std::to_string(capSeconds / 60) + "m (Tier " + std::to_string(itemDef.trainingTier) + ").",
        "GOOD"
    ));
    out.push_back(ev::CharacterUpdated{player});
    return out;
}

std::vector<WorldSimulationEvent> clearOfflineTrainingFuel(WorldSimulation& sim, std::string_view characterId) {
    std::vector<WorldSimulationEvent> out;
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return out;
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return out;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return out;
    auto player = pit->second;
    if (player.trainingState.foodTier == 0 && player.trainingState.fueledSeconds == 0) return out;
    player.trainingState.foodTier = 0;
    player.trainingState.fueledSeconds = 0;
    player.trainingState.capSeconds = 0;
    sim.players[cid] = player;
    out.push_back(sim.tellPlayer(player, "Offline training rations cleared. You may now load any food tier.", "INFO"));
    out.push_back(ev::CharacterUpdated{player});
    return out;
}

std::vector<WorldSimulationEvent> toggleAfkTraining(WorldSimulation& sim, std::string_view characterId, bool active) {
    std::vector<WorldSimulationEvent> out;
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return out;
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return out;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return out;
    auto player = pit->second;
    const int64_t dayIndex = sim.wallClockMillis > 0 ? (sim.wallClockMillis / kMillisPerDay) : player.trainingState.afkDayIndex;
    auto& st = player.trainingState;
    if (dayIndex > 0 && st.afkDayIndex != dayIndex) {
        st.afkDayIndex = dayIndex;
        st.afkUsedSecondsToday = 0;
    }
    if (active) {
        if (st.focusKind.empty() || st.focusId.empty()) {
            out.push_back(sim.tellPlayer(player, "Choose a weapon or skill to train before starting AFK mode.", "WARNING"));
            return out;
        }
        const int remaining = st.remainingAfkSeconds(cfg->onlineAfkDailyLimitMinutes, dayIndex);
        if (remaining <= 0) {
            out.push_back(sim.tellPlayer(
                player,
                "Daily online AFK training limit (" + std::to_string(cfg->onlineAfkDailyLimitMinutes) + "m) reached. Resets at 00:00 UTC.",
                "WARNING"
            ));
            return out;
        }
        st.afkActive = true;
        sim.players[cid] = player;
        const std::string focusName = trainingFocusDisplayName(sim, st.focusKind, st.focusId);
        out.push_back(sim.tellPlayer(
            player,
            "Online AFK training started for " + focusName + " (" +
            std::to_string(remaining / 60) + "m " + std::to_string(remaining % 60) + "s left today).",
            "GOOD"
        ));
        out.push_back(ev::CharacterUpdated{player});
    } else {
        if (!st.afkActive) return out;
        st.afkActive = false;
        sim.players[cid] = player;
        out.push_back(sim.tellPlayer(player, "Online AFK training paused.", "INFO"));
        out.push_back(ev::CharacterUpdated{player});
    }
    return out;
}

entity::CharacterState resolveOfflineTrainingOnLogin(
    WorldSimulation& sim, const entity::CharacterState& character, std::vector<WorldSimulationEvent>& out
) {
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return character;
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return character;
    const int64_t nowMs = sim.wallClockMillis;
    auto updated = character;
    auto& st = updated.trainingState;
    st.afkActive = false;
    const int64_t dayIndex = nowMs > 0 ? (nowMs / kMillisPerDay) : st.afkDayIndex;
    if (dayIndex > 0 && st.afkDayIndex != dayIndex) {
        st.afkDayIndex = dayIndex;
        st.afkUsedSecondsToday = 0;
    }
    if (nowMs <= 0) return updated;

    const int64_t lastMs = st.lastOnlineEpochMs;
    if (lastMs <= 0 || nowMs <= lastMs || st.fueledSeconds <= 0 || st.focusKind.empty() || st.focusId.empty()) {
        st.lastOnlineEpochMs = nowMs;
        return updated;
    }

    const int64_t elapsedSeconds = std::max<int64_t>(0, (nowMs - lastMs) / 1000LL);
    const int consumedSeconds = static_cast<int>(std::min<int64_t>(elapsedSeconds, st.fueledSeconds));
    const int trainedMinutes = consumedSeconds / 60;
    if (trainedMinutes <= 0) {
        st.lastOnlineEpochMs = nowMs;
        return updated;
    }

    const int remainingFuel = std::max(0, st.fueledSeconds - trainedMinutes * 60);
    if (remainingFuel <= 0) {
        st.foodTier = 0;
        st.fueledSeconds = 0;
        st.capSeconds = 0;
    } else {
        st.fueledSeconds = remainingFuel;
    }
    st.lastOnlineEpochMs = nowMs;

    const std::string focusKind = st.focusKind;
    const std::string focusId = st.focusId;
    const int hits = trainedMinutes * std::max(1, cfg->offlineHitsPerMinute);
    int startLv = 1;
    int endLv = 1;
    if (focusKind == entity::TrainingFocusKind::kWeapon) {
        const auto& wpCfg = sim.game.definition().weaponProficiency;
        const int prog = (wpCfg.has_value() && wpCfg->isDamageMode()) ? (hits * std::max(1, wpCfg->trainingProgressPerHit)) : hits;
        auto [u, s, e] = applyWeaponMasteryHits(sim, updated, focusId, prog, out, false);
        updated = std::move(u);
        startLv = s;
        endLv = e;
    } else if (focusKind == entity::TrainingFocusKind::kSkill) {
        const int sid = parseIntStrict(focusId).value_or(0);
        auto [u, s, e] = applySkillMasteryHits(sim, updated, sid, trainingSkillPoints(sim, hits), out, false);
        updated = std::move(u);
        startLv = s;
        endLv = e;
    }

    out.push_back(ev::OfflineTrainingCompleted{
        updated.id, trainedMinutes, focusKind, focusId,
        trainingFocusDisplayName(sim, focusKind, focusId),
        hits, startLv, endLv, remainingFuel
    });
    return updated;
}

entity::CharacterState stampTrainingLogout(const WorldSimulation& sim, const entity::CharacterState& character) {
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return character;
    auto updated = character;
    updated.trainingState.afkActive = false;
    if (sim.wallClockMillis > 0) updated.trainingState.lastOnlineEpochMs = sim.wallClockMillis;
    return updated;
}

void tickOnlineAfkTraining(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return;
    const auto& cfg = sim.game.definition().training;
    if (!cfg.has_value() || !cfg->enabled) return;
    const int64_t interval = std::max(20, cfg->onlineAfkIntervalTicks);
    if (sim.currentTick == 0 || (sim.currentTick % interval) != 0) return;

    const int intervalSeconds = std::max(1, static_cast<int>(interval / 20));
    const int64_t dayIndex = sim.wallClockMillis > 0 ? (sim.wallClockMillis / kMillisPerDay) : 0;
    const int hitsPerGrant = std::max(1, (cfg->onlineAfkHitsPerMinute * intervalSeconds) / 60);

    std::vector<std::string> charIds;
    charIds.reserve(sim.players.size());
    for (const auto& [cid, _] : sim.players) charIds.push_back(cid);

    for (const auto& charId : charIds) {
        auto pit = sim.players.find(charId);
        if (pit == sim.players.end()) continue;
        auto player = pit->second;
        auto& st = player.trainingState;
        const bool stampTime = (sim.wallClockMillis > 0 && (sim.currentTick % 200) == 0);
        if (!st.afkActive || !player.isAlive()) {
            if (stampTime) {
                st.lastOnlineEpochMs = sim.wallClockMillis;
                sim.players[charId] = player;
            }
            continue;
        }
        if (dayIndex > 0 && st.afkDayIndex != dayIndex) {
            st.afkDayIndex = dayIndex;
            st.afkUsedSecondsToday = 0;
        }
        const int remaining = st.remainingAfkSeconds(cfg->onlineAfkDailyLimitMinutes, dayIndex);
        if (remaining <= 0 || st.focusKind.empty() || st.focusId.empty()) {
            st.afkActive = false;
            sim.players[charId] = player;
            out.push_back(sim.tellPlayer(
                player, "Daily online AFK training limit (" + std::to_string(cfg->onlineAfkDailyLimitMinutes) + "m) reached.", "INFO"
            ));
            out.push_back(ev::CharacterUpdated{player});
            continue;
        }
        const int spent = std::min(intervalSeconds, remaining);
        st.afkUsedSecondsToday += spent;
        const bool exhausted = st.afkUsedSecondsToday >= cfg->onlineAfkDailyLimitMinutes * 60;
        st.afkActive = !exhausted;
        if (sim.wallClockMillis > 0) st.lastOnlineEpochMs = sim.wallClockMillis;

        if (st.focusKind == entity::TrainingFocusKind::kWeapon) {
            const auto& wpCfg = sim.game.definition().weaponProficiency;
            const int prog = (wpCfg.has_value() && wpCfg->isDamageMode())
                ? (hitsPerGrant * std::max(1, wpCfg->trainingProgressPerHit)) : hitsPerGrant;
            player = std::get<0>(applyWeaponMasteryHits(sim, player, st.focusId, prog, out, true));
        } else if (st.focusKind == entity::TrainingFocusKind::kSkill) {
            const int sid = parseIntStrict(st.focusId).value_or(0);
            player = std::get<0>(applySkillMasteryHits(sim, player, sid, trainingSkillPoints(sim, hitsPerGrant), out, true));
        }
        sim.players[charId] = player;
        out.push_back(ev::FloatingTextEmitted{
            player.position.mapId, player.position.tileX, player.position.tileY,
            "+Mastery", "XP", "#38BDF8", std::nullopt
        });
        if (exhausted) {
            out.push_back(sim.tellPlayer(
                player, "Daily online AFK training limit (" + std::to_string(cfg->onlineAfkDailyLimitMinutes) + "m) reached.", "INFO"
            ));
        }
        out.push_back(ev::CharacterUpdated{player});
    }
}

void wireMasteryPhysicsSwarmDelegates(WorldSimulation& sim) {
    sim.delegates.resolveOfflineTrainingOnLogin = [](WorldSimulation& s, const entity::CharacterState& ch, std::vector<WorldSimulationEvent>& o) {
        return resolveOfflineTrainingOnLogin(s, ch, o);
    };
    sim.delegates.stampTrainingLogout = [](WorldSimulation& s, const entity::CharacterState& ch) {
        return stampTrainingLogout(s, ch);
    };
    sim.delegates.setKinematicInput = [](WorldSimulation& s, std::string_view id, float ix, float iy) {
        setKinematicInput(s, id, ix, iy);
    };
    sim.delegates.requestKinematicJump = [](WorldSimulation& s, std::string_view id, bool drop) {
        requestKinematicJump(s, id, drop);
    };
    sim.delegates.hasActivePhysics = [](WorldSimulation& s) {
        return activePhysics(s) != nullptr;
    };
    sim.delegates.isSideViewPhysics = [](WorldSimulation& s) {
        const auto* p = activePhysics(s);
        return p != nullptr && p->mode == game::PhysicsMode::SIDE_VIEW;
    };
    sim.delegates.onActionCombatHitLanded = [](WorldSimulation& s, std::string_view id, int sid, std::vector<WorldSimulationEvent>& o, const entity::MapNpcInstance* tgt) {
        onActionCombatHitLanded(s, id, sid, o, tgt);
    };

    auto& hooks = simExtensionHooks();
    hooks.lifeskillHarvestPower = [](const WorldSimulation& s, const entity::CharacterState& p, const content::ResourceDefinition& r) {
        return lifeskillHarvestPower(s, p, r);
    };
    hooks.onLifeskillResourceHarvested = [](WorldSimulation& s, std::string_view id, const content::ResourceDefinition& r, std::vector<WorldSimulationEvent>& o) {
        const auto* ls = resolveLifeskillForResource(s, r);
        return ls ? onLifeskillActionCompleted(s, id, *ls, "", o) : 0;
    };
    hooks.checkLifeskillRecipeRequirement = [](const WorldSimulation& s, const entity::CharacterState& p, const content::RecipeDefinition& r) {
        return checkLifeskillRecipeRequirement(s, p, r);
    };
    hooks.onLifeskillRecipeCrafted = [](WorldSimulation& s, std::string_view id, const content::RecipeDefinition& r, std::vector<WorldSimulationEvent>& o) {
        const auto res = resolveLifeskillForRecipe(s, r);
        return res.has_value() ? onLifeskillActionCompleted(s, id, *res->first, r.branchId, o) : 0;
    };
    hooks.spawnSwarm = [](WorldSimulation& s, const script::effect::SpawnSwarm& eff, std::vector<WorldSimulationEvent>& o) {
        spawnSwarm(s, eff.mapId, eff.kind, eff.spriteId, eff.x, eff.y, eff.count, eff.spreadTiles, eff.hp, eff.speed, eff.damage, eff.radiusTiles, &o);
    };
    hooks.clearSwarm = [](WorldSimulation& s, int mapId, std::optional<std::string_view> kind, std::vector<WorldSimulationEvent>& o) {
        return clearSwarm(s, mapId, kind, &o);
    };
    hooks.swarmCount = [](const WorldSimulation& s, int mapId, std::optional<std::string_view> kind) {
        return swarmCount(s, mapId, kind);
    };
    hooks.applyKinematicImpulse = [](WorldSimulation& s, std::string_view key, float vx, float vy) {
        return applyKinematicImpulse(s, key, vx, vy);
    };
    hooks.kinematicBodyOf = [](const WorldSimulation& s, std::string_view key) {
        return kinematicBodyOf(s, key);
    };
}

} // namespace morgana::domain::sim
