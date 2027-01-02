#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/mail/MailRules.hpp"
#include "morgana/domain/script/ScriptCapability.hpp"
#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace morgana::domain::sim {

namespace {

std::string trimCopy(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string toUpperCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::optional<int> parsePositiveInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int val = 0;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
        val = val * 10 + (c - '0');
        if (val > 1000000) return std::nullopt;
    }
    return val;
}

} // namespace

std::vector<WorldSimulationEvent> applyScriptEffectImpl(WorldSimulation& sim, const script::ScriptEffect& effect) {
    if (sim.game.definition().capabilities.has_value()) {
        const std::string reqCap(script::ScriptCapability::requiredCapability(effect));
        if (!sim.game.definition().capabilities->contains(reqCap)) return {};
    }

    std::vector<WorldSimulationEvent> out;
    using namespace script::effect;
    const auto& v = effect.data;

    if (const auto* e = std::get_if<DamagePlayer>(&v)) {
        auto pit = sim.players.find(e->targetId);
        if (pit == sim.players.end()) return {};
        auto vit = pit->second.vitals.find(e->vitalId);
        if (vit == pit->second.vitals.end()) return {};
        const int newCur = std::max(0, vit->second.cur - e->amount);
        auto updated = pit->second;
        updated.vitals[e->vitalId].cur = newCur;
        sim.players[updated.id] = updated;
        out.push_back(ev::FloatingTextEmitted{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            "-" + std::to_string(e->amount), "DAMAGE", "#EF4444", std::nullopt
        });
        out.push_back(ev::CharacterUpdated{updated});
        if (e->vitalId == sim.game.lifeVitalId() && newCur <= 0) {
            auto mit = sim.maps.find(updated.position.mapId);
            handlePlayerDeath(sim, updated, mit != sim.maps.end() ? &mit->second : nullptr, out);
        }
    } else if (const auto* e = std::get_if<DamageNpc>(&v)) {
        auto lit = sim.mapNpcs.find(e->mapId);
        if (lit == sim.mapNpcs.end()) return {};
        auto& list = lit->second;
        int idx = -1;
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].instanceId == e->npcInstanceId) { idx = static_cast<int>(i); break; }
        }
        if (idx < 0) return {};
        auto updatedNpc = list[static_cast<size_t>(idx)];
        auto vit = updatedNpc.vitals.find(e->vitalId);
        if (vit == updatedNpc.vitals.end()) return {};
        const int newCur = std::max(0, vit->second.cur - e->amount);
        updatedNpc.vitals[e->vitalId].cur = newCur;
        out.push_back(ev::FloatingTextEmitted{
            e->mapId, updatedNpc.tileX, updatedNpc.tileY,
            "-" + std::to_string(e->amount), "DAMAGE", "#EF4444", std::nullopt
        });
        if (e->vitalId == sim.game.lifeVitalId() && newCur <= 0) {
            if (auto dit = sim.npcs.find(updatedNpc.npcId); dit != sim.npcs.end()) {
                const entity::CharacterState* killer = nullptr;
                if (e->sourcePlayerId.has_value()) {
                    if (auto kit = sim.players.find(*e->sourcePlayerId); kit != sim.players.end()) killer = &kit->second;
                }
                updatedNpc = handleNpcKilled(sim, updatedNpc, dit->second, killer, out);
            }
        }
        list[static_cast<size_t>(idx)] = updatedNpc;
        out.push_back(ev::NpcUpdated{updatedNpc});
    } else if (const auto* e = std::get_if<HealPlayer>(&v)) {
        auto pit = sim.players.find(e->targetId);
        if (pit == sim.players.end()) return {};
        auto vit = pit->second.vitals.find(e->vitalId);
        if (vit == pit->second.vitals.end()) return {};
        auto updated = pit->second;
        updated.vitals[e->vitalId].cur = std::min(vit->second.max, vit->second.cur + e->amount);
        sim.players[updated.id] = updated;
        out.push_back(ev::FloatingTextEmitted{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            "+" + std::to_string(e->amount), "HEAL", "#22C55E", std::nullopt
        });
        out.push_back(ev::CharacterUpdated{updated});
    } else if (const auto* e = std::get_if<HealNpc>(&v)) {
        auto lit = sim.mapNpcs.find(e->mapId);
        if (lit == sim.mapNpcs.end()) return {};
        auto& list = lit->second;
        for (auto& npc : list) {
            if (npc.instanceId != e->npcInstanceId) continue;
            auto vit = npc.vitals.find(e->vitalId);
            if (vit == npc.vitals.end()) return {};
            vit->second.cur = std::min(vit->second.max, vit->second.cur + e->amount);
            out.push_back(ev::FloatingTextEmitted{
                e->mapId, npc.tileX, npc.tileY,
                "+" + std::to_string(e->amount), "HEAL", "#22C55E", std::nullopt
            });
            out.push_back(ev::NpcUpdated{npc});
            break;
        }
    } else if (const auto* e = std::get_if<StunNpc>(&v)) {
        auto lit = sim.mapNpcs.find(e->mapId);
        if (lit == sim.mapNpcs.end()) return {};
        for (auto& npc : lit->second) {
            if (npc.instanceId != e->npcInstanceId || !npc.isAlive()) continue;
            npc.statusEffects.erase(
                std::remove_if(npc.statusEffects.begin(), npc.statusEffects.end(),
                               [](const stats::ActiveStatusEffect& s) { return s.id == "script-stun"; }),
                npc.statusEffects.end()
            );
            npc.statusEffects.push_back(stats::ActiveStatusEffect{
                "script-stun", stats::StatusEffectType::STUN, "", 0, {}, std::clamp(e->durationTicks, 1, 600), 20
            });
            out.push_back(ev::NpcUpdated{npc});
            break;
        }
    } else if (const auto* e = std::get_if<GiveItem>(&v)) {
        auto pit = sim.players.find(e->playerId);
        auto iit = sim.items.find(e->itemId);
        if (pit == sim.players.end() || iit == sim.items.end()) return {};
        pit->second.inventory = pit->second.inventory.addItem(iit->second, e->amount).updatedInventory;
        out.push_back(ev::CharacterUpdated{pit->second});
    } else if (const auto* e = std::get_if<RemoveItem>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        auto after = e->slot.has_value()
            ? pit->second.inventory.removeFromSlotByItem(*e->slot, e->itemId, e->amount)
            : pit->second.inventory.removeByItemId(e->itemId, e->amount);
        if (!after.has_value()) return {};
        pit->second.inventory = std::move(*after);
        out.push_back(ev::CharacterUpdated{pit->second});
    } else if (const auto* e = std::get_if<WarpPlayer>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        const int oldMap = pit->second.position.mapId;
        auto updated = sim.warpedPlayer(pit->second, e->mapId, e->x, e->y, spatial::Direction::DOWN, out);
        if (!updated.has_value()) return out;
        sim.players[e->playerId] = *updated;
        out.push_back(ev::PlayerMoved{*updated, oldMap, updated->position.mapId});
        out.push_back(ev::CharacterUpdated{*updated});
        checkQuestVisitMap(sim, *updated, updated->position.mapId, out);
        fireMapEntryEvents(sim, e->playerId, out);
    } else if (const auto* e = std::get_if<GrapplePlayer>(&v)) {
        if (auto& fn = simExtensionHooks().grapple) {
            auto sub = fn(sim, e->characterId, e->maxRange);
            out.insert(out.end(), sub.begin(), sub.end());
        }
    } else if (const auto* e = std::get_if<ApplyStatus>(&v)) {
        auto pit = sim.players.find(e->targetPlayerId);
        if (pit == sim.players.end()) return {};
        auto& effs = pit->second.statusEffects;
        effs.erase(std::remove_if(effs.begin(), effs.end(),
                                  [&](const stats::ActiveStatusEffect& s) { return s.id == e->effect.id; }),
                   effs.end());
        effs.push_back(e->effect);
        out.push_back(ev::CharacterUpdated{pit->second});
    } else if (const auto* e = std::get_if<RemoveStatus>(&v)) {
        auto pit = sim.players.find(e->targetPlayerId);
        if (pit == sim.players.end()) return {};
        auto& effs = pit->second.statusEffects;
        effs.erase(std::remove_if(effs.begin(), effs.end(),
                                  [&](const stats::ActiveStatusEffect& s) { return s.type == e->type; }),
                   effs.end());
        out.push_back(ev::CharacterUpdated{pit->second});
    } else if (const auto* e = std::get_if<BroadcastMessage>(&v)) {
        out.push_back(ev::ChatEmitted{
            "GLOBAL", e->mapId.value_or(0), "SYSTEM", "SYSTEM",
            std::nullopt, e->message, false, e->colorHex, std::nullopt
        });
    } else if (const auto* e = std::get_if<SetWorldText>(&v)) {
        const std::string key = trimCopy(e->key);
        if (key.empty() || key.size() > static_cast<size_t>(SetWorldText::kMaxKey)) return {};
        std::string val = e->value;
        if (val.size() > static_cast<size_t>(SetWorldText::kMaxValue)) val.resize(static_cast<size_t>(SetWorldText::kMaxValue));
        if (val.empty()) sim.worldStringVariables.erase(key);
        else sim.worldStringVariables[key] = std::move(val);
    } else if (const auto* e = std::get_if<OpenWindow>(&v)) {
        if (!sim.players.contains(e->playerId)) return {};
        out.push_back(ev::ScriptWindowOpened{e->playerId, e->window.clipped()});
    } else if (const auto* e = std::get_if<CloseWindow>(&v)) {
        if (!sim.players.contains(e->playerId)) return {};
        out.push_back(ev::ScriptWindowClosed{e->playerId, script::ScriptWindow::safeName(e->name)});
    } else if (const auto* e = std::get_if<NpcSay>(&v)) {
        auto lit = sim.mapNpcs.find(e->mapId);
        if (lit == sim.mapNpcs.end()) return {};
        for (const auto& npc : lit->second) {
            if (npc.instanceId != e->npcInstanceId) continue;
            std::string text = trimCopy(e->message);
            if (text.size() > static_cast<size_t>(NpcSay::kMaxNpcSay)) text.resize(static_cast<size_t>(NpcSay::kMaxNpcSay));
            if (text.empty()) return {};
            auto dit = sim.npcs.find(npc.npcId);
            out.push_back(ev::ChatEmitted{
                "MAP", e->mapId, npc.instanceId, dit != sim.npcs.end() ? dit->second.name : "NPC",
                std::nullopt, std::move(text), true, e->colorHex, std::nullopt
            });
            break;
        }
    } else if (const auto* e = std::get_if<SendPlayerMessage>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        out.push_back(ev::ChatEmitted{
            "SYSTEM", pit->second.position.mapId, "SYSTEM", "SYSTEM",
            e->playerId, e->message, false, e->colorHex, std::nullopt
        });
    } else if (const auto* e = std::get_if<EmitFloatingText>(&v)) {
        out.push_back(ev::FloatingTextEmitted{e->mapId, e->x, e->y, e->text, e->category, e->colorHex, std::nullopt});
    } else if (const auto* e = std::get_if<TriggerAnimation>(&v)) {
        out.push_back(ev::AnimationTriggered{e->mapId, e->x, e->y, e->animationId, e->soundId, "", 0});
    } else if (const auto* e = std::get_if<EmitSkillEffect>(&v)) {
        out.push_back(ev::SkillEffect{
            e->mapId, static_cast<int>(e->toX / 32.0f), static_cast<int>(e->toY / 32.0f),
            e->effect, e->fromX, e->fromY, e->toX, e->toY, e->radius, 0, std::clamp(e->spanTicks, 1, 60), ""
        });
    } else if (const auto* e = std::get_if<SpawnProjectile>(&v)) {
        entity::MapProjectile proj;
        proj.projectileId = sim.nextId("proj");
        proj.sourceEntityId = e->sourceEntityId;
        proj.isFromPlayer = e->isFromPlayer;
        proj.mapId = e->mapId;
        proj.currentTileX = e->currentTileX;
        proj.currentTileY = e->currentTileY;
        proj.direction = e->direction;
        proj.remainingTiles = std::max(1, e->remainingTiles);
        proj.spriteId = std::max(1, e->spriteId);
        proj.damage = std::max(1, e->damage);
        proj.spellId = e->spellId;
        proj.ticksPerTile = std::max(1, e->ticksPerTile);
        proj.nextStepTick = sim.currentTick + proj.ticksPerTile;
        auto& list = sim.mapProjectiles[e->mapId];
        list.push_back(std::move(proj));
        out.push_back(ev::ProjectilesChanged{e->mapId, list});
    } else if (const auto* e = std::get_if<SpawnBulletPattern>(&v)) {
        spawnBulletPattern(sim, *e, out);
    } else if (const auto* e = std::get_if<AwardExperience>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        awardPartyOrSoloExperience(sim, pit->second, e->amount, out);
    } else if (const auto* e = std::get_if<ScheduleOnce>(&v)) {
        if (auto& fn = simExtensionHooks().scheduleOnce) {
            fn(sim, e->id, e->atMillis, e->name, e->warningsSeconds, e->data, e->warningMessage, e->fireMessage);
        }
    } else if (const auto* e = std::get_if<CancelSchedule>(&v)) {
        sim.cancelSchedule(e->id);
    } else if (const auto* e = std::get_if<DespawnNpcs>(&v)) {
        sim.despawnNpcs(e->mapId, e->npcId, &out);
    } else if (const auto* e = std::get_if<SpawnNpc>(&v)) {
        sim.spawnScriptNpc(*e, out);
    } else if (const auto* e = std::get_if<GiveGift>(&v)) {
        if (auto& fn = simExtensionHooks().giveGift) fn(sim, e->playerId, e->npcId, e->itemId, out);
    } else if (const auto* e = std::get_if<AddFriendship>(&v)) {
        if (auto& fn = simExtensionHooks().addFriendship) fn(sim, e->playerId, e->npcId, e->delta, out);
    } else if (const auto* e = std::get_if<SetWorldFlag>(&v)) {
        if (auto& fn = simExtensionHooks().setWorldFlag) fn(sim, e->id, e->on, out);
    } else if (const auto* e = std::get_if<OpenShop>(&v)) {
        if (sim.players.contains(e->playerId) && sim.shops.contains(e->shopId)) openShopFor(sim, e->playerId, e->shopId, out);
    } else if (const auto* e = std::get_if<RunEventCommands>(&v)) {
        if (sim.players.contains(e->playerId) && !e->commands.empty()) {
            runEventSteps(sim, e->playerId, kScriptEventId, {e->commands}, out, e->commands);
        }
    } else if (const auto* e = std::get_if<PlaySound>(&v)) {
        const int mapId = sim.players.contains(e->playerId) ? sim.players.at(e->playerId).position.mapId : 0;
        out.push_back(ev::SoundPlayed{e->playerId, mapId, e->soundId});
    } else if (const auto* e = std::get_if<PlayMusic>(&v)) {
        const int mapId = sim.players.contains(e->playerId) ? sim.players.at(e->playerId).position.mapId : 0;
        out.push_back(ev::MusicChanged{e->playerId, mapId, e->trackId, std::clamp(e->fadeMs, 0, 10000), e->restoreDefault});
    } else if (const auto* e = std::get_if<PlayAmbient>(&v)) {
        const int mapId = sim.players.contains(e->playerId) ? sim.players.at(e->playerId).position.mapId : 0;
        out.push_back(ev::AmbientChanged{e->playerId, mapId, e->trackId, std::clamp(e->fadeMs, 0, 10000), e->restoreDefault});
    } else if (const auto* e = std::get_if<RemoveNpc>(&v)) {
        auto lit = sim.mapNpcs.find(e->mapId);
        if (lit == sim.mapNpcs.end()) return {};
        auto& list = lit->second;
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].instanceId != e->instanceId) continue;
            auto gone = list[i];
            list.erase(list.begin() + static_cast<ptrdiff_t>(i));
            const auto& lifeId = sim.game.lifeVitalId();
            const int maxHp = gone.vitals.contains(lifeId) ? gone.vitals.at(lifeId).max : 1;
            gone.vitals[lifeId] = stats::VitalState{0, maxHp};
            gone.respawnAtTick = 0;
            out.push_back(ev::NpcUpdated{gone});
            break;
        }
    } else if (const auto* e = std::get_if<ResetMap>(&v)) {
        sim.resetMapRuntime(e->mapId, &out);
    } else if (const auto* e = std::get_if<PlaceObject>(&v)) {
        if (auto& fn = simExtensionHooks().placeWorldObject) {
            std::optional<std::string_view> owner = e->ownerId.has_value() ? std::optional<std::string_view>(*e->ownerId) : std::nullopt;
            fn(sim, e->kind, e->mapId, e->x, e->y, owner, std::nullopt, e->data, out);
        }
    } else if (const auto* e = std::get_if<RemoveObject>(&v)) {
        if (auto& fn = simExtensionHooks().removeWorldObject) fn(sim, e->id, e->reason, out);
    } else if (const auto* e = std::get_if<DamageObject>(&v)) {
        if (auto& fn = simExtensionHooks().damageWorldObject) fn(sim, e->id, e->amount, out);
    } else if (const auto* e = std::get_if<HealObject>(&v)) {
        if (auto& fn = simExtensionHooks().healWorldObject) fn(sim, e->id, e->amount, out);
    } else if (const auto* e = std::get_if<SetObjectData>(&v)) {
        if (auto& fn = simExtensionHooks().setWorldObjectData) fn(sim, e->id, e->data, out);
    } else if (const auto* e = std::get_if<WaterSoil>(&v)) {
        if (auto& fn = simExtensionHooks().waterSoil) fn(sim, e->mapId, e->x, e->y, e->ticks, out);
    } else if (const auto* e = std::get_if<EnsureHome>(&v)) {
        if (auto& fn = simExtensionHooks().ensureHome) fn(sim, e->ownerId, e->tier);
    } else if (const auto* e = std::get_if<EnterHome>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        if (auto& fn = simExtensionHooks().enterHome) {
            auto [ok, reason] = fn(sim, pit->second, e->ownerId, out);
            if (!ok && reason.has_value()) out.push_back(sim.tellPlayer(pit->second, *reason, "WARNING"));
        }
    } else if (const auto* e = std::get_if<LeaveHome>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        if (auto& fn = simExtensionHooks().leaveHome) fn(sim, pit->second, out);
    } else if (const auto* e = std::get_if<SetHomeAccess>(&v)) {
        const std::string pol = toUpperCopy(e->policy);
        std::optional<entity::HomeAccessPolicy> parsed;
        for (const auto& en : schema::EnumTraits<entity::HomeAccessPolicy>::entries()) {
            if (en.name == pol) { parsed = en.value; break; }
        }
        if (!parsed.has_value()) return {};
        if (auto& fn = simExtensionHooks().setHomeAccess) fn(sim, e->ownerId, *parsed, out);
    } else if (const auto* e = std::get_if<InviteToHome>(&v)) {
        if (auto& fn = simExtensionHooks().inviteToHome) fn(sim, e->ownerId, e->targetId);
    } else if (const auto* e = std::get_if<UninviteFromHome>(&v)) {
        if (auto& fn = simExtensionHooks().uninviteFromHome) fn(sim, e->ownerId, e->targetId, out);
    } else if (const auto* e = std::get_if<UpgradeHome>(&v)) {
        if (auto& fn = simExtensionHooks().upgradeHome) {
            auto [ok, reason] = fn(sim, e->ownerId, e->newTier, out);
            if (!ok && reason.has_value()) {
                if (auto pit = sim.players.find(e->ownerId); pit != sim.players.end()) {
                    out.push_back(sim.tellPlayer(pit->second, *reason, "WARNING"));
                }
            }
        }
    } else if (const auto* e = std::get_if<StartTurns>(&v)) {
        if (auto& fn = simExtensionHooks().startTurns) fn(sim, e->mapId, e->participants, e->phase, out);
    } else if (const auto* e = std::get_if<AdvanceTurn>(&v)) {
        if (auto& fn = simExtensionHooks().advanceTurn) fn(sim, e->mapId, out);
    } else if (const auto* e = std::get_if<EndTurns>(&v)) {
        if (auto& fn = simExtensionHooks().endTurns) fn(sim, e->mapId, out);
    } else if (const auto* e = std::get_if<SetTileHighlights>(&v)) {
        const int mapId = e->mapId > 0 ? e->mapId : (sim.players.contains(e->characterId) ? sim.players.at(e->characterId).position.mapId : 0);
        std::vector<game::TileHighlight> tiles = e->tiles;
        if (tiles.size() > 256) tiles.resize(256);
        out.push_back(ev::TileHighlightsChanged{e->characterId, mapId, e->group.empty() ? "default" : e->group, std::move(tiles)});
    } else if (const auto* e = std::get_if<ClearTileHighlights>(&v)) {
        const int mapId = sim.players.contains(e->characterId) ? sim.players.at(e->characterId).position.mapId : 0;
        out.push_back(ev::TileHighlightsChanged{e->characterId, mapId, e->group, {}});
    } else if (const auto* e = std::get_if<SpawnSwarm>(&v)) {
        if (auto& fn = simExtensionHooks().spawnSwarm) fn(sim, *e, out);
    } else if (const auto* e = std::get_if<ClearSwarm>(&v)) {
        if (auto& fn = simExtensionHooks().clearSwarm) {
            std::optional<std::string_view> k = e->kind.empty() ? std::nullopt : std::optional<std::string_view>(e->kind);
            fn(sim, e->mapId, k, out);
        }
    } else if (const auto* e = std::get_if<PhysicsImpulse>(&v)) {
        if (auto& fn = simExtensionHooks().applyKinematicImpulse) fn(sim, e->entityId, e->vx, e->vy);
    } else if (const auto* e = std::get_if<SetTileLayer>(&v)) {
        auto mit = sim.maps.find(e->mapId);
        if (mit == sim.maps.end()) return {};
        const auto* cell = mit->second.getCell(e->x, e->y);
        if (!cell) return {};
        auto next = *cell;
        if (!e->placement.has_value()) next.layers.erase(e->layer);
        else next.layers[e->layer] = *e->placement;
        sim.setTileCell(e->mapId, e->x, e->y, next, &out);
    } else if (const auto* e = std::get_if<SetTileAttribute>(&v)) {
        auto mit = sim.maps.find(e->mapId);
        if (mit == sim.maps.end()) return {};
        const auto* cell = mit->second.getCell(e->x, e->y);
        if (!cell) return {};
        if (script::ScriptTileAttributes::isNotSettable(script::ScriptTileAttributes::typeOf(e->attribute))) return {};
        auto next = *cell;
        next.attribute = e->attribute;
        sim.setTileCell(e->mapId, e->x, e->y, next, &out);
    } else if (const auto* e = std::get_if<RestoreTile>(&v)) {
        sim.restoreTile(e->mapId, e->x, e->y, &out);
    } else if (const auto* e = std::get_if<SetState>(&v)) {
        if (e->values.empty()) sim.scriptState.erase(e->key);
        else sim.scriptState[e->key] = e->values;
    } else if (const auto* e = std::get_if<SetPlayerVariable>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end() || trimCopy(e->name).empty()) return {};
        auto curIt = pit->second.variables.find(e->name);
        if (curIt != pit->second.variables.end() && curIt->second == e->value) return {};
        auto after = pit->second;
        after.variables[e->name] = e->value;
        auto updated = sim.withBuildVitals(pit->second, after);
        sim.players[e->playerId] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    } else if (const auto* e = std::get_if<SetCompanions>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        const size_t cap = static_cast<size_t>(std::clamp(sim.game.definition().maxCompanions, 0, 8));
        std::vector<int> ids;
        std::set<int> seen;
        for (int nid : e->npcIds) {
            if (ids.size() >= cap) break;
            if (!seen.insert(nid).second) continue;
            if (auto dit = sim.npcs.find(nid); dit != sim.npcs.end() && dit->second.companion.has_value()) {
                ids.push_back(nid);
            }
        }
        if (ids == pit->second.companionNpcIds) return {};
        pit->second.companionNpcIds = std::move(ids);
        out.push_back(ev::CharacterUpdated{pit->second});
    } else if (const auto* e = std::get_if<SendMail>(&v)) {
        if (trimCopy(e->playerId).empty() || trimCopy(e->senderName).empty()) return {};
        const std::string subject = trimCopy(e->subject);
        if (mail::MailRules::textProblem(subject, e->body).has_value()) return {};
        const bool attach = e->itemId != 0;
        if (attach && (!sim.items.contains(e->itemId) || e->amount < 1)) return {};
        std::string sender = trimCopy(e->senderName);
        if (sender.size() > 32) sender.resize(32);
        out.push_back(ev::ScriptMailRequested{
            e->playerId, std::move(sender), subject, e->body,
            attach ? e->itemId : 0, attach ? e->amount : 0
        });
    } else if (const auto* e = std::get_if<SetRunSeed>(&v)) {
        if (!sim.players.contains(e->playerId)) return {};
        if (e->seed == 0) sim.customRunSeeds.erase(e->playerId);
        else sim.customRunSeeds[e->playerId] = e->seed;
    } else if (const auto* e = std::get_if<ConsumeVital>(&v)) {
        auto pit = sim.players.find(e->playerId);
        if (pit == sim.players.end()) return {};
        auto vit = pit->second.vitals.find(e->vitalId);
        if (vit == pit->second.vitals.end()) return {};
        vit->second.cur = std::max(0, vit->second.cur - e->amount);
        out.push_back(ev::CharacterUpdated{pit->second});
    } else if (const auto* e = std::get_if<UpgradeGear>(&v)) {
        item::EquipmentSlot eqSlot;
        if (e->slot.size() >= 4 && equalsIgnoreCase(std::string_view(e->slot).substr(0, 4), "BAG_")) {
            auto bagIdx = parsePositiveInt(std::string_view(e->slot).substr(4));
            if (!bagIdx.has_value()) return {};
            auto pit = sim.players.find(e->playerId);
            if (pit == sim.players.end()) return {};
            auto bagStack = pit->second.inventory.getSlot(*bagIdx);
            if (!bagStack.has_value()) return {};
            auto biit = sim.items.find(bagStack->itemId);
            if (biit == sim.items.end()) return {};
            auto used = useInventorySlotImpl(sim, e->playerId, *bagIdx);
            out.insert(out.end(), used.begin(), used.end());
            if (equalsIgnoreCase(e->kind, "EQUIP")) return out;
            auto targetSlot = biit->second.equipmentSlotOrNull();
            if (!targetSlot.has_value()) return out;
            auto pAfter = sim.players.find(e->playerId);
            if (pAfter == sim.players.end()) return out;
            auto worn = pAfter->second.equipment.getEquipped(*targetSlot);
            if (!worn.has_value() || worn->itemId != bagStack->itemId) return out;
            eqSlot = *targetSlot;
        } else {
            eqSlot = item::EquipmentSlot{toUpperCopy(e->slot)};
        }
        std::optional<event::GearUpgradeKind> kind;
        for (const auto& en : schema::EnumTraits<event::GearUpgradeKind>::entries()) {
            if (equalsIgnoreCase(en.name, e->kind)) { kind = en.value; break; }
        }
        if (!kind.has_value()) return out;
        int matId = 0;
        switch (*kind) {
            case event::GearUpgradeKind::ENHANCE: matId = 2; break;
            case event::GearUpgradeKind::ADD_SOCKET:
            case event::GearUpgradeKind::UPGRADE_QUALITY: matId = 5; break;
            case event::GearUpgradeKind::SOCKET_GEM:
            case event::GearUpgradeKind::UPGRADE_LEVEL: matId = 0; break;
        }
        event::cmd::UpgradeGear up;
        up.kind = *kind;
        up.slot = eqSlot;
        up.materialItemId = matId;
        up.amount = 1;
        up.successPercent = 100;
        event::EventCommand cmd(std::move(up));
        sim.runSystemCommand(e->playerId, cmd, out);
    }

    return out;
}

} // namespace morgana::domain::sim
