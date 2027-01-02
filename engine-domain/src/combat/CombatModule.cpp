#include "morgana/domain/combat/ActionCombatModule.hpp"
#include "morgana/domain/combat/CombatModule.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <cctype>
#include <stdexcept>
#include <string>

namespace morgana::domain::combat {

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

std::optional<int> parseInt(const std::map<std::string, std::string>& m, const std::string& key) {
    auto it = m.find(key);
    if (it == m.end() || it->second.empty()) return std::nullopt;
    size_t i = 0;
    bool neg = false;
    if (it->second[0] == '-') { neg = true; i = 1; }
    if (i >= it->second.size()) return std::nullopt;
    int64_t val = 0;
    for (; i < it->second.size(); ++i) {
        if (it->second[i] < '0' || it->second[i] > '9') return std::nullopt;
        val = val * 10 + (it->second[i] - '0');
        if (val > 2'000'000'000LL) return std::nullopt;
    }
    return static_cast<int>(neg ? -val : val);
}

std::unique_ptr<script::ScriptWorldView> makeView(sim::WorldSimulation& sim) {
    if (sim.delegates.makeScriptWorldView) return sim.delegates.makeScriptWorldView(sim);
    return nullptr;
}

[[maybe_unused]] void applyEffects(sim::WorldSimulation& sim, const std::vector<script::ScriptEffect>& effects, std::vector<sim::WorldSimulationEvent>& out) {
    if (!sim.delegates.applyScriptEffect) return;
    for (const auto& eff : effects) {
        auto evs = sim.delegates.applyScriptEffect(sim, eff);
        out.insert(out.end(), evs.begin(), evs.end());
    }
}

} // namespace

bool CombatModule::isCombatEnabled(std::string_view moduleId) noexcept {
    const std::string low = toLowerAscii(moduleId);
    return low != "noop" && low != "none";
}

// --- RealtimeCombatModule ---

void RealtimeCombatModule::tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    sim::tickProjectiles(sim, out);
}

void RealtimeCombatModule::tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    sim::tickPlayers(sim, out);
}

std::vector<sim::WorldSimulationEvent> RealtimeCombatModule::onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) {
    return sim::playerAttackImpl(sim, characterId);
}

std::vector<sim::WorldSimulationEvent> RealtimeCombatModule::onPlayerCastSpell(
    sim::WorldSimulation& sim,
    std::string_view characterId,
    int spellId,
    std::optional<std::string_view> targetEntityId,
    int targetTileX,
    int targetTileY
) {
    return sim::playerCastSpellImpl(sim, characterId, spellId, targetEntityId, targetTileX, targetTileY);
}

CombatActionResult RealtimeCombatModule::handleAction(
    sim::WorldSimulation& sim,
    std::string_view characterId,
    std::string_view actionId,
    const std::map<std::string, std::string>& params
) {
    const std::string low = toLowerAscii(actionId);
    if (low == "attack") {
        return CombatActionResult{true, onPlayerAttack(sim, characterId)};
    }
    if (low == "cast" || low == "cast_spell") {
        const auto spellId = parseInt(params, "spellId");
        if (!spellId.has_value()) return CombatActionResult{true, {}};
        std::optional<std::string_view> targetEntityId;
        if (auto it = params.find("targetEntityId"); it != params.end()) targetEntityId = it->second;
        const int tx = parseInt(params, "targetTileX").value_or(0);
        const int ty = parseInt(params, "targetTileY").value_or(0);
        return CombatActionResult{true, onPlayerCastSpell(sim, characterId, *spellId, targetEntityId, tx, ty)};
    }
    return CombatActionResult{false, {}};
}

// --- LuaCombatModule ---

void LuaCombatModule::tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    const auto* hooks = sim.scripts->registry().getCombatHooks();
    if (hooks && hooks->onTickProjectiles) {
        if (auto view = makeView(sim)) {
            applyEffects(sim, hooks->onTickProjectiles(*view), out);
            return;
        }
    }
    fallback_->tickProjectiles(sim, out);
}

void LuaCombatModule::tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    const auto* hooks = sim.scripts->registry().getCombatHooks();
    if (hooks && hooks->onTickPlayers) {
        if (auto view = makeView(sim)) {
            applyEffects(sim, hooks->onTickPlayers(*view), out);
            return;
        }
    }
    fallback_->tickPlayers(sim, out);
}

std::vector<sim::WorldSimulationEvent> LuaCombatModule::onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) {
    const auto* hooks = sim.scripts->registry().getCombatHooks();
    if (hooks && hooks->onPlayerAttack) {
        if (auto view = makeView(sim)) {
            std::vector<sim::WorldSimulationEvent> out;
            applyEffects(sim, hooks->onPlayerAttack(characterId, *view), out);
            return out;
        }
    }
    return fallback_->onPlayerAttack(sim, characterId);
}

std::vector<sim::WorldSimulationEvent> LuaCombatModule::onPlayerCastSpell(
    sim::WorldSimulation& sim,
    std::string_view characterId,
    int spellId,
    std::optional<std::string_view> targetEntityId,
    int targetTileX,
    int targetTileY
) {
    const auto* hooks = sim.scripts->registry().getCombatHooks();
    if (hooks && hooks->onPlayerCastSpell) {
        if (auto view = makeView(sim)) {
            std::vector<sim::WorldSimulationEvent> out;
            applyEffects(sim, hooks->onPlayerCastSpell(characterId, spellId, targetEntityId, targetTileX, targetTileY, *view), out);
            return out;
        }
    }
    return fallback_->onPlayerCastSpell(sim, characterId, spellId, targetEntityId, targetTileX, targetTileY);
}

CombatActionResult LuaCombatModule::handleAction(
    sim::WorldSimulation& sim,
    std::string_view characterId,
    std::string_view actionId,
    const std::map<std::string, std::string>& params
) {
    const auto* hooks = sim.scripts->registry().getCombatHooks();
    if (hooks && hooks->handleAction) {
        if (auto view = makeView(sim)) {
            std::vector<sim::WorldSimulationEvent> out;
            applyEffects(sim, hooks->handleAction(characterId, actionId, params, *view), out);
            return CombatActionResult{true, std::move(out)};
        }
    }
    return fallback_->handleAction(sim, characterId, actionId, params);
}

std::unique_ptr<CombatModule> makeDefaultCombatModule(std::string_view moduleId) {
    const std::string low = toLowerAscii(moduleId);
    if (low == "realtime" || low == "morgana_classic" || low == "classic") {
        return std::make_unique<RealtimeCombatModule>();
    }
    if (low == "noop" || low == "none") {
        return std::make_unique<NoOpCombatModule>();
    }
    if (low == "lua_combat" || low == "lua") {
        return std::make_unique<LuaCombatModule>();
    }
    if (low == "action" || low == "action_combat") {
        return std::make_unique<ActionCombatModule>();
    }
    throw std::invalid_argument("Unknown combat module '" + std::string(moduleId) + "'");
}

} // namespace morgana::domain::combat
