#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace morgana::domain::sim {

namespace {

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

const char* resourceCategoryName(content::ResourceCategory cat) noexcept {
    switch (cat) {
        case content::ResourceCategory::TREE: return "TREE";
        case content::ResourceCategory::ORE_VEIN: return "ORE_VEIN";
        case content::ResourceCategory::FISHING_SPOT: return "FISHING_SPOT";
        case content::ResourceCategory::HERB_PATCH: return "HERB_PATCH";
    }
    return "TREE";
}

const char* stationTypeName(content::CraftingStationType st) noexcept {
    switch (st) {
        case content::CraftingStationType::ANYWHERE: return "ANYWHERE";
        case content::CraftingStationType::ANVIL: return "ANVIL";
        case content::CraftingStationType::ALCHEMY_TABLE: return "ALCHEMY_TABLE";
        case content::CraftingStationType::COOKING_FIRE: return "COOKING_FIRE";
        case content::CraftingStationType::WORKBENCH: return "WORKBENCH";
    }
    return "ANYWHERE";
}

} // namespace

const game::LifeskillMasteryConfig* lifeskillConfig(const WorldSimulation& sim) {
    if (!sim.systemOn(optionalModuleKey(OptionalModule::LIFESKILL_MASTERY))) return nullptr;
    const auto& opt = sim.game.definition().lifeskillMastery;
    if (!opt.has_value() || !opt->enabled || opt->lifeskills.empty()) return nullptr;
    return &(*opt);
}

const game::LifeskillDefinition* resolveLifeskillForResource(const WorldSimulation& sim, const content::ResourceDefinition& resDef) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return nullptr;
    const std::string_view cat = resourceCategoryName(resDef.category);
    for (const auto& ls : cfg->lifeskills) {
        for (const auto& rc : ls.resourceCategories) {
            if (equalsIgnoreCase(rc, cat)) return &ls;
        }
    }
    return nullptr;
}

std::optional<std::pair<const game::LifeskillDefinition*, const game::LifeskillBranchDefinition*>>
resolveLifeskillForRecipe(const WorldSimulation& sim, const content::RecipeDefinition& recipe) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return std::nullopt;
    const game::LifeskillDefinition* ls = nullptr;
    if (!recipe.professionId.empty()) {
        ls = cfg->findLifeskill(recipe.professionId);
    } else {
        const std::string_view st = stationTypeName(recipe.stationType);
        for (const auto& cand : cfg->lifeskills) {
            for (const auto& s : cand.stationTypes) {
                if (equalsIgnoreCase(s, st)) {
                    ls = &cand;
                    break;
                }
            }
            if (ls) break;
        }
    }
    if (!ls) return std::nullopt;
    const game::LifeskillBranchDefinition* branch = nullptr;
    if (!recipe.branchId.empty()) {
        for (const auto& b : ls->branches) {
            if (b.id == recipe.branchId) {
                branch = &b;
                break;
            }
        }
    }
    return std::make_pair(ls, branch);
}

std::optional<std::string> checkLifeskillRecipeRequirement(
    const WorldSimulation& sim, const entity::CharacterState& player, const content::RecipeDefinition& recipe
) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return std::nullopt;
    const int reqLv = recipe.requiredProfessionLevel;
    if (reqLv <= 0 && recipe.branchId.empty()) return std::nullopt;

    const auto resolved = resolveLifeskillForRecipe(sim, recipe);
    if (!resolved.has_value()) return std::nullopt;
    const auto* ls = resolved->first;
    const auto* branch = resolved->second;
    const auto& state = player.lifeskillState;

    if (branch != nullptr) {
        if (!state.journeymanBranches.contains(branch->id)) {
            return "Requires the " + branch->name + " specialization (" + ls->name + " Lv " +
                   std::to_string(cfg->apprenticeMaxLevel) + " -> Journeyman).";
        }
        const int bLv = state.branchLevelOf(branch->id, cfg->apprenticeMaxLevel);
        if (reqLv > 0 && bLv < reqLv) {
            return "Requires " + branch->name + " Lv " + std::to_string(reqLv) + " (you are Lv " + std::to_string(bLv) + ").";
        }
        return std::nullopt;
    }

    const int baseLv = state.levelOf(ls->id);
    int bestBranchLv = 0;
    for (const auto& b : ls->branches) {
        bestBranchLv = std::max(bestBranchLv, state.branchLevelOf(b.id, cfg->apprenticeMaxLevel));
    }
    const int effectiveLv = std::max(baseLv, bestBranchLv);
    if (reqLv > 0 && effectiveLv < reqLv) {
        return "Requires " + ls->name + " Lv " + std::to_string(reqLv) + " (you are Lv " + std::to_string(effectiveLv) + ").";
    }
    return std::nullopt;
}

int lifeskillHarvestPower(const WorldSimulation& sim, const entity::CharacterState& player, const content::ResourceDefinition& resDef) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return 1;
    const auto* ls = resolveLifeskillForResource(sim, resDef);
    if (!ls) return 1;
    const auto& state = player.lifeskillState;
    for (const auto& b : ls->branches) {
        if (b.extraHarvestHitAtLevel > 0 &&
            state.journeymanBranches.contains(b.id) &&
            state.branchLevelOf(b.id, cfg->apprenticeMaxLevel) >= b.extraHarvestHitAtLevel) {
            return 2;
        }
    }
    return 1;
}

int onLifeskillActionCompleted(
    WorldSimulation& sim,
    std::string_view characterId,
    const game::LifeskillDefinition& lifeskill,
    std::string_view preferredBranchId,
    std::vector<WorldSimulationEvent>& out
) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return 0;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return 0;
    const auto player = pit->second;
    auto st = player.lifeskillState;
    bool changed = false;

    auto advanceTrack = [&](const std::string& trackId, const std::string& trackName, int maxLevel, int minLevel) {
        auto lit = st.levels.find(trackId);
        const int curLv = std::max(lit != st.levels.end() ? lit->second : minLevel, minLevel);
        if (curLv >= maxLevel) return;
        const int need = std::max(1, std::max(1, cfg->actionsPerLevel) * curLv);
        auto pitProg = st.progress.find(trackId);
        const int nextProg = (pitProg != st.progress.end() ? pitProg->second : 0) + 1;
        changed = true;
        if (nextProg >= need) {
            const int newLv = std::min(curLv + 1, maxLevel);
            st.levels[trackId] = newLv;
            st.progress[trackId] = nextProg - need;
            out.push_back(ev::FloatingTextEmitted{
                player.position.mapId, player.position.tileX, player.position.tileY,
                trackName + " Lv " + std::to_string(newLv) + "!", "LEVEL_UP", "#FACC15", std::nullopt
            });
            out.push_back(sim.tellPlayer(player, trackName + " mastery reached level " + std::to_string(newLv) + "!", "INFO"));
        } else {
            st.progress[trackId] = nextProg;
        }
    };

    advanceTrack(lifeskill.id, lifeskill.name, cfg->apprenticeMaxLevel, 1);

    std::vector<const game::LifeskillBranchDefinition*> unlockedBranches;
    bool hasPreferred = false;
    for (const auto& b : lifeskill.branches) {
        if (st.journeymanBranches.contains(b.id)) {
            unlockedBranches.push_back(&b);
            if (!preferredBranchId.empty() && b.id == preferredBranchId) hasPreferred = true;
        }
    }
    std::vector<const game::LifeskillBranchDefinition*> targetBranches;
    if (hasPreferred) {
        for (const auto* b : unlockedBranches) {
            if (b->id == preferredBranchId) targetBranches.push_back(b);
        }
    } else {
        targetBranches = unlockedBranches;
    }

    for (const auto* b : targetBranches) {
        const int cap = st.grandmasterBranches.contains(b->id) ? cfg->grandmasterMaxLevel : cfg->journeymanMaxLevel;
        advanceTrack(b->id, b->name, cap, cfg->apprenticeMaxLevel + 1);
    }

    if (changed) {
        auto updated = player;
        updated.lifeskillState = st;
        sim.players[cid] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    }

    const int baseLv = st.levelOf(lifeskill.id);
    const int baseBonus = std::max(0, baseLv - 1) * std::max(0, cfg->apprenticeBonusPercentPerLevel);
    int branchBonus = 0;
    for (const auto* b : targetBranches) {
        const int bLv = st.branchLevelOf(b->id, cfg->apprenticeMaxLevel);
        const int cand = std::max(0, bLv - cfg->apprenticeMaxLevel) * std::max(0, b->bonusPercentPerLevel);
        branchBonus = std::max(branchBonus, cand);
    }
    return std::clamp(baseBonus + branchBonus, 0, 95);
}

std::vector<WorldSimulationEvent> unlockLifeskillBranch(WorldSimulation& sim, std::string_view characterId, std::string_view branchId) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return {};
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    const auto player = pit->second;
    const auto found = cfg->findBranchWithParent(branchId);
    if (!found.has_value()) return {};
    const auto* ls = found->first;
    const auto* branch = found->second;
    auto st = player.lifeskillState;

    if (st.journeymanBranches.contains(branch->id)) {
        return {sim.tellPlayer(player, "You have already specialized in " + branch->name + ".", "INFO")};
    }
    const int baseLv = st.levelOf(ls->id);
    if (baseLv < cfg->apprenticeMaxLevel) {
        return {sim.tellPlayer(
            player,
            "Reach " + ls->name + " Lv " + std::to_string(cfg->apprenticeMaxLevel) + " before specializing in " + branch->name + ".",
            "WARNING"
        )};
    }
    if (static_cast<int>(st.journeymanBranches.size()) >= cfg->maxJourneymanBranches) {
        return {sim.tellPlayer(
            player,
            "All " + std::to_string(cfg->maxJourneymanBranches) + " Journeyman slots are full. Step down another specialization first.",
            "WARNING"
        )};
    }

    const int startLv = cfg->apprenticeMaxLevel + 1;
    st.journeymanBranches.insert(branch->id);
    st.levels[branch->id] = startLv;
    st.progress[branch->id] = 0;
    auto updated = player;
    updated.lifeskillState = st;
    sim.players[cid] = updated;
    return {
        ev::CharacterUpdated{updated},
        ev::FloatingTextEmitted{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            "Journeyman: " + branch->name + "!", "LEVEL_UP", "#38BDF8", std::nullopt
        },
        sim.tellPlayer(updated, "Unlocked Journeyman specialization: " + branch->name + " (Lv " + std::to_string(startLv) + ")!", "INFO")
    };
}

std::vector<WorldSimulationEvent> promoteLifeskillGrandmaster(WorldSimulation& sim, std::string_view characterId, std::string_view branchId) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return {};
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    const auto player = pit->second;
    const auto found = cfg->findBranchWithParent(branchId);
    if (!found.has_value()) return {};
    const auto* branch = found->second;
    auto st = player.lifeskillState;

    if (!st.journeymanBranches.contains(branch->id)) {
        return {sim.tellPlayer(player, "Unlock " + branch->name + " as a Journeyman specialization first.", "WARNING")};
    }
    if (st.grandmasterBranches.contains(branch->id)) {
        return {sim.tellPlayer(player, "You are already a Grandmaster in " + branch->name + ".", "INFO")};
    }
    const int bLv = st.branchLevelOf(branch->id, cfg->apprenticeMaxLevel);
    if (bLv < cfg->journeymanMaxLevel) {
        return {sim.tellPlayer(
            player,
            "Reach " + branch->name + " Lv " + std::to_string(cfg->journeymanMaxLevel) + " before promoting to Grandmaster.",
            "WARNING"
        )};
    }
    if (static_cast<int>(st.grandmasterBranches.size()) >= cfg->maxGrandmasterBranches) {
        return {sim.tellPlayer(
            player,
            "All " + std::to_string(cfg->maxGrandmasterBranches) + " Grandmaster slot(s) are full. Step down your current Grandmaster first.",
            "WARNING"
        )};
    }

    const int startLv = cfg->journeymanMaxLevel + 1;
    st.grandmasterBranches.insert(branch->id);
    st.levels[branch->id] = startLv;
    st.progress[branch->id] = 0;
    auto updated = player;
    updated.lifeskillState = st;
    sim.players[cid] = updated;
    return {
        ev::CharacterUpdated{updated},
        ev::FloatingTextEmitted{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            "Grandmaster: " + branch->name + "!", "LEVEL_UP", "#FACC15", std::nullopt
        },
        sim.tellPlayer(updated, "Promoted to Grandmaster in " + branch->name + " (Lv " + std::to_string(startLv) + ")!", "INFO")
    };
}

std::vector<WorldSimulationEvent> stepDownLifeskillBranch(WorldSimulation& sim, std::string_view characterId, std::string_view branchId) {
    const auto* cfg = lifeskillConfig(sim);
    if (!cfg) return {};
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    const auto player = pit->second;
    const auto found = cfg->findBranchWithParent(branchId);
    if (!found.has_value()) return {};
    const auto* branch = found->second;
    auto st = player.lifeskillState;

    const bool wasGm = st.grandmasterBranches.contains(branch->id);
    std::string msg;
    if (wasGm) {
        st.grandmasterBranches.erase(branch->id);
        st.levels[branch->id] = cfg->journeymanMaxLevel;
        st.progress[branch->id] = 0;
        msg = "Stepped down " + branch->name + " from Grandmaster to Journeyman (Lv " + std::to_string(cfg->journeymanMaxLevel) + ").";
    } else if (st.journeymanBranches.contains(branch->id)) {
        st.journeymanBranches.erase(branch->id);
        st.levels.erase(branch->id);
        st.progress.erase(branch->id);
        msg = "Released Journeyman specialization: " + branch->name + ". Slot is now open.";
    } else {
        return {sim.tellPlayer(player, "You do not hold the " + branch->name + " specialization.", "INFO")};
    }

    auto updated = player;
    updated.lifeskillState = st;
    sim.players[cid] = updated;
    return {
        ev::CharacterUpdated{updated},
        sim.tellPlayer(updated, msg, "INFO")
    };
}

} // namespace morgana::domain::sim
