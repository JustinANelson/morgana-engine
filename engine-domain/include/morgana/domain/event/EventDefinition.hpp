#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/EventConditions.hpp"

#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::event {

struct EventPage {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventPage"; }

    int pageIndex = 0;
    EventPageCondition condition;
    EventTriggerType trigger = EventTriggerType::ACTION_INTERACT;
    int spriteId = 0;
    std::vector<EventCommand> commands;
    std::string regionId;
    int timerIntervalTicks = 0;
    int triggerItemId = 0;
    int triggerNpcId = 0;
    int triggerQuestId = 0;
    std::string triggerFlagId;
    std::string triggerClockPhase;

    bool operator==(const EventPage&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("pageIndex", &EventPage::pageIndex),
            schema::field("condition", &EventPage::condition),
            schema::field("trigger", &EventPage::trigger),
            schema::field("spriteId", &EventPage::spriteId),
            schema::field("commands", &EventPage::commands),
            schema::field("regionId", &EventPage::regionId),
            schema::field("timerIntervalTicks", &EventPage::timerIntervalTicks),
            schema::field("triggerItemId", &EventPage::triggerItemId),
            schema::field("triggerNpcId", &EventPage::triggerNpcId),
            schema::field("triggerQuestId", &EventPage::triggerQuestId),
            schema::field("triggerFlagId", &EventPage::triggerFlagId),
            schema::field("triggerClockPhase", &EventPage::triggerClockPhase)
        );
    }
};

struct EventDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventDefinition"; }

    int id = 0;
    std::string name;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::vector<EventPage> pages = {EventPage{}};
    EventScope scope = EventScope::PLAYER;
    int schemaVersion = content::ContentSchema::kCurrentVersion;

    bool operator==(const EventDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &EventDefinition::id),
            schema::field("name", &EventDefinition::name),
            schema::field("mapId", &EventDefinition::mapId),
            schema::field("tileX", &EventDefinition::tileX),
            schema::field("tileY", &EventDefinition::tileY),
            schema::field("pages", &EventDefinition::pages),
            schema::field("scope", &EventDefinition::scope),
            schema::field("schemaVersion", &EventDefinition::schemaVersion)
        );
    }
};

struct CommonEventDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.CommonEventDefinition"; }

    int id = 0;
    std::string name;
    std::string description;
    std::vector<EventCommand> commands;
    CommonEventTrigger trigger = CommonEventTrigger::MANUAL;
    std::string triggerFilter;
    int intervalTicks = 200;
    int schemaVersion = content::ContentSchema::kCurrentVersion;

    bool operator==(const CommonEventDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &CommonEventDefinition::id),
            schema::field("name", &CommonEventDefinition::name),
            schema::field("description", &CommonEventDefinition::description),
            schema::field("commands", &CommonEventDefinition::commands),
            schema::field("trigger", &CommonEventDefinition::trigger),
            schema::field("triggerFilter", &CommonEventDefinition::triggerFilter),
            schema::field("intervalTicks", &CommonEventDefinition::intervalTicks),
            schema::field("schemaVersion", &CommonEventDefinition::schemaVersion)
        );
    }
};

} // namespace morgana::domain::event
