#pragma once

#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GamePresentation.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/RealmsModels.hpp"

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace morgana::protocol {

// Exact port of shared-protocol/.../Packets.kt (ClientPacket sealed interface).
namespace client_pkt {

struct Unknown {
    static constexpr const char* kWireType = "c_unknown";
    std::string rawType;
    std::string rawPayload;
    bool operator==(const Unknown&) const = default;
};

struct Authenticate {
    static constexpr const char* kWireType = "c_auth";
    std::string username;
    std::string password;
    bool registerIfNew = true;
    int requestedClassId = 1;
    int requestedSpriteId = 1;
    int protocolVersion = 0;
    std::vector<std::string> capabilities = ProtocolCapabilities::defaultClientCapabilities();
    bool operator==(const Authenticate&) const = default;
};

struct ResumeSession {
    static constexpr const char* kWireType = "c_resume";
    std::string token;
    int protocolVersion = 0;
    std::vector<std::string> capabilities = ProtocolCapabilities::defaultClientCapabilities();
    bool operator==(const ResumeSession&) const = default;
};

struct Ping {
    static constexpr const char* kWireType = "c_ping";
    int64_t clientTimestampMs = 0;
    bool operator==(const Ping&) const = default;
};

struct RequestRealmInfo {
    static constexpr const char* kWireType = "c_realm_info";
    bool operator==(const RequestRealmInfo&) const = default;
};

struct RequestMapResync {
    static constexpr const char* kWireType = "c_map_resync";
    bool operator==(const RequestMapResync&) const = default;
};

struct RequestWorldMap {
    static constexpr const char* kWireType = "c_world_map";
    bool operator==(const RequestWorldMap&) const = default;
};

struct MoveInput {
    static constexpr const char* kWireType = "c_move";
    domain::spatial::Direction direction = domain::spatial::Direction::DOWN;
    domain::spatial::MovementMode mode = domain::spatial::MovementMode::GRID_LOCKED;
    float deltaPixelsX = 0.0f;
    float deltaPixelsY = 0.0f;
    int seq = 0;
    bool operator==(const MoveInput&) const = default;
};

struct FaceDirection {
    static constexpr const char* kWireType = "c_face";
    domain::spatial::Direction direction = domain::spatial::Direction::DOWN;
    bool operator==(const FaceDirection&) const = default;
};

struct Attack {
    static constexpr const char* kWireType = "c_attack";
    bool operator==(const Attack&) const = default;
};

struct CastSpell {
    static constexpr const char* kWireType = "c_cast";
    int spellId = 0;
    std::optional<std::string> targetEntityId = std::nullopt;
    int targetTileX = 0;
    int targetTileY = 0;
    bool operator==(const CastSpell&) const = default;
};

struct CustomAction {
    static constexpr const char* kWireType = "c_action";
    std::string actionId;
    std::map<std::string, std::string> params;
    bool operator==(const CustomAction&) const = default;
};

struct InteractFacing {
    static constexpr const char* kWireType = "c_interact";
    bool operator==(const InteractFacing&) const = default;
};

struct PickupGroundItem {
    static constexpr const char* kWireType = "c_pickup";
    bool operator==(const PickupGroundItem&) const = default;
};

struct UseInventorySlot {
    static constexpr const char* kWireType = "c_use_slot";
    int slotIndex = 0;
    bool operator==(const UseInventorySlot&) const = default;
};

struct DropInventorySlot {
    static constexpr const char* kWireType = "c_drop_slot";
    int slotIndex = 0;
    int amount = 1;
    bool operator==(const DropInventorySlot&) const = default;
};

struct SwapInventorySlots {
    static constexpr const char* kWireType = "c_swap_slots";
    int fromSlot = 0;
    int toSlot = 0;
    bool operator==(const SwapInventorySlots&) const = default;
};

struct MergeGear {
    static constexpr const char* kWireType = "c_merge_gear";
    int targetSlotIndex = 0;
    int materialSlotIndex = 0;
    bool operator==(const MergeGear&) const = default;
};

struct SortInventory {
    static constexpr const char* kWireType = "c_sort_inventory";
    bool operator==(const SortInventory&) const = default;
};

struct UnequipSlot {
    static constexpr const char* kWireType = "c_unequip";
    domain::item::EquipmentSlot slot;
    bool operator==(const UnequipSlot&) const = default;
};

struct AllocateStatPoint {
    static constexpr const char* kWireType = "c_alloc_stat";
    std::string attributeId;
    bool operator==(const AllocateStatPoint&) const = default;
};

struct SetPkMode {
    static constexpr const char* kWireType = "c_set_pk_mode";
    domain::entity::PkMode mode = domain::entity::PkMode::PEACE;
    bool operator==(const SetPkMode&) const = default;
};

struct JumpTo {
    static constexpr const char* kWireType = "c_jump_to";
    int targetX = 0;
    int targetY = 0;
    bool operator==(const JumpTo&) const = default;
};

struct UnitOrder {
    static constexpr const char* kWireType = "c_unit_order";
    std::vector<std::string> entityIds;
    std::string action = "move";
    int tileX = 0;
    int tileY = 0;
    std::string targetEntityId;
    bool operator==(const UnitOrder&) const = default;
};

struct SetHotbarSlot {
    static constexpr const char* kWireType = "c_hotbar";
    int hotbarIndex = 0;
    domain::entity::HotbarBindingType type = domain::entity::HotbarBindingType::NONE;
    int targetId = 0;
    bool operator==(const SetHotbarSlot&) const = default;
};

struct SendChat {
    static constexpr const char* kWireType = "c_chat";
    ChatChannel channel = ChatChannel::MAP;
    std::string message;
    std::string targetPlayerName;
    bool operator==(const SendChat&) const = default;
};

struct ShopBuy {
    static constexpr const char* kWireType = "c_shop_buy";
    int shopId = 0;
    int entryIndex = 0;
    int quantity = 1;
    bool operator==(const ShopBuy&) const = default;
};

struct ShopSell {
    static constexpr const char* kWireType = "c_shop_sell";
    int shopId = 0;
    int inventorySlotIndex = -1;
    int quantity = 1;
    std::vector<int> slotIndices;
    bool operator==(const ShopSell&) const = default;
};

struct ShopBuyback {
    static constexpr const char* kWireType = "c_shop_buyback";
    int shopId = 0;
    int entryIndex = 0;
    bool operator==(const ShopBuyback&) const = default;
};

struct BankDeposit {
    static constexpr const char* kWireType = "c_bank_deposit";
    int inventorySlotIndex = 0;
    int amount = 1;
    bool operator==(const BankDeposit&) const = default;
};

struct BankWithdraw {
    static constexpr const char* kWireType = "c_bank_withdraw";
    int bankSlotIndex = 0;
    int amount = 1;
    bool operator==(const BankWithdraw&) const = default;
};

struct GuildBankDeposit {
    static constexpr const char* kWireType = "c_guild_bank_deposit";
    int inventorySlotIndex = 0;
    int amount = 1;
    int tab = -1;
    bool operator==(const GuildBankDeposit&) const = default;
};

struct GuildBankUpgrade {
    static constexpr const char* kWireType = "c_guild_bank_upgrade";
    bool operator==(const GuildBankUpgrade&) const = default;
};

struct GuildBankWithdraw {
    static constexpr const char* kWireType = "c_guild_bank_withdraw";
    int bankSlotIndex = 0;
    int amount = 1;
    bool operator==(const GuildBankWithdraw&) const = default;
};

struct GuildBankSetAccess {
    static constexpr const char* kWireType = "c_guild_bank_access";
    std::string rank;
    bool operator==(const GuildBankSetAccess&) const = default;
};

struct CraftRecipe {
    static constexpr const char* kWireType = "c_craft";
    int recipeId = 0;
    bool operator==(const CraftRecipe&) const = default;
};

struct SelectDialogueChoice {
    static constexpr const char* kWireType = "c_dialogue_choice";
    int eventId = 0;
    int choiceIndex = 0;
    bool operator==(const SelectDialogueChoice&) const = default;
};

struct SubmitTextInput {
    static constexpr const char* kWireType = "c_text_input";
    int eventId = 0;
    std::string value;
    bool cancelled = false;
    bool operator==(const SubmitTextInput&) const = default;
};

struct PartyAction {
    static constexpr const char* kWireType = "c_party";
    PartyActionType action = PartyActionType::INVITE;
    std::string targetPlayerName;
    bool operator==(const PartyAction&) const = default;
};

struct GuildAction {
    static constexpr const char* kWireType = "c_guild";
    GuildActionType action = GuildActionType::REFRESH;
    std::string primaryArg;
    std::string secondaryArg;
    bool operator==(const GuildAction&) const = default;
};

struct SendMail {
    static constexpr const char* kWireType = "c_mail_send";
    std::string recipientName;
    std::string subject;
    std::string body;
    int inventorySlotIndex = -1;
    int amount = 1;
    bool operator==(const SendMail&) const = default;
};

struct MarketAction {
    static constexpr const char* kWireType = "c_market";
    MarketActionType action = MarketActionType::BROWSE;
    std::string listingId;
    int inventorySlotIndex = -1;
    int amount = 1;
    int price = 0;
    bool operator==(const MarketAction&) const = default;
};

struct IgnoreAction {
    static constexpr const char* kWireType = "c_ignore";
    IgnoreActionType action = IgnoreActionType::REFRESH;
    std::string name;
    bool operator==(const IgnoreAction&) const = default;
};

struct FriendAction {
    static constexpr const char* kWireType = "c_friend";
    FriendActionType action = FriendActionType::REFRESH;
    std::string name;
    bool operator==(const FriendAction&) const = default;
};

struct MailAction {
    static constexpr const char* kWireType = "c_mail";
    MailActionType action = MailActionType::REFRESH;
    std::string mailId;
    bool operator==(const MailAction&) const = default;
};

struct TradeAction {
    static constexpr const char* kWireType = "c_trade";
    TradeActionType action = TradeActionType::REQUEST;
    std::string targetPlayerName;
    int inventorySlotIndex = 0;
    int amount = 1;
    bool operator==(const TradeAction&) const = default;
};

struct AdminSlashCommand {
    static constexpr const char* kWireType = "c_admin_cmd";
    std::string commandLine;
    bool operator==(const AdminSlashCommand&) const = default;
};

struct RequestAdminCatalog {
    static constexpr const char* kWireType = "c_admin_req_catalog";
    bool operator==(const RequestAdminCatalog&) const = default;
};

struct SaveMapDefinition {
    static constexpr const char* kWireType = "c_admin_save_map";
    domain::map::MapDefinition map;
    bool operator==(const SaveMapDefinition&) const = default;
};

struct SaveItemDefinition {
    static constexpr const char* kWireType = "c_admin_save_item";
    domain::item::ItemDefinition item;
    bool operator==(const SaveItemDefinition&) const = default;
};

struct SaveNpcDefinition {
    static constexpr const char* kWireType = "c_admin_save_npc";
    domain::content::NpcDefinition npc;
    bool operator==(const SaveNpcDefinition&) const = default;
};

struct SaveSpellDefinition {
    static constexpr const char* kWireType = "c_admin_save_spell";
    domain::content::SpellDefinition spell;
    bool operator==(const SaveSpellDefinition&) const = default;
};

struct SaveShopDefinition {
    static constexpr const char* kWireType = "c_admin_save_shop";
    domain::content::ShopDefinition shop;
    bool operator==(const SaveShopDefinition&) const = default;
};

struct SaveResourceDefinition {
    static constexpr const char* kWireType = "c_admin_save_resource";
    domain::content::ResourceDefinition resource;
    bool operator==(const SaveResourceDefinition&) const = default;
};

struct SaveGameDefinition {
    static constexpr const char* kWireType = "c_admin_save_game";
    domain::game::GameDefinition game;
    bool operator==(const SaveGameDefinition&) const = default;
};

struct SaveActionSkillDefinition {
    static constexpr const char* kWireType = "c_admin_save_action_skill";
    domain::content::ActionSkillDefinition skill;
    bool operator==(const SaveActionSkillDefinition&) const = default;
};

struct SaveWeaponSetDefinition {
    static constexpr const char* kWireType = "c_admin_save_weapon_set";
    domain::content::WeaponSetDefinition weaponSet;
    bool operator==(const SaveWeaponSetDefinition&) const = default;
};

struct SetModules {
    static constexpr const char* kWireType = "c_admin_set_modules";
    std::vector<std::string> disabled;
    bool operator==(const SetModules&) const = default;
};

struct SaveClassDefinition {
    static constexpr const char* kWireType = "c_admin_save_class";
    domain::content::ClassDefinition classDefinition;
    bool operator==(const SaveClassDefinition&) const = default;
};

struct SaveRecipeDefinition {
    static constexpr const char* kWireType = "c_admin_save_recipe";
    domain::content::RecipeDefinition recipe;
    bool operator==(const SaveRecipeDefinition&) const = default;
};

struct SaveQuestDefinition {
    static constexpr const char* kWireType = "c_admin_save_quest";
    domain::event::QuestDefinition quest;
    bool operator==(const SaveQuestDefinition&) const = default;
};

struct SaveEventDefinition {
    static constexpr const char* kWireType = "c_admin_save_event";
    domain::event::EventDefinition event;
    bool operator==(const SaveEventDefinition&) const = default;
};

struct TestEventCommands {
    static constexpr const char* kWireType = "c_admin_test_event";
    int eventId = 0;
    std::vector<domain::event::EventCommand> commands;
    bool operator==(const TestEventCommands&) const = default;
};

struct SaveCommonEventDefinition {
    static constexpr const char* kWireType = "c_admin_save_common_event";
    domain::event::CommonEventDefinition commonEvent;
    bool operator==(const SaveCommonEventDefinition&) const = default;
};

struct SaveAnimationDefinition {
    static constexpr const char* kWireType = "c_admin_save_animation";
    domain::content::AnimationDefinition animation;
    bool operator==(const SaveAnimationDefinition&) const = default;
};

struct SaveTilesetDefinition {
    static constexpr const char* kWireType = "c_admin_save_tileset";
    domain::map::TilesetDefinition tileset;
    bool operator==(const SaveTilesetDefinition&) const = default;
};

struct ImportGameArt {
    static constexpr const char* kWireType = "c_admin_import_art";
    realms::AssetKind kind = realms::AssetKind::MISC;
    std::string assetId;
    std::string pngBase64;
    bool operator==(const ImportGameArt&) const = default;
};

struct TipsControl {
    static constexpr const char* kWireType = "c_tips";
    TipsAction action = TipsAction::ON;
    bool operator==(const TipsControl&) const = default;
};

struct PluginMessage {
    static constexpr const char* kWireType = "c_plugin_msg";
    std::string channel;
    std::map<std::string, std::string> payload;
    bool operator==(const PluginMessage&) const = default;
};

struct PluginAction {
    static constexpr const char* kWireType = "c_plugin_action";
    std::string windowId;
    std::string buttonId;
    std::map<std::string, std::string> values;
    bool operator==(const PluginAction&) const = default;
};

struct PluginWindowClosed {
    static constexpr const char* kWireType = "c_plugin_window_closed";
    std::string windowId;
    bool operator==(const PluginWindowClosed&) const = default;
};

struct ChooseCharacter {
    static constexpr const char* kWireType = "c_choose_character";
    std::string characterId;
    bool operator==(const ChooseCharacter&) const = default;
};

struct CreateCharacter {
    static constexpr const char* kWireType = "c_create_character";
    std::string name;
    int classId = 1;
    int spriteId = 0;
    std::optional<domain::game::CharacterAppearanceChoice> appearance = std::nullopt;
    bool operator==(const CreateCharacter&) const = default;
};

struct UpdateAppearance {
    static constexpr const char* kWireType = "c_update_appearance";
    domain::game::CharacterAppearanceChoice appearance;
    bool operator==(const UpdateAppearance&) const = default;
};

struct EquipUltimate {
    static constexpr const char* kWireType = "c_equip_ultimate";
    int skillId = 0;
    bool operator==(const EquipUltimate&) const = default;
};

struct DeleteCharacter {
    static constexpr const char* kWireType = "c_delete_character";
    std::string characterId;
    std::string confirmName;
    bool operator==(const DeleteCharacter&) const = default;
};

struct SetTrainingFocus {
    static constexpr const char* kWireType = "c_training_focus";
    std::string focusKind;
    std::string focusId;
    bool operator==(const SetTrainingFocus&) const = default;
};

struct FuelOfflineTraining {
    static constexpr const char* kWireType = "c_training_fuel";
    int slotIndex = 0;
    int amount = 1;
    bool operator==(const FuelOfflineTraining&) const = default;
};

struct ClearOfflineTrainingFuel {
    static constexpr const char* kWireType = "c_training_clear";
    bool operator==(const ClearOfflineTrainingFuel&) const = default;
};

struct ToggleAfkTraining {
    static constexpr const char* kWireType = "c_training_afk";
    bool active = false;
    bool operator==(const ToggleAfkTraining&) const = default;
};

struct LifeskillAction {
    static constexpr const char* kWireType = "c_lifeskill_action";
    std::string action;
    std::string branchId;
    bool operator==(const LifeskillAction&) const = default;
};

} // namespace client_pkt

using ClientPacket = std::variant<
    client_pkt::Unknown,
    client_pkt::Authenticate,
    client_pkt::ResumeSession,
    client_pkt::Ping,
    client_pkt::RequestRealmInfo,
    client_pkt::RequestMapResync,
    client_pkt::RequestWorldMap,
    client_pkt::MoveInput,
    client_pkt::FaceDirection,
    client_pkt::Attack,
    client_pkt::CastSpell,
    client_pkt::CustomAction,
    client_pkt::InteractFacing,
    client_pkt::PickupGroundItem,
    client_pkt::UseInventorySlot,
    client_pkt::DropInventorySlot,
    client_pkt::SwapInventorySlots,
    client_pkt::MergeGear,
    client_pkt::SortInventory,
    client_pkt::UnequipSlot,
    client_pkt::AllocateStatPoint,
    client_pkt::SetPkMode,
    client_pkt::JumpTo,
    client_pkt::UnitOrder,
    client_pkt::SetHotbarSlot,
    client_pkt::SendChat,
    client_pkt::ShopBuy,
    client_pkt::ShopSell,
    client_pkt::ShopBuyback,
    client_pkt::BankDeposit,
    client_pkt::BankWithdraw,
    client_pkt::GuildBankDeposit,
    client_pkt::GuildBankUpgrade,
    client_pkt::GuildBankWithdraw,
    client_pkt::GuildBankSetAccess,
    client_pkt::CraftRecipe,
    client_pkt::SelectDialogueChoice,
    client_pkt::SubmitTextInput,
    client_pkt::PartyAction,
    client_pkt::GuildAction,
    client_pkt::SendMail,
    client_pkt::MarketAction,
    client_pkt::IgnoreAction,
    client_pkt::FriendAction,
    client_pkt::MailAction,
    client_pkt::TradeAction,
    client_pkt::AdminSlashCommand,
    client_pkt::RequestAdminCatalog,
    client_pkt::SaveMapDefinition,
    client_pkt::SaveItemDefinition,
    client_pkt::SaveNpcDefinition,
    client_pkt::SaveSpellDefinition,
    client_pkt::SaveShopDefinition,
    client_pkt::SaveResourceDefinition,
    client_pkt::SaveGameDefinition,
    client_pkt::SaveActionSkillDefinition,
    client_pkt::SaveWeaponSetDefinition,
    client_pkt::SetModules,
    client_pkt::SaveClassDefinition,
    client_pkt::SaveRecipeDefinition,
    client_pkt::SaveQuestDefinition,
    client_pkt::SaveEventDefinition,
    client_pkt::TestEventCommands,
    client_pkt::SaveCommonEventDefinition,
    client_pkt::SaveAnimationDefinition,
    client_pkt::SaveTilesetDefinition,
    client_pkt::ImportGameArt,
    client_pkt::TipsControl,
    client_pkt::PluginMessage,
    client_pkt::PluginAction,
    client_pkt::PluginWindowClosed,
    client_pkt::ChooseCharacter,
    client_pkt::CreateCharacter,
    client_pkt::UpdateAppearance,
    client_pkt::EquipUltimate,
    client_pkt::DeleteCharacter,
    client_pkt::SetTrainingFocus,
    client_pkt::FuelOfflineTraining,
    client_pkt::ClearOfflineTrainingFuel,
    client_pkt::ToggleAfkTraining,
    client_pkt::LifeskillAction
>;

nlohmann::json clientPacketToJson(const ClientPacket& packet);
ClientPacket clientPacketFromJson(const nlohmann::json& j);

} // namespace morgana::protocol
