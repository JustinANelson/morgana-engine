#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/event/QuestModels.hpp"

#include <array>
#include <optional>
#include <string>
#include <tuple>

namespace morgana::domain::event {

enum class EventTriggerType {
    ACTION_INTERACT,
    PLAYER_TOUCH,
    AUTORUN_ON_ENTER,
    REGION_ENTER,
    REGION_LEAVE,
    PARALLEL,
    TIMER,
    ITEM_USED,
    NPC_KILLED,
    QUEST_STATE_CHANGED,
    WORLD_FLAG_CHANGED,
    CLOCK_PHASE,
};

enum class EventScope {
    PLAYER,
    MAP,
    PARTY,
};

enum class VariableOperation {
    SET,
    ADD,
    SUB,
    MUL,
};

enum class CommonEventTrigger {
    MANUAL,
    ON_TIMER,
    ON_LOGIN,
    ON_LEVEL_UP,
    ON_ENTER_TILE,
    ON_KILL_NPC,
    ON_USE_ITEM,
    ON_DEATH,
    ON_QUEST_COMPLETE,
};

struct EventPageCondition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventPageCondition"; }

    std::optional<std::string> requiredSwitchId = std::nullopt;
    bool requiredSwitchValue = true;
    VariableScope switchScope = VariableScope::PLAYER;
    std::optional<std::string> variableId = std::nullopt;
    int minVariableValue = 0;
    VariableScope variableScope = VariableScope::PLAYER;
    int requiredQuestId = 0;
    std::optional<QuestStatus> requiredQuestStatus = std::nullopt;
    int requiredItemId = 0;
    int minPlayerLevel = 1;
    std::optional<std::string> requiredSelfSwitch = std::nullopt;
    bool requiredSelfSwitchValue = true;
    std::optional<std::string> selfVariableId = std::nullopt;
    int minSelfVariableValue = 0;

    bool operator==(const EventPageCondition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("requiredSwitchId", &EventPageCondition::requiredSwitchId),
            schema::field("requiredSwitchValue", &EventPageCondition::requiredSwitchValue),
            schema::field("switchScope", &EventPageCondition::switchScope),
            schema::field("variableId", &EventPageCondition::variableId),
            schema::field("minVariableValue", &EventPageCondition::minVariableValue),
            schema::field("variableScope", &EventPageCondition::variableScope),
            schema::field("requiredQuestId", &EventPageCondition::requiredQuestId),
            schema::field("requiredQuestStatus", &EventPageCondition::requiredQuestStatus),
            schema::field("requiredItemId", &EventPageCondition::requiredItemId),
            schema::field("minPlayerLevel", &EventPageCondition::minPlayerLevel),
            schema::field("requiredSelfSwitch", &EventPageCondition::requiredSelfSwitch),
            schema::field("requiredSelfSwitchValue", &EventPageCondition::requiredSelfSwitchValue),
            schema::field("selfVariableId", &EventPageCondition::selfVariableId),
            schema::field("minSelfVariableValue", &EventPageCondition::minSelfVariableValue)
        );
    }
};

enum class EventConditionType {
    SWITCH,
    VARIABLE,
    HAS_ITEM,
    QUEST,
    LEVEL,
    CLASS,
    KNOWS_SPELL,
    CHANCE,
    GUILD_HOLDS_AREA,
};

enum class Comparison {
    EQUAL,
    NOT_EQUAL,
    AT_LEAST,
    AT_MOST,
    GREATER,
    LESS,
};

inline constexpr bool comparisonHolds(Comparison cmp, int left, int right) noexcept {
    switch (cmp) {
        case Comparison::EQUAL: return left == right;
        case Comparison::NOT_EQUAL: return left != right;
        case Comparison::AT_LEAST: return left >= right;
        case Comparison::AT_MOST: return left <= right;
        case Comparison::GREATER: return left > right;
        case Comparison::LESS: return left < right;
    }
    return false;
}

enum class QuestCheck {
    NOT_STARTED,
    IN_PROGRESS,
    READY_TO_COMPLETE,
    COMPLETED,
};

struct EventCondition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCondition"; }

    EventConditionType type = EventConditionType::SWITCH;
    std::string key;
    int targetId = 0;
    Comparison comparison = Comparison::AT_LEAST;
    int value = 1;
    QuestCheck quest = QuestCheck::COMPLETED;
    VariableScope scope = VariableScope::PLAYER;

    bool operator==(const EventCondition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("type", &EventCondition::type),
            schema::field("key", &EventCondition::key),
            schema::field("targetId", &EventCondition::targetId),
            schema::field("comparison", &EventCondition::comparison),
            schema::field("value", &EventCondition::value),
            schema::field("quest", &EventCondition::quest),
            schema::field("scope", &EventCondition::scope)
        );
    }
};

enum class ConditionMatchMode {
    ALL,
    ANY,
};

enum class GearUpgradeKind {
    ADD_SOCKET,
    SOCKET_GEM,
    UPGRADE_LEVEL,
    UPGRADE_QUALITY,
    ENHANCE,
};

} // namespace morgana::domain::event

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::event::EventTriggerType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.EventTriggerType"; }
    struct Entry { const char* name; morgana::domain::event::EventTriggerType value; };
    static constexpr std::array<Entry, 12> entries() noexcept {
        using T = morgana::domain::event::EventTriggerType;
        return {{
            {"ACTION_INTERACT", T::ACTION_INTERACT}, {"PLAYER_TOUCH", T::PLAYER_TOUCH},
            {"AUTORUN_ON_ENTER", T::AUTORUN_ON_ENTER}, {"REGION_ENTER", T::REGION_ENTER},
            {"REGION_LEAVE", T::REGION_LEAVE}, {"PARALLEL", T::PARALLEL},
            {"TIMER", T::TIMER}, {"ITEM_USED", T::ITEM_USED},
            {"NPC_KILLED", T::NPC_KILLED}, {"QUEST_STATE_CHANGED", T::QUEST_STATE_CHANGED},
            {"WORLD_FLAG_CHANGED", T::WORLD_FLAG_CHANGED}, {"CLOCK_PHASE", T::CLOCK_PHASE},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::event::EventScope> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.EventScope"; }
    struct Entry { const char* name; morgana::domain::event::EventScope value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using S = morgana::domain::event::EventScope;
        return {{{"PLAYER", S::PLAYER}, {"MAP", S::MAP}, {"PARTY", S::PARTY}}};
    }
};

template <>
struct EnumTraits<morgana::domain::event::VariableOperation> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.VariableOperation"; }
    struct Entry { const char* name; morgana::domain::event::VariableOperation value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using O = morgana::domain::event::VariableOperation;
        return {{{"SET", O::SET}, {"ADD", O::ADD}, {"SUB", O::SUB}, {"MUL", O::MUL}}};
    }
};

template <>
struct EnumTraits<morgana::domain::event::CommonEventTrigger> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.CommonEventTrigger"; }
    struct Entry { const char* name; morgana::domain::event::CommonEventTrigger value; };
    static constexpr std::array<Entry, 9> entries() noexcept {
        using T = morgana::domain::event::CommonEventTrigger;
        return {{
            {"MANUAL", T::MANUAL}, {"ON_TIMER", T::ON_TIMER}, {"ON_LOGIN", T::ON_LOGIN},
            {"ON_LEVEL_UP", T::ON_LEVEL_UP}, {"ON_ENTER_TILE", T::ON_ENTER_TILE},
            {"ON_KILL_NPC", T::ON_KILL_NPC}, {"ON_USE_ITEM", T::ON_USE_ITEM},
            {"ON_DEATH", T::ON_DEATH}, {"ON_QUEST_COMPLETE", T::ON_QUEST_COMPLETE},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::event::EventConditionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.EventConditionType"; }
    struct Entry { const char* name; morgana::domain::event::EventConditionType value; };
    static constexpr std::array<Entry, 9> entries() noexcept {
        using T = morgana::domain::event::EventConditionType;
        return {{
            {"SWITCH", T::SWITCH}, {"VARIABLE", T::VARIABLE}, {"HAS_ITEM", T::HAS_ITEM},
            {"QUEST", T::QUEST}, {"LEVEL", T::LEVEL}, {"CLASS", T::CLASS},
            {"KNOWS_SPELL", T::KNOWS_SPELL}, {"CHANCE", T::CHANCE},
            {"GUILD_HOLDS_AREA", T::GUILD_HOLDS_AREA},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::event::Comparison> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.Comparison"; }
    struct Entry { const char* name; morgana::domain::event::Comparison value; };
    static constexpr std::array<Entry, 6> entries() noexcept {
        using C = morgana::domain::event::Comparison;
        return {{
            {"EQUAL", C::EQUAL}, {"NOT_EQUAL", C::NOT_EQUAL}, {"AT_LEAST", C::AT_LEAST},
            {"AT_MOST", C::AT_MOST}, {"GREATER", C::GREATER}, {"LESS", C::LESS},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::event::QuestCheck> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.QuestCheck"; }
    struct Entry { const char* name; morgana::domain::event::QuestCheck value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using Q = morgana::domain::event::QuestCheck;
        return {{
            {"NOT_STARTED", Q::NOT_STARTED}, {"IN_PROGRESS", Q::IN_PROGRESS},
            {"READY_TO_COMPLETE", Q::READY_TO_COMPLETE}, {"COMPLETED", Q::COMPLETED},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::event::ConditionMatchMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.ConditionMatchMode"; }
    struct Entry { const char* name; morgana::domain::event::ConditionMatchMode value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using M = morgana::domain::event::ConditionMatchMode;
        return {{{"ALL", M::ALL}, {"ANY", M::ANY}}};
    }
};

template <>
struct EnumTraits<morgana::domain::event::GearUpgradeKind> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.event.GearUpgradeKind"; }
    struct Entry { const char* name; morgana::domain::event::GearUpgradeKind value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using G = morgana::domain::event::GearUpgradeKind;
        return {{
            {"ADD_SOCKET", G::ADD_SOCKET}, {"SOCKET_GEM", G::SOCKET_GEM},
            {"UPGRADE_LEVEL", G::UPGRADE_LEVEL}, {"UPGRADE_QUALITY", G::UPGRADE_QUALITY},
            {"ENHANCE", G::ENHANCE},
        }};
    }
};

} // namespace morgana::domain::schema
