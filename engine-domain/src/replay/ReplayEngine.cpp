#include "morgana/domain/replay/ReplayEngine.hpp"

#include "morgana/domain/Fnv1a.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/InventoryEconomyOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"

#include <sstream>
#include <stdexcept>
#include <type_traits>

namespace morgana::domain::replay {

namespace {

template <typename T>
std::string jsonStr(const T& value) {
    return schema::toJson(value).dump();
}

std::string sortedKeysCsv(const std::vector<std::string>& keys) {
    std::string out;
    bool first = true;
    for (const auto& k : keys) {
        if (!first) out.push_back(',');
        out += k;
        first = false;
    }
    return out;
}

template <typename MapT>
std::string tileCoordNestedMapJson(const MapT& outer) {
    schema::Json obj = schema::Json::object();
    for (const auto& [mapId, inner] : outer) {
        schema::Json innerObj = schema::Json::object();
        for (const auto& [coord, val] : inner) {
            innerObj[std::to_string(coord.x) + "," + std::to_string(coord.y)] = schema::toJson(val);
        }
        obj[std::to_string(mapId)] = std::move(innerObj);
    }
    return obj.dump();
}

template <typename MapT>
std::string mapFingerprint(const MapT& m) {
    std::string out;
    out.push_back('{');
    bool first = true;
    for (const auto& [k, v] : m) {
        if (!first) out += ", ";
        out += k;
        out.push_back('=');
        out += schema::toJson(v).dump();
        first = false;
    }
    out.push_back('}');
    return out;
}

} // namespace

std::vector<sim::WorldSimulationEvent> applySimInput(sim::WorldSimulation& sim, const SimInput& input) {
    using namespace input;
    return std::visit([&](const auto& in) -> std::vector<sim::WorldSimulationEvent> {
        using T = std::decay_t<decltype(in)>;
        if constexpr (std::is_same_v<T, Tick>) {
            return sim.stepTick(in.deltaMs);
        } else if constexpr (std::is_same_v<T, WallClock>) {
            return sim.advanceWallClock(in.millis);
        } else if constexpr (std::is_same_v<T, PlaceWorldObject>) {
            std::vector<sim::WorldSimulationEvent> out;
            if (auto& fn = sim::simExtensionHooks().placeWorldObject) {
                (void)fn(sim, in.kind, in.mapId, in.tileX, in.tileY, in.ownerCharacterId, in.ownerGuildId, in.data, out);
            }
            return out;
        } else if constexpr (std::is_same_v<T, RemoveWorldObject>) {
            std::vector<sim::WorldSimulationEvent> out;
            if (auto& fn = sim::simExtensionHooks().removeWorldObject) {
                (void)fn(sim, in.id, in.reason, out);
            }
            return out;
        } else if constexpr (std::is_same_v<T, SpawnPlayer>) {
            return sim.spawnOrUpdatePlayer(in.character);
        } else if constexpr (std::is_same_v<T, SetPlayerState>) {
            sim.players[in.character.id] = in.character;
            return {sim::ev::CharacterUpdated{in.character}};
        } else if constexpr (std::is_same_v<T, RemovePlayer>) {
            return sim.removePlayer(in.characterId);
        } else if constexpr (std::is_same_v<T, Move>) {
            return sim.movePlayer(in.characterId, in.direction, in.mode, in.deltaPixelsX, in.deltaPixelsY);
        } else if constexpr (std::is_same_v<T, Attack>) {
            return sim.combat ? sim.combat->onPlayerAttack(sim, in.characterId) : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, CastSpell>) {
            std::optional<std::string_view> tid;
            if (in.targetEntityId.has_value()) tid = *in.targetEntityId;
            return sim.combat
                ? sim.combat->onPlayerCastSpell(sim, in.characterId, in.spellId, tid, in.targetTileX, in.targetTileY)
                : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, InteractFacing>) {
            return sim::playerInteractFacingImpl(sim, in.characterId);
        } else if constexpr (std::is_same_v<T, PickupGroundItem>) {
            return sim::pickupGroundItemImpl(sim, in.characterId);
        } else if constexpr (std::is_same_v<T, UseInventorySlot>) {
            return sim::useInventorySlotImpl(sim, in.characterId, in.slotIndex);
        } else if constexpr (std::is_same_v<T, DropInventorySlot>) {
            return sim::dropInventorySlotImpl(sim, in.characterId, in.slotIndex, in.amount);
        } else if constexpr (std::is_same_v<T, UnequipSlot>) {
            return sim::unequipSlotImpl(sim, in.characterId, in.slot);
        } else if constexpr (std::is_same_v<T, AllocateStatPoint>) {
            return sim::allocateStatPointImpl(sim, in.characterId, in.statName);
        } else if constexpr (std::is_same_v<T, SetPkMode>) {
            return sim.setPkMode(in.characterId, in.mode);
        } else if constexpr (std::is_same_v<T, JumpTo>) {
            return sim.jumpTo(in.characterId, in.targetX, in.targetY);
        } else if constexpr (std::is_same_v<T, ShopBuy>) {
            return sim::shopBuyImpl(sim, in.characterId, in.shopId, in.entryIndex, in.quantity);
        } else if constexpr (std::is_same_v<T, ShopSell>) {
            return sim::shopSellImpl(sim, in.characterId, in.shopId, in.inventorySlotIndex, in.quantity, in.slotIndices);
        } else if constexpr (std::is_same_v<T, ShopBuyback>) {
            return sim::shopBuybackImpl(sim, in.characterId, in.shopId, in.entryIndex);
        } else if constexpr (std::is_same_v<T, SortInventory>) {
            return sim::sortInventoryImpl(sim, in.characterId);
        } else if constexpr (std::is_same_v<T, BankDeposit>) {
            return sim::bankDepositImpl(sim, in.characterId, in.inventorySlotIndex, in.amount);
        } else if constexpr (std::is_same_v<T, BankWithdraw>) {
            return sim::bankWithdrawImpl(sim, in.characterId, in.bankSlotIndex, in.amount);
        } else if constexpr (std::is_same_v<T, GuildBankDeposit>) {
            auto& h = sim::simExtensionHooks();
            return h.guildBankDeposit ? h.guildBankDeposit(sim, in.characterId, in.inventorySlotIndex, in.amount, in.tab)
                                      : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, UpgradeGuildBank>) {
            auto& h = sim::simExtensionHooks();
            return h.upgradeGuildBank ? h.upgradeGuildBank(sim, in.characterId)
                                      : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, GuildBankWithdraw>) {
            auto& h = sim::simExtensionHooks();
            return h.guildBankWithdraw ? h.guildBankWithdraw(sim, in.characterId, in.bankSlotIndex, in.amount)
                                       : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, SetGuildBankAccess>) {
            auto& h = sim::simExtensionHooks();
            return h.setGuildBankAccess ? h.setGuildBankAccess(sim, in.characterId, in.rank)
                                        : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, InitiateTrade>) {
            auto& h = sim::simExtensionHooks();
            return h.initiateTrade ? h.initiateTrade(sim, in.initiatorId, in.partnerId)
                                   : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, AddTradeOfferItem>) {
            auto& h = sim::simExtensionHooks();
            return h.addTradeOfferItem ? h.addTradeOfferItem(sim, in.characterId, in.inventorySlotIndex, in.amount)
                                       : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, ConfirmTrade>) {
            auto& h = sim::simExtensionHooks();
            return h.lockAndConfirmTrade ? h.lockAndConfirmTrade(sim, in.characterId, in.confirmStage)
                                         : std::vector<sim::WorldSimulationEvent>{};
        } else if constexpr (std::is_same_v<T, EjectFromGuildHall>) {
            return sim.ejectFromGuildHall(in.characterId);
        } else if constexpr (std::is_same_v<T, CraftRecipe>) {
            return sim::craftRecipeImpl(sim, in.characterId, in.recipeId);
        } else if constexpr (std::is_same_v<T, MergeGear>) {
            return sim::mergeGearImpl(sim, in.characterId, in.targetSlotIndex, in.materialSlotIndex);
        } else if constexpr (std::is_same_v<T, SelectDialogueChoice>) {
            return sim::selectDialogueChoiceImpl(sim, in.characterId, in.eventId, in.choiceIndex);
        } else if constexpr (std::is_same_v<T, ScriptWindowAction>) {
            return sim::scriptWindowActionImpl(sim, in.characterId, in.hook, in.window, in.button, in.values);
        } else if constexpr (std::is_same_v<T, SubmitTextInput>) {
            return sim::submitTextInputImpl(sim, in.characterId, in.eventId, in.value, in.cancelled);
        } else if constexpr (std::is_same_v<T, AdminCommand>) {
            return sim::executeAdminSlashCommandImpl(sim, in.characterId, in.commandLine);
        } else if constexpr (std::is_same_v<T, ExecuteScriptEffect>) {
            return sim::applyScriptEffectImpl(sim, in.effect);
        } else if constexpr (std::is_same_v<T, CustomAction>) {
            return sim::handleActionImpl(sim, in.characterId, in.actionId, in.params);
        } else if constexpr (std::is_same_v<T, UnitOrder>) {
            return sim.issueUnitOrder(in.characterId, in.entityIds, in.action, in.tileX, in.tileY, in.targetEntityId);
        }
    }, input.data);
}

std::string StateHasher::fnv1a64(std::string_view text) {
    return fnv1a64Hex(text);
}

std::string StateHasher::canonicalState(const sim::WorldSimulation& sim) {
    std::ostringstream oss;
    oss << "tick=" << sim.currentTick << '\n';
    if (sim.worldEpochTicks != 0) oss << "epoch=" << sim.worldEpochTicks << '\n';
    if (!sim.worldSwitches.empty()) oss << "worldSwitches=" << mapFingerprint(sim.worldSwitches) << '\n';
    if (!sim.worldVariables.empty()) oss << "worldVariables=" << mapFingerprint(sim.worldVariables) << '\n';
    if (!sim.worldStringVariables.empty()) oss << "worldStringVariables=" << mapFingerprint(sim.worldStringVariables) << '\n';
    if (sim.wallClockMillis != 0) oss << "wallClock=" << sim.wallClockMillis << '\n';
    if (sim.scheduleCursorMillis != 0) oss << "scheduleCursor=" << sim.scheduleCursorMillis << '\n';
    if (!sim.scheduleLastFired.empty()) oss << "scheduleLastFired=" << mapFingerprint(sim.scheduleLastFired) << '\n';
    if (!sim.scheduleOneShots.empty()) oss << "scheduleOneShots=" << jsonStr(sim.scheduleOneShots) << '\n';
    if (!sim.tileOriginals.empty()) oss << "tileEdits=" << jsonStr(sim.tileEditsSnapshot()) << '\n';
    if (!sim.worldObjects.empty()) oss << "worldObjects=" << jsonStr(sim.worldObjects) << '\n';
    if (!sim.homes.empty()) oss << "homes=" << jsonStr(sim.homes) << '\n';
    if (!sim.turnStates.empty()) oss << "turnStates=" << jsonStr(sim.turnStates) << '\n';
    if (!sim.physicsBodies.empty()) oss << "physicsBodies=" << jsonStr(sim.physicsBodies) << '\n';
    if (!sim.mapSwarms.empty()) oss << "swarms=" << jsonStr(sim.mapSwarms) << '\n';
    if (!sim.pendingEventWaits.empty()) oss << "waits=" << sim.pendingEventWaits.size() << '\n';
    if (!sim.pendingTextInputs.empty()) oss << "textInputs=" << sim.pendingTextInputs.size() << '\n';
    oss << "entitySeq=" << sim.entitySeqSnapshot() << '\n';
    oss << "rng=" << sim.rng->stateFingerprint() << '\n';
    oss << "players=" << jsonStr(sim.players) << '\n';
    oss << "npcs=" << jsonStr(sim.mapNpcs) << '\n';
    oss << "ground=" << jsonStr(sim.mapGroundItems) << '\n';
    oss << "projectiles=" << jsonStr(sim.mapProjectiles) << '\n';
    oss << "resources=" << tileCoordNestedMapJson(sim.mapResources) << '\n';
    oss << "doors=" << tileCoordNestedMapJson(sim.unlockedDoors) << '\n';
    oss << "parties=" << jsonStr(sim.parties) << '\n';
    if (!sim.scriptState.empty()) oss << "scriptState=" << jsonStr(sim.scriptState) << '\n';
    if (!sim.actionStates.empty()) oss << "actionStates=" << sim.actionStates.size() << '\n';
    if (!sim.instances.empty()) oss << "instances=" << sim.instances.size() << '\n';
    if (!sim.activeRuns.empty()) oss << "activeRuns=" << jsonStr(sim.activeRuns) << '\n';
    if (!sim.customRunSeeds.empty()) oss << "customRunSeeds=" << jsonStr(sim.customRunSeeds) << '\n';
    if (!sim.returnPortals.empty()) oss << "returnPortals=" << sim.returnPortals.size() << '\n';
    if (!sim.pendingBoonOffers.empty()) oss << "pendingBoonOffers=" << jsonStr(sim.pendingBoonOffers) << '\n';
    oss << "guilds=" << jsonStr(sim.guilds) << '\n';
    oss << "trades=" << jsonStr(sim.tradeSessions) << '\n';
    return oss.str();
}

std::string StateHasher::hash(const sim::WorldSimulation& sim) {
    return fnv1a64(canonicalState(sim));
}

std::string StateHasher::contentFingerprint(const sim::WorldSimulation& sim) {
    auto maps = sim.contentMaps();
    if (!sim.tileOriginals.empty()) {
        for (auto& [mid, m] : maps) {
            if (auto orig = sim.authoredMap(mid)) m = std::move(*orig);
        }
    }
    std::ostringstream oss;
    oss << jsonStr(maps) << '\n'
        << jsonStr(sim.classes) << '\n'
        << jsonStr(sim.items) << '\n'
        << jsonStr(sim.npcs) << '\n'
        << jsonStr(sim.spells) << '\n'
        << jsonStr(sim.shops) << '\n'
        << jsonStr(sim.resources) << '\n'
        << jsonStr(sim.recipes) << '\n'
        << jsonStr(sim.quests) << '\n'
        << jsonStr(sim.events) << '\n'
        << jsonStr(sim.animations);
    if (!sim.modules.disabled.empty()) {
        oss << "\nmodules-disabled=" << sortedKeysCsv(sim.modules.disabledKeys());
    }
    if (!sim.commonEvents.empty()) oss << "\ncommonEvents=" << jsonStr(sim.commonEvents);
    if (!sim.actionSkills.empty()) oss << "\nactionSkills=" << jsonStr(sim.actionSkills);
    if (!sim.weaponSets.empty()) oss << "\nweaponSets=" << jsonStr(sim.weaponSets);
    if (!sim.tilesets.empty()) oss << "\ntilesets=" << jsonStr(sim.tilesets);
    return fnv1a64(oss.str());
}

InputRecorder::InputRecorder(sim::WorldSimulation& s, int64_t seed, int checkpointEveryTicks)
    : sim(s),
      seed_(seed),
      checkpointEveryTicks_(checkpointEveryTicks),
      contentFingerprint_(StateHasher::contentFingerprint(s)),
      startEpochTicks_(s.worldEpochTicks),
      startSwitches_(s.worldSwitches),
      startVariables_(s.worldVariables),
      startStringVariables_(s.worldStringVariables),
      startScheduleCursor_(s.scheduleCursorMillis),
      startScheduleLastFired_(s.scheduleLastFired),
      startScheduleOneShots_(s.scheduleOneShots) {
    for (const auto& [_, objMap] : s.worldObjects) {
        for (const auto& [__, obj] : objMap) startWorldObjects_.push_back(obj);
    }
}

void InputRecorder::markGap(std::string_view reason) {
    std::string r(reason);
    if (gapSet_.insert(r).second) gaps_.push_back(std::move(r));
}

std::vector<sim::WorldSimulationEvent> InputRecorder::apply(const SimInput& input) {
    auto events = applySimInput(sim, input);
    inputs_.push_back(input);
    if (std::holds_alternative<input::Tick>(input.data) && checkpointEveryTicks_ > 0 &&
        (sim.currentTick % checkpointEveryTicks_) == 0) {
        checkpoints_.push_back(ReplayCheckpoint{sim.currentTick, StateHasher::hash(sim)});
    }
    return events;
}

ReplayLog InputRecorder::finish() const {
    ReplayLog log;
    log.seed = seed_;
    log.contentFingerprint = contentFingerprint_;
    log.inputs = inputs_;
    log.checkpoints = checkpoints_;
    log.finalTick = sim.currentTick;
    log.finalHash = StateHasher::hash(sim);
    log.gaps = gaps_;
    log.startingEpochTicks = startEpochTicks_;
    log.startingWorldSwitches = startSwitches_;
    log.startingWorldVariables = startVariables_;
    log.startingWorldStringVariables = startStringVariables_;
    log.startingScheduleCursorMillis = startScheduleCursor_;
    log.startingScheduleLastFired = startScheduleLastFired_;
    log.startingScheduleOneShots = startScheduleOneShots_;
    log.startingWorldObjects = startWorldObjects_;
    return log;
}

ReplayResult ReplayPlayer::replay(sim::WorldSimulation& sim, const ReplayLog& log) {
    if (log.formatVersion != ReplayLog::kFormatVersion) {
        throw std::invalid_argument("Unsupported replay format " + std::to_string(log.formatVersion));
    }
    sim.worldEpochTicks = log.startingEpochTicks;
    for (const auto& [k, v] : log.startingWorldSwitches) sim.worldSwitches[k] = v;
    for (const auto& [k, v] : log.startingWorldVariables) sim.worldVariables[k] = v;
    for (const auto& [k, v] : log.startingWorldStringVariables) sim.worldStringVariables[k] = v;
    sim.scheduleCursorMillis = log.startingScheduleCursorMillis;
    for (const auto& [k, v] : log.startingScheduleLastFired) sim.scheduleLastFired[k] = v;
    for (const auto& [k, v] : log.startingScheduleOneShots) sim.scheduleOneShots[k] = v;
    sim.loadWorldObjects(log.startingWorldObjects);

    const bool contentMatches = log.contentFingerprint.empty() ||
                                log.contentFingerprint == StateHasher::contentFingerprint(sim);
    std::map<int64_t, std::string> expected;
    for (const auto& cp : log.checkpoints) expected[cp.tick] = cp.hash;

    std::vector<ReplayDivergence> divergences;
    for (const auto& input : log.inputs) {
        (void)applySimInput(sim, input);
        if (std::holds_alternative<input::Tick>(input.data)) {
            auto eit = expected.find(sim.currentTick);
            if (eit != expected.end()) {
                const std::string actual = StateHasher::hash(sim);
                if (actual != eit->second) {
                    divergences.push_back(ReplayDivergence{sim.currentTick, eit->second, actual});
                    break;
                }
            }
        }
    }
    const std::string finalHash = StateHasher::hash(sim);
    if (divergences.empty() && (sim.currentTick != log.finalTick || finalHash != log.finalHash)) {
        divergences.push_back(ReplayDivergence{sim.currentTick, log.finalHash, finalHash});
    }
    return ReplayResult{sim.currentTick, finalHash, contentMatches, std::move(divergences)};
}

} // namespace morgana::domain::replay
