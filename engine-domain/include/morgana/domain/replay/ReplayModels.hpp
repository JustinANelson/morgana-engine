#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace morgana::domain::replay::input {

struct Tick {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.Tick";
    int deltaMs = 50;
    bool operator==(const Tick&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("deltaMs", &Tick::deltaMs)); }
};

struct WallClock {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.WallClock";
    int64_t millis = 0;
    bool operator==(const WallClock&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("millis", &WallClock::millis)); }
};

struct PlaceWorldObject {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.PlaceWorldObject";
    std::string kind;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::optional<std::string> ownerCharacterId = std::nullopt;
    std::optional<std::string> ownerGuildId = std::nullopt;
    std::map<std::string, std::string> data;
    bool operator==(const PlaceWorldObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &PlaceWorldObject::kind),
            schema::field("mapId", &PlaceWorldObject::mapId),
            schema::field("tileX", &PlaceWorldObject::tileX),
            schema::field("tileY", &PlaceWorldObject::tileY),
            schema::field("ownerCharacterId", &PlaceWorldObject::ownerCharacterId),
            schema::field("ownerGuildId", &PlaceWorldObject::ownerGuildId),
            schema::field("data", &PlaceWorldObject::data)
        );
    }
};

struct RemoveWorldObject {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.RemoveWorldObject";
    std::string id;
    std::string reason = "removed";
    bool operator==(const RemoveWorldObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("id", &RemoveWorldObject::id), schema::field("reason", &RemoveWorldObject::reason));
    }
};

struct SpawnPlayer {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SpawnPlayer";
    entity::CharacterState character;
    bool operator==(const SpawnPlayer&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("character", &SpawnPlayer::character)); }
};

struct SetPlayerState {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SetPlayerState";
    entity::CharacterState character;
    bool operator==(const SetPlayerState&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("character", &SetPlayerState::character)); }
};

struct RemovePlayer {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.RemovePlayer";
    std::string characterId;
    bool operator==(const RemovePlayer&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &RemovePlayer::characterId)); }
};

struct Move {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.Move";
    std::string characterId;
    spatial::Direction direction = spatial::Direction::DOWN;
    spatial::MovementMode mode = spatial::MovementMode::GRID_LOCKED;
    float deltaPixelsX = 0.0f;
    float deltaPixelsY = 0.0f;
    bool operator==(const Move&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &Move::characterId),
            schema::field("direction", &Move::direction),
            schema::field("mode", &Move::mode),
            schema::field("deltaPixelsX", &Move::deltaPixelsX),
            schema::field("deltaPixelsY", &Move::deltaPixelsY)
        );
    }
};

struct Attack {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.Attack";
    std::string characterId;
    bool operator==(const Attack&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &Attack::characterId)); }
};

struct CastSpell {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.CastSpell";
    std::string characterId;
    int spellId = 0;
    std::optional<std::string> targetEntityId = std::nullopt;
    int targetTileX = 0;
    int targetTileY = 0;
    bool operator==(const CastSpell&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &CastSpell::characterId),
            schema::field("spellId", &CastSpell::spellId),
            schema::field("targetEntityId", &CastSpell::targetEntityId),
            schema::field("targetTileX", &CastSpell::targetTileX),
            schema::field("targetTileY", &CastSpell::targetTileY)
        );
    }
};

struct InteractFacing {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.InteractFacing";
    std::string characterId;
    bool operator==(const InteractFacing&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &InteractFacing::characterId)); }
};

struct PickupGroundItem {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.PickupGroundItem";
    std::string characterId;
    bool operator==(const PickupGroundItem&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &PickupGroundItem::characterId)); }
};

struct UseInventorySlot {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.UseInventorySlot";
    std::string characterId;
    int slotIndex = 0;
    bool operator==(const UseInventorySlot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &UseInventorySlot::characterId), schema::field("slotIndex", &UseInventorySlot::slotIndex));
    }
};

struct DropInventorySlot {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.DropInventorySlot";
    std::string characterId;
    int slotIndex = 0;
    int amount = 1;
    bool operator==(const DropInventorySlot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &DropInventorySlot::characterId),
            schema::field("slotIndex", &DropInventorySlot::slotIndex),
            schema::field("amount", &DropInventorySlot::amount)
        );
    }
};

struct UnequipSlot {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.UnequipSlot";
    std::string characterId;
    item::EquipmentSlot slot;
    bool operator==(const UnequipSlot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &UnequipSlot::characterId), schema::field("slot", &UnequipSlot::slot));
    }
};

struct AllocateStatPoint {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.AllocateStatPoint";
    std::string characterId;
    std::string statName;
    bool operator==(const AllocateStatPoint&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &AllocateStatPoint::characterId), schema::field("statName", &AllocateStatPoint::statName));
    }
};

struct SetPkMode {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SetPkMode";
    std::string characterId;
    entity::PkMode mode = entity::PkMode::PEACE;
    bool operator==(const SetPkMode&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &SetPkMode::characterId), schema::field("mode", &SetPkMode::mode));
    }
};

struct JumpTo {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.JumpTo";
    std::string characterId;
    int targetX = 0;
    int targetY = 0;
    bool operator==(const JumpTo&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &JumpTo::characterId),
            schema::field("targetX", &JumpTo::targetX),
            schema::field("targetY", &JumpTo::targetY)
        );
    }
};

struct ShopBuy {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.ShopBuy";
    std::string characterId;
    int shopId = 0;
    int entryIndex = 0;
    int quantity = 1;
    bool operator==(const ShopBuy&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &ShopBuy::characterId),
            schema::field("shopId", &ShopBuy::shopId),
            schema::field("entryIndex", &ShopBuy::entryIndex),
            schema::field("quantity", &ShopBuy::quantity)
        );
    }
};

struct ShopSell {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.ShopSell";
    std::string characterId;
    int shopId = 0;
    int inventorySlotIndex = -1;
    int quantity = 1;
    std::vector<int> slotIndices;
    bool operator==(const ShopSell&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &ShopSell::characterId),
            schema::field("shopId", &ShopSell::shopId),
            schema::field("inventorySlotIndex", &ShopSell::inventorySlotIndex),
            schema::field("quantity", &ShopSell::quantity),
            schema::field("slotIndices", &ShopSell::slotIndices)
        );
    }
};

struct ShopBuyback {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.ShopBuyback";
    std::string characterId;
    int shopId = 0;
    int entryIndex = 0;
    bool operator==(const ShopBuyback&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &ShopBuyback::characterId),
            schema::field("shopId", &ShopBuyback::shopId),
            schema::field("entryIndex", &ShopBuyback::entryIndex)
        );
    }
};

struct SortInventory {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SortInventory";
    std::string characterId;
    bool operator==(const SortInventory&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &SortInventory::characterId)); }
};

struct BankDeposit {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.BankDeposit";
    std::string characterId;
    int inventorySlotIndex = 0;
    int amount = 1;
    bool operator==(const BankDeposit&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &BankDeposit::characterId),
            schema::field("inventorySlotIndex", &BankDeposit::inventorySlotIndex),
            schema::field("amount", &BankDeposit::amount)
        );
    }
};

struct BankWithdraw {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.BankWithdraw";
    std::string characterId;
    int bankSlotIndex = 0;
    int amount = 1;
    bool operator==(const BankWithdraw&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &BankWithdraw::characterId),
            schema::field("bankSlotIndex", &BankWithdraw::bankSlotIndex),
            schema::field("amount", &BankWithdraw::amount)
        );
    }
};

struct GuildBankDeposit {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.GuildBankDeposit";
    std::string characterId;
    int inventorySlotIndex = 0;
    int amount = 1;
    int tab = -1;
    bool operator==(const GuildBankDeposit&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &GuildBankDeposit::characterId),
            schema::field("inventorySlotIndex", &GuildBankDeposit::inventorySlotIndex),
            schema::field("amount", &GuildBankDeposit::amount),
            schema::field("tab", &GuildBankDeposit::tab)
        );
    }
};

struct EjectFromGuildHall {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.EjectFromGuildHall";
    std::string characterId;
    bool operator==(const EjectFromGuildHall&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &EjectFromGuildHall::characterId)); }
};

struct UpgradeGuildBank {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.UpgradeGuildBank";
    std::string characterId;
    bool operator==(const UpgradeGuildBank&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("characterId", &UpgradeGuildBank::characterId)); }
};

struct GuildBankWithdraw {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.GuildBankWithdraw";
    std::string characterId;
    int bankSlotIndex = 0;
    int amount = 1;
    bool operator==(const GuildBankWithdraw&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &GuildBankWithdraw::characterId),
            schema::field("bankSlotIndex", &GuildBankWithdraw::bankSlotIndex),
            schema::field("amount", &GuildBankWithdraw::amount)
        );
    }
};

struct SetGuildBankAccess {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SetGuildBankAccess";
    std::string characterId;
    std::string rank;
    bool operator==(const SetGuildBankAccess&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &SetGuildBankAccess::characterId), schema::field("rank", &SetGuildBankAccess::rank));
    }
};

struct CraftRecipe {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.CraftRecipe";
    std::string characterId;
    int recipeId = 0;
    bool operator==(const CraftRecipe&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &CraftRecipe::characterId), schema::field("recipeId", &CraftRecipe::recipeId));
    }
};

struct MergeGear {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.MergeGear";
    std::string characterId;
    int targetSlotIndex = 0;
    int materialSlotIndex = 0;
    bool operator==(const MergeGear&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &MergeGear::characterId),
            schema::field("targetSlotIndex", &MergeGear::targetSlotIndex),
            schema::field("materialSlotIndex", &MergeGear::materialSlotIndex)
        );
    }
};

struct SelectDialogueChoice {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SelectDialogueChoice";
    std::string characterId;
    int eventId = 0;
    int choiceIndex = 0;
    bool operator==(const SelectDialogueChoice&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &SelectDialogueChoice::characterId),
            schema::field("eventId", &SelectDialogueChoice::eventId),
            schema::field("choiceIndex", &SelectDialogueChoice::choiceIndex)
        );
    }
};

struct ScriptWindowAction {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.ScriptWindowAction";
    std::string characterId;
    std::string hook;
    std::string window;
    std::string button;
    std::map<std::string, std::string> values;
    bool operator==(const ScriptWindowAction&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &ScriptWindowAction::characterId),
            schema::field("hook", &ScriptWindowAction::hook),
            schema::field("window", &ScriptWindowAction::window),
            schema::field("button", &ScriptWindowAction::button),
            schema::field("values", &ScriptWindowAction::values)
        );
    }
};

struct SubmitTextInput {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.SubmitTextInput";
    std::string characterId;
    int eventId = 0;
    std::string value;
    bool cancelled = false;
    bool operator==(const SubmitTextInput&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &SubmitTextInput::characterId),
            schema::field("eventId", &SubmitTextInput::eventId),
            schema::field("value", &SubmitTextInput::value),
            schema::field("cancelled", &SubmitTextInput::cancelled)
        );
    }
};

struct AdminCommand {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.AdminCommand";
    std::string characterId;
    std::string commandLine;
    bool operator==(const AdminCommand&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &AdminCommand::characterId), schema::field("commandLine", &AdminCommand::commandLine));
    }
};

struct InitiateTrade {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.InitiateTrade";
    std::string initiatorId;
    std::string partnerId;
    bool operator==(const InitiateTrade&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("initiatorId", &InitiateTrade::initiatorId), schema::field("partnerId", &InitiateTrade::partnerId));
    }
};

struct AddTradeOfferItem {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.AddTradeOfferItem";
    std::string characterId;
    int inventorySlotIndex = 0;
    int amount = 0;
    bool operator==(const AddTradeOfferItem&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &AddTradeOfferItem::characterId),
            schema::field("inventorySlotIndex", &AddTradeOfferItem::inventorySlotIndex),
            schema::field("amount", &AddTradeOfferItem::amount)
        );
    }
};

struct ConfirmTrade {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.ConfirmTrade";
    std::string characterId;
    bool confirmStage = false;
    bool operator==(const ConfirmTrade&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("characterId", &ConfirmTrade::characterId), schema::field("confirmStage", &ConfirmTrade::confirmStage));
    }
};

struct ExecuteScriptEffect {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.ExecuteScriptEffect";
    script::ScriptEffect effect;
    bool operator==(const ExecuteScriptEffect&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("effect", &ExecuteScriptEffect::effect)); }
};

struct CustomAction {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.CustomAction";
    std::string characterId;
    std::string actionId;
    std::map<std::string, std::string> params;
    bool operator==(const CustomAction&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &CustomAction::characterId),
            schema::field("actionId", &CustomAction::actionId),
            schema::field("params", &CustomAction::params)
        );
    }
};

struct UnitOrder {
    static constexpr const char* kType = "com.morgana.domain.replay.SimInput.UnitOrder";
    std::string characterId;
    std::vector<std::string> entityIds;
    std::string action = "move";
    int tileX = 0;
    int tileY = 0;
    std::string targetEntityId;
    bool operator==(const UnitOrder&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &UnitOrder::characterId),
            schema::field("entityIds", &UnitOrder::entityIds),
            schema::field("action", &UnitOrder::action),
            schema::field("tileX", &UnitOrder::tileX),
            schema::field("tileY", &UnitOrder::tileY),
            schema::field("targetEntityId", &UnitOrder::targetEntityId)
        );
    }
};

} // namespace morgana::domain::replay::input

namespace morgana::domain::replay {

using SimInputVariant = std::variant<
    input::Tick, input::WallClock, input::PlaceWorldObject, input::RemoveWorldObject,
    input::SpawnPlayer, input::SetPlayerState, input::RemovePlayer, input::Move,
    input::Attack, input::CastSpell, input::InteractFacing, input::PickupGroundItem,
    input::UseInventorySlot, input::DropInventorySlot, input::UnequipSlot,
    input::AllocateStatPoint, input::SetPkMode, input::JumpTo, input::ShopBuy,
    input::ShopSell, input::ShopBuyback, input::SortInventory, input::BankDeposit,
    input::BankWithdraw, input::GuildBankDeposit, input::EjectFromGuildHall,
    input::UpgradeGuildBank, input::GuildBankWithdraw, input::SetGuildBankAccess,
    input::CraftRecipe, input::MergeGear, input::SelectDialogueChoice,
    input::ScriptWindowAction, input::SubmitTextInput, input::AdminCommand,
    input::InitiateTrade, input::AddTradeOfferItem, input::ConfirmTrade,
    input::ExecuteScriptEffect, input::CustomAction, input::UnitOrder
>;

struct SimInput {
    static constexpr const char* kDiscriminator = "type";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.replay.SimInput"; }

    SimInputVariant data;

    SimInput() : data(input::Tick{}) {}
    template <typename T>
        requires (!std::is_same_v<std::decay_t<T>, SimInput>)
    SimInput(T&& value) : data(std::forward<T>(value)) {}

    const char* typeName() const noexcept;
    bool operator==(const SimInput& other) const = default;
};

struct ReplayCheckpoint {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.replay.ReplayCheckpoint"; }

    int64_t tick = 0;
    std::string hash;

    bool operator==(const ReplayCheckpoint&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tick", &ReplayCheckpoint::tick),
            schema::field("hash", &ReplayCheckpoint::hash)
        );
    }
};

struct ReplayLog {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.replay.ReplayLog"; }
    static constexpr int kFormatVersion = 1;

    int formatVersion = kFormatVersion;
    int64_t seed = 0;
    std::string contentFingerprint;
    std::vector<SimInput> inputs;
    std::vector<ReplayCheckpoint> checkpoints;
    int64_t finalTick = 0;
    std::string finalHash;
    std::vector<std::string> gaps;
    int64_t startingEpochTicks = 0;
    std::map<std::string, bool> startingWorldSwitches;
    std::map<std::string, int> startingWorldVariables;
    std::map<std::string, std::string> startingWorldStringVariables;
    int64_t startingScheduleCursorMillis = 0;
    std::map<std::string, int64_t> startingScheduleLastFired;
    std::map<std::string, game::ScheduledOneShot> startingScheduleOneShots;
    std::vector<entity::WorldObject> startingWorldObjects;

    bool operator==(const ReplayLog&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("formatVersion", &ReplayLog::formatVersion),
            schema::field("seed", &ReplayLog::seed),
            schema::field("contentFingerprint", &ReplayLog::contentFingerprint),
            schema::field("inputs", &ReplayLog::inputs),
            schema::field("checkpoints", &ReplayLog::checkpoints),
            schema::field("finalTick", &ReplayLog::finalTick),
            schema::field("finalHash", &ReplayLog::finalHash),
            schema::field("gaps", &ReplayLog::gaps),
            schema::field("startingEpochTicks", &ReplayLog::startingEpochTicks),
            schema::field("startingWorldSwitches", &ReplayLog::startingWorldSwitches),
            schema::field("startingWorldVariables", &ReplayLog::startingWorldVariables),
            schema::field("startingWorldStringVariables", &ReplayLog::startingWorldStringVariables),
            schema::field("startingScheduleCursorMillis", &ReplayLog::startingScheduleCursorMillis),
            schema::field("startingScheduleLastFired", &ReplayLog::startingScheduleLastFired),
            schema::field("startingScheduleOneShots", &ReplayLog::startingScheduleOneShots),
            schema::field("startingWorldObjects", &ReplayLog::startingWorldObjects)
        );
    }
};

} // namespace morgana::domain::replay

namespace morgana::domain::schema {

template <>
struct CustomJsonTraits<morgana::domain::replay::SimInput> {
    static Json toJson(const morgana::domain::replay::SimInput& value);
    static morgana::domain::replay::SimInput fromJson(const Json& j);
    static void emitSchema(Json& out, Json& defs);
};

} // namespace morgana::domain::schema
