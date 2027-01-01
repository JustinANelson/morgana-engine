#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/map/MapDefinition.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace morgana::domain::map {

struct EventQuestLinks {
    std::set<int> starts;
    std::set<int> completes;
    std::set<int> shopIds;
    std::set<content::CraftingStationType> craftingStations;
};

struct QuestGuides {
    static constexpr int kMaxGuides = 12;

    using LiveTargetFn = std::function<std::vector<std::pair<int, int>>(int mapId, event::QuestObjectiveType type, int targetId)>;

    static std::map<int, EventQuestLinks> extractEventQuestLinks(const std::map<int, event::EventDefinition>& events);

    static std::map<int, std::string> computeNpcMarkers(
        const entity::CharacterState& character,
        const std::map<int, MapDefinition>& maps,
        const std::map<int, content::NpcDefinition>& npcs,
        const std::map<int, event::EventDefinition>& events,
        const std::map<int, event::QuestDefinition>& quests,
        int64_t currentTick = 0);

    static std::set<int> mapsHolding(const std::map<int, MapDefinition>& maps,
                                     event::QuestObjectiveType type,
                                     int targetId);

    static std::vector<event::QuestGuide> compute(
        const std::map<int, MapDefinition>& maps,
        int mapId,
        int tileX,
        int tileY,
        const std::map<int, event::PlayerQuestState>& quests,
        const std::map<int, event::QuestDefinition>& definitions,
        const std::map<int, event::EventDefinition>& events = {},
        const std::map<int, content::NpcDefinition>& npcs = {},
        const std::map<int, content::ResourceDefinition>& resources = {},
        const std::map<int, content::RecipeDefinition>& recipes = {},
        const std::map<int, content::ShopDefinition>& shops = {},
        const LiveTargetFn& liveTargets = {});
};

} // namespace morgana::domain::map
