#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/game/GameProgressionRules.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace morgana::domain::sim {

WorldSimulation::WorldSimulation(
    std::unique_ptr<RandomSource> rngIn,
    game::CompiledGame gameIn,
    std::unique_ptr<script::ScriptRuntime> scriptsIn,
    std::unique_ptr<combat::CombatModule> combatIn,
    int64_t epochTicks
)
    : rng(rngIn ? std::move(rngIn) : std::make_unique<SeededRandomSource>(kDefaultSeed)),
      game(std::move(gameIn)),
      scripts(scriptsIn ? std::move(scriptsIn) : std::make_unique<script::NoOpScriptRuntime>()),
      combat(combatIn ? std::move(combatIn) : combat::makeDefaultCombatModule(game.definition().combat.module)),
      worldEpochTicks(epochTicks) {
    wireCombatDelegates(*this);
    wireInventoryEventScriptDelegates(*this);
    wireMasteryPhysicsSwarmDelegates(*this);
    systems::installBuiltInSystems(*this);
}

WorldSimulation::WorldSimulation(game::CompiledGame gameIn)
    : WorldSimulation(std::make_unique<SeededRandomSource>(kDefaultSeed), std::move(gameIn), nullptr, nullptr, 0) {}

std::string WorldSimulation::nextId(std::string_view prefix) {
    return std::string(prefix) + "-" + std::to_string(entitySeq++);
}

std::optional<game::ClockTime> WorldSimulation::clockNow() const {
    if (!game.definition().clock.has_value()) return std::nullopt;
    return game::WorldClock(*game.definition().clock).at(effectiveWorldTick());
}

void WorldSimulation::profile(std::string_view section, const std::function<void()>& block) const {
    if (!tickProfiler) block();
    else tickProfiler(section, block);
}

WorldSimulationEvent WorldSimulation::tellPlayer(
    const entity::CharacterState& player, std::string text, std::optional<std::string> notice
) const {
    return ev::ChatEmitted{
        "SYSTEM", player.position.mapId, "system", "System",
        player.id, std::move(text), false, "#E2E8F0", std::move(notice)
    };
}

void WorldSimulation::recordEventTrace(EventTraceEntry entry) {
    if (eventTraceBuffer.size() >= 128) eventTraceBuffer.pop_front();
    eventTraceBuffer.push_back(std::move(entry));
}

void WorldSimulation::install(const std::shared_ptr<SystemObject>& system) {
    if (!system) return;
    for (const auto& existing : systems) {
        if (existing.get() == system.get()) return;
    }
    systems.push_back(system);
    auto* raw = system.get();
    if (auto* x = dynamic_cast<EventCommandHandler*>(raw)) eventCommandHandlers.push_back(x);
    if (auto* x = dynamic_cast<RequirementGate*>(raw)) requirementGates.push_back(x);
    if (auto* x = dynamic_cast<TickParticipant*>(raw)) tickParticipants.push_back(x);
    if (auto* x = dynamic_cast<CombatArbiter*>(raw)) combatArbiters.push_back(x);
    if (auto* x = dynamic_cast<KillObserver*>(raw)) killObservers.push_back(x);
    if (auto* x = dynamic_cast<BossObserver*>(raw)) bossObservers.push_back(x);
    if (auto* x = dynamic_cast<ActionGate*>(raw)) actionGates.push_back(x);
    if (auto* x = dynamic_cast<ActivityInterrupter*>(raw)) activityInterrupters.push_back(x);
    if (auto* x = dynamic_cast<CombatObserver*>(raw)) combatObservers.push_back(x);
    if (auto* x = dynamic_cast<MonsterBehavior*>(raw)) monsterBehaviors.push_back(x);
    if (auto* x = dynamic_cast<WarpRouter*>(raw)) warpRouters.push_back(x);
    if (auto* x = dynamic_cast<ChatCommandHandler*>(raw)) chatCommandHandlers.push_back(x);
    if (auto* x = dynamic_cast<ItemUseHandler*>(raw)) itemUseHandlers.push_back(x);
    if (auto* x = dynamic_cast<WallClockListener*>(raw)) wallClockListeners.push_back(x);
    if (auto* x = dynamic_cast<ScheduleHandler*>(raw)) scheduleHandlers.push_back(x);
    if (auto* x = dynamic_cast<WorldObjectGate*>(raw)) worldObjectGates.push_back(x);
    if (auto* x = dynamic_cast<StanceForcer*>(raw)) stanceForcers.push_back(x);
    if (auto* x = dynamic_cast<WorldObjectDamageGate*>(raw)) worldObjectDamageGates.push_back(x);
    if (auto* x = dynamic_cast<WorldObjectInteraction*>(raw)) worldObjectInteractions.push_back(x);
    if (auto* x = dynamic_cast<WorldObjectObserver*>(raw)) worldObjectObservers.push_back(x);
    if (auto* x = dynamic_cast<WorldObjectTickHandler*>(raw)) worldObjectTickHandlers.push_back(x);
    if (auto* x = dynamic_cast<TileWorkGate*>(raw)) tileWorkGates.push_back(x);
    if (auto* x = dynamic_cast<GroundInteraction*>(raw)) groundInteractions.push_back(x);
    if (auto* x = dynamic_cast<TileEntryObserver*>(raw)) tileEntryObservers.push_back(x);
    if (auto* x = dynamic_cast<NpcInteraction*>(raw)) npcInteractions.push_back(x);
}

bool WorldSimulation::pluginRunning(const script::ScriptPluginManifest& plugin) const {
    for (const auto& req : plugin.requiresModules) {
        if (!modules.isEnabled(req)) return false;
    }
    return !scripts->isModuleDisabled(plugin.moduleId);
}

const script::ScriptPluginManifest* WorldSimulation::pluginReplacing(std::string_view key) const {
    const auto& reg = scripts->registry();
    if (!reg.hasReplacements()) return nullptr;
    const std::string keyStr(key);
    for (const auto& p : reg.allPlugins()) {
        if (p.replaces.contains(keyStr) && pluginRunning(p)) {
            // Re-fetch stable pointer from registry storage
            return reg.pluginOf(p.moduleId);
        }
    }
    return nullptr;
}

bool WorldSimulation::systemOn(std::string_view key) const {
    if (!modules.isEnabled(key)) return false;
    return pluginReplacing(key) == nullptr;
}

bool WorldSimulation::isOn(const SystemObject* system) const {
    if (const auto* gs = dynamic_cast<const GameSystem*>(system)) {
        return systemOn(gs->key());
    }
    return true;
}

std::vector<SystemStatus> WorldSimulation::systemStatus() const {
    std::vector<SystemStatus> out;
    const auto& all = allOptionalModules();
    out.reserve(all.size());
    for (const auto& info : all) {
        SystemStatus st;
        st.key = std::string(info.configKey);
        st.name = std::string(info.displayName);
        st.description = std::string(info.description);
        for (std::string_view t : info.tags) st.tags.emplace(t);
        for (std::string_view r : info.requiresKeys) st.requiresKeys.emplace(r);
        st.switchedOn = modules.isEnabled(info.module);
        if (const auto* rep = pluginReplacing(info.configKey)) st.replacedBy = rep->id;
        for (const auto& s : systems) {
            if (const auto* gs = dynamic_cast<const GameSystem*>(s.get()); gs && gs->key() == info.configKey) {
                st.installed = true;
                break;
            }
        }
        out.push_back(std::move(st));
    }
    return out;
}

std::optional<std::string> WorldSimulation::tileWorkRefusal(std::string_view characterId, int mapId, int tileX, int tileY) {
    for (auto* g : tileWorkGates) {
        if (!isOn(g)) continue;
        if (auto r = g->workRefusal(*this, characterId, mapId, tileX, tileY); r.has_value()) return r;
    }
    return std::nullopt;
}

bool WorldSimulation::runGroundInteraction(const entity::CharacterState& player, int mapId, int tileX, int tileY, std::vector<WorldSimulationEvent>& out) {
    for (auto* g : groundInteractions) {
        if (isOn(g) && g->interactGround(*this, player, mapId, tileX, tileY, out)) return true;
    }
    return false;
}

bool WorldSimulation::runNpcTalk(const entity::CharacterState& player, const entity::MapNpcInstance& npc, const content::NpcDefinition& def, std::vector<WorldSimulationEvent>& out) {
    auto it = players.find(player.id);
    const auto& cur = it != players.end() ? it->second : player;
    for (auto* n : npcInteractions) {
        if (isOn(n) && n->talk(*this, cur, npc, def, out)) return true;
    }
    return false;
}

void WorldSimulation::notifyWorldObject(const entity::WorldObject& obj, WorldObjectChange change, std::string_view reason, std::vector<WorldSimulationEvent>& out) {
    for (auto* o : worldObjectObservers) {
        if (isOn(o)) o->onWorldObject(*this, obj, change, reason, out);
    }
}

void WorldSimulation::notifyWallClock(int64_t nowMillis, std::vector<WorldSimulationEvent>& out) {
    for (auto* l : wallClockListeners) {
        if (isOn(l)) l->onWallClock(*this, nowMillis, out);
    }
}

void WorldSimulation::notifySchedule(const ScheduleTrigger& trigger, std::vector<WorldSimulationEvent>& out) {
    out.push_back(ev::ScheduleTriggered{trigger});
    for (auto* h : scheduleHandlers) {
        if (isOn(h)) h->onSchedule(*this, trigger, out);
    }
}

void WorldSimulation::tickSystems(TickStage stage, std::vector<WorldSimulationEvent>& out) {
    for (auto* p : tickParticipants) {
        if (p->stage() != stage || !isOn(p)) continue;
        std::string key = "system";
        if (const auto* gs = dynamic_cast<const GameSystem*>(p)) key = std::string(gs->key());
        profile("system:" + key, [&]() { p->onTick(*this, out); });
    }
}

std::optional<bool> WorldSimulation::arbitratedMayFight(const entity::CharacterState& attacker, const entity::CharacterState& defender) {
    for (auto* a : combatArbiters) {
        if (!isOn(a)) continue;
        if (auto r = a->mayFight(*this, attacker, defender); r.has_value()) return r;
    }
    return std::nullopt;
}

std::optional<entity::CharacterState> WorldSimulation::arbitratedDeath(const entity::CharacterState& player, std::vector<WorldSimulationEvent>& out) {
    for (auto* a : combatArbiters) {
        if (!isOn(a)) continue;
        if (auto r = a->deathOutcome(*this, player, out); r.has_value()) return r;
    }
    return std::nullopt;
}

bool WorldSimulation::hitOnNpcTakenOver(const entity::CharacterState& attacker, const entity::MapNpcInstance& npc, const content::NpcDefinition& npcDef, int damage, std::vector<WorldSimulationEvent>& out) {
    for (auto* a : combatArbiters) {
        if (isOn(a) && a->takesHitOnNpc(*this, attacker, npc, npcDef, damage, out)) return true;
    }
    return false;
}

void WorldSimulation::notifyKillReward(const entity::CharacterState& killer, int64_t xpReward, std::vector<WorldSimulationEvent>& out) {
    for (auto* k : killObservers) {
        if (isOn(k)) k->onKillReward(*this, killer, xpReward, out);
    }
}

bool WorldSimulation::actionBlocked(std::string_view characterId, PlayerActivity activity) {
    for (auto* g : actionGates) {
        if (isOn(g) && g->blocks(*this, characterId, activity)) return true;
    }
    return false;
}

void WorldSimulation::interruptActivities(std::string_view characterId, std::vector<WorldSimulationEvent>& out) {
    for (auto* i : activityInterrupters) {
        if (isOn(i)) i->interrupt(*this, characterId, out);
    }
}

void WorldSimulation::afterAttack(std::string_view attackerId, std::vector<WorldSimulationEvent>& out) {
    for (auto* o : combatObservers) {
        if (isOn(o)) o->afterAttack(*this, attackerId, out);
    }
}

void WorldSimulation::afterSkillHit(std::string_view attackerId, const script::ScriptSkillHit& hit, std::vector<WorldSimulationEvent>& out) {
    for (auto* o : combatObservers) {
        if (isOn(o)) o->afterSkillHit(*this, attackerId, hit, out);
    }
}

entity::CharacterState WorldSimulation::afterStruck(const entity::CharacterState& victim, std::vector<WorldSimulationEvent>& out) {
    entity::CharacterState cur = victim;
    for (auto* o : combatObservers) {
        if (isOn(o)) cur = o->afterStruck(*this, cur, out);
    }
    return cur;
}

bool WorldSimulation::runChatCommand(const entity::CharacterState& player, const std::vector<std::string>& parts, std::vector<WorldSimulationEvent>& out) {
    for (auto* h : chatCommandHandlers) {
        if (isOn(h) && h->handle(*this, player, parts, out)) return true;
    }
    return false;
}

bool WorldSimulation::runItemUse(const entity::CharacterState& player, int slotIndex, const item::ItemDefinition& item, std::vector<WorldSimulationEvent>& out) {
    for (auto* h : itemUseHandlers) {
        if (isOn(h) && h->use(*this, player, slotIndex, item, out)) return true;
    }
    return false;
}

bool WorldSimulation::runSystemCommand(std::string_view characterId, const event::EventCommand& cmd, std::vector<WorldSimulationEvent>& out) {
    for (auto* h : eventCommandHandlers) {
        if (isOn(h) && h->handle(*this, characterId, cmd, out)) return true;
    }
    return false;
}

std::optional<std::string> WorldSimulation::spellRefusal(const entity::CharacterState& player, const content::SpellDefinition& spell) {
    for (auto* g : requirementGates) {
        if (!isOn(g)) continue;
        if (auto r = g->spellRefusal(*this, player, spell); r.has_value()) return r;
    }
    return std::nullopt;
}

std::optional<std::string> WorldSimulation::itemRefusal(const entity::CharacterState& player, const item::ItemDefinition& item) {
    for (auto* g : requirementGates) {
        if (!isOn(g)) continue;
        if (auto r = g->itemRefusal(*this, player, item); r.has_value()) return r;
    }
    return std::nullopt;
}

const map::MapDefinition* WorldSimulation::routedMap(
    const entity::CharacterState& player, const map::MapDefinition& target, int tileX, int tileY, std::vector<WorldSimulationEvent>& out
) {
    constexpr int kMaxRedirects = 4;
    const map::MapDefinition* current = &target;
    for (int i = 0; i <= kMaxRedirects; ++i) {
        std::optional<WarpRoute> chosen;
        for (auto* router : warpRouters) {
            if (!isOn(router)) continue;
            chosen = router->route(*this, player, *current, tileX, tileY, out);
            if (chosen.has_value()) break;
        }
        if (!chosen.has_value()) return current;
        if (std::holds_alternative<WarpRouteRefused>(*chosen)) return nullptr;
        if (auto* to = std::get_if<WarpRouteTo>(&*chosen)) {
            if (auto it = maps.find(to->map.id); it != maps.end()) return &it->second;
            return nullptr;
        }
        if (auto* redir = std::get_if<WarpRouteRedirect>(&*chosen)) {
            auto it = maps.find(redir->mapId);
            if (it == maps.end()) return nullptr;
            current = &it->second;
        }
    }
    return nullptr;
}

void WorldSimulation::beforeMonstersOf(int mapId, const std::vector<entity::MapNpcInstance>& monsters, std::vector<WorldSimulationEvent>& out) {
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) b->beforeMap(*this, mapId, monsters, out);
    }
}

bool WorldSimulation::monsterHoldsStill(const entity::MapNpcInstance& npc, const content::NpcDefinition& def) {
    for (auto* b : monsterBehaviors) {
        if (isOn(b) && b->holdsStill(*this, npc, def)) return true;
    }
    return false;
}

entity::MapNpcInstance WorldSimulation::stepMonster(const entity::MapNpcInstance& npc, const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<WorldSimulationEvent>& out) {
    auto cur = npc;
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) cur = b->step(*this, cur, def, map, out);
    }
    return cur;
}

std::optional<game::EnemyVariantDefinition> WorldSimulation::adjustedVariant(const entity::MapNpcInstance& npc, const std::optional<game::EnemyVariantDefinition>& base) {
    auto cur = base;
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) cur = b->adjustVariant(*this, npc, cur);
    }
    return cur;
}

entity::MapNpcInstance WorldSimulation::retargetMonster(const entity::MapNpcInstance& npc) {
    auto cur = npc;
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) cur = b->retarget(*this, cur);
    }
    return cur;
}

entity::MapNpcInstance WorldSimulation::tauntedMonster(const entity::MapNpcInstance& npc, const entity::CharacterState& taunter) {
    auto cur = npc;
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) cur = b->onTaunted(*this, cur, taunter);
    }
    return cur;
}

std::optional<entity::MapNpcInstance> WorldSimulation::monsterHit(const entity::MapNpcInstance& npc, const entity::CharacterState& attacker, int damage) {
    for (auto* b : monsterBehaviors) {
        if (!isOn(b)) continue;
        if (auto r = b->onHit(*this, npc, attacker, damage); r.has_value()) return r;
    }
    return std::nullopt;
}

void WorldSimulation::afterHealed(const entity::CharacterState& healer, const entity::CharacterState& healed, int amount) {
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) b->afterHeal(*this, healer, healed, amount);
    }
}

bool WorldSimulation::monsterMayBeElite(const content::NpcDefinition& def) {
    for (auto* b : monsterBehaviors) {
        if (isOn(b) && !b->mayBeElite(*this, def)) return false;
    }
    return true;
}

int64_t WorldSimulation::monsterKillLockout(const content::NpcDefinition& def) {
    int64_t best = 0;
    for (auto* b : monsterBehaviors) {
        if (isOn(b)) best = std::max(best, b->killLockoutTicks(*this, def));
    }
    return best;
}

std::vector<WorldSimulationEvent> WorldSimulation::stepTick(int deltaMs) {
    if (deltaMs <= 0) throw std::invalid_argument("deltaMs must be positive");
    currentTick += 1;
    std::vector<WorldSimulationEvent> out;

    profile("doors", [&]() {
        for (auto& [_, doorMap] : unlockedDoors) {
            for (auto it = doorMap.begin(); it != doorMap.end();) {
                if (currentTick >= it->second) it = doorMap.erase(it);
                else ++it;
            }
        }
    });

    profile("resources", [&]() {
        for (auto& [_, resOnMap] : mapResources) {
            for (auto& [__, state] : resOnMap) {
                if (state.depleted && state.respawnAtTick > 0 && currentTick >= state.respawnAtTick) {
                    auto rit = resources.find(state.resourceId);
                    state.currentHealth = rit != resources.end() ? rit->second.maxHealth : 3;
                    state.depleted = false;
                    state.respawnAtTick = 0;
                    out.push_back(ev::ResourceNodeChanged{state});
                }
            }
        }
    });

    profile("groundItems", [&]() {
        for (auto& [mapId, itemList] : mapGroundItems) {
            const size_t before = itemList.size();
            itemList.erase(
                std::remove_if(itemList.begin(), itemList.end(), [&](const entity::MapGroundItem& gi) {
                    return gi.despawnAtTick >= 1 && gi.despawnAtTick <= currentTick;
                }),
                itemList.end()
            );
            if (itemList.size() != before) {
                out.push_back(ev::GroundItemsChanged{mapId, itemList});
            }
        }
    });

    profile("projectiles", [&]() { combat->tickProjectiles(*this, out); });
    profile("players", [&]() {
        combat->tickPlayers(*this, out);
        settleBorderCrossings(out);
    });
    profile("npcs", [&]() {
        if (delegates.tickNpcs) delegates.tickNpcs(*this, out);
        if (delegates.tickHealthOrbs) delegates.tickHealthOrbs(*this, out);
    });
    tickSystems(TickStage::AFTER_NPCS, out);
    profile("eventWaits", [&]() {
        if (delegates.tickEventWaits) delegates.tickEventWaits(*this, out);
    });
    profile("commonEvents", [&]() {
        if (delegates.tickTimedCommonEvents) delegates.tickTimedCommonEvents(*this, out);
    });
    profile("extendedEvents", [&]() {
        if (delegates.tickExtendedMapEvents) delegates.tickExtendedMapEvents(*this, out);
    });
    tickSystems(TickStage::AFTER_EVENTS, out);
    profile("instances", [&]() { tickInstances(out); });
    return out;
}

std::vector<WorldSimulationEvent> WorldSimulation::advanceWallClock(int64_t nowMillis) {
    if (nowMillis <= 0) return {};
    wallClockMillis = nowMillis;
    std::vector<WorldSimulationEvent> out;
    notifyWallClock(nowMillis, out);
    return out;
}

std::vector<WorldSimulationEvent> WorldSimulation::jumpTo(std::string_view characterId, int targetX, int targetY) {
    std::string id(characterId);
    auto pit = players.find(id);
    if (pit == players.end()) return {};
    const auto& player = pit->second;
    const auto& lifeId = game.lifeVitalId();
    if (!player.isAlive(lifeId) || player.isCasting()) return {};
    for (const auto& st : player.statusEffects) {
        if (st.preventsActions() || st.preventsMovement()) return {};
    }
    if (delegates.hasActivePhysics && delegates.hasActivePhysics(*this)) {
        if (delegates.requestKinematicJump) delegates.requestKinematicJump(*this, characterId, targetY > 0);
        return {};
    }
    if (!game.definition().jump.has_value() || !game.definition().jump->enabled) return {};
    const auto& jumpDef = *game.definition().jump;
    if (auto lit = lastJumpTickByPlayer.find(id); lit != lastJumpTickByPlayer.end() &&
        currentTick - lit->second < jumpDef.cooldownTicks) {
        return {};
    }
    auto mit = maps.find(player.position.mapId);
    if (mit == maps.end()) return {};
    const auto& map = mit->second;
    if (std::find(jumpDef.disabledMapIds.begin(), jumpDef.disabledMapIds.end(), map.id) != jumpDef.disabledMapIds.end()) {
        return {};
    }
    const spatial::TileCoord targetCoord{targetX, targetY};
    if (!map.isInBounds(targetCoord)) return {};
    const auto* cell = map.getCell(targetX, targetY);
    if (!cell || cell->isBlocked()) return {};
    const int dx = targetX - player.position.tileX;
    const int dy = targetY - player.position.tileY;
    const int dist = std::max(std::abs(dx), std::abs(dy));
    if (dist < 1 || dist > jumpDef.maxRangeTiles) return {};

    auto vit = player.vitals.find(jumpDef.staminaVitalId);
    if (jumpDef.staminaCost > 0 && (vit == player.vitals.end() || vit->second.cur < jumpDef.staminaCost)) {
        return {ev::FloatingTextEmitted{
            map.id, player.position.tileX, player.position.tileY,
            "Low Stamina", "MISS_DODGE", "#EAB308", id
        }};
    }
    spatial::Direction dir = spatial::Direction::DOWN;
    if (std::abs(dx) >= std::abs(dy)) dir = dx > 0 ? spatial::Direction::RIGHT : spatial::Direction::LEFT;
    else dir = dy > 0 ? spatial::Direction::DOWN : spatial::Direction::UP;

    auto updated = player;
    if (jumpDef.staminaCost > 0) {
        auto& st = updated.vitals[jumpDef.staminaVitalId];
        st.cur = std::max(0, st.cur - jumpDef.staminaCost);
    }
    updated.position = spatial::WorldPosition::fromTile(map.id, targetX, targetY, dir, map.tileSize);
    lastJumpTickByPlayer[id] = currentTick;
    players[id] = updated;
    return {ev::CharacterUpdated{updated}, ev::PlayerMoved{updated, map.id, map.id}};
}

std::vector<WorldSimulationEvent> WorldSimulation::setPkMode(std::string_view characterId, entity::PkMode mode) {
    auto pit = players.find(std::string(characterId));
    if (pit == players.end() || pit->second.pkMode == mode) return {};
    pit->second.pkMode = mode;
    const auto updated = pit->second;
    return {
        ev::CharacterUpdated{updated},
        ev::ChatEmitted{
            "SYSTEM", updated.position.mapId, "server", "System",
            std::string(characterId), std::string("PK Mode set to ") + entity::pkModeLabel(mode) + ".",
            true, "#E2E8F0", std::nullopt
        }
    };
}

bool WorldSimulation::canAttackPlayer(const entity::CharacterState& attacker, const entity::CharacterState& defender) {
    if (attacker.id == defender.id) return false;
    if (auto r = arbitratedMayFight(attacker, defender); r.has_value()) return *r;
    if (!game.definition().combat.pk.has_value()) return true;
    const bool sameParty = attacker.partyId.has_value() && attacker.partyId == defender.partyId;
    const bool sameGuild = attacker.guildId.has_value() && attacker.guildId == defender.guildId;
    switch (attacker.pkMode) {
        case entity::PkMode::PEACE: return false;
        case entity::PkMode::TEAM: return !sameParty;
        case entity::PkMode::GUILD: return !sameParty && !sameGuild;
        case entity::PkMode::PK: return true;
    }
    return true;
}

bool WorldSimulation::inPvpCombat(std::string_view characterId, int64_t withinTicks) const {
    auto it = lastPvpCombatTick.find(std::string(characterId));
    return it != lastPvpCombatTick.end() && (currentTick - it->second) <= withinTicks;
}

void WorldSimulation::setMapWeatherOverride(int mapId, std::optional<map::WeatherType> weather) {
    if (!weather.has_value()) mapWeatherOverrides.erase(mapId);
    else mapWeatherOverrides[mapId] = *weather;
}

std::pair<map::WeatherType, float> WorldSimulation::effectiveWeatherAt(int mapId) const {
    if (auto it = mapWeatherOverrides.find(mapId); it != mapWeatherOverrides.end()) {
        return {it->second, it->second == map::WeatherType::NONE ? 0.0f : 1.0f};
    }
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return {map::WeatherType::NONE, 0.0f};
    const auto w = game::WorldWeather::effective(
        mit->second,
        game.definition().weather.has_value() ? &(*game.definition().weather) : nullptr,
        effectiveWorldTick());
    return {w.type, w.intensity};
}

WorldSnapshot WorldSimulation::captureSnapshot() const {
    WorldSnapshot snap;
    snap.currentTick = currentTick;
    snap.worldEpochTicks = worldEpochTicks;
    snap.entitySeq = entitySeq;
    snap.worldSwitches = worldSwitches;
    snap.worldVariables = worldVariables;
    snap.worldStringVariables = worldStringVariables;
    snap.mapWeatherOverrides = mapWeatherOverrides;
    snap.players = players;
    for (const auto& [_, byId] : worldObjects) {
        for (const auto& [__, obj] : byId) snap.worldObjects.push_back(obj);
    }
    snap.mapNpcs = mapNpcs;
    snap.mapGroundItems = mapGroundItems;
    return snap;
}

void WorldSimulation::restoreSnapshot(const WorldSnapshot& snapshot) {
    currentTick = snapshot.currentTick;
    worldEpochTicks = snapshot.worldEpochTicks;
    entitySeq = snapshot.entitySeq;
    worldSwitches = snapshot.worldSwitches;
    worldVariables = snapshot.worldVariables;
    worldStringVariables = snapshot.worldStringVariables;
    mapWeatherOverrides = snapshot.mapWeatherOverrides;
    players = snapshot.players;
    worldObjects.clear();
    worldObjectTiles.clear();
    worldObjectsByKind.clear();
    loadWorldObjects(snapshot.worldObjects);
    npcPathCache.clear();
    flowFieldCache.clear();
    flowFieldOrder.clear();
    mapNpcs = snapshot.mapNpcs;
    mapGroundItems = snapshot.mapGroundItems;
}

std::optional<entity::CharacterState> WorldSimulation::equipUltimateSkill(std::string_view characterId, int skillId) {
    auto it = players.find(std::string(characterId));
    if (it == players.end()) return std::nullopt;
    if (skillId != 0 && std::find(it->second.learnedUltimateSkillIds.begin(),
                                  it->second.learnedUltimateSkillIds.end(), skillId) == it->second.learnedUltimateSkillIds.end()) {
        return std::nullopt;
    }
    it->second.equippedUltimateSkillId = skillId;
    return it->second;
}

entity::CharacterState WorldSimulation::withBuildVitals(const entity::CharacterState& before, const entity::CharacterState& after) const {
    const auto& rules = game.definition();
    if (game::BuildBonuses::attributeBonuses(before, rules) == game::BuildBonuses::attributeBonuses(after, rules)) {
        return after;
    }
    auto fresh = after.recalculateVitals(game.toCore(), items);
    if (after.isGhost) return fresh;
    for (auto& [id, v] : fresh.vitals) {
        auto oldIt = after.vitals.find(id);
        const int oldMax = oldIt != after.vitals.end() ? oldIt->second.max : v.max;
        const int gain = v.max - oldMax;
        if (gain > 0) v.cur = std::min(v.max, v.cur + gain);
    }
    return fresh;
}

const game::GuildLevelDefinition* WorldSimulation::guildLevelPerks(const entity::CharacterState& player) const {
    const auto& def = game.definition();
    if (!def.guildDonations.has_value() || !def.guildDonations->enabled) return nullptr;
    if (!modules.isEnabled(OptionalModule::GUILD_DONATIONS)) return nullptr;
    if (!player.guildId.has_value()) return nullptr;
    auto git = guilds.find(*player.guildId);
    if (git == guilds.end()) return nullptr;
    return def.guildDonations->level(def.guildDonations->levelFor(git->second.contributionPoints));
}

std::vector<WorldSimulationEvent> WorldSimulation::issueUnitOrder(
    std::string_view characterId, const std::vector<std::string>& entityIds,
    std::string_view action, int tileX, int tileY, std::string_view targetEntityId
) {
    if (!players.contains(std::string(characterId))) return {};
    const auto& hooks = scripts->registry().unitOrderHooks();
    if (hooks.empty() || !modules.isEnabled(OptionalModule::LUA_PLUGINS)) return {};
    std::vector<std::string> capped;
    std::set<std::string> seen;
    for (const auto& eid : entityIds) {
        if (eid.empty() || !seen.insert(eid).second) continue;
        capped.push_back(eid);
        if (capped.size() >= 64) break;
    }
    if (capped.empty() || !delegates.makeScriptWorldView) return {};
    auto view = delegates.makeScriptWorldView(*this);
    const auto snap = view->getPlayer(characterId);
    if (!snap.has_value()) return {};
    std::vector<WorldSimulationEvent> out;
    for (const auto& hook : hooks) {
        bool active = true;
        if (const auto* manifest = scripts->registry().pluginOf(hook.moduleId)) {
            for (const auto& req : manifest->requiresModules) {
                if (!modules.isEnabled(req)) { active = false; break; }
            }
        }
        if (!active || !hook.onOrder) continue;
        for (const auto& eff : hook.onOrder(*snap, capped, action, tileX, tileY, targetEntityId, *view)) {
            if (delegates.applyScriptEffect) {
                auto sub = delegates.applyScriptEffect(*this, eff);
                out.insert(out.end(), sub.begin(), sub.end());
            }
        }
    }
    return out;
}

} // namespace morgana::domain::sim
