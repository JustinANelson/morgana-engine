#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

std::string toLowerCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trimCopy(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

template <typename E>
std::string enumName(E value) {
    for (const auto& e : schema::EnumTraits<E>::entries()) {
        if (e.value == value) return e.name;
    }
    return {};
}

std::optional<int> parseStrictInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') { if (s.size() == 1) return std::nullopt; i = 1; }
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return std::nullopt;
        val = val * 10 + (s[i] - '0');
        if (val > static_cast<int64_t>(INT_MAX) + 1) return std::nullopt;
    }
    if (s[0] == '-') val = -val;
    if (val < INT_MIN || val > INT_MAX) return std::nullopt;
    return static_cast<int>(val);
}

bool isTokenChar(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

bool isArgChar(char c) noexcept {
    return isTokenChar(c) || c == ' ' || c == '-';
}

std::string resolvePlaceholder(const WorldSimulation& sim, const entity::CharacterState& player, std::string_view rawToken) {
    const std::string token = trimCopy(rawToken);
    const size_t colon = token.find(':');
    if (colon == std::string::npos) {
        const std::string low = toLowerCopy(token);
        if (low == "player" || low == "name") return player.name;
        if (low == "level") return std::to_string(player.level);
        if (low == "map") {
            auto mit = sim.maps.find(player.position.mapId);
            return mit != sim.maps.end() ? mit->second.name : ("Map #" + std::to_string(player.position.mapId));
        }
        if (low == "promotion" || low == "rank") {
            if (!sim.game.definition().promotion.has_value()) return "";
            const auto& p = *sim.game.definition().promotion;
            return p.nameOf(p.tierOf(player), player.classId);
        }
        if (low == "nobility") {
            if (sim.game.definition().nobility.has_value()) {
                if (const auto* r = sim.game.definition().nobility->rankOf(player)) return r->name;
            }
            return "Commoner";
        }
        if (low == "battlepower" || low == "bp") {
            const int bp = sim.game.definition().battlePower.has_value()
                ? sim.game.definition().battlePower->of(player, sim.game.definition(), sim.items) : 0;
            return std::to_string(bp);
        }
        if (low == "guild") {
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) return git->second.name;
            }
            return "no guild";
        }
        if (low == "guildtag") {
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) return git->second.tag;
            }
            return "";
        }
        if (low == "guildmotd") {
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) return git->second.motd;
            }
            return "";
        }
        if (low == "guildwins") {
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) return std::to_string(git->second.warWins);
            }
            return "0";
        }
        if (low == "guildlevel") {
            if (player.guildId.has_value() && sim.game.definition().guildDonations.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) {
                    return std::to_string(sim.game.definition().guildDonations->levelFor(git->second.contributionPoints));
                }
            }
            return "0";
        }
        if (low == "guildpoints") {
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) return std::to_string(git->second.contributionPoints);
            }
            return "0";
        }
        if (low == "mycontribution") {
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) {
                    if (auto mit = git->second.memberContributions.find(player.id); mit != git->second.memberContributions.end()) {
                        return std::to_string(mit->second);
                    }
                }
            }
            return "0";
        }
        if (auto it = player.stringVariables.find(token); it != player.stringVariables.end()) return it->second;
        if (auto it = sim.worldStringVariables.find(token); it != sim.worldStringVariables.end()) return it->second;
        if (auto it = player.variables.find(token); it != player.variables.end()) return std::to_string(it->second);
        if (auto it = sim.worldVariables.find(token); it != sim.worldVariables.end()) return std::to_string(it->second);
        return "0";
    }

    const std::string prefix = toLowerCopy(trimCopy(token.substr(0, colon)));
    const std::string arg = trimCopy(token.substr(colon + 1));
    if (prefix == "var") {
        auto it = player.variables.find(arg);
        return std::to_string(it != player.variables.end() ? it->second : 0);
    }
    if (prefix == "world" || prefix == "world_var") {
        auto it = sim.worldVariables.find(arg);
        return std::to_string(it != sim.worldVariables.end() ? it->second : 0);
    }
    if (prefix == "switch") {
        auto it = player.switches.find(arg);
        return (it != player.switches.end() && it->second) ? "on" : "off";
    }
    if (prefix == "world_switch") {
        auto it = sim.worldSwitches.find(arg);
        return (it != sim.worldSwitches.end() && it->second) ? "on" : "off";
    }
    if (prefix == "text" || prefix == "str") {
        auto it = player.stringVariables.find(arg);
        return it != player.stringVariables.end() ? it->second : "";
    }
    if (prefix == "world_text" || prefix == "world_str") {
        auto it = sim.worldStringVariables.find(arg);
        return it != sim.worldStringVariables.end() ? it->second : "";
    }
    if (prefix == "item") {
        if (auto n = parseStrictInt(arg)) return std::to_string(player.inventory.totalCountOf(*n));
        return "{" + std::string(rawToken) + "}";
    }
    if (prefix == "item_name") {
        if (auto n = parseStrictInt(arg)) {
            auto iit = sim.items.find(*n);
            return iit != sim.items.end() ? iit->second.name : ("#" + std::to_string(*n));
        }
        return "{" + std::string(rawToken) + "}";
    }
    if (prefix == "vital") {
        auto it = player.vitals.find(arg);
        return std::to_string(it != player.vitals.end() ? it->second.cur : 0);
    }
    if (prefix == "max_vital") {
        auto it = player.vitals.find(arg);
        return std::to_string(it != player.vitals.end() ? it->second.max : 0);
    }
    if (prefix == "attr") {
        auto it = player.attributes.find(arg);
        return std::to_string(it != player.attributes.end() ? it->second : 0);
    }
    return "{" + std::string(rawToken) + "}";
}

} // namespace

bool readSwitch(const WorldSimulation& sim, const entity::CharacterState& player, const std::string& key, event::VariableScope scope) {
    const auto& map = (scope == event::VariableScope::WORLD) ? sim.worldSwitches : player.switches;
    auto it = map.find(key);
    return it != map.end() && it->second;
}

void writeSwitch(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const std::string& key, bool value, event::VariableScope scope, std::vector<WorldSimulationEvent>& out
) {
    if (scope == event::VariableScope::WORLD) {
        sim.worldSwitches[key] = value;
    } else {
        auto updated = player;
        updated.switches[key] = value;
        sim.players[std::string(characterId)] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    }
}

int readVariable(const WorldSimulation& sim, const entity::CharacterState& player, const std::string& key, event::VariableScope scope) {
    const auto& map = (scope == event::VariableScope::WORLD) ? sim.worldVariables : player.variables;
    auto it = map.find(key);
    return it != map.end() ? it->second : 0;
}

void writeVariable(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const std::string& key, int value, event::VariableScope scope, std::vector<WorldSimulationEvent>& out
) {
    if (scope == event::VariableScope::WORLD) {
        sim.worldVariables[key] = value;
    } else {
        auto updated = player;
        updated.variables[key] = value;
        sim.players[std::string(characterId)] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    }
}

void writeStringVariable(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const std::string& key, const std::string& value, event::VariableScope scope, std::vector<WorldSimulationEvent>& out
) {
    if (scope == event::VariableScope::WORLD) {
        sim.worldStringVariables[key] = value;
    } else {
        auto updated = player;
        updated.stringVariables[key] = value;
        sim.players[std::string(characterId)] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    }
}

std::string formatEventText(const WorldSimulation& sim, const entity::CharacterState& player, const std::string& raw) {
    if (raw.find('{') == std::string::npos) return raw;
    std::string out;
    out.reserve(raw.size());
    size_t i = 0;
    while (i < raw.size()) {
        if (raw[i] == '{') {
            size_t j = i + 1;
            while (j < raw.size() && isTokenChar(raw[j])) ++j;
            bool ok = (j > i + 1);
            if (ok && j < raw.size() && raw[j] == ':') {
                const size_t argStart = j + 1;
                size_t k = argStart;
                while (k < raw.size() && isArgChar(raw[k])) ++k;
                ok = (k > argStart);
                j = k;
            }
            if (ok && j < raw.size() && raw[j] == '}') {
                out += resolvePlaceholder(sim, player, std::string_view(raw).substr(i + 1, j - i - 1));
                i = j + 1;
                continue;
            }
        }
        out.push_back(raw[i++]);
    }
    return out;
}

std::pair<std::string, event::VariableScope> selfKey(
    const WorldSimulation& sim, const entity::CharacterState& player, const event::EventDefinition& ev, const std::string& key
) {
    switch (ev.scope) {
        case event::EventScope::PLAYER:
            return {"ev:" + std::to_string(ev.id) + ":" + key, event::VariableScope::PLAYER};
        case event::EventScope::MAP:
            return {"map:" + std::to_string(ev.mapId) + ":ev:" + std::to_string(ev.id) + ":" + key, event::VariableScope::WORLD};
        case event::EventScope::PARTY: {
            std::string party = player.id;
            for (const auto& [_, p] : sim.parties) {
                if (std::find(p.memberCharacterIds.begin(), p.memberCharacterIds.end(), player.id) != p.memberCharacterIds.end()) {
                    party = p.partyId;
                    break;
                }
            }
            return {"party:" + party + ":ev:" + std::to_string(ev.id) + ":" + key, event::VariableScope::WORLD};
        }
    }
    return {"ev:" + std::to_string(ev.id) + ":" + key, event::VariableScope::PLAYER};
}

const event::EventPage* resolveActiveEventPageImpl(
    WorldSimulation& sim, const entity::CharacterState& player, const event::EventDefinition& ev
) {
    std::vector<const event::EventPage*> sorted;
    sorted.reserve(ev.pages.size());
    for (const auto& p : ev.pages) sorted.push_back(&p);
    std::sort(sorted.begin(), sorted.end(), [](const event::EventPage* a, const event::EventPage* b) {
        return a->pageIndex > b->pageIndex;
    });

    std::vector<std::string> checks;
    const event::EventPage* chosen = nullptr;
    for (const auto* page : sorted) {
        const auto& cond = page->condition;
        const bool switchOk = !cond.requiredSwitchId.has_value() ||
            readSwitch(sim, player, *cond.requiredSwitchId, cond.switchScope) == cond.requiredSwitchValue;
        const bool varOk = !cond.variableId.has_value() ||
            readVariable(sim, player, *cond.variableId, cond.variableScope) >= cond.minVariableValue;
        bool selfSwitchOk = true;
        if (cond.requiredSelfSwitch.has_value()) {
            const auto [k, s] = selfKey(sim, player, ev, *cond.requiredSelfSwitch);
            selfSwitchOk = readSwitch(sim, player, k, s) == cond.requiredSelfSwitchValue;
        }
        bool selfVarOk = true;
        if (cond.selfVariableId.has_value()) {
            const auto [k, s] = selfKey(sim, player, ev, *cond.selfVariableId);
            selfVarOk = readVariable(sim, player, k, s) >= cond.minSelfVariableValue;
        }
        bool questOk = true;
        if (cond.requiredQuestId > 0) {
            auto qit = player.quests.find(cond.requiredQuestId);
            questOk = !cond.requiredQuestStatus.has_value() ||
                (qit != player.quests.end() && qit->second.status == *cond.requiredQuestStatus);
        }
        const bool itemOk = cond.requiredItemId <= 0 || player.inventory.hasItem(cond.requiredItemId, 1);
        const bool levelOk = player.level >= cond.minPlayerLevel;
        const bool ok = switchOk && varOk && selfSwitchOk && selfVarOk && questOk && itemOk && levelOk;
        checks.push_back(
            "p" + std::to_string(page->pageIndex) + ":" + (ok ? "ok" : "fail") +
            "(sw=" + (switchOk ? "true" : "false") + ",v=" + (varOk ? "true" : "false") +
            ",ssw=" + (selfSwitchOk ? "true" : "false") + ",sv=" + (selfVarOk ? "true" : "false") +
            ",q=" + (questOk ? "true" : "false") + ",it=" + (itemOk ? "true" : "false") +
            ",lv=" + (levelOk ? "true" : "false") + ")"
        );
        if (ok && !chosen) {
            chosen = page;
            break;
        }
    }

    EventTraceEntry entry;
    entry.tick = sim.effectiveWorldTick();
    entry.eventId = ev.id;
    entry.eventName = ev.name;
    entry.playerId = player.id;
    entry.trigger = chosen ? enumName(chosen->trigger) : "NONE";
    entry.pageChosen = chosen ? chosen->pageIndex : -1;
    entry.conditionChecks = std::move(checks);
    if (chosen) {
        for (const auto& c : chosen->commands) entry.commandsRun.push_back(c.typeName());
    }
    sim.recordEventTrace(std::move(entry));
    return chosen;
}

void tickEventWaits(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out) {
    if (sim.pendingEventWaits.empty()) return;
    std::vector<std::pair<std::string, PendingEventWait>> due;
    for (const auto& [k, v] : sim.pendingEventWaits) {
        if (sim.currentTick >= v.resumeAtTick) due.push_back({k, v});
    }
    for (const auto& [charId, wait] : due) {
        sim.pendingEventWaits.erase(charId);
        if (sim.players.contains(charId)) {
            runEventSteps(sim, charId, wait.eventId, wait.remaining, out, wait.root);
        }
    }
}

void moveNpcByEvent(
    WorldSimulation& sim, const entity::CharacterState& player, const event::cmd::MoveNpc& cmd, std::vector<WorldSimulationEvent>& out
) {
    auto mit = sim.maps.find(player.position.mapId);
    if (mit == sim.maps.end()) return;
    auto nit = sim.mapNpcs.find(mit->second.id);
    if (nit == sim.mapNpcs.end()) return;
    auto& npcList = nit->second;
    int idx = -1;
    int bestDist = INT_MAX;
    for (size_t i = 0; i < npcList.size(); ++i) {
        if (npcList[i].npcId != cmd.npcId || !npcList[i].isAlive()) continue;
        const int d = std::abs(npcList[i].tileX - player.position.tileX) + std::abs(npcList[i].tileY - player.position.tileY);
        if (d < bestDist) { bestDist = d; idx = static_cast<int>(i); }
    }
    if (idx < 0) return;
    auto npc = npcList[static_cast<size_t>(idx)];
    npc.direction = cmd.direction;
    if (!cmd.faceOnly) {
        const int count = std::clamp(cmd.steps, 1, 20);
        for (int i = 0; i < count; ++i) {
            const auto nextTile = npc.tileCoord().step(cmd.direction);
            if (!canNpcStepTo(sim, mit->second, npc.tileCoord(), nextTile, cmd.direction)) break;
            npc.tileX = nextTile.x;
            npc.tileY = nextTile.y;
            npc.homeX = nextTile.x;
            npc.homeY = nextTile.y;
            npc.direction = cmd.direction;
            npc.lastMoveTick = sim.currentTick;
        }
    }
    npcList[static_cast<size_t>(idx)] = npc;
    out.push_back(ev::NpcUpdated{npc});
}

bool eventConditionHolds(WorldSimulation& sim, const entity::CharacterState& player, const event::EventCondition& cond) {
    using T = event::EventConditionType;
    switch (cond.type) {
        case T::SWITCH:
            return readSwitch(sim, player, cond.key, cond.scope) == (cond.value != 0);
        case T::VARIABLE:
            return event::comparisonHolds(cond.comparison, readVariable(sim, player, cond.key, cond.scope), cond.value);
        case T::HAS_ITEM:
            return player.inventory.hasItem(cond.targetId, std::max(1, cond.value));
        case T::GUILD_HOLDS_AREA: {
            bool holds = false;
            if (player.guildId.has_value()) {
                if (auto git = sim.guilds.find(*player.guildId); git != sim.guilds.end()) holds = git->second.holdsGuildArea;
            }
            return holds == (cond.value != 0);
        }
        case T::QUEST: {
            auto qit = player.quests.find(cond.targetId);
            const event::PlayerQuestState* st = qit != player.quests.end() ? &qit->second : nullptr;
            auto dit = sim.quests.find(cond.targetId);
            const event::QuestDefinition* def = dit != sim.quests.end() ? &dit->second : nullptr;
            switch (cond.quest) {
                case event::QuestCheck::NOT_STARTED:
                    return !st || questReady(sim, def, *st);
                case event::QuestCheck::IN_PROGRESS:
                    return st && st->status == event::QuestStatus::IN_PROGRESS;
                case event::QuestCheck::COMPLETED:
                    return st && st->status == event::QuestStatus::COMPLETED;
                case event::QuestCheck::READY_TO_COMPLETE:
                    if (!st || st->status != event::QuestStatus::IN_PROGRESS || !def) return false;
                    for (size_t i = 0; i < def->objectives.size(); ++i) {
                        if (effectiveObjectiveCount(sim, player, *st, *def, i) < def->objectives[i].requiredCount) return false;
                    }
                    return true;
            }
            return false;
        }
        case T::LEVEL:
            return event::comparisonHolds(cond.comparison, player.level, cond.value);
        case T::CLASS:
            return player.classId == cond.targetId;
        case T::KNOWS_SPELL:
            return std::find(player.knownSpellIds.begin(), player.knownSpellIds.end(), cond.targetId) != player.knownSpellIds.end();
        case T::CHANCE:
            return sim.rng->nextIntInclusive(1, 100) <= cond.value;
    }
    return false;
}

void finishPendingEventsOnDisconnect(WorldSimulation& sim, std::string_view characterId, std::vector<WorldSimulationEvent>& out) {
    const std::string id(characterId);
    std::optional<PendingDialogue> dialogue;
    if (auto it = sim.pendingDialogues.find(id); it != sim.pendingDialogues.end()) {
        dialogue = std::move(it->second);
        sim.pendingDialogues.erase(it);
    }
    std::optional<PendingEventWait> wait;
    if (auto it = sim.pendingEventWaits.find(id); it != sim.pendingEventWaits.end()) {
        wait = std::move(it->second);
        sim.pendingEventWaits.erase(it);
    }
    sim.pendingTextInputs.erase(id);
    if (dialogue.has_value() && dialogue->choices.empty() && !dialogue->remaining.empty()) {
        runEventSteps(sim, id, dialogue->eventId, dialogue->remaining, out, dialogue->root, true);
    } else if (wait.has_value() && !wait->remaining.empty()) {
        runEventSteps(sim, id, wait->eventId, wait->remaining, out, wait->root, true);
    }
}

std::vector<WorldSimulationEvent> selectDialogueChoiceImpl(WorldSimulation& sim, std::string_view characterId, int eventId, int choiceIndex) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    if (auto dit = sim.pendingDialogues.find(id); dit != sim.pendingDialogues.end() && dit->second.eventId == eventId) {
        auto pending = dit->second;
        std::vector<WorldSimulationEvent> out;
        if (pending.choices.empty()) {
            sim.pendingDialogues.erase(dit);
            runEventSteps(sim, id, eventId, pending.remaining, out, pending.root);
        } else {
            if (choiceIndex < 0 || static_cast<size_t>(choiceIndex) >= pending.choices.size()) return {};
            const auto choiceCmds = pending.choices[static_cast<size_t>(choiceIndex)].commands;
            sim.pendingDialogues.erase(dit);
            std::vector<std::vector<event::EventCommand>> next;
            next.push_back(choiceCmds);
            next.insert(next.end(), pending.remaining.begin(), pending.remaining.end());
            runEventSteps(sim, id, eventId, next, out, pending.root);
        }
        return out;
    }
    auto eit = sim.events.find(eventId);
    if (eit == sim.events.end()) return {};
    const auto* page = resolveActiveEventPageImpl(sim, pit->second, eit->second);
    if (!page) return {};
    for (const auto& cmd : page->commands) {
        if (const auto* dlg = std::get_if<event::cmd::ShowDialogue>(&cmd.data)) {
            if (choiceIndex < 0 || static_cast<size_t>(choiceIndex) >= dlg->choices.size()) return {};
            std::vector<WorldSimulationEvent> out;
            executeEventCommandsImpl(sim, id, eventId, dlg->choices[static_cast<size_t>(choiceIndex)].commands, out);
            return out;
        }
    }
    return {};
}

std::vector<WorldSimulationEvent> submitTextInputImpl(
    WorldSimulation& sim, std::string_view characterId, int eventId, std::string_view value, bool cancelled
) {
    const std::string id(characterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    auto tit = sim.pendingTextInputs.find(id);
    if (tit == sim.pendingTextInputs.end() || tit->second.eventId != eventId) return {};
    const auto pending = tit->second;
    sim.pendingTextInputs.erase(tit);
    if (cancelled) return {};

    std::vector<WorldSimulationEvent> out;
    std::string clean = trimCopy(value);
    if (clean.size() > static_cast<size_t>(pending.maxLength)) clean.resize(static_cast<size_t>(pending.maxLength));
    if (pending.isNumeric) {
        writeVariable(sim, id, pit->second, pending.variableId, parseStrictInt(clean).value_or(0), pending.scope, out);
    } else {
        writeStringVariable(sim, id, pit->second, pending.variableId, clean, pending.scope, out);
    }
    if (!pending.remaining.empty()) {
        runEventSteps(sim, id, eventId, pending.remaining, out, pending.root);
    }
    return out;
}

} // namespace morgana::domain::sim
