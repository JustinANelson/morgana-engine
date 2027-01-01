#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/event/EventConditions.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/item/GearRules.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace morgana::domain::event {

struct EventCommand;

struct CameraWaypoint {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.CameraWaypoint"; }

    float tileX = 0.0f;
    float tileY = 0.0f;
    int durationTicks = 20;
    float zoom = 0.0f;

    bool operator==(const CameraWaypoint&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tileX", &CameraWaypoint::tileX),
            schema::field("tileY", &CameraWaypoint::tileY),
            schema::field("durationTicks", &CameraWaypoint::durationTicks),
            schema::field("zoom", &CameraWaypoint::zoom)
        );
    }
};

struct DialogueChoice {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.DialogueChoice"; }

    std::string label;
    std::vector<EventCommand> commands;

    bool operator==(const DialogueChoice& other) const;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("label", &DialogueChoice::label),
            schema::field("commands", &DialogueChoice::commands)
        );
    }
};

namespace cmd {

struct ShowDialogue {
    static constexpr const char* kType = "dialogue";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ShowDialogue"; }
    std::string speakerName;
    std::string text;
    int portraitId = 0;
    std::vector<DialogueChoice> choices;
    bool operator==(const ShowDialogue& o) const;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("speakerName", &ShowDialogue::speakerName),
            schema::field("text", &ShowDialogue::text),
            schema::field("portraitId", &ShowDialogue::portraitId),
            schema::field("choices", &ShowDialogue::choices)
        );
    }
};

struct GiveItem {
    static constexpr const char* kType = "give_item";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.GiveItem"; }
    int itemId = 0;
    int amount = 1;
    bool operator==(const GiveItem&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("itemId", &GiveItem::itemId), schema::field("amount", &GiveItem::amount));
    }
};

struct TakeItem {
    static constexpr const char* kType = "take_item";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.TakeItem"; }
    int itemId = 0;
    int amount = 1;
    bool operator==(const TakeItem&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("itemId", &TakeItem::itemId), schema::field("amount", &TakeItem::amount));
    }
};

struct GiveXp {
    static constexpr const char* kType = "give_xp";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.GiveXp"; }
    int64_t amount = 0;
    bool operator==(const GiveXp&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("amount", &GiveXp::amount));
    }
};

struct SetSwitch {
    static constexpr const char* kType = "set_switch";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.SetSwitch"; }
    std::string switchId;
    bool value = false;
    VariableScope scope = VariableScope::PLAYER;
    bool operator==(const SetSwitch&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("switchId", &SetSwitch::switchId),
            schema::field("value", &SetSwitch::value),
            schema::field("scope", &SetSwitch::scope)
        );
    }
};

struct AddVariable {
    static constexpr const char* kType = "add_variable";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.AddVariable"; }
    std::string variableId;
    int delta = 0;
    VariableScope scope = VariableScope::PLAYER;
    bool operator==(const AddVariable&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("variableId", &AddVariable::variableId),
            schema::field("delta", &AddVariable::delta),
            schema::field("scope", &AddVariable::scope)
        );
    }
};

struct StartQuest {
    static constexpr const char* kType = "start_quest";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.StartQuest"; }
    int questId = 0;
    bool operator==(const StartQuest&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("questId", &StartQuest::questId)); }
};

struct CompleteQuest {
    static constexpr const char* kType = "complete_quest";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.CompleteQuest"; }
    int questId = 0;
    bool operator==(const CompleteQuest&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("questId", &CompleteQuest::questId)); }
};

struct WarpPlayer {
    static constexpr const char* kType = "warp_player";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.WarpPlayer"; }
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    bool operator==(const WarpPlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &WarpPlayer::mapId),
            schema::field("tileX", &WarpPlayer::tileX),
            schema::field("tileY", &WarpPlayer::tileY)
        );
    }
};

struct HealPlayerFull {
    static constexpr const char* kType = "heal_player";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.HealPlayerFull"; }
    bool operator==(const HealPlayerFull&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct OpenShop {
    static constexpr const char* kType = "open_shop";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.OpenShop"; }
    int shopId = 0;
    bool operator==(const OpenShop&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("shopId", &OpenShop::shopId)); }
};

struct OpenBank {
    static constexpr const char* kType = "open_bank";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.OpenBank"; }
    bool operator==(const OpenBank&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct OpenCrafting {
    static constexpr const char* kType = "open_crafting";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.OpenCrafting"; }
    content::CraftingStationType stationType = content::CraftingStationType::ANVIL;
    bool operator==(const OpenCrafting&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("stationType", &OpenCrafting::stationType)); }
};

struct PlayAnimation {
    static constexpr const char* kType = "play_animation";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.PlayAnimation"; }
    int animationId = 0;
    bool operator==(const PlayAnimation&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("animationId", &PlayAnimation::animationId)); }
};

struct FloatingText {
    static constexpr const char* kType = "floating_text";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.FloatingText"; }
    std::string text;
    std::string category = "INFO";
    bool operator==(const FloatingText&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("text", &FloatingText::text), schema::field("category", &FloatingText::category));
    }
};

struct DamagePlayer {
    static constexpr const char* kType = "damage_player";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.DamagePlayer"; }
    int amount = 0;
    std::string source = "Hazard";
    bool operator==(const DamagePlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("amount", &DamagePlayer::amount), schema::field("source", &DamagePlayer::source));
    }
};

struct ConsumeVital {
    static constexpr const char* kType = "consume_vital";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ConsumeVital"; }
    std::string vitalId = "mp";
    int amount = 10;
    bool operator==(const ConsumeVital&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("vitalId", &ConsumeVital::vitalId), schema::field("amount", &ConsumeVital::amount));
    }
};

struct SetTile {
    static constexpr const char* kType = "set_tile";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.SetTile"; }
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::string layer = "MASK_1";
    int tilesetId = 1;
    int srcX = 0;
    int srcY = 0;
    bool operator==(const SetTile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SetTile::mapId),
            schema::field("x", &SetTile::x),
            schema::field("y", &SetTile::y),
            schema::field("layer", &SetTile::layer),
            schema::field("tilesetId", &SetTile::tilesetId),
            schema::field("srcX", &SetTile::srcX),
            schema::field("srcY", &SetTile::srcY)
        );
    }
};

struct RestoreTile {
    static constexpr const char* kType = "restore_tile";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.RestoreTile"; }
    int mapId = 0;
    int x = 0;
    int y = 0;
    bool operator==(const RestoreTile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("mapId", &RestoreTile::mapId), schema::field("x", &RestoreTile::x), schema::field("y", &RestoreTile::y));
    }
};

struct InvokeKotlinHook {
    static constexpr const char* kType = "kotlin_hook";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.InvokeKotlinHook"; }
    std::string hookId;
    std::map<std::string, std::string> payload;
    bool operator==(const InvokeKotlinHook&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("hookId", &InvokeKotlinHook::hookId), schema::field("payload", &InvokeKotlinHook::payload));
    }
};

struct Conditional {
    static constexpr const char* kType = "if";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Conditional"; }
    EventCondition condition;
    std::vector<EventCommand> then;
    std::vector<EventCommand> otherwise;
    std::vector<EventCondition> extraConditions;
    ConditionMatchMode matchMode = ConditionMatchMode::ALL;
    std::vector<EventCondition> allConditions() const;
    bool operator==(const Conditional& o) const;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("condition", &Conditional::condition),
            schema::field("then", &Conditional::then),
            schema::field("otherwise", &Conditional::otherwise),
            schema::field("extraConditions", &Conditional::extraConditions),
            schema::field("matchMode", &Conditional::matchMode)
        );
    }
};

struct SetVariable {
    static constexpr const char* kType = "set_variable";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.SetVariable"; }
    std::string variableId;
    int value = 0;
    VariableScope scope = VariableScope::PLAYER;
    bool operator==(const SetVariable&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("variableId", &SetVariable::variableId),
            schema::field("value", &SetVariable::value),
            schema::field("scope", &SetVariable::scope)
        );
    }
};

struct ShowMessage {
    static constexpr const char* kType = "message";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ShowMessage"; }
    std::string text;
    bool operator==(const ShowMessage&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("text", &ShowMessage::text)); }
};

struct UpgradeGear {
    static constexpr const char* kType = "upgrade_gear";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.UpgradeGear"; }
    GearUpgradeKind kind = GearUpgradeKind::ADD_SOCKET;
    item::EquipmentSlot slot = item::EquipmentSlot{"WEAPON"};
    int materialItemId = 0;
    int amount = 1;
    int successPercent = 100;
    bool operator==(const UpgradeGear&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &UpgradeGear::kind),
            schema::field("slot", &UpgradeGear::slot),
            schema::field("materialItemId", &UpgradeGear::materialItemId),
            schema::field("amount", &UpgradeGear::amount),
            schema::field("successPercent", &UpgradeGear::successPercent)
        );
    }
};

struct Rebirth {
    static constexpr const char* kType = "rebirth";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Rebirth"; }
    int classId = 0;
    bool operator==(const Rebirth&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("classId", &Rebirth::classId)); }
};

struct GuildDonate {
    static constexpr const char* kType = "guild_donate";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.GuildDonate"; }
    int itemId = 0;
    int amount = 0;
    bool operator==(const GuildDonate&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("itemId", &GuildDonate::itemId), schema::field("amount", &GuildDonate::amount));
    }
};

struct GuildContributions {
    static constexpr const char* kType = "guild_contributions";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.GuildContributions"; }
    bool operator==(const GuildContributions&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct Promote {
    static constexpr const char* kType = "promote";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Promote"; }
    bool operator==(const Promote&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct RepairGear {
    static constexpr const char* kType = "repair_gear";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.RepairGear"; }
    int currencyItemId = 1;
    bool operator==(const RepairGear&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("currencyItemId", &RepairGear::currencyItemId)); }
};

struct RespecAttributes {
    static constexpr const char* kType = "respec_attributes";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.RespecAttributes"; }
    int currencyItemId = 1;
    int pricePerPoint = 0;
    bool operator==(const RespecAttributes&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("currencyItemId", &RespecAttributes::currencyItemId),
            schema::field("pricePerPoint", &RespecAttributes::pricePerPoint)
        );
    }
};

struct ChangeClass {
    static constexpr const char* kType = "change_class";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ChangeClass"; }
    int classId = 0;
    int currencyItemId = 0;
    int cost = 0;
    bool operator==(const ChangeClass&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("classId", &ChangeClass::classId),
            schema::field("currencyItemId", &ChangeClass::currencyItemId),
            schema::field("cost", &ChangeClass::cost)
        );
    }
};

struct ArenaQueue {
    static constexpr const char* kType = "arena_queue";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ArenaQueue"; }
    ArenaQueueAction action = ArenaQueueAction::JOIN;
    int size = 0;
    bool operator==(const ArenaQueue&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("action", &ArenaQueue::action), schema::field("size", &ArenaQueue::size));
    }
};

struct TeachSpell {
    static constexpr const char* kType = "teach_spell";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.TeachSpell"; }
    int spellId = 0;
    bool operator==(const TeachSpell&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("spellId", &TeachSpell::spellId)); }
};

struct RunCommonEvent {
    static constexpr const char* kType = "run_common_event";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.RunCommonEvent"; }
    int commonEventId = 0;
    bool operator==(const RunCommonEvent&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("commonEventId", &RunCommonEvent::commonEventId)); }
};

struct Wait {
    static constexpr const char* kType = "wait";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Wait"; }
    int ticks = 20;
    bool operator==(const Wait&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("ticks", &Wait::ticks)); }
};

struct PlaySound {
    static constexpr const char* kType = "play_sound";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.PlaySound"; }
    std::string soundId = "click";
    bool operator==(const PlaySound&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("soundId", &PlaySound::soundId)); }
};

struct PlayMusic {
    static constexpr const char* kType = "play_music";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.PlayMusic"; }
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
    bool operator==(const PlayMusic&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("trackId", &PlayMusic::trackId),
            schema::field("fadeMs", &PlayMusic::fadeMs),
            schema::field("restoreDefault", &PlayMusic::restoreDefault)
        );
    }
};

struct PlayAmbient {
    static constexpr const char* kType = "play_ambient";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.PlayAmbient"; }
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
    bool operator==(const PlayAmbient&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("trackId", &PlayAmbient::trackId),
            schema::field("fadeMs", &PlayAmbient::fadeMs),
            schema::field("restoreDefault", &PlayAmbient::restoreDefault)
        );
    }
};

struct ShowPicture {
    static constexpr const char* kType = "show_picture";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ShowPicture"; }
    std::string pictureId = "icon:1";
    std::string title;
    int durationTicks = 0;
    bool operator==(const ShowPicture&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("pictureId", &ShowPicture::pictureId),
            schema::field("title", &ShowPicture::title),
            schema::field("durationTicks", &ShowPicture::durationTicks)
        );
    }
};

struct MoveNpc {
    static constexpr const char* kType = "move_npc";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.MoveNpc"; }
    int npcId = 1;
    spatial::Direction direction = spatial::Direction::DOWN;
    int steps = 1;
    bool faceOnly = false;
    bool operator==(const MoveNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("npcId", &MoveNpc::npcId),
            schema::field("direction", &MoveNpc::direction),
            schema::field("steps", &MoveNpc::steps),
            schema::field("faceOnly", &MoveNpc::faceOnly)
        );
    }
};

struct TextInput {
    static constexpr const char* kType = "text_input";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.TextInput"; }
    std::string prompt = "Enter text:";
    std::string variableId = "input_text";
    VariableScope scope = VariableScope::PLAYER;
    bool isNumeric = false;
    std::string defaultValue;
    int maxLength = 64;
    bool operator==(const TextInput&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("prompt", &TextInput::prompt),
            schema::field("variableId", &TextInput::variableId),
            schema::field("scope", &TextInput::scope),
            schema::field("isNumeric", &TextInput::isNumeric),
            schema::field("defaultValue", &TextInput::defaultValue),
            schema::field("maxLength", &TextInput::maxLength)
        );
    }
};

struct Label {
    static constexpr const char* kType = "label";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Label"; }
    std::string name = "start";
    bool operator==(const Label&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("name", &Label::name)); }
};

struct JumpToLabel {
    static constexpr const char* kType = "jump_to_label";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.JumpToLabel"; }
    std::string name = "start";
    bool operator==(const JumpToLabel&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("name", &JumpToLabel::name)); }
};

struct Loop {
    static constexpr const char* kType = "loop";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Loop"; }
    std::vector<EventCommand> commands;
    bool operator==(const Loop& o) const;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("commands", &Loop::commands)); }
};

struct BreakLoop {
    static constexpr const char* kType = "break_loop";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.BreakLoop"; }
    bool operator==(const BreakLoop&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct Stop {
    static constexpr const char* kType = "stop";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.Stop"; }
    bool operator==(const Stop&) const = default;
    static constexpr auto schemaFields() noexcept { return std::tuple<>{}; }
};

struct SetSelfSwitch {
    static constexpr const char* kType = "set_self_switch";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.SetSelfSwitch"; }
    std::string key;
    bool value = true;
    bool operator==(const SetSelfSwitch&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("key", &SetSelfSwitch::key), schema::field("value", &SetSelfSwitch::value));
    }
};

struct SetSelfVariable {
    static constexpr const char* kType = "set_self_variable";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.SetSelfVariable"; }
    std::string key;
    VariableOperation operation = VariableOperation::SET;
    int value = 0;
    bool operator==(const SetSelfVariable&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("key", &SetSelfVariable::key),
            schema::field("operation", &SetSelfVariable::operation),
            schema::field("value", &SetSelfVariable::value)
        );
    }
};

struct ScreenEffect {
    static constexpr const char* kType = "screen_effect";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.ScreenEffect"; }
    std::string kind = "flash";
    std::string colorHex = "#ffffff";
    float alpha = 0.6f;
    int durationTicks = 20;
    float intensity = 0.5f;
    bool hold = false;
    bool operator==(const ScreenEffect&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &ScreenEffect::kind),
            schema::field("colorHex", &ScreenEffect::colorHex),
            schema::field("alpha", &ScreenEffect::alpha),
            schema::field("durationTicks", &ScreenEffect::durationTicks),
            schema::field("intensity", &ScreenEffect::intensity),
            schema::field("hold", &ScreenEffect::hold)
        );
    }
};

struct CameraControl {
    static constexpr const char* kType = "camera_control";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand.CameraControl"; }
    std::string mode = "follow";
    float tileX = 0.0f;
    float tileY = 0.0f;
    int targetNpcId = 0;
    float zoom = 0.0f;
    int durationTicks = 0;
    std::vector<CameraWaypoint> rail;
    bool operator==(const CameraControl&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mode", &CameraControl::mode),
            schema::field("tileX", &CameraControl::tileX),
            schema::field("tileY", &CameraControl::tileY),
            schema::field("targetNpcId", &CameraControl::targetNpcId),
            schema::field("zoom", &CameraControl::zoom),
            schema::field("durationTicks", &CameraControl::durationTicks),
            schema::field("rail", &CameraControl::rail)
        );
    }
};

} // namespace cmd

using EventCommandVariant = std::variant<
    cmd::ShowDialogue, cmd::GiveItem, cmd::TakeItem, cmd::GiveXp, cmd::SetSwitch,
    cmd::AddVariable, cmd::StartQuest, cmd::CompleteQuest, cmd::WarpPlayer, cmd::HealPlayerFull,
    cmd::OpenShop, cmd::OpenBank, cmd::OpenCrafting, cmd::PlayAnimation, cmd::FloatingText,
    cmd::DamagePlayer, cmd::ConsumeVital, cmd::SetTile, cmd::RestoreTile, cmd::InvokeKotlinHook,
    cmd::Conditional, cmd::SetVariable, cmd::ShowMessage, cmd::UpgradeGear, cmd::Rebirth,
    cmd::GuildDonate, cmd::GuildContributions, cmd::Promote, cmd::RepairGear, cmd::RespecAttributes,
    cmd::ChangeClass, cmd::ArenaQueue, cmd::TeachSpell, cmd::RunCommonEvent, cmd::Wait,
    cmd::PlaySound, cmd::PlayMusic, cmd::PlayAmbient, cmd::ShowPicture, cmd::MoveNpc,
    cmd::TextInput, cmd::Label, cmd::JumpToLabel, cmd::Loop, cmd::BreakLoop,
    cmd::Stop, cmd::SetSelfSwitch, cmd::SetSelfVariable, cmd::ScreenEffect, cmd::CameraControl
>;

struct EventCommand {
    static constexpr const char* kDiscriminator = "_type";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.event.EventCommand"; }

    EventCommandVariant data;

    EventCommand() : data(cmd::Stop{}) {}
    template <typename T>
        requires (!std::is_same_v<std::decay_t<T>, EventCommand>)
    EventCommand(T&& value) : data(std::forward<T>(value)) {}

    const char* typeName() const noexcept;
    bool operator==(const EventCommand& other) const = default;
};

} // namespace morgana::domain::event

namespace morgana::domain::schema {

template <>
struct CustomJsonTraits<morgana::domain::event::EventCommand> {
    static Json toJson(const morgana::domain::event::EventCommand& value);
    static morgana::domain::event::EventCommand fromJson(const Json& j);
    static void emitSchema(Json& out, Json& defs);
};

} // namespace morgana::domain::schema
