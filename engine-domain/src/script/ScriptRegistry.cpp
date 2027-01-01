#include "morgana/domain/script/ScriptRegistry.hpp"

#include <cctype>

namespace morgana::domain::script {

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

} // namespace

void ScriptRegistry::registerCommand(ScriptCommandDefinition definition) {
    commands_[toLowerAscii(definition.name)] = std::move(definition);
}

const ScriptCommandDefinition* ScriptRegistry::getCommand(std::string_view name) const {
    auto it = commands_.find(toLowerAscii(name));
    return it == commands_.end() ? nullptr : &it->second;
}

std::vector<ScriptCommandDefinition> ScriptRegistry::allCommands() const {
    std::vector<ScriptCommandDefinition> out;
    out.reserve(commands_.size());
    for (const auto& [_, def] : commands_) out.push_back(def);
    return out;
}

void ScriptRegistry::registerFormula(std::string name, FormulaFn formula) {
    formulas_[std::move(name)] = std::move(formula);
}

std::optional<int64_t> ScriptRegistry::evaluateFormula(
    std::string_view name, const std::map<std::string, int64_t>& params, ScriptWorldView& world
) const {
    auto it = formulas_.find(std::string(name));
    if (it == formulas_.end() || !it->second) return std::nullopt;
    return it->second(params, world);
}

bool ScriptRegistry::hasFormula(std::string_view name) const {
    return formulas_.contains(std::string(name));
}

void ScriptRegistry::registerEventCommand(std::string commandId, EventCommandFn handler) {
    eventCommands_[std::move(commandId)] = std::move(handler);
}

std::optional<std::vector<ScriptEffect>> ScriptRegistry::executeEventCommand(
    std::string_view commandId, const ScriptPlayerSnapshot& player, int eventId,
    const std::map<std::string, std::string>& params, ScriptWorldView& world
) const {
    auto it = eventCommands_.find(std::string(commandId));
    if (it == eventCommands_.end() || !it->second) return std::nullopt;
    return it->second(player, eventId, params, world);
}

void ScriptRegistry::registerEventCondition(std::string conditionId, EventConditionFn predicate) {
    eventConditions_[std::move(conditionId)] = std::move(predicate);
}

std::optional<bool> ScriptRegistry::checkEventCondition(
    std::string_view conditionId, const ScriptPlayerSnapshot& player, int eventId,
    const std::map<std::string, std::string>& params, ScriptWorldView& world
) const {
    auto it = eventConditions_.find(std::string(conditionId));
    if (it == eventConditions_.end() || !it->second) return std::nullopt;
    return it->second(player, eventId, params, world);
}

void ScriptRegistry::registerAction(std::string actionId, ActionFn handler) {
    actions_[toLowerAscii(actionId)] = std::move(handler);
}

std::optional<std::vector<ScriptEffect>> ScriptRegistry::executeAction(
    std::string_view characterId, std::string_view actionId,
    const std::map<std::string, std::string>& params, ScriptWorldView& world
) const {
    auto it = actions_.find(toLowerAscii(actionId));
    if (it == actions_.end() || !it->second) return std::nullopt;
    return it->second(characterId, params, world);
}

bool ScriptRegistry::hasAction(std::string_view actionId) const {
    return actions_.contains(toLowerAscii(actionId));
}

void ScriptRegistry::registerCombatHooks(ScriptCombatHooks hooks) {
    combatHooks_ = std::move(hooks);
}

void ScriptRegistry::registerPlugin(ScriptPluginManifest manifest) {
    bool replaced = false;
    for (auto& p : plugins_) {
        if (p.moduleId == manifest.moduleId) {
            p = std::move(manifest);
            replaced = true;
            break;
        }
    }
    if (!replaced) plugins_.push_back(std::move(manifest));
    anyReplaces_ = false;
    for (const auto& p : plugins_) {
        if (!p.replaces.empty()) {
            anyReplaces_ = true;
            break;
        }
    }
}

const ScriptPluginManifest* ScriptRegistry::pluginOf(std::string_view moduleId) const {
    for (const auto& p : plugins_) {
        if (p.moduleId == moduleId) return &p;
    }
    return nullptr;
}

std::vector<ScriptPluginManifest> ScriptRegistry::allPlugins() const {
    return plugins_;
}

void ScriptRegistry::clear() {
    commands_.clear();
    formulas_.clear();
    eventCommands_.clear();
    eventConditions_.clear();
    actions_.clear();
    combatHooks_.reset();
    plugins_.clear();
    anyReplaces_ = false;
    requirementHooks_.clear();
    monsterHooks_.clear();
    fightHooks_.clear();
    tickHooks_.clear();
    itemUseHooks_.clear();
    actionGateHooks_.clear();
    interruptHooks_.clear();
    combatObserverHooks_.clear();
    killHooks_.clear();
    bossHooks_.clear();
    scheduleHooks_.clear();
    objectGateHooks_.clear();
    objectUseHooks_.clear();
    objectTickHooks_.clear();
    npcTalkHooks_.clear();
    warpHooks_.clear();
    enterTileHooks_.clear();
    unitOrderHooks_.clear();
}

} // namespace morgana::domain::script
