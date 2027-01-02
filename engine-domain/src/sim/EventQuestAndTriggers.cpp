#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::domain::sim {

namespace {

constexpr int kMaxAutorunDepth = 3;
constexpr int kMaxCommonEventDepth = 4;

int commonEventRuntimeId(int commonEventId) noexcept { return -commonEventId; }

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::string trimCopy(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string dayPhaseName(game::DayPhase phase) {
    switch (phase) {
        case game::DayPhase::NIGHT: return "NIGHT";
        case game::DayPhase::DAWN: return "DAWN";
        case game::DayPhase::DAY: return "DAY";
        case game::DayPhase::DUSK: return "DUSK";
    }
    return "NIGHT";
}

} // namespace

void checkQuestVisitMap(WorldSimulation& sim, const entity::CharacterState& player, int mapId, std::vector<WorldSimulationEvent>& out) {
    advanceQuestProgress(sim, player.id, event::QuestObjectiveType::VISIT_MAP, sim.contentMapId(mapId), 1, out);
}

void advanceQuestProgress(
    WorldSimulation& sim, std::string_view characterId, event::QuestObjectiveType objectiveType,
    int targetId, int delta, std::vector<WorldSimulationEvent>& out
) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return;
    auto nextPlayer = pit->second;
    bool modified = false;

    for (auto& [questId, state] : nextPlayer.quests) {
        if (state.status != event::QuestStatus::IN_PROGRESS) continue;
        auto qit = sim.quests.find(questId);
        if (qit == sim.quests.end()) continue;
        const auto& qDef = qit->second;
        while (state.objectiveCounts.size() < qDef.objectives.size()) state.objectiveCounts.push_back(0);
        bool questChanged = false;
        for (size_t i = 0; i < qDef.objectives.size(); ++i) {
            const auto& obj = qDef.objectives[i];
            if (obj.type == objectiveType && obj.targetId == targetId && state.objectiveCounts[i] < obj.requiredCount) {
                state.objectiveCounts[i] = std::min(state.objectiveCounts[i] + delta, obj.requiredCount);
                questChanged = true;
            }
        }
        if (questChanged) modified = true;
    }

    if (modified) {
        sim.players[id] = nextPlayer;
        out.push_back(ev::CharacterUpdated{nextPlayer});
    }
}

int effectiveObjectiveCount(
    const WorldSimulation&, const entity::CharacterState& player,
    const event::PlayerQuestState& state, const event::QuestDefinition& def, size_t index
) {
    const int recorded = index < state.objectiveCounts.size() ? state.objectiveCounts[index] : 0;
    if (index >= def.objectives.size()) return recorded;
    const auto& obj = def.objectives[index];
    if (obj.type == event::QuestObjectiveType::COLLECT_ITEM) {
        return std::max(recorded, player.inventory.totalCountOf(obj.targetId));
    }
    return recorded;
}

void completeQuestIfEligible(WorldSimulation& sim, std::string_view characterId, int questId, std::vector<WorldSimulationEvent>& out) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    auto qit = sim.quests.find(questId);
    if (pit == sim.players.end() || qit == sim.quests.end()) return;
    auto player = pit->second;
    const auto& qDef = qit->second;
    auto qstIt = player.quests.find(questId);
    if (qstIt == player.quests.end()) return;
    auto qState = qstIt->second;
    if (qState.status == event::QuestStatus::COMPLETED && !qDef.repeatable) return;

    for (size_t i = 0; i < qDef.objectives.size(); ++i) {
        if (effectiveObjectiveCount(sim, player, qState, qDef, i) < qDef.objectives[i].requiredCount) return;
    }

    auto workingInv = player.inventory;
    const item::ItemDefinition* goldDef = nullptr;
    if (auto g1 = sim.items.find(1); g1 != sim.items.end() && g1->second.type == item::ItemType::CURRENCY) {
        goldDef = &g1->second;
    } else {
        for (const auto& [_, itDef] : sim.items) {
            if (itDef.type == item::ItemType::CURRENCY) { goldDef = &itDef; break; }
        }
    }
    if (goldDef && qDef.reward.currencyAmount > 0) {
        workingInv = workingInv.addItem(*goldDef, qDef.reward.currencyAmount).updatedInventory;
    }
    for (const auto& rewardItem : qDef.reward.items) {
        if (auto iit = sim.items.find(rewardItem.itemId); iit != sim.items.end()) {
            workingInv = workingInv.addItem(iit->second, rewardItem.amount).updatedInventory;
        }
    }
    player.inventory = std::move(workingInv);

    if (qDef.reward.teachSpellId > 0) {
        if (auto sit = sim.spells.find(qDef.reward.teachSpellId); sit != sim.spells.end()) {
            const auto& sp = sit->second;
            const bool already = std::find(player.knownSpellIds.begin(), player.knownSpellIds.end(), qDef.reward.teachSpellId) != player.knownSpellIds.end();
            if (!already && player.level >= sp.levelReq && (sp.classReqIds.empty() || sp.classReqIds.contains(player.classId))) {
                player.knownSpellIds.push_back(qDef.reward.teachSpellId);
            }
        }
    }

    bool learnedNewUlt = false;
    std::string taughtUltName;
    if (qDef.reward.teachUltimateSkillId > 0) {
        if (auto uit = sim.actionSkills.find(qDef.reward.teachUltimateSkillId); uit != sim.actionSkills.end()) {
            taughtUltName = uit->second.name;
            if (std::find(player.learnedUltimateSkillIds.begin(), player.learnedUltimateSkillIds.end(), uit->second.id) == player.learnedUltimateSkillIds.end()) {
                player.learnedUltimateSkillIds.push_back(uit->second.id);
                learnedNewUlt = true;
            }
            if (player.equippedUltimateSkillId == 0) player.equippedUltimateSkillId = uit->second.id;
        }
    }

    qState.status = event::QuestStatus::COMPLETED;
    qState.completedAtTick = sim.effectiveWorldTick();
    player.quests[questId] = std::move(qState);
    sim.players[id] = player;

    if (learnedNewUlt) {
        out.push_back(sim.tellPlayer(player, "Learned Ultimate Skill: " + taughtUltName + "!", "GOOD"));
        out.push_back(ev::FloatingTextEmitted{
            player.position.mapId, player.position.tileX, player.position.tileY,
            "Ultimate: " + taughtUltName + "!", "LEVEL_UP", "#FBBF24", std::nullopt
        });
    }
    grantXpToCharacter(sim, id, qDef.reward.xp, out);
    const std::string qStr = std::to_string(questId);
    fireCommonEvents(sim, id, event::CommonEventTrigger::ON_QUEST_COMPLETE, out, [qStr](std::string_view f) { return f == qStr; });
}

void fireMapEntryEvents(WorldSimulation& sim, std::string_view characterId, std::vector<WorldSimulationEvent>& out) {
    if (sim.autorunDepth >= kMaxAutorunDepth) return;
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return;
    const int mapId = pit->second.position.mapId;
    const int contentId = sim.contentMapId(mapId);

    struct DepthGuard {
        int& depth;
        explicit DepthGuard(int& d) : depth(d) { ++depth; }
        ~DepthGuard() { --depth; }
    } guard(sim.autorunDepth);

    for (const auto& [_, evDef] : sim.events) {
        if (evDef.mapId != contentId) continue;
        auto curIt = sim.players.find(id);
        if (curIt == sim.players.end() || curIt->second.position.mapId != mapId) return;
        const auto* page = resolveActiveEventPageImpl(sim, curIt->second, evDef);
        if (page && page->trigger == event::EventTriggerType::AUTORUN_ON_ENTER) {
            executeEventCommandsImpl(sim, id, evDef.id, page->commands, out);
        }
    }
}

void fireCommonEvents(
    WorldSimulation& sim, std::string_view characterId, event::CommonEventTrigger trigger,
    std::vector<WorldSimulationEvent>& out,
    const std::function<bool(std::string_view)>& filterMatch
) {
    if (trigger == event::CommonEventTrigger::MANUAL || sim.commonEventDepth >= kMaxCommonEventDepth) return;
    const std::string id(characterId);
    std::vector<const event::CommonEventDefinition*> matching;
    for (const auto& [_, ce] : sim.commonEvents) {
        if (ce.trigger != trigger || ce.commands.empty()) continue;
        const std::string filt = trimCopy(ce.triggerFilter);
        if (!filt.empty() && (!filterMatch || !filterMatch(filt))) continue;
        matching.push_back(&ce);
    }
    if (matching.empty()) return;

    struct DepthGuard {
        int& depth;
        explicit DepthGuard(int& d) : depth(d) { ++depth; }
        ~DepthGuard() { --depth; }
    } guard(sim.commonEventDepth);

    for (const auto* ce : matching) {
        if (!sim.players.contains(id)) return;
        executeEventCommandsImpl(sim, id, commonEventRuntimeId(ce->id), ce->commands, out);
    }
}

void tickTimedCommonEvents(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    if (sim.currentTick <= 0 || sim.players.empty() || sim.commonEvents.empty()) return;
    std::vector<const event::CommonEventDefinition*> timed;
    for (const auto& [_, ce] : sim.commonEvents) {
        if (ce.trigger == event::CommonEventTrigger::ON_TIMER && ce.intervalTicks > 0 &&
            sim.currentTick % ce.intervalTicks == 0 && !ce.commands.empty()) {
            timed.push_back(&ce);
        }
    }
    if (timed.empty()) return;
    std::vector<std::string> playerIds;
    playerIds.reserve(sim.players.size());
    for (const auto& [pid, _] : sim.players) playerIds.push_back(pid);
    for (const auto* ce : timed) {
        for (const auto& charId : playerIds) {
            if (!sim.players.contains(charId)) continue;
            executeEventCommandsImpl(sim, charId, commonEventRuntimeId(ce->id), ce->commands, out);
        }
    }
}

void fireRegionEvents(
    WorldSimulation& sim, std::string_view characterId, int mapId,
    int oldX, int oldY, int newX, int newY, std::vector<WorldSimulationEvent>& out
) {
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end() || mit->second.regions.empty() || mit->second.eventIds.empty()) return;
    std::set<std::string> prev;
    std::set<std::string> next;
    for (const auto& r : mit->second.regionsAt(oldX, oldY)) prev.insert(r.id);
    for (const auto& r : mit->second.regionsAt(newX, newY)) next.insert(r.id);
    if (prev == next) return;
    const std::string id(characterId);
    if (!sim.players.contains(id)) return;
    std::vector<int> eids = mit->second.eventIds;
    std::sort(eids.begin(), eids.end());
    for (int eid : eids) {
        auto eit = sim.events.find(eid);
        if (eit == sim.events.end()) continue;
        const auto* page = resolveActiveEventPageImpl(sim, sim.players.at(id), eit->second);
        if (!page) continue;
        if (page->trigger == event::EventTriggerType::REGION_ENTER && next.contains(page->regionId) && !prev.contains(page->regionId)) {
            executeEventCommandsImpl(sim, id, eid, page->commands, out);
        } else if (page->trigger == event::EventTriggerType::REGION_LEAVE && prev.contains(page->regionId) && !next.contains(page->regionId)) {
            executeEventCommandsImpl(sim, id, eid, page->commands, out);
        }
    }
}

void tickExtendedMapEvents(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    if (sim.currentTick <= 0 || sim.players.empty() || sim.events.empty()) return;
    auto isExtended = [](event::EventTriggerType t) {
        return t == event::EventTriggerType::TIMER || t == event::EventTriggerType::PARALLEL || t == event::EventTriggerType::CLOCK_PHASE;
    };
    bool hasExtended = false;
    for (const auto& [_, evDef] : sim.events) {
        for (const auto& p : evDef.pages) {
            if (isExtended(p.trigger)) { hasExtended = true; break; }
        }
        if (hasExtended) break;
    }
    if (!hasExtended) return;

    const auto clk = sim.clockNow();
    const std::optional<std::string> curPhase = clk.has_value() ? std::optional<std::string>(dayPhaseName(clk->phase)) : std::nullopt;
    const bool phaseChanged = curPhase.has_value() && curPhase != sim.lastExtendedClockPhase;
    sim.lastExtendedClockPhase = curPhase;

    std::map<int, std::vector<std::string>> playersByMap;
    for (const auto& [pid, p] : sim.players) playersByMap[p.position.mapId].push_back(pid);

    for (const auto& [mapId, pids] : playersByMap) {
        auto mit = sim.maps.find(mapId);
        if (mit == sim.maps.end() || mit->second.eventIds.empty()) continue;
        std::vector<int> eids = mit->second.eventIds;
        std::sort(eids.begin(), eids.end());
        for (int eid : eids) {
            auto eit = sim.events.find(eid);
            if (eit == sim.events.end()) continue;
            bool evExt = false;
            for (const auto& pg : eit->second.pages) {
                if (isExtended(pg.trigger)) { evExt = true; break; }
            }
            if (!evExt) continue;
            for (const auto& pid : pids) {
                auto pit = sim.players.find(pid);
                if (pit == sim.players.end()) continue;
                const auto* page = resolveActiveEventPageImpl(sim, pit->second, eit->second);
                if (!page) continue;
                if (page->trigger == event::EventTriggerType::TIMER) {
                    const int64_t interval = std::max(1, page->timerIntervalTicks);
                    if (sim.currentTick % interval == 0) executeEventCommandsImpl(sim, pid, eid, page->commands, out);
                } else if (page->trigger == event::EventTriggerType::PARALLEL) {
                    const int64_t interval = page->timerIntervalTicks > 0 ? page->timerIntervalTicks : 20;
                    if (sim.currentTick % interval == 0) executeEventCommandsImpl(sim, pid, eid, page->commands, out);
                } else if (page->trigger == event::EventTriggerType::CLOCK_PHASE) {
                    if (phaseChanged && (page->triggerClockPhase.empty() || equalsIgnoreCase(page->triggerClockPhase, *curPhase))) {
                        executeEventCommandsImpl(sim, pid, eid, page->commands, out);
                    }
                }
            }
        }
    }
}

void fireTriggerEvents(
    WorldSimulation& sim, int mapId, std::string_view playerId, event::EventTriggerType trigger,
    int matchId, std::string_view matchTag, std::vector<WorldSimulationEvent>* out
) {
    if (!out) return;
    auto mit = sim.maps.find(mapId);
    const std::string id(playerId);
    if (mit == sim.maps.end() || !sim.players.contains(id)) return;
    std::vector<int> eids = mit->second.eventIds;
    std::sort(eids.begin(), eids.end());
    for (int eid : eids) {
        auto eit = sim.events.find(eid);
        if (eit == sim.events.end()) continue;
        const auto* page = resolveActiveEventPageImpl(sim, sim.players.at(id), eit->second);
        if (!page || page->trigger != trigger) continue;
        bool matched = false;
        switch (trigger) {
            case event::EventTriggerType::ITEM_USED: matched = page->triggerItemId == 0 || page->triggerItemId == matchId; break;
            case event::EventTriggerType::NPC_KILLED: matched = page->triggerNpcId == 0 || page->triggerNpcId == matchId; break;
            case event::EventTriggerType::QUEST_STATE_CHANGED: matched = page->triggerQuestId == 0 || page->triggerQuestId == matchId; break;
            case event::EventTriggerType::WORLD_FLAG_CHANGED: matched = page->triggerFlagId.empty() || page->triggerFlagId == matchTag; break;
            default: break;
        }
        if (matched) executeEventCommandsImpl(sim, id, eid, page->commands, *out);
    }
}

bool questReady(const WorldSimulation& sim, const event::QuestDefinition* def, const event::PlayerQuestState& state) {
    return def && def->repeatable && def->cooldownTicks > 0 &&
           state.status == event::QuestStatus::COMPLETED &&
           (sim.effectiveWorldTick() - state.completedAtTick) >= def->cooldownTicks;
}

} // namespace morgana::domain::sim
