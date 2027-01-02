#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool moduleActive(const sim::WorldSimulation& sim, std::string_view moduleId) {
    const auto* plugin = sim.scripts->registry().pluginOf(moduleId);
    if (!plugin) return true;
    for (const auto& req : plugin->requiresModules) {
        if (!sim.modules.isEnabled(req)) return false;
    }
    return true;
}

bool effectChangesPlayer(const script::ScriptEffect& eff, std::string_view playerId) {
    namespace se = script::effect;
    if (const auto* e = std::get_if<se::DamagePlayer>(&eff.data)) return e->targetId == playerId;
    if (const auto* e = std::get_if<se::HealPlayer>(&eff.data)) return e->targetId == playerId;
    if (const auto* e = std::get_if<se::GiveItem>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::RemoveItem>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::WarpPlayer>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::EnterHome>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::LeaveHome>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::ApplyStatus>(&eff.data)) return e->targetPlayerId == playerId;
    if (const auto* e = std::get_if<se::RemoveStatus>(&eff.data)) return e->targetPlayerId == playerId;
    if (const auto* e = std::get_if<se::AwardExperience>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::SetPlayerVariable>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::SetRunSeed>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::ConsumeVital>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::GiveGift>(&eff.data)) return e->playerId == playerId;
    if (const auto* e = std::get_if<se::AddFriendship>(&eff.data)) return e->playerId == playerId;
    return false;
}

void applyEffects(
    sim::WorldSimulation& sim,
    const std::vector<script::ScriptEffect>& effects,
    std::vector<sim::WorldSimulationEvent>& out,
    std::string_view keepOutOf = ""
) {
    for (const auto& eff : effects) {
        if (!keepOutOf.empty() && effectChangesPlayer(eff, keepOutOf)) continue;
        auto evs = sim::applyScriptEffectImpl(sim, eff);
        out.insert(out.end(), evs.begin(), evs.end());
    }
}

std::string activityName(sim::PlayerActivity a) {
    switch (a) {
        case sim::PlayerActivity::MOVE: return "move";
        case sim::PlayerActivity::ATTACK: return "attack";
        case sim::PlayerActivity::CAST: return "cast";
        case sim::PlayerActivity::USE_ITEM: return "use_item";
        case sim::PlayerActivity::TRADE: return "trade";
    }
    return "move";
}

std::string itemTypeLower(item::ItemType t) {
    for (const auto& e : schema::EnumTraits<item::ItemType>::entries()) {
        if (e.value == t) return lowerCopy(e.name);
    }
    return "";
}

class ScriptedSystemImpl final
    : public sim::RequirementGate,
      public sim::MonsterBehavior,
      public sim::CombatArbiter,
      public sim::ActionGate,
      public sim::ActivityInterrupter,
      public sim::CombatObserver,
      public sim::KillObserver,
      public sim::ItemUseHandler,
      public sim::ScheduleHandler,
      public sim::WorldObjectGate,
      public sim::WorldObjectInteraction,
      public sim::WorldObjectTickHandler,
      public sim::TileEntryObserver,
      public sim::NpcInteraction,
      public sim::BossObserver,
      public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::LUA_PLUGINS);
    }

    std::optional<std::string> checkRefusal(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const script::ScriptRequirementSubject& subject
    ) {
        const auto& hooks = sim.scripts->registry().requirementHooks();
        if (hooks.empty()) return std::nullopt;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(player.id);
        if (!snap.has_value()) return std::nullopt;
        for (const auto& hook : hooks) {
            if (!moduleActive(sim, hook.moduleId) || !hook.check) continue;
            if (auto msg = hook.check(subject, *snap, *view); msg.has_value() && !msg->empty()) {
                return msg;
            }
        }
        return std::nullopt;
    }

    std::optional<std::string> spellRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& player, const content::SpellDefinition& spell
    ) override {
        return checkRefusal(sim, player, script::ScriptRequirementSubject{"spell", spell.id, spell.name, spell.levelReq});
    }

    std::optional<std::string> itemRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& player, const item::ItemDefinition& item
    ) override {
        return checkRefusal(sim, player, script::ScriptRequirementSubject{"item", item.id, item.name, item.levelReq});
    }

    std::optional<bool> mayFight(
        sim::WorldSimulation& sim, const entity::CharacterState& attacker, const entity::CharacterState& defender
    ) override {
        const auto& hooks = sim.scripts->registry().fightHooks();
        if (hooks.empty()) return std::nullopt;
        auto view = sim::buildScriptWorldView(sim);
        const auto a = view->getPlayer(attacker.id);
        const auto d = view->getPlayer(defender.id);
        if (!a.has_value() || !d.has_value()) return std::nullopt;
        for (const auto& hook : hooks) {
            if (!moduleActive(sim, hook.moduleId) || !hook.check) continue;
            if (auto r = hook.check(*a, *d, *view); r.has_value()) return r;
        }
        return std::nullopt;
    }

    bool blocks(sim::WorldSimulation& sim, std::string_view characterId, sim::PlayerActivity activity) override {
        const auto& hooks = sim.scripts->registry().actionGateHooks();
        if (hooks.empty()) return false;
        const std::string name = activityName(activity);
        auto view = sim::buildScriptWorldView(const_cast<sim::WorldSimulation&>(sim));
        const auto snap = view->getPlayer(characterId);
        if (!snap.has_value()) return false;
        for (const auto& hook : hooks) {
            if (!hook.covers(name) || !moduleActive(sim, hook.moduleId) || !hook.blocks) continue;
            if (hook.blocks(*snap, name, *view)) return true;
        }
        return false;
    }

    void interrupt(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& hooks = sim.scripts->registry().interruptHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(characterId);
        if (!snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!moduleActive(sim, hook.moduleId) || !hook.run) continue;
            applyEffects(sim, hook.run(*snap, *view), out, characterId);
        }
    }

    void afterAttack(sim::WorldSimulation& sim, std::string_view attackerId, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& hooks = sim.scripts->registry().combatObserverHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(attackerId);
        if (!snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!hook.afterAttack || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.afterAttack(*snap, *view), out);
        }
    }

    void afterSkillHit(
        sim::WorldSimulation& sim, std::string_view attackerId,
        const script::ScriptSkillHit& hit, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().combatObserverHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(attackerId);
        if (!snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!hook.afterSkillHit || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.afterSkillHit(*snap, hit, *view), out);
        }
    }

    entity::CharacterState afterStruck(
        sim::WorldSimulation& sim, const entity::CharacterState& victim, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().combatObserverHooks();
        if (hooks.empty()) return victim;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(victim.id);
        if (!snap.has_value()) return victim;
        for (const auto& hook : hooks) {
            if (!hook.afterStruck || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.afterStruck(*snap, *view), out, victim.id);
        }
        return victim;
    }

    void onBossPhase(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& boss, int phaseIndex,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().bossHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getNpc(boss.mapId, boss.instanceId);
        if (!snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!hook.onPhase || !hook.covers(boss.npcId) || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.onPhase(*snap, phaseIndex + 1, *view), out);
        }
    }

    void onBossEnraged(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& boss,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().bossHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getNpc(boss.mapId, boss.instanceId);
        if (!snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!hook.onEnrage || !hook.covers(boss.npcId) || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.onEnrage(*snap, *view), out);
        }
    }

    void onKillReward(
        sim::WorldSimulation& sim, const entity::CharacterState& killer, int64_t xpReward,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().killHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(killer.id);
        if (!snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!moduleActive(sim, hook.moduleId) || !hook.run) continue;
            applyEffects(sim, hook.run(*snap, xpReward, *view), out);
        }
    }

    std::optional<std::string> refusal(
        sim::WorldSimulation& sim, const game::WorldObjectKind& kind, int mapId, int tileX, int tileY,
        const std::optional<std::string>& ownerCharacterId
    ) override {
        const auto& hooks = sim.scripts->registry().objectGateHooks();
        if (hooks.empty()) return std::nullopt;
        auto view = sim::buildScriptWorldView(sim);
        script::ScriptObjectRequest req;
        req.kind = kind.id;
        req.mapId = mapId;
        req.x = tileX;
        req.y = tileY;
        if (ownerCharacterId.has_value()) req.ownerId = std::string(*ownerCharacterId);
        for (const auto& hook : hooks) {
            if (!hook.covers(kind.id) || !moduleActive(sim, hook.moduleId) || !hook.check) continue;
            if (auto r = hook.check(req, *view); r.has_value()) return r;
        }
        return std::nullopt;
    }

    void onEnterTile(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().enterTileHooks();
        if (hooks.empty()) return;
        const int mapId = player.position.mapId;
        const int contentId = sim.contentMapId(mapId);
        auto view = sim::buildScriptWorldView(sim);
        const auto tile = view->getTile(mapId, player.position.tileX, player.position.tileY);
        const auto snap = view->getPlayer(player.id);
        if (!tile.has_value() || !snap.has_value()) return;
        for (const auto& hook : hooks) {
            if (!hook.coversMap(mapId, contentId) || !hook.coversTags(tile->tags) || !moduleActive(sim, hook.moduleId) || !hook.run) continue;
            applyEffects(sim, hook.run(*snap, *tile, *view), out);
        }
    }

    std::optional<std::string> interactionRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const entity::WorldObject& obj, const game::WorldObjectKind& kind
    ) override {
        const auto& hooks = sim.scripts->registry().objectUseHooks();
        if (hooks.empty()) return std::nullopt;
        auto view = sim::buildScriptWorldView(sim);
        const auto who = view->getPlayer(player.id);
        const auto what = view->getWorldObject(obj.id);
        if (!who.has_value() || !what.has_value()) return std::nullopt;
        for (const auto& hook : hooks) {
            if (!hook.gate || !hook.covers(kind.id) || !moduleActive(sim, hook.moduleId)) continue;
            if (auto r = hook.gate(*who, *what, *view); r.has_value()) return r;
        }
        return std::nullopt;
    }

    bool interact(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const entity::WorldObject& obj, const game::WorldObjectKind& kind,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().objectUseHooks();
        if (hooks.empty()) return false;
        auto view = sim::buildScriptWorldView(sim);
        const auto who = view->getPlayer(player.id);
        const auto what = view->getWorldObject(obj.id);
        if (!who.has_value() || !what.has_value()) return false;
        bool any = false;
        for (const auto& hook : hooks) {
            if (!hook.use || !hook.covers(kind.id) || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.use(*who, *what, *view), out);
            any = true;
        }
        return any;
    }

    bool talk(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const entity::MapNpcInstance& npc, const content::NpcDefinition& def,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().npcTalkHooks();
        if (hooks.empty()) return false;
        auto view = sim::buildScriptWorldView(sim);
        const auto who = view->getPlayer(player.id);
        const auto whom = view->getNpc(npc.mapId, npc.instanceId);
        if (!who.has_value() || !whom.has_value()) return false;
        bool any = false;
        for (const auto& hook : hooks) {
            if (!hook.talk || !hook.covers(def.id) || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.talk(*who, *whom, *view), out);
            any = true;
        }
        return any;
    }

    void tickObjects(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& hooks = sim.scripts->registry().objectTickHooks();
        if (hooks.empty() || sim.worldObjects.empty()) return;
        const int64_t now = sim.effectiveWorldTick();
        auto view = sim::buildScriptWorldView(sim);
        for (const auto& hook : hooks) {
            if (!moduleActive(sim, hook.moduleId) || !hook.onTick) continue;
            const int interval = std::max(1, hook.intervalTicks);
            for (const auto& [_, objs] : sim.worldObjects) {
                for (const auto& [__, obj] : objs) {
                    if (!hook.covers(obj.kind)) continue;
                    const int64_t elapsed = now - obj.createdAtTick;
                    if (elapsed > 0 && elapsed % interval == 0) {
                        if (auto snap = view->getWorldObject(obj.id)) {
                            applyEffects(sim, hook.onTick(*snap, *view), out);
                        }
                    }
                }
            }
        }
    }

    void onSchedule(sim::WorldSimulation& sim, const sim::ScheduleTrigger& trigger, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& hooks = sim.scripts->registry().scheduleHooks();
        if (hooks.empty()) return;
        auto view = sim::buildScriptWorldView(sim);
        script::ScriptScheduleTrigger info;
        info.scheduleId = trigger.scheduleId;
        info.name = trigger.name;
        info.phase = (trigger.phase == sim::SchedulePhase::WARNING) ? "warning" : "fire";
        info.secondsBefore = trigger.secondsBefore;
        info.occurrenceMillis = trigger.occurrenceMillis;
        info.recurring = trigger.recurring;
        info.data = trigger.data;
        for (const auto& hook : hooks) {
            if (!hook.covers(trigger.scheduleId) || !moduleActive(sim, hook.moduleId)) continue;
            const auto& fn = (trigger.phase == sim::SchedulePhase::WARNING) ? hook.onWarning : hook.onFire;
            if (fn) applyEffects(sim, fn(info, *view), out);
        }
    }

    bool use(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        int slotIndex, const item::ItemDefinition& item, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().itemUseHooks();
        if (hooks.empty()) return false;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(player.id);
        if (!snap.has_value()) return false;
        script::ScriptItemSubject subject{item.id, item.name, itemTypeLower(item.type), item.levelReq};
        for (const auto& hook : hooks) {
            if (!hook.covers(item.id) || !moduleActive(sim, hook.moduleId) || !hook.use) continue;
            const auto res = hook.use(subject, *snap, slotIndex, *view);
            if (res.handled) {
                applyEffects(sim, res.effects, out);
                return true;
            }
        }
        return false;
    }

    bool holdsStill(sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const content::NpcDefinition& def) override {
        const auto& hooks = sim.scripts->registry().monsterHooks();
        if (hooks.empty()) return false;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getNpc(npc.mapId, npc.instanceId);
        if (!snap.has_value()) return false;
        for (const auto& hook : hooks) {
            if (!hook.holdsStill || !hook.covers(def.id) || !moduleActive(sim, hook.moduleId)) continue;
            if (hook.holdsStill(*snap, *view)) return true;
        }
        return false;
    }

    entity::MapNpcInstance step(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const content::NpcDefinition& def,
        const map::MapDefinition& /*map*/, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().monsterHooks();
        if (hooks.empty()) return npc;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getNpc(npc.mapId, npc.instanceId);
        if (!snap.has_value()) return npc;
        bool ran = false;
        for (const auto& hook : hooks) {
            if (!hook.step || !hook.covers(def.id) || !moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.step(*snap, *view), out);
            ran = true;
        }
        if (!ran) return npc;
        auto mit = sim.mapNpcs.find(npc.mapId);
        if (mit != sim.mapNpcs.end()) {
            for (const auto& n : mit->second) {
                if (n.instanceId == npc.instanceId) return n;
            }
        }
        return npc;
    }

    std::optional<game::EnemyVariantDefinition> adjustVariant(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& npc,
        const std::optional<game::EnemyVariantDefinition>& variant
    ) override {
        const auto& hooks = sim.scripts->registry().monsterHooks();
        if (hooks.empty()) return variant;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getNpc(npc.mapId, npc.instanceId);
        if (!snap.has_value()) return variant;
        auto cur = variant;
        for (const auto& hook : hooks) {
            if (!hook.variant || !hook.covers(npc.npcId) || !moduleActive(sim, hook.moduleId)) continue;
            auto mult = hook.variant(*snap, *view);
            if (!mult.has_value()) continue;
            if (!cur.has_value()) {
                game::EnemyVariantDefinition base;
                base.id = "plugin";
                cur = base;
            }
            cur->attackPercent = cur->attackPercent * mult->attackPercent / 100;
            cur->moveSpeedPercent = cur->moveSpeedPercent * mult->moveSpeedPercent / 100;
        }
        return cur;
    }

    entity::MapNpcInstance retarget(sim::WorldSimulation& sim, const entity::MapNpcInstance& npc) override {
        const auto& hooks = sim.scripts->registry().monsterHooks();
        if (hooks.empty()) return npc;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getNpc(npc.mapId, npc.instanceId);
        if (!snap.has_value()) return npc;
        std::optional<std::string> wanted;
        for (const auto& hook : hooks) {
            if (!hook.retarget || !hook.covers(npc.npcId) || !moduleActive(sim, hook.moduleId)) continue;
            if (auto r = hook.retarget(*snap, *view); r.has_value()) { wanted = r; break; }
        }
        if (!wanted.has_value() || wanted == npc.targetEntityId) return npc;
        auto pit = sim.players.find(*wanted);
        if (pit == sim.players.end() || !pit->second.isAlive(sim.game.lifeVitalId()) || pit->second.position.mapId != npc.mapId) {
            return npc;
        }
        auto copy = npc;
        copy.targetEntityId = *wanted;
        return copy;
    }

    bool mayBeElite(sim::WorldSimulation& sim, const content::NpcDefinition& def) override {
        const auto& hooks = sim.scripts->registry().monsterHooks();
        if (hooks.empty()) return true;
        auto view = sim::buildScriptWorldView(sim);
        for (const auto& hook : hooks) {
            if (!hook.mayBeElite || !hook.covers(def.id) || !moduleActive(sim, hook.moduleId)) continue;
            if (!hook.mayBeElite(def.id, *view)) return false;
        }
        return true;
    }

    int64_t killLockoutTicks(sim::WorldSimulation& sim, const content::NpcDefinition& def) override {
        const auto& hooks = sim.scripts->registry().monsterHooks();
        if (hooks.empty()) return 0;
        auto view = sim::buildScriptWorldView(sim);
        int64_t best = 0;
        for (const auto& hook : hooks) {
            if (!hook.killLockoutTicks || !hook.covers(def.id) || !moduleActive(sim, hook.moduleId)) continue;
            if (auto r = hook.killLockoutTicks(def.id, *view); r.has_value()) {
                best = std::max(best, std::max<int64_t>(0, *r));
            }
        }
        return best;
    }
};

class ScriptedTicksImpl final : public sim::TickParticipant, public sim::GameSystem {
public:
    explicit ScriptedTicksImpl(sim::TickStage st) : stage_(st) {}
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::LUA_PLUGINS);
    }
    sim::TickStage stage() const noexcept override { return stage_; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& hooks = sim.scripts->registry().tickHooks();
        if (hooks.empty()) return;
        const std::string_view wanted = (stage_ == sim::TickStage::AFTER_NPCS)
            ? script::ScriptTickStage::kAfterNpcs
            : script::ScriptTickStage::kAfterEvents;
        const int64_t now = sim.currentTick;
        auto view = sim::buildScriptWorldView(sim);
        for (const auto& hook : hooks) {
            if (hook.stage != wanted || !hook.run) continue;
            if (now % std::max(1, hook.everyTicks) != 0) continue;
            if (!moduleActive(sim, hook.moduleId)) continue;
            applyEffects(sim, hook.run(*view), out);
        }
    }

private:
    sim::TickStage stage_;
};

class ScriptedWarpsImpl final : public sim::WarpRouter, public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::LUA_PLUGINS);
    }

    std::optional<sim::WarpRoute> route(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const map::MapDefinition& target,
        int tileX,
        int tileY,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto& hooks = sim.scripts->registry().warpHooks();
        if (hooks.empty()) return std::nullopt;
        auto view = sim::buildScriptWorldView(sim);
        const auto snap = view->getPlayer(player.id);
        if (!snap.has_value()) return std::nullopt;
        script::ScriptWarpRequest req{target.id, target.name, tileX, tileY, target.instanced};
        for (const auto& hook : hooks) {
            if (!moduleActive(sim, hook.moduleId) || !hook.check) continue;
            auto ruling = hook.check(*snap, req, *view);
            if (!ruling.has_value()) continue;
            if (const auto* ref = std::get_if<script::ScriptWarpRulingRefuse>(&*ruling)) {
                if (ref->message.has_value() && !ref->message->empty()) {
                    out.push_back(sim.tellPlayer(player, *ref->message, "WARN"));
                }
                return sim::WarpRouteRefused{};
            }
            if (const auto* red = std::get_if<script::ScriptWarpRulingRedirect>(&*ruling)) {
                if (red->mapId != target.id && sim.maps.contains(red->mapId)) {
                    return sim::WarpRouteRedirect{red->mapId};
                }
                return std::nullopt;
            }
        }
        return std::nullopt;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeScriptedSystem() {
    static auto inst = std::make_shared<ScriptedSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeScriptedTicks(sim::TickStage stage) {
    if (stage == sim::TickStage::AFTER_NPCS) {
        static auto inst = std::make_shared<ScriptedTicksImpl>(sim::TickStage::AFTER_NPCS);
        return inst;
    }
    static auto inst = std::make_shared<ScriptedTicksImpl>(sim::TickStage::AFTER_EVENTS);
    return inst;
}

std::shared_ptr<sim::SystemObject> makeScriptedWarps() {
    static auto inst = std::make_shared<ScriptedWarpsImpl>();
    return inst;
}

} // namespace morgana::domain::systems
