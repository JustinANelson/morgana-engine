#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <deque>

namespace morgana::domain::sim {

namespace {

std::optional<std::vector<std::vector<event::EventCommand>>> findLabelContinuation(
    const std::vector<event::EventCommand>& list, const std::string& target
) {
    for (size_t i = 0; i < list.size(); ++i) {
        std::vector<event::EventCommand> tail(list.begin() + static_cast<ptrdiff_t>(i + 1), list.end());
        const auto& v = list[i].data;
        if (const auto* lbl = std::get_if<event::cmd::Label>(&v)) {
            if (lbl->name == target) return std::vector<std::vector<event::EventCommand>>{std::move(tail)};
        } else if (const auto* cond = std::get_if<event::cmd::Conditional>(&v)) {
            if (auto found = findLabelContinuation(cond->then, target)) {
                found->push_back(std::move(tail));
                return found;
            }
            if (auto found = findLabelContinuation(cond->otherwise, target)) {
                found->push_back(std::move(tail));
                return found;
            }
        } else if (const auto* dlg = std::get_if<event::cmd::ShowDialogue>(&v)) {
            for (const auto& ch : dlg->choices) {
                if (auto found = findLabelContinuation(ch.commands, target)) {
                    found->push_back(std::move(tail));
                    return found;
                }
            }
        } else if (const auto* lp = std::get_if<event::cmd::Loop>(&v)) {
            if (auto found = findLabelContinuation(lp->commands, target)) {
                found->push_back({list[i]});
                found->push_back(std::move(tail));
                return found;
            }
        }
    }
    return std::nullopt;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

struct StepFrame {
    std::vector<event::EventCommand> cmds;
    int scopeId = 0;
    std::vector<event::EventCommand> scopeRoot;
};

} // namespace

void executeEventCommandsImpl(
    WorldSimulation& sim, std::string_view characterId, int eventId,
    const std::vector<event::EventCommand>& commands, std::vector<WorldSimulationEvent>& out
) {
    const std::string id(characterId);
    sim.pendingEventWaits.erase(id);
    sim.pendingTextInputs.erase(id);
    runEventSteps(sim, id, eventId, {commands}, out, commands);
}

std::vector<WorldSimulationEvent> testEventCommandsImpl(
    WorldSimulation& sim, std::string_view editorCharacterId, int eventId,
    const std::vector<event::EventCommand>& commands
) {
    const std::string id(editorCharacterId);
    auto pit = sim.players.find(id);
    if (pit == sim.players.end()) return {};
    if (!access::hasPermission(pit->second.accessLevel, access::PermissionFlag::EDIT_CONTENT)) return {};
    if (commands.empty()) return {};
    sim.pendingDialogues.erase(id);
    sim.pendingEventWaits.erase(id);
    sim.pendingTextInputs.erase(id);
    std::vector<WorldSimulationEvent> out;
    runEventSteps(sim, id, eventId, {commands}, out, commands);
    return out;
}

void executeExtraEventCommand(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const event::EventCommand& cmd, std::vector<WorldSimulationEvent>& out
) {
    const std::string id(characterId);
    if (const auto* ft = std::get_if<event::cmd::FloatingText>(&cmd.data)) {
        out.push_back(ev::FloatingTextEmitted{
            player.position.mapId, player.position.tileX, player.position.tileY,
            formatEventText(sim, player, ft->text), ft->category.empty() ? "INFO" : ft->category, "#F8FAFC", std::nullopt
        });
    } else if (const auto* dp = std::get_if<event::cmd::DamagePlayer>(&cmd.data)) {
        const int dmg = std::max(0, dp->amount);
        if (dmg <= 0) return;
        const auto& lifeId = sim.game.lifeVitalId();
        auto vit = player.vitals.find(lifeId);
        if (vit == player.vitals.end()) return;
        auto updated = player;
        updated.vitals[lifeId].cur = std::max(0, vit->second.cur - dmg);
        sim.players[id] = updated;
        out.push_back(ev::CharacterUpdated{updated});
        out.push_back(ev::FloatingTextEmitted{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            "-" + std::to_string(dmg), "DAMAGE", "#EF4444", std::nullopt
        });
        if (!updated.isAlive(lifeId)) {
            auto mit = sim.maps.find(updated.position.mapId);
            const auto afterDeath = handlePlayerDeath(sim, updated, mit != sim.maps.end() ? &mit->second : nullptr, out);
            sim.players[id] = afterDeath;
            out.push_back(ev::CharacterUpdated{afterDeath});
        }
    } else if (const auto* cv = std::get_if<event::cmd::ConsumeVital>(&cmd.data)) {
        const int amt = std::max(0, cv->amount);
        auto vit = player.vitals.find(cv->vitalId);
        if (vit == player.vitals.end()) return;
        auto updated = player;
        updated.vitals[cv->vitalId].cur = std::max(0, vit->second.cur - amt);
        sim.players[id] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    } else if (const auto* st = std::get_if<event::cmd::SetTile>(&cmd.data)) {
        const int targetMapId = st->mapId > 0 ? st->mapId : player.position.mapId;
        auto mit = sim.maps.find(targetMapId);
        if (mit == sim.maps.end() || !mit->second.isInBounds(st->x, st->y)) return;
        map::MapLayer layer = map::MapLayer::MASK_1;
        for (const auto& e : schema::EnumTraits<map::MapLayer>::entries()) {
            if (equalsIgnoreCase(e.name, st->layer)) { layer = e.value; break; }
        }
        const auto* oldCell = mit->second.getCell(st->x, st->y);
        if (!oldCell) return;
        auto nextCell = *oldCell;
        nextCell.layers[layer] = map::TilePlacement{st->tilesetId, st->srcX, st->srcY};
        sim.setTileCell(targetMapId, st->x, st->y, nextCell, &out);
    } else if (const auto* rt = std::get_if<event::cmd::RestoreTile>(&cmd.data)) {
        const int targetMapId = rt->mapId > 0 ? rt->mapId : player.position.mapId;
        sim.restoreTile(targetMapId, rt->x, rt->y, &out);
    }
}

void runEventSteps(
    WorldSimulation& sim, std::string_view characterId, int eventId,
    const std::vector<std::vector<event::EventCommand>>& lists,
    std::vector<WorldSimulationEvent>& out,
    const std::vector<event::EventCommand>& root,
    bool disconnectDrain
) {
    const std::string id(characterId);
    int nextScopeId = 1;
    constexpr int kRootScopeId = 0;
    std::deque<StepFrame> stack;
    for (const auto& l : lists) stack.push_back(StepFrame{l, kRootScopeId, root});

    auto remainingCmds = [&]() {
        std::vector<std::vector<event::EventCommand>> rem;
        for (const auto& f : stack) {
            if (!f.cmds.empty()) rem.push_back(f.cmds);
        }
        return rem;
    };

    int steps = 0;
    while (!stack.empty()) {
        StepFrame frame = std::move(stack.front());
        stack.pop_front();
        if (frame.cmds.empty()) continue;
        event::EventCommand cmd = frame.cmds.front();
        if (frame.cmds.size() > 1) {
            std::vector<event::EventCommand> tail(frame.cmds.begin() + 1, frame.cmds.end());
            stack.push_front(StepFrame{std::move(tail), frame.scopeId, frame.scopeRoot});
        }
        if (++steps > kMaxEventSteps) return;
        auto pit = sim.players.find(id);
        if (pit == sim.players.end()) return;
        const auto player = pit->second;

        using namespace event::cmd;
        if (const auto* c = std::get_if<ShowDialogue>(&cmd.data)) {
            if (disconnectDrain) {
                if (!c->choices.empty()) return;
                continue;
            }
            sim.pendingTextInputs.erase(id);
            std::vector<std::string> labels;
            labels.reserve(c->choices.size());
            for (const auto& ch : c->choices) labels.push_back(formatEventText(sim, player, ch.label));
            out.push_back(ev::OpenUiRequested{
                id, "DIALOGUE", 0, content::CraftingStationType::ANYWHERE, eventId,
                formatEventText(sim, player, c->speakerName), formatEventText(sim, player, c->text), std::move(labels)
            });
            auto rem = remainingCmds();
            if (c->choices.empty() && rem.empty()) sim.pendingDialogues.erase(id);
            else sim.pendingDialogues[id] = PendingDialogue{eventId, c->choices, std::move(rem), root};
            return;
        }
        if (const auto* c = std::get_if<TextInput>(&cmd.data)) {
            if (disconnectDrain) return;
            const int maxLen = std::clamp(c->maxLength, 1, 200);
            std::string initial = formatEventText(sim, player, c->defaultValue);
            if (initial.size() > static_cast<size_t>(maxLen)) initial.resize(static_cast<size_t>(maxLen));
            out.push_back(ev::TextInputRequested{
                id, eventId, formatEventText(sim, player, c->prompt), c->isNumeric, initial, maxLen
            });
            sim.pendingDialogues.erase(id);
            sim.pendingTextInputs[id] = PendingTextInput{
                eventId, c->variableId, c->scope, c->isNumeric, maxLen, remainingCmds(), root
            };
            return;
        }
        if (const auto* c = std::get_if<Conditional>(&cmd.data)) {
            const auto all = c->allConditions();
            bool matched = (c->matchMode == event::ConditionMatchMode::ALL);
            for (const auto& cond : all) {
                const bool ok = eventConditionHolds(sim, player, cond);
                if (c->matchMode == event::ConditionMatchMode::ALL && !ok) { matched = false; break; }
                if (c->matchMode == event::ConditionMatchMode::ANY && ok) { matched = true; break; }
            }
            stack.push_front(StepFrame{matched ? c->then : c->otherwise, frame.scopeId, frame.scopeRoot});
        } else if (const auto* c = std::get_if<RunCommonEvent>(&cmd.data)) {
            if (auto cit = sim.commonEvents.find(c->commonEventId); cit != sim.commonEvents.end() && !cit->second.commands.empty()) {
                stack.push_front(StepFrame{cit->second.commands, nextScopeId++, cit->second.commands});
            }
        } else if (std::get_if<Label>(&cmd.data)) {
            // marker only
        } else if (const auto* c = std::get_if<JumpToLabel>(&cmd.data)) {
            auto localCont = !frame.scopeRoot.empty() ? findLabelContinuation(frame.scopeRoot, c->name) : std::nullopt;
            if (localCont.has_value()) {
                while (!stack.empty() && stack.front().scopeId == frame.scopeId) stack.pop_front();
                for (auto it = localCont->rbegin(); it != localCont->rend(); ++it) {
                    if (!it->empty()) stack.push_front(StepFrame{*it, frame.scopeId, frame.scopeRoot});
                }
            } else if (frame.scopeId != kRootScopeId && !root.empty()) {
                if (auto rootCont = findLabelContinuation(root, c->name)) {
                    stack.clear();
                    for (auto it = rootCont->rbegin(); it != rootCont->rend(); ++it) {
                        if (!it->empty()) stack.push_front(StepFrame{*it, kRootScopeId, root});
                    }
                }
            }
        } else if (const auto* c = std::get_if<Loop>(&cmd.data)) {
            if (!c->commands.empty()) {
                stack.push_front(StepFrame{{cmd}, frame.scopeId, frame.scopeRoot});
                stack.push_front(StepFrame{c->commands, frame.scopeId, frame.scopeRoot});
            }
        } else if (std::get_if<BreakLoop>(&cmd.data)) {
            int loopIdx = -1;
            for (size_t i = 0; i < stack.size(); ++i) {
                if (!stack[i].cmds.empty() && std::holds_alternative<Loop>(stack[i].cmds.front().data)) {
                    loopIdx = static_cast<int>(i);
                    break;
                }
            }
            if (loopIdx >= 0) {
                for (int i = 0; i <= loopIdx; ++i) stack.pop_front();
            }
        } else if (const auto* c = std::get_if<Wait>(&cmd.data)) {
            if (disconnectDrain) continue;
            auto rem = remainingCmds();
            if (!rem.empty()) {
                sim.pendingDialogues.erase(id);
                sim.pendingTextInputs.erase(id);
                sim.pendingEventWaits[id] = PendingEventWait{
                    eventId, sim.currentTick + std::max(1, c->ticks), std::move(rem), root
                };
            }
            return;
        } else if (const auto* c = std::get_if<PlaySound>(&cmd.data)) {
            if (!disconnectDrain) out.push_back(ev::SoundPlayed{id, player.position.mapId, c->soundId});
        } else if (const auto* c = std::get_if<PlayMusic>(&cmd.data)) {
            if (!disconnectDrain) out.push_back(ev::MusicChanged{id, player.position.mapId, c->trackId, c->fadeMs, c->restoreDefault});
        } else if (const auto* c = std::get_if<PlayAmbient>(&cmd.data)) {
            if (!disconnectDrain) out.push_back(ev::AmbientChanged{id, player.position.mapId, c->trackId, c->fadeMs, c->restoreDefault});
        } else if (const auto* c = std::get_if<ShowPicture>(&cmd.data)) {
            if (!disconnectDrain) out.push_back(ev::PictureShown{id, c->pictureId, c->title, c->durationTicks});
        } else if (const auto* c = std::get_if<ScreenEffect>(&cmd.data)) {
            if (!disconnectDrain) {
                out.push_back(ev::ScreenEffectTriggered{
                    id, player.position.mapId, c->kind, c->colorHex,
                    std::clamp(c->alpha, 0.0f, 1.0f), std::clamp(c->durationTicks, 0, 12000),
                    std::clamp(c->intensity, 0.0f, 1.0f), c->hold
                });
            }
        } else if (const auto* c = std::get_if<CameraControl>(&cmd.data)) {
            if (!disconnectDrain) {
                std::string targetId;
                if (c->mode == "npc" && c->targetNpcId > 0) {
                    if (auto nit = sim.mapNpcs.find(player.position.mapId); nit != sim.mapNpcs.end()) {
                        int bestD = INT_MAX;
                        for (const auto& n : nit->second) {
                            if (n.npcId != c->targetNpcId || !n.isAlive()) continue;
                            const int d = std::abs(n.tileX - player.position.tileX) + std::abs(n.tileY - player.position.tileY);
                            if (d < bestD) { bestD = d; targetId = n.instanceId; }
                        }
                    }
                }
                out.push_back(ev::CameraCommandIssued{
                    id, player.position.mapId, c->mode, c->tileX, c->tileY, targetId,
                    std::clamp(c->zoom, 0.0f, 6.0f), std::clamp(c->durationTicks, 0, 12000), c->rail
                });
            }
        } else if (const auto* c = std::get_if<MoveNpc>(&cmd.data)) {
            moveNpcByEvent(sim, player, *c, out);
        } else if (std::get_if<Stop>(&cmd.data)) {
            return;
        } else if (const auto* c = std::get_if<SetVariable>(&cmd.data)) {
            writeVariable(sim, id, player, c->variableId, c->value, c->scope, out);
        } else if (const auto* c = std::get_if<ShowMessage>(&cmd.data)) {
            out.push_back(ev::ChatEmitted{
                "SYSTEM", player.position.mapId, "system", "System", id,
                formatEventText(sim, player, c->text), false, "#E2E8F0", std::nullopt
            });
        } else if (std::holds_alternative<Rebirth>(cmd.data) || std::holds_alternative<Promote>(cmd.data) ||
                   std::holds_alternative<ArenaQueue>(cmd.data) || std::holds_alternative<UpgradeGear>(cmd.data) ||
                   std::holds_alternative<RepairGear>(cmd.data) || std::holds_alternative<RespecAttributes>(cmd.data) ||
                   std::holds_alternative<ChangeClass>(cmd.data) || std::holds_alternative<GuildDonate>(cmd.data) ||
                   std::holds_alternative<GuildContributions>(cmd.data)) {
            sim.runSystemCommand(id, cmd, out);
        } else if (const auto* c = std::get_if<TeachSpell>(&cmd.data)) {
            if (auto sit = sim.spells.find(c->spellId); sit != sim.spells.end()) {
                const auto& sp = sit->second;
                const bool already = std::find(player.knownSpellIds.begin(), player.knownSpellIds.end(), c->spellId) != player.knownSpellIds.end();
                if (!already && player.level >= sp.levelReq && (sp.classReqIds.empty() || sp.classReqIds.contains(player.classId)) &&
                    !sim.spellRefusal(player, sp).has_value()) {
                    auto updated = player;
                    updated.knownSpellIds.push_back(c->spellId);
                    sim.players[id] = updated;
                    out.push_back(ev::CharacterUpdated{updated});
                }
            }
        } else if (const auto* c = std::get_if<GiveItem>(&cmd.data)) {
            if (auto iit = sim.items.find(c->itemId); iit != sim.items.end()) {
                auto updated = player;
                updated.inventory = updated.inventory.addItem(iit->second, c->amount).updatedInventory;
                sim.players[id] = updated;
                out.push_back(ev::CharacterUpdated{updated});
            }
        } else if (const auto* c = std::get_if<TakeItem>(&cmd.data)) {
            if (auto after = player.inventory.removeByItemId(c->itemId, c->amount)) {
                auto updated = player;
                updated.inventory = std::move(*after);
                sim.players[id] = updated;
                out.push_back(ev::CharacterUpdated{updated});
            }
        } else if (const auto* c = std::get_if<GiveXp>(&cmd.data)) {
            grantXpToCharacter(sim, id, c->amount, out);
        } else if (const auto* c = std::get_if<SetSwitch>(&cmd.data)) {
            writeSwitch(sim, id, player, c->switchId, c->value, c->scope, out);
        } else if (const auto* c = std::get_if<AddVariable>(&cmd.data)) {
            writeVariable(sim, id, player, c->variableId, readVariable(sim, player, c->variableId, c->scope) + c->delta, c->scope, out);
        } else if (const auto* c = std::get_if<StartQuest>(&cmd.data)) {
            if (auto qit = sim.quests.find(c->questId); qit != sim.quests.end()) {
                const auto& qDef = qit->second;
                auto prevIt = player.quests.find(c->questId);
                const bool hasPrev = prevIt != player.quests.end();
                const bool coolingDown = qDef.cooldownTicks > 0 && hasPrev &&
                    prevIt->second.status == event::QuestStatus::COMPLETED && !questReady(sim, &qDef, prevIt->second);
                if (!coolingDown && (!hasPrev || qDef.repeatable)) {
                    event::PlayerQuestState qs;
                    qs.questId = qDef.id;
                    qs.status = event::QuestStatus::IN_PROGRESS;
                    for (const auto& obj : qDef.objectives) {
                        qs.objectiveCounts.push_back(obj.type == event::QuestObjectiveType::COLLECT_ITEM
                            ? std::min(player.inventory.totalCountOf(obj.targetId), obj.requiredCount) : 0);
                    }
                    auto updated = player;
                    updated.quests[qDef.id] = std::move(qs);
                    sim.players[id] = updated;
                    out.push_back(ev::CharacterUpdated{updated});
                }
            }
        } else if (const auto* c = std::get_if<CompleteQuest>(&cmd.data)) {
            completeQuestIfEligible(sim, id, c->questId, out);
        } else if (const auto* c = std::get_if<WarpPlayer>(&cmd.data)) {
            if (auto updated = sim.warpedPlayer(player, c->mapId, c->tileX, c->tileY, player.position.direction, out)) {
                const int oldMap = player.position.mapId;
                sim.players[id] = *updated;
                out.push_back(ev::PlayerMoved{*updated, oldMap, updated->position.mapId});
                out.push_back(ev::CharacterUpdated{*updated});
                checkQuestVisitMap(sim, *updated, updated->position.mapId, out);
                if (!disconnectDrain) fireMapEntryEvents(sim, id, out);
            }
        } else if (std::get_if<HealPlayerFull>(&cmd.data)) {
            auto healed = player;
            for (auto& [_, v] : healed.vitals) v.cur = v.max;
            sim.players[id] = healed;
            out.push_back(ev::CharacterUpdated{healed});
        } else if (const auto* c = std::get_if<OpenShop>(&cmd.data)) {
            if (!disconnectDrain) openShopFor(sim, id, c->shopId, out);
        } else if (std::get_if<OpenBank>(&cmd.data)) {
            if (!disconnectDrain) out.push_back(ev::OpenUiRequested{id, "BANK", 0, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
        } else if (const auto* c = std::get_if<OpenCrafting>(&cmd.data)) {
            if (!disconnectDrain) {
                sim.craftingAnchors[id] = CraftingAnchor{c->stationType, player.position.mapId, player.position.tileX, player.position.tileY};
                out.push_back(ev::OpenUiRequested{id, "CRAFTING", 0, c->stationType, 0, "", "", {}});
            }
        } else if (const auto* c = std::get_if<PlayAnimation>(&cmd.data)) {
            out.push_back(ev::AnimationTriggered{player.position.mapId, player.position.tileX, player.position.tileY, c->animationId, "", "", 0});
        } else if (const auto* c = std::get_if<SetSelfSwitch>(&cmd.data)) {
            if (auto eit = sim.events.find(eventId); eit != sim.events.end()) {
                const auto [k, s] = selfKey(sim, player, eit->second, c->key);
                writeSwitch(sim, id, player, k, c->value, s, out);
            }
        } else if (const auto* c = std::get_if<SetSelfVariable>(&cmd.data)) {
            if (auto eit = sim.events.find(eventId); eit != sim.events.end()) {
                const auto [k, s] = selfKey(sim, player, eit->second, c->key);
                const int cur = readVariable(sim, player, k, s);
                int next = c->value;
                switch (c->operation) {
                    case event::VariableOperation::SET: next = c->value; break;
                    case event::VariableOperation::ADD: next = cur + c->value; break;
                    case event::VariableOperation::SUB: next = cur - c->value; break;
                    case event::VariableOperation::MUL: next = cur * c->value; break;
                }
                writeVariable(sim, id, player, k, next, s, out);
            }
        } else if (std::holds_alternative<FloatingText>(cmd.data) || std::holds_alternative<DamagePlayer>(cmd.data) ||
                   std::holds_alternative<ConsumeVital>(cmd.data) || std::holds_alternative<SetTile>(cmd.data) ||
                   std::holds_alternative<RestoreTile>(cmd.data)) {
            executeExtraEventCommand(sim, id, player, cmd, out);
        } else if (const auto* c = std::get_if<InvokeKotlinHook>(&cmd.data)) {
            auto worldView = buildScriptWorldView(sim);
            const auto snap = worldView->getPlayer(id);
            std::optional<std::vector<script::ScriptEffect>> effects;
            if (snap.has_value()) {
                effects = sim.scripts->registry().executeEventCommand(c->hookId, *snap, eventId, c->payload, *worldView);
            }
            if (effects.has_value()) {
                for (const auto& eff : *effects) {
                    auto sub = applyScriptEffectImpl(sim, eff);
                    out.insert(out.end(), sub.begin(), sub.end());
                }
            } else {
                out.push_back(ev::CustomHookRequested{id, eventId, c->hookId, c->payload});
            }
        }
    }
}

} // namespace morgana::domain::sim
