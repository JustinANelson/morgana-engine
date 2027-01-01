#pragma once

#include "morgana/domain/script/ScriptSystemHooks.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::script {

struct ScriptCommandResult {
    bool handled = false;
    std::optional<std::string> feedbackMessage = std::nullopt;
    std::vector<ScriptEffect> effects;
};

struct ScriptCommandDefinition {
    std::string name;
    std::string description;
    int minAccessLevel = 0;
    std::function<ScriptCommandResult(const ScriptPlayerSnapshot&, const std::vector<std::string>&, ScriptWorldView&)> handler;
};

struct ScriptCombatHooks {
    std::function<std::vector<ScriptEffect>(ScriptWorldView&)> onTickProjectiles;
    std::function<std::vector<ScriptEffect>(ScriptWorldView&)> onTickPlayers;
    std::function<std::vector<ScriptEffect>(std::string_view, ScriptWorldView&)> onPlayerAttack;
    std::function<std::vector<ScriptEffect>(std::string_view, int, std::optional<std::string_view>, int, int, ScriptWorldView&)> onPlayerCastSpell;
    std::function<std::vector<ScriptEffect>(std::string_view, std::string_view, const std::map<std::string, std::string>&, ScriptWorldView&)> handleAction;
};

class ScriptRegistry {
public:
    using FormulaFn = std::function<int64_t(const std::map<std::string, int64_t>&, ScriptWorldView&)>;
    using EventCommandFn = std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, int, const std::map<std::string, std::string>&, ScriptWorldView&)>;
    using EventConditionFn = std::function<bool(const ScriptPlayerSnapshot&, int, const std::map<std::string, std::string>&, ScriptWorldView&)>;
    using ActionFn = std::function<std::vector<ScriptEffect>(std::string_view, const std::map<std::string, std::string>&, ScriptWorldView&)>;

    void registerCommand(ScriptCommandDefinition definition);
    const ScriptCommandDefinition* getCommand(std::string_view name) const;
    std::vector<ScriptCommandDefinition> allCommands() const;

    void registerFormula(std::string name, FormulaFn formula);
    std::optional<int64_t> evaluateFormula(std::string_view name, const std::map<std::string, int64_t>& params, ScriptWorldView& world) const;
    bool hasFormula(std::string_view name) const;

    void registerEventCommand(std::string commandId, EventCommandFn handler);
    std::optional<std::vector<ScriptEffect>> executeEventCommand(
        std::string_view commandId, const ScriptPlayerSnapshot& player, int eventId,
        const std::map<std::string, std::string>& params, ScriptWorldView& world) const;

    void registerEventCondition(std::string conditionId, EventConditionFn predicate);
    std::optional<bool> checkEventCondition(
        std::string_view conditionId, const ScriptPlayerSnapshot& player, int eventId,
        const std::map<std::string, std::string>& params, ScriptWorldView& world) const;

    void registerAction(std::string actionId, ActionFn handler);
    std::optional<std::vector<ScriptEffect>> executeAction(
        std::string_view characterId, std::string_view actionId,
        const std::map<std::string, std::string>& params, ScriptWorldView& world) const;
    bool hasAction(std::string_view actionId) const;

    void registerCombatHooks(ScriptCombatHooks hooks);
    const ScriptCombatHooks* getCombatHooks() const noexcept { return combatHooks_.has_value() ? &*combatHooks_ : nullptr; }

    void registerPlugin(ScriptPluginManifest manifest);
    bool hasReplacements() const noexcept { return anyReplaces_; }
    const ScriptPluginManifest* pluginOf(std::string_view moduleId) const;
    std::vector<ScriptPluginManifest> allPlugins() const;

    void registerRequirementHook(ScriptRequirementHook hook) { requirementHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptRequirementHook>& requirementHooks() const noexcept { return requirementHooks_; }

    void registerMonsterHook(ScriptMonsterHook hook) { monsterHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptMonsterHook>& monsterHooks() const noexcept { return monsterHooks_; }

    void registerFightHook(ScriptFightHook hook) { fightHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptFightHook>& fightHooks() const noexcept { return fightHooks_; }

    void registerTickHook(ScriptTickHook hook) { tickHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptTickHook>& tickHooks() const noexcept { return tickHooks_; }

    void registerItemUseHook(ScriptItemUseHook hook) { itemUseHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptItemUseHook>& itemUseHooks() const noexcept { return itemUseHooks_; }

    void registerActionGateHook(ScriptActionGateHook hook) { actionGateHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptActionGateHook>& actionGateHooks() const noexcept { return actionGateHooks_; }

    void registerInterruptHook(ScriptInterruptHook hook) { interruptHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptInterruptHook>& interruptHooks() const noexcept { return interruptHooks_; }

    void registerCombatObserverHook(ScriptCombatObserverHook hook) { combatObserverHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptCombatObserverHook>& combatObserverHooks() const noexcept { return combatObserverHooks_; }

    void registerKillHook(ScriptKillHook hook) { killHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptKillHook>& killHooks() const noexcept { return killHooks_; }

    void registerBossHook(ScriptBossHook hook) { bossHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptBossHook>& bossHooks() const noexcept { return bossHooks_; }

    void registerScheduleHook(ScriptScheduleHook hook) { scheduleHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptScheduleHook>& scheduleHooks() const noexcept { return scheduleHooks_; }

    void registerObjectGateHook(ScriptObjectGateHook hook) { objectGateHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptObjectGateHook>& objectGateHooks() const noexcept { return objectGateHooks_; }

    void registerObjectUseHook(ScriptObjectUseHook hook) { objectUseHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptObjectUseHook>& objectUseHooks() const noexcept { return objectUseHooks_; }

    void registerObjectTickHook(ScriptObjectTickHook hook) { objectTickHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptObjectTickHook>& objectTickHooks() const noexcept { return objectTickHooks_; }

    void registerNpcTalkHook(ScriptNpcTalkHook hook) { npcTalkHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptNpcTalkHook>& npcTalkHooks() const noexcept { return npcTalkHooks_; }

    void registerWarpHook(ScriptWarpHook hook) { warpHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptWarpHook>& warpHooks() const noexcept { return warpHooks_; }

    void registerEnterTileHook(ScriptEnterTileHook hook) { enterTileHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptEnterTileHook>& enterTileHooks() const noexcept { return enterTileHooks_; }

    void registerUnitOrderHook(ScriptUnitOrderHook hook) { unitOrderHooks_.push_back(std::move(hook)); }
    const std::vector<ScriptUnitOrderHook>& unitOrderHooks() const noexcept { return unitOrderHooks_; }

    void clear();

private:
    std::map<std::string, ScriptCommandDefinition> commands_;
    std::map<std::string, FormulaFn> formulas_;
    std::map<std::string, EventCommandFn> eventCommands_;
    std::map<std::string, EventConditionFn> eventConditions_;
    std::map<std::string, ActionFn> actions_;
    std::optional<ScriptCombatHooks> combatHooks_;
    std::vector<ScriptPluginManifest> plugins_;
    bool anyReplaces_ = false;
    std::vector<ScriptRequirementHook> requirementHooks_;
    std::vector<ScriptMonsterHook> monsterHooks_;
    std::vector<ScriptFightHook> fightHooks_;
    std::vector<ScriptTickHook> tickHooks_;
    std::vector<ScriptItemUseHook> itemUseHooks_;
    std::vector<ScriptActionGateHook> actionGateHooks_;
    std::vector<ScriptInterruptHook> interruptHooks_;
    std::vector<ScriptCombatObserverHook> combatObserverHooks_;
    std::vector<ScriptKillHook> killHooks_;
    std::vector<ScriptBossHook> bossHooks_;
    std::vector<ScriptScheduleHook> scheduleHooks_;
    std::vector<ScriptObjectGateHook> objectGateHooks_;
    std::vector<ScriptObjectUseHook> objectUseHooks_;
    std::vector<ScriptObjectTickHook> objectTickHooks_;
    std::vector<ScriptNpcTalkHook> npcTalkHooks_;
    std::vector<ScriptWarpHook> warpHooks_;
    std::vector<ScriptEnterTileHook> enterTileHooks_;
    std::vector<ScriptUnitOrderHook> unitOrderHooks_;
};

} // namespace morgana::domain::script
