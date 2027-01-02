#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/script/ScriptVillagers.hpp"
#include "morgana/domain/sim/KinematicBody.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::sim {

class WorldSimulation;

struct SimExtensionHooks {
    // 8C3: Lifeskill mastery
    std::function<int(const WorldSimulation&, const entity::CharacterState&, const content::ResourceDefinition&)> lifeskillHarvestPower;
    std::function<int(WorldSimulation&, std::string_view, const content::ResourceDefinition&, std::vector<WorldSimulationEvent>&)> onLifeskillResourceHarvested;
    std::function<std::optional<std::string>(const WorldSimulation&, const entity::CharacterState&, const content::RecipeDefinition&)> checkLifeskillRecipeRequirement;
    std::function<int(WorldSimulation&, std::string_view, const content::RecipeDefinition&, std::vector<WorldSimulationEvent>&)> onLifeskillRecipeCrafted;

    // 8C3: Swarm & physics
    std::function<void(WorldSimulation&, const script::effect::SpawnSwarm&, std::vector<WorldSimulationEvent>&)> spawnSwarm;
    std::function<int(WorldSimulation&, int, std::optional<std::string_view>, std::vector<WorldSimulationEvent>&)> clearSwarm;
    std::function<int(const WorldSimulation&, int, std::optional<std::string_view>)> swarmCount;
    std::function<bool(WorldSimulation&, std::string_view, float, float)> applyKinematicImpulse;
    std::function<std::optional<KinematicBody>(const WorldSimulation&, std::string_view)> kinematicBodyOf;

    // 9A: Grapple
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, int)> grapple;

    // 9B/9C: World state objects & farming
    std::function<bool(WorldSimulation&, const entity::CharacterState&, const entity::WorldObject&, std::vector<WorldSimulationEvent>&)> interactWorldObject;
    std::function<WorldObjectResult(WorldSimulation&, std::string_view, int, int, int, std::optional<std::string_view>, std::optional<std::string_view>, const std::map<std::string, std::string>&, std::vector<WorldSimulationEvent>&)> placeWorldObject;
    std::function<bool(WorldSimulation&, std::string_view, std::string_view, std::vector<WorldSimulationEvent>&)> removeWorldObject;
    std::function<bool(WorldSimulation&, std::string_view, int, std::vector<WorldSimulationEvent>&)> damageWorldObject;
    std::function<bool(WorldSimulation&, std::string_view, int, std::vector<WorldSimulationEvent>&)> healWorldObject;
    std::function<bool(WorldSimulation&, std::string_view, const std::map<std::string, std::string>&, std::vector<WorldSimulationEvent>&)> setWorldObjectData;
    std::function<bool(WorldSimulation&, int, int, int, int64_t, std::vector<WorldSimulationEvent>&)> waterSoil;

    // 9B/9C: Scheduler
    std::function<bool(WorldSimulation&, std::string_view, int64_t, std::string_view, const std::vector<int>&, const std::map<std::string, std::string>&, std::string_view, std::string_view)> scheduleOnce;

    // 9B: Relationships, WorldFlags, Territory, NpcSchedules
    std::function<bool(WorldSimulation&, std::string_view, int, int, std::vector<WorldSimulationEvent>&)> giveGift;
    std::function<bool(WorldSimulation&, std::string_view, int, int, std::vector<WorldSimulationEvent>&)> addFriendship;
    std::function<std::optional<script::ScriptFriendship>(const WorldSimulation&, std::string_view, int)> friendshipView;
    std::function<script::ScriptGiftPreview(const WorldSimulation&, std::string_view, int, int)> giftPreview;
    std::function<bool(WorldSimulation&, std::string_view, bool, std::vector<WorldSimulationEvent>&)> setWorldFlag;
    std::function<std::optional<bool>(const WorldSimulation&, std::string_view)> worldFlagState;
    std::function<std::optional<script::ScriptNpcSchedule>(const WorldSimulation&, int)> npcScheduleView;
    std::function<bool(const WorldSimulation&, std::string_view, std::string_view)> claimAllows;

    // 9B: Housing
    std::function<std::optional<entity::OwnedHome>(WorldSimulation&, std::string_view, int)> ensureHome;
    std::function<std::pair<bool, std::optional<std::string>>(WorldSimulation&, const entity::CharacterState&, std::string_view, std::vector<WorldSimulationEvent>&)> enterHome;
    std::function<bool(WorldSimulation&, const entity::CharacterState&, std::vector<WorldSimulationEvent>&)> leaveHome;
    std::function<bool(WorldSimulation&, std::string_view, entity::HomeAccessPolicy, std::vector<WorldSimulationEvent>&)> setHomeAccess;
    std::function<bool(WorldSimulation&, std::string_view, std::string_view)> inviteToHome;
    std::function<bool(WorldSimulation&, std::string_view, std::string_view, std::vector<WorldSimulationEvent>&)> uninviteFromHome;
    std::function<std::pair<bool, std::optional<std::string>>(WorldSimulation&, std::string_view, int, std::vector<WorldSimulationEvent>&)> upgradeHome;
    std::function<std::optional<std::string>(const WorldSimulation&, int)> homeOwnerOfMap;

    // 9B: Guild bank & trading
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, int, int, int)> guildBankDeposit;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, int, int)> guildBankWithdraw;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, std::string_view)> setGuildBankAccess;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view)> upgradeGuildBank;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, std::string_view)> initiateTrade;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, int, int)> addTradeOfferItem;
    std::function<std::vector<WorldSimulationEvent>(WorldSimulation&, std::string_view, bool)> lockAndConfirmTrade;

    // 9C: Turn engine
    std::function<void(WorldSimulation&, int, const std::vector<std::string>&, std::string_view, std::vector<WorldSimulationEvent>&)> startTurns;
    std::function<void(WorldSimulation&, int, std::vector<WorldSimulationEvent>&)> advanceTurn;
    std::function<void(WorldSimulation&, int, std::vector<WorldSimulationEvent>&)> endTurns;
};

inline SimExtensionHooks& simExtensionHooks() noexcept {
    static SimExtensionHooks hooks;
    return hooks;
}

} // namespace morgana::domain::sim
