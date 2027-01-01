#include "morgana/domain/validation/ValidationInternal.hpp"

#include <cmath>
#include <type_traits>
#include <variant>

namespace morgana::domain::validation::detail {

namespace {

void validateEventCondition(Collector& c, ContentCollection col, int id, const std::string& ptr, const event::EventCondition& cond) {
    using T = event::EventConditionType;
    switch (cond.type) {
        case T::SWITCH:
        case T::VARIABLE:
            if (isBlank(cond.key)) c.error(col, id, ptr + "/key", "missing_required", "An if step checking a switch or number needs its name");
            break;
        case T::HAS_ITEM:
            c.itemRef(col, id, ptr + "/targetId", cond.targetId, false);
            break;
        case T::QUEST:
            c.ref(col, id, ptr + "/targetId", ContentCollection::QUESTS, cond.targetId, c.cat.quests.contains(cond.targetId), false);
            break;
        case T::CLASS:
            c.ref(col, id, ptr + "/targetId", ContentCollection::CLASSES, cond.targetId, c.cat.classes.contains(cond.targetId), false);
            break;
        case T::KNOWS_SPELL:
            c.ref(col, id, ptr + "/targetId", ContentCollection::SPELLS, cond.targetId, c.cat.spells.contains(cond.targetId), false);
            break;
        case T::CHANCE:
            if (cond.value < 0 || cond.value > 100) c.error(col, id, ptr + "/value", "out_of_range", "A chance must be between 0 and 100");
            break;
        case T::LEVEL:
        case T::GUILD_HOLDS_AREA:
            break;
    }
}

bool isValidScreenEffectKind(std::string_view k) noexcept {
    return k == "flash" || k == "fade_out" || k == "fade_in" || k == "tint" ||
           k == "shake" || k == "letterbox" || k == "clear";
}

bool isValidCameraMode(std::string_view m) noexcept {
    return m == "follow" || m == "point" || m == "npc" || m == "rail" ||
           m == "free" || m == "zoom" || m == "reset";
}

void validateCommands(Collector& c,
                      ContentCollection col,
                      int id,
                      const std::string& pointer,
                      const std::vector<event::EventCommand>& list,
                      int depth) {
    if (depth > kMaxEventNesting) {
        if (!list.empty()) {
            c.error(col, id, pointer, "too_deep",
                    "Steps are nested more than " + std::to_string(kMaxEventNesting) + " levels deep");
        }
        return;
    }
    for (size_t i = 0; i < list.size(); ++i) {
        const std::string p = pointer + "/" + std::to_string(i);
        std::visit([&](const auto& cmd) {
            using Cmd = std::decay_t<decltype(cmd)>;
            if constexpr (std::is_same_v<Cmd, event::cmd::Conditional>) {
                validateEventCondition(c, col, id, p + "/condition", cmd.condition);
                for (size_t ci = 0; ci < cmd.extraConditions.size(); ++ci) {
                    validateEventCondition(c, col, id, p + "/extraConditions/" + std::to_string(ci), cmd.extraConditions[ci]);
                }
                validateCommands(c, col, id, p + "/then", cmd.then, depth + 1);
                validateCommands(c, col, id, p + "/otherwise", cmd.otherwise, depth + 1);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::SetVariable>) {
                if (isBlank(cmd.variableId)) c.error(col, id, p + "/variableId", "missing_required", "set_variable needs the number's name");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ShowMessage>) {
                if (isBlank(cmd.text)) c.error(col, id, p + "/text", "missing_required", "message needs some text");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::UpgradeGear>) {
                if (cmd.amount < 1) c.error(col, id, p + "/amount", "out_of_range", "upgrade_gear needs an amount of at least 1");
                if (cmd.successPercent < 1 || cmd.successPercent > 100) c.error(col, id, p + "/successPercent", "out_of_range", "successPercent must be 1 to 100");
                const bool optional = (cmd.materialItemId == 0) &&
                    (cmd.kind == event::GearUpgradeKind::SOCKET_GEM ||
                     cmd.kind == event::GearUpgradeKind::ENHANCE ||
                     cmd.kind == event::GearUpgradeKind::UPGRADE_LEVEL);
                c.itemRef(col, id, p + "/materialItemId", cmd.materialItemId, optional);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::Rebirth>) {
                if (cmd.classId != 0) c.ref(col, id, p + "/classId", ContentCollection::CLASSES, cmd.classId, c.cat.classes.contains(cmd.classId), false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::RepairGear>) {
                c.itemRef(col, id, p + "/currencyItemId", cmd.currencyItemId, false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::GuildDonate>) {
                if (cmd.amount < 0) c.error(col, id, p + "/amount", "out_of_range", "guild_donate amount must be 0 (all) or more");
                c.itemRef(col, id, p + "/itemId", cmd.itemId, cmd.itemId == 0);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::RespecAttributes>) {
                if (cmd.pricePerPoint < 0) c.error(col, id, p + "/pricePerPoint", "out_of_range", "pricePerPoint must be 0 or more");
                if (cmd.pricePerPoint > 0) c.itemRef(col, id, p + "/currencyItemId", cmd.currencyItemId, false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ChangeClass>) {
                c.ref(col, id, p + "/classId", ContentCollection::CLASSES, cmd.classId, c.cat.classes.contains(cmd.classId), false);
                if (cmd.cost < 0) c.error(col, id, p + "/cost", "out_of_range", "cost must be 0 or more");
                if (cmd.cost > 0) c.itemRef(col, id, p + "/currencyItemId", cmd.currencyItemId, false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ArenaQueue>) {
                if (cmd.size < 0) c.error(col, id, p + "/size", "out_of_range", "size must be 0 or more");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::TeachSpell>) {
                c.ref(col, id, p + "/spellId", ContentCollection::SPELLS, cmd.spellId, c.cat.spells.contains(cmd.spellId), false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::GiveItem> || std::is_same_v<Cmd, event::cmd::TakeItem>) {
                c.itemRef(col, id, p + "/itemId", cmd.itemId, false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::StartQuest> || std::is_same_v<Cmd, event::cmd::CompleteQuest>) {
                c.ref(col, id, p + "/questId", ContentCollection::QUESTS, cmd.questId, c.cat.quests.contains(cmd.questId), false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::OpenShop>) {
                c.ref(col, id, p + "/shopId", ContentCollection::SHOPS, cmd.shopId, c.cat.shops.contains(cmd.shopId), false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::PlayAnimation>) {
                c.ref(col, id, p + "/animationId", ContentCollection::ANIMATIONS, cmd.animationId, c.cat.animations.contains(cmd.animationId), false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::RunCommonEvent>) {
                c.ref(col, id, p + "/commonEventId", ContentCollection::COMMON_EVENTS, cmd.commonEventId, c.cat.commonEvents.contains(cmd.commonEventId), false);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::Wait>) {
                if (cmd.ticks < 1 || cmd.ticks > 12000) c.error(col, id, p + "/ticks", "out_of_range", "Wait ticks must be between 1 and 12000");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::PlaySound>) {
                if (isBlank(cmd.soundId)) c.error(col, id, p + "/soundId", "missing_required", "play_sound needs a sound id");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::PlayMusic>) {
                if (cmd.fadeMs < 0 || cmd.fadeMs > 10'000) c.error(col, id, p + "/fadeMs", "out_of_range", "Music fadeMs must be between 0 and 10000");
                if (!isBlank(cmd.trackId) && !matchesTrackId(cmd.trackId)) c.error(col, id, p + "/trackId", "invalid_format", "Music trackId must be lower-case letters, digits, or '_'");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::PlayAmbient>) {
                if (cmd.fadeMs < 0 || cmd.fadeMs > 10'000) c.error(col, id, p + "/fadeMs", "out_of_range", "Ambient fadeMs must be between 0 and 10000");
                if (!isBlank(cmd.trackId) && !matchesTrackId(cmd.trackId)) c.error(col, id, p + "/trackId", "invalid_format", "Ambient trackId must be lower-case letters, digits, or '_'");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ShowPicture>) {
                if (isBlank(cmd.pictureId)) c.error(col, id, p + "/pictureId", "missing_required", "show_picture needs a picture id");
                if (cmd.durationTicks < 0 || cmd.durationTicks > 12000) c.error(col, id, p + "/durationTicks", "out_of_range", "Picture duration ticks must be between 0 and 12000");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::MoveNpc>) {
                c.ref(col, id, p + "/npcId", ContentCollection::NPCS, cmd.npcId, c.cat.npcs.contains(cmd.npcId), false);
                if (cmd.steps < 1 || cmd.steps > 20) c.error(col, id, p + "/steps", "out_of_range", "NPC move steps must be between 1 and 20");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::TextInput>) {
                if (isBlank(cmd.prompt)) c.error(col, id, p + "/prompt", "missing_required", "text_input needs a prompt");
                if (isBlank(cmd.variableId)) c.error(col, id, p + "/variableId", "missing_required", "text_input needs a variable name");
                if (cmd.maxLength < 1 || cmd.maxLength > 200) c.error(col, id, p + "/maxLength", "out_of_range", "Text input max length must be between 1 and 200");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::WarpPlayer>) {
                auto mit = c.cat.maps.find(cmd.mapId);
                if (mit == c.cat.maps.end()) c.mapLink(col, id, p + "/mapId", cmd.mapId, "Warp command");
                else if (!mit->second.isInBounds(cmd.tileX, cmd.tileY)) {
                    c.error(col, id, p, "out_of_bounds", "Warp target (" + std::to_string(cmd.tileX) + "," + std::to_string(cmd.tileY) + ") is outside map " + std::to_string(mit->second.id));
                }
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ShowDialogue>) {
                for (size_t ci = 0; ci < cmd.choices.size(); ++ci) {
                    validateCommands(c, col, id, p + "/choices/" + std::to_string(ci) + "/commands", cmd.choices[ci].commands, depth + 1);
                }
            } else if constexpr (std::is_same_v<Cmd, event::cmd::Label>) {
                if (isBlank(cmd.name)) c.error(col, id, p + "/name", "missing_required", "label needs a name");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::JumpToLabel>) {
                if (isBlank(cmd.name)) c.error(col, id, p + "/name", "missing_required", "jump_to_label needs a label name");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::Loop>) {
                validateCommands(c, col, id, p + "/commands", cmd.commands, depth + 1);
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ScreenEffect>) {
                if (!isValidScreenEffectKind(cmd.kind)) c.error(col, id, p + "/kind", "invalid_value", "screen_effect kind '" + cmd.kind + "' is invalid");
                if (!matchesHexColor6(cmd.colorHex)) c.error(col, id, p + "/colorHex", "invalid_format", "colorHex must be #RRGGBB (got '" + cmd.colorHex + "')");
                if (!std::isfinite(cmd.alpha) || cmd.alpha < 0.0f || cmd.alpha > 1.0f) c.error(col, id, p + "/alpha", "out_of_range", "alpha must be between 0 and 1");
                if (cmd.durationTicks < 0 || cmd.durationTicks > 12000) c.error(col, id, p + "/durationTicks", "out_of_range", "durationTicks must be between 0 and 12000");
                if (!std::isfinite(cmd.intensity) || cmd.intensity < 0.0f || cmd.intensity > 1.0f) c.error(col, id, p + "/intensity", "out_of_range", "intensity must be between 0 and 1");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::CameraControl>) {
                if (!isValidCameraMode(cmd.mode)) c.error(col, id, p + "/mode", "invalid_value", "camera_control mode '" + cmd.mode + "' is invalid");
                if (!std::isfinite(cmd.tileX) || !std::isfinite(cmd.tileY)) c.error(col, id, p, "invalid_value", "camera_control coordinates must be finite");
                if (!std::isfinite(cmd.zoom) || cmd.zoom < 0.0f || cmd.zoom > 6.0f) c.error(col, id, p + "/zoom", "out_of_range", "zoom must be between 0 and 6 (0 = unchanged)");
                if (cmd.durationTicks < 0 || cmd.durationTicks > 12000) c.error(col, id, p + "/durationTicks", "out_of_range", "durationTicks must be between 0 and 12000");
                if (cmd.rail.size() > 16) c.error(col, id, p + "/rail", "out_of_range", "camera_control rail may have at most 16 waypoints");
                if (cmd.mode == "rail" && cmd.rail.empty()) c.error(col, id, p + "/rail", "missing_required", "camera_control rail mode needs at least one waypoint");
                for (size_t wi = 0; wi < cmd.rail.size(); ++wi) {
                    const auto& wp = cmd.rail[wi];
                    const std::string wpPtr = p + "/rail/" + std::to_string(wi);
                    if (!std::isfinite(wp.tileX) || !std::isfinite(wp.tileY)) c.error(col, id, wpPtr, "invalid_value", "waypoint coordinates must be finite");
                    if (wp.durationTicks < 1 || wp.durationTicks > 12000) c.error(col, id, wpPtr + "/durationTicks", "out_of_range", "waypoint durationTicks must be 1..12000");
                    if (!std::isfinite(wp.zoom) || wp.zoom < 0.0f || wp.zoom > 6.0f) c.error(col, id, wpPtr + "/zoom", "out_of_range", "waypoint zoom must be 0..6");
                }
            } else if constexpr (std::is_same_v<Cmd, event::cmd::DamagePlayer>) {
                if (cmd.amount < 0) c.error(col, id, p + "/amount", "out_of_range", "damage_player amount must be 0 or more");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::ConsumeVital>) {
                if (cmd.amount < 0) c.error(col, id, p + "/amount", "out_of_range", "consume_vital amount must be 0 or more");
            } else if constexpr (std::is_same_v<Cmd, event::cmd::SetTile>) {
                if (cmd.tilesetId < 0) c.error(col, id, p + "/tilesetId", "out_of_range", "set_tile tilesetId must be 0 or more");
            }
        }, list[i].data);
    }
}

} // namespace

void validateEvent(Collector& c, const event::EventDefinition& e) {
    const auto col = ContentCollection::EVENTS;
    c.common(col, e.id, e.name, e.schemaVersion);
    if (e.mapId != 0) {
        auto mit = c.cat.maps.find(e.mapId);
        if (mit == c.cat.maps.end()) c.error(col, e.id, "/mapId", "missing_reference", "References maps id " + std::to_string(e.mapId) + " which does not exist");
        else if (!mit->second.isInBounds(e.tileX, e.tileY)) {
            c.error(col, e.id, "/tileX", "out_of_bounds", "Event tile (" + std::to_string(e.tileX) + "," + std::to_string(e.tileY) + ") is outside map " + std::to_string(mit->second.id));
        }
    }
    if (e.pages.empty()) c.error(col, e.id, "/pages", "empty_list", "An event needs at least one page");
    for (size_t i = 0; i < e.pages.size(); ++i) {
        const auto& page = e.pages[i];
        const std::string p = "/pages/" + std::to_string(i);
        c.ref(col, e.id, p + "/condition/requiredQuestId", ContentCollection::QUESTS, page.condition.requiredQuestId, c.cat.quests.contains(page.condition.requiredQuestId));
        c.itemRef(col, e.id, p + "/condition/requiredItemId", page.condition.requiredItemId);
        validateCommands(c, col, e.id, p + "/commands", page.commands, 0);
    }
}

void validateCommonEvent(Collector& c, const event::CommonEventDefinition& ce) {
    const auto col = ContentCollection::COMMON_EVENTS;
    c.common(col, ce.id, ce.name, ce.schemaVersion);
    if (ce.trigger == event::CommonEventTrigger::ON_TIMER && (ce.intervalTicks < 1 || ce.intervalTicks > 72000)) {
        c.error(col, ce.id, "/intervalTicks", "out_of_range", "Timer interval must be between 1 and 72000 ticks");
    }
    validateCommands(c, col, ce.id, "/commands", ce.commands, 0);
}

} // namespace morgana::domain::validation::detail
