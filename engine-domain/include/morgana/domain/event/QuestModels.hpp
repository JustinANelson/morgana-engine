#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::event {

enum class QuestObjectiveType {
    KILL_NPC,
    COLLECT_ITEM,
    TALK_TO_NPC,
    HARVEST_RESOURCE,
    CRAFT_RECIPE,
    VISIT_MAP,
};

struct QuestGuide {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.QuestGuide"; }

    int questId = 0;
    int objectiveIndex = 0;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string targetMapName;
    std::string viaMapName;
    std::string kind = "OBJECTIVE";
    std::string label;

    bool operator==(const QuestGuide&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("questId", &QuestGuide::questId),
            schema::field("objectiveIndex", &QuestGuide::objectiveIndex),
            schema::field("mapId", &QuestGuide::mapId),
            schema::field("tileX", &QuestGuide::tileX),
            schema::field("tileY", &QuestGuide::tileY),
            schema::field("targetMapName", &QuestGuide::targetMapName),
            schema::field("viaMapName", &QuestGuide::viaMapName),
            schema::field("kind", &QuestGuide::kind),
            schema::field("label", &QuestGuide::label)
        );
    }
};

struct QuestObjective {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.QuestObjective"; }

    QuestObjectiveType type = QuestObjectiveType::KILL_NPC;
    int targetId = 0;
    int requiredCount = 1;
    std::string description;

    bool operator==(const QuestObjective&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("type", &QuestObjective::type),
            schema::field("targetId", &QuestObjective::targetId),
            schema::field("requiredCount", &QuestObjective::requiredCount),
            schema::field("description", &QuestObjective::description)
        );
    }
};

struct QuestReward {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.QuestReward"; }

    int64_t xp = 50;
    int currencyAmount = 25;
    std::vector<content::RecipeIngredient> items;
    int teachSpellId = 0;
    int teachUltimateSkillId = 0;

    bool operator==(const QuestReward&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("xp", &QuestReward::xp),
            schema::field("currencyAmount", &QuestReward::currencyAmount),
            schema::field("items", &QuestReward::items),
            schema::field("teachSpellId", &QuestReward::teachSpellId),
            schema::field("teachUltimateSkillId", &QuestReward::teachUltimateSkillId)
        );
    }
};

struct QuestDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.QuestDefinition"; }

    int id = 0;
    std::string name;
    std::string summary;
    int levelReq = 1;
    std::set<int> prerequisiteQuestIds;
    std::string startText;
    std::string inProgressText;
    std::string completionText;
    std::vector<QuestObjective> objectives;
    QuestReward reward;
    bool repeatable = false;
    int64_t cooldownTicks = 0;
    int schemaVersion = content::ContentSchema::kCurrentVersion;

    bool operator==(const QuestDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &QuestDefinition::id),
            schema::field("name", &QuestDefinition::name),
            schema::field("summary", &QuestDefinition::summary),
            schema::field("levelReq", &QuestDefinition::levelReq),
            schema::field("prerequisiteQuestIds", &QuestDefinition::prerequisiteQuestIds),
            schema::field("startText", &QuestDefinition::startText),
            schema::field("inProgressText", &QuestDefinition::inProgressText),
            schema::field("completionText", &QuestDefinition::completionText),
            schema::field("objectives", &QuestDefinition::objectives),
            schema::field("reward", &QuestDefinition::reward),
            schema::field("repeatable", &QuestDefinition::repeatable),
            schema::field("cooldownTicks", &QuestDefinition::cooldownTicks),
            schema::field("schemaVersion", &QuestDefinition::schemaVersion)
        );
    }
};

enum class QuestStatus {
    IN_PROGRESS,
    COMPLETED,
};

struct PlayerQuestState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.PlayerQuestState"; }

    int questId = 0;
    QuestStatus status = QuestStatus::IN_PROGRESS;
    std::vector<int> objectiveCounts;
    int64_t completedAtTick = 0;

    bool operator==(const PlayerQuestState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("questId", &PlayerQuestState::questId),
            schema::field("status", &PlayerQuestState::status),
            schema::field("objectiveCounts", &PlayerQuestState::objectiveCounts),
            schema::field("completedAtTick", &PlayerQuestState::completedAtTick)
        );
    }
};

enum class VariableScope {
    PLAYER,
    WORLD,
};

enum class ArenaQueueAction {
    JOIN,
    LEAVE,
    RATING,
    STANDINGS,
};

inline constexpr const char* arenaQueueCommand(ArenaQueueAction action) noexcept {
    switch (action) {
        case ArenaQueueAction::JOIN: return "join";
        case ArenaQueueAction::LEAVE: return "leave";
        case ArenaQueueAction::RATING: return "rating";
        case ArenaQueueAction::STANDINGS: return "top";
    }
    return "join";
}

} // namespace morgana::domain::event

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::event::QuestObjectiveType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.QuestObjectiveType"; }
    struct Entry { const char* name; morgana::domain::event::QuestObjectiveType value; };
    static constexpr std::array<Entry, 6> entries() noexcept {
        using T = morgana::domain::event::QuestObjectiveType;
        return {{
            {"KILL_NPC", T::KILL_NPC}, {"COLLECT_ITEM", T::COLLECT_ITEM},
            {"TALK_TO_NPC", T::TALK_TO_NPC}, {"HARVEST_RESOURCE", T::HARVEST_RESOURCE},
            {"CRAFT_RECIPE", T::CRAFT_RECIPE}, {"VISIT_MAP", T::VISIT_MAP},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::event::QuestStatus> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.QuestStatus"; }
    struct Entry { const char* name; morgana::domain::event::QuestStatus value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using S = morgana::domain::event::QuestStatus;
        return {{{"IN_PROGRESS", S::IN_PROGRESS}, {"COMPLETED", S::COMPLETED}}};
    }
};

template <>
struct EnumTraits<morgana::domain::event::VariableScope> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.VariableScope"; }
    struct Entry { const char* name; morgana::domain::event::VariableScope value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using S = morgana::domain::event::VariableScope;
        return {{{"PLAYER", S::PLAYER}, {"WORLD", S::WORLD}}};
    }
};

template <>
struct EnumTraits<morgana::domain::event::ArenaQueueAction> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.ArenaQueueAction"; }
    struct Entry { const char* name; morgana::domain::event::ArenaQueueAction value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using A = morgana::domain::event::ArenaQueueAction;
        return {{{"JOIN", A::JOIN}, {"LEAVE", A::LEAVE}, {"RATING", A::RATING}, {"STANDINGS", A::STANDINGS}}};
    }
};

} // namespace morgana::domain::schema
