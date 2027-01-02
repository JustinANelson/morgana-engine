#pragma once

#include "morgana/domain/combat/ActionCombatRules.hpp"
#include "morgana/domain/combat/CombatModule.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::combat {

struct ActionHitResult {
    bool crit = false;
    bool electric = false;
};

class RealtimeCombatModule final : public CombatModule {
public:
    std::string_view id() const noexcept override { return kDefaultId; }
    void tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override;
    void tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override;
    std::vector<sim::WorldSimulationEvent> onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) override;
    std::vector<sim::WorldSimulationEvent> onPlayerCastSpell(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        int spellId,
        std::optional<std::string_view> targetEntityId,
        int targetTileX,
        int targetTileY
    ) override;
    CombatActionResult handleAction(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        std::string_view actionId,
        const std::map<std::string, std::string>& params
    ) override;
};

class NoOpCombatModule final : public CombatModule {
public:
    explicit NoOpCombatModule(std::string id = "noop") : id_(std::move(id)) {}
    std::string_view id() const noexcept override { return id_; }
    void tickProjectiles(sim::WorldSimulation&, std::vector<sim::WorldSimulationEvent>&) override {}
    void tickPlayers(sim::WorldSimulation&, std::vector<sim::WorldSimulationEvent>&) override {}
    std::vector<sim::WorldSimulationEvent> onPlayerAttack(sim::WorldSimulation&, std::string_view) override { return {}; }
    std::vector<sim::WorldSimulationEvent> onPlayerCastSpell(
        sim::WorldSimulation&, std::string_view, int, std::optional<std::string_view>, int, int
    ) override { return {}; }

private:
    std::string id_;
};

class LuaCombatModule final : public CombatModule {
public:
    explicit LuaCombatModule(
        std::string id = "lua_combat",
        std::unique_ptr<CombatModule> fallback = std::make_unique<NoOpCombatModule>()
    ) : id_(std::move(id)), fallback_(fallback ? std::move(fallback) : std::make_unique<NoOpCombatModule>()) {}

    std::string_view id() const noexcept override { return id_; }
    void tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override;
    void tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override;
    std::vector<sim::WorldSimulationEvent> onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) override;
    std::vector<sim::WorldSimulationEvent> onPlayerCastSpell(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        int spellId,
        std::optional<std::string_view> targetEntityId,
        int targetTileX,
        int targetTileY
    ) override;
    CombatActionResult handleAction(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        std::string_view actionId,
        const std::map<std::string, std::string>& params
    ) override;

private:
    std::string id_;
    std::unique_ptr<CombatModule> fallback_;
};

class ActionCombatModule final : public CombatModule {
public:
    static constexpr std::string_view kId = "action";

    explicit ActionCombatModule(
        std::unique_ptr<CombatModule> base = std::make_unique<RealtimeCombatModule>()
    ) : base_(base ? std::move(base) : std::make_unique<RealtimeCombatModule>()) {}

    std::string_view id() const noexcept override { return kId; }
    void tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override;
    void tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override;
    std::vector<sim::WorldSimulationEvent> onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) override;
    std::vector<sim::WorldSimulationEvent> onPlayerCastSpell(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        int spellId,
        std::optional<std::string_view> targetEntityId,
        int targetTileX,
        int targetTileY
    ) override;
    CombatActionResult handleAction(
        sim::WorldSimulation& sim,
        std::string_view characterId,
        std::string_view actionId,
        const std::map<std::string, std::string>& params
    ) override;

    void projectileCrit(sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out);
    int incomingDamage(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        int sourceTileX,
        int sourceTileY,
        int damage,
        std::vector<sim::WorldSimulationEvent>& out
    );
    int skillHitDamage(
        const sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const std::map<std::string, int>& defender,
        const content::SkillHit& hit,
        int skillId,
        bool crit
    ) const;
    std::map<std::string, int> defenderAttributes(const sim::WorldSimulation& sim, const entity::MapNpcInstance* npc) const;

    // Resolution helpers (implemented in ActionCombatResolution.cpp)
    ActionState evalHitboxes(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& state,
        const content::ActionSkillDefinition& skill,
        int u,
        std::vector<sim::WorldSimulationEvent>& out
    );
    void applyMoves(
        sim::WorldSimulation& sim,
        std::string_view charId,
        const ActionState& st,
        const content::ActionSkillDefinition& skill,
        int last,
        std::vector<sim::WorldSimulationEvent>& out
    );
    void finish(sim::WorldSimulation& sim, std::string_view charId, const ActionState& st) const;

private:
    std::vector<sim::WorldSimulationEvent> input(
        sim::WorldSimulation& sim,
        std::string_view charId,
        std::string_view token,
        std::optional<std::pair<double, double>> aim
    );
    std::vector<sim::WorldSimulationEvent> itemSkill(
        sim::WorldSimulation& sim,
        std::string_view charId,
        int skillId,
        std::optional<std::pair<double, double>> aim
    );
    void release(sim::WorldSimulation& sim, std::string_view charId);
    std::optional<ActionState> handleInput(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& st,
        std::string_view token,
        std::optional<std::pair<double, double>> aim,
        bool fromBuffer,
        std::vector<sim::WorldSimulationEvent>& out
    );
    std::optional<ActionState> startEntry(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const content::WeaponSetDefinition& set,
        const ActionState& state,
        const content::ComboEntry& entry,
        std::optional<std::pair<double, double>> aim,
        std::vector<sim::WorldSimulationEvent>& out
    );
    std::optional<ActionState> startSkill(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& st,
        int skillId,
        std::optional<std::pair<double, double>> aim,
        std::vector<sim::WorldSimulationEvent>& out
    );
    sim::ev::SkillEffect buildSkillEffect(
        const sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const content::ActionSkillDefinition& skill,
        const std::string& effectName,
        double cx, double cy,
        std::pair<double, double> vector,
        std::optional<std::pair<double, double>> aim
    ) const;
    void step(sim::WorldSimulation& sim, std::string_view charId, std::vector<sim::WorldSimulationEvent>& out);

    int64_t weaponDamage(const sim::WorldSimulation& sim, const entity::CharacterState& player) const;
    std::pair<int, bool> damageOf(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const entity::MapNpcInstance* npc,
        const content::SkillHit& hit,
        int skillId = 0
    ) const;
    std::pair<int, bool> damageOf(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const std::map<std::string, int>& defender,
        const content::SkillHit& hit,
        int skillId = 0
    ) const;
    ActionState armOnCrit(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& st,
        std::vector<sim::WorldSimulationEvent>& out
    );
    ActionHitResult hitNpc(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const entity::MapNpcInstance& npc,
        const content::SkillHit& hit,
        const ActionState& st,
        std::vector<sim::WorldSimulationEvent>& out,
        const entity::CharacterState& geometry
    );
    ActionHitResult landHit(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const entity::MapNpcInstance& npc,
        const content::SkillHit& hit,
        const ActionState& st,
        std::vector<sim::WorldSimulationEvent>& out,
        const entity::CharacterState& geometry,
        int damage,
        bool crit
    );
    void chainLightning(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const entity::MapNpcInstance& from,
        int damage,
        const content::SkillHit& hit,
        std::vector<sim::WorldSimulationEvent>& out
    );
    entity::MapNpcInstance pulledToward(
        const sim::WorldSimulation& sim,
        const entity::MapNpcInstance& npc,
        const entity::CharacterState& attacker,
        int pixels
    ) const;
    entity::MapNpcInstance knockedBack(
        const sim::WorldSimulation& sim,
        const entity::MapNpcInstance& npc,
        const ActionState& st,
        int pixels,
        const entity::CharacterState* awayFrom
    ) const;
    void spawnProjectile(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& st,
        const content::SkillHitbox& hb,
        std::vector<sim::WorldSimulationEvent>& out
    );
    void chargeMomentum(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& st,
        std::vector<sim::WorldSimulationEvent>& out
    );
    ActionState hitPlayersInArea(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const ActionState& state,
        const content::SkillHitbox& hb,
        const content::SkillHitbox& shape,
        double ox, double oy,
        int tileSize,
        std::vector<sim::WorldSimulationEvent>& out
    );

    std::unique_ptr<CombatModule> base_;
};

} // namespace morgana::domain::combat
