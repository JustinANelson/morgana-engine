#pragma once

#include "protocol/ProtocolDtos.hpp"

namespace morgana::protocol::inline client_wire {

// ---- Client Packets ----

struct AuthenticatePacket {
    std::string username;
    std::string password;
    bool registerIfNew = true;
    int requestedClassId = 1;
    int requestedSpriteId = 1;
    int protocolVersion = PROTOCOL_VERSION;
    std::vector<std::string> capabilities = defaultClientCapabilities();
};

struct ResumeSessionPacket {
    std::string token;
    int protocolVersion = PROTOCOL_VERSION;
    std::vector<std::string> capabilities = defaultClientCapabilities();
};

struct ChooseCharacterPacket {
    std::string characterId;
};

struct CreateCharacterPacket {
    std::string name;
    int classId = 1;
    int spriteId = 0;
    std::optional<CharacterAppearanceChoice> appearance;
};

struct DeleteCharacterPacket {
    std::string characterId;
    std::string confirmName;
};

struct UpdateAppearancePacket {
    CharacterAppearanceChoice appearance;
};

struct EquipUltimatePacket {
    int skillId = 0;
};

struct MoveInputPacket {
    Direction direction = Direction::DOWN;
    MovementMode mode = MovementMode::GRID_LOCKED;
    float deltaPixelsX = 0.0f;
    float deltaPixelsY = 0.0f;
    int seq = 0;
};

struct FaceDirectionPacket {
    Direction direction = Direction::DOWN;
};

struct AttackPacket {};
struct InteractPacket {};
struct PickupPacket {};

struct UseInventorySlotPacket {
    int slotIndex = 0;
};

struct DropInventorySlotPacket {
    int slotIndex = 0;
    int amount = 1;
};

struct SortInventoryPacket {};

struct UnequipSlotPacket {
    std::string slot;
};

struct AllocateStatPointPacket {
    std::string attributeId;
};

struct ShopBuyPacket {
    int shopId = 0;
    int entryIndex = 0;
    int quantity = 1;
};

struct ShopSellPacket {
    int shopId = 0;
    int inventorySlotIndex = -1;
    int quantity = 1;
};

struct CastSpellPacket {
    int spellId = 0;
    std::string targetEntityId;
    int targetTileX = 0;
    int targetTileY = 0;
};

struct CraftRecipePacket {
    int recipeId = 0;
};

struct BankDepositPacket {
    int inventorySlotIndex = 0;
    int amount = 1;
};

struct BankWithdrawPacket {
    int bankSlotIndex = 0;
    int amount = 1;
};

struct SetHotbarSlotPacket {
    int hotbarIndex = 0;
    std::string type = "ITEM";
    int targetId = 0;
};

struct ShopBuybackPacket {
    int shopId = 0;
    int entryIndex = 0;
};

struct SwapInventorySlotsPacket {
    int fromSlot = 0;
    int toSlot = 0;
};

struct MergeGearPacket {
    int targetSlotIndex = 0;
    int materialSlotIndex = 0;
};

struct SelectDialogueChoicePacket {
    int eventId = 0;
    int choiceIndex = -1;
};

struct SendChatPacket {
    std::string channel = "MAP";
    std::string message;
};

struct PingPacket {
    long long clientTimestampMs = 0;
};

struct RequestWorldMapPacket {};

struct CustomActionPacket {
    std::string actionId;
    std::unordered_map<std::string, std::string> params;
};

struct PartyActionPacket {
    std::string action;
    std::string targetPlayerName;
};

struct GuildActionPacket {
    std::string action;
    std::string primaryArg;
    std::string secondaryArg;
};

struct FriendActionPacket {
    std::string action;
    std::string name;
};

struct IgnoreActionPacket {
    std::string action;
    std::string name;
};

struct MailActionPacket {
    std::string action;
    std::string mailId;
};

struct SendMailPacket {
    std::string recipientName;
    std::string subject;
    std::string body;
    int inventorySlotIndex = -1;
    int amount = 1;
};

struct TradeActionPacket {
    std::string action;
    std::string targetPlayerName;
    int inventorySlotIndex = 0;
    int amount = 1;
};

struct MarketActionPacket {
    std::string action;
    std::string listingId;
    int inventorySlotIndex = -1;
    int amount = 1;
    int price = 0;
};

struct GuildBankDepositPacket {
    int inventorySlotIndex = 0;
    int amount = 1;
    int tab = -1;
};

struct GuildBankWithdrawPacket {
    int bankSlotIndex = 0;
    int amount = 1;
};

struct GuildBankUpgradePacket {};

struct GuildBankSetAccessPacket {
    std::string rank;
};

struct SubmitTextInputPacket {
    int eventId = 0;
    std::string value;
    bool cancelled = false;
};

struct PluginActionPacket {
    std::string windowId;
    std::string buttonId;
    std::unordered_map<std::string, std::string> values;
};

struct PluginWindowClosedPacket {
    std::string windowId;
};

struct SetTrainingFocusPacket {
    std::string focusKind;
    std::string focusId;
};

struct FuelOfflineTrainingPacket {
    int slotIndex = 0;
    int amount = 1;
};

struct ClearOfflineTrainingFuelPacket {};

struct ToggleAfkTrainingPacket {
    bool active = false;
};

struct LifeskillActionPacket {
    std::string action;
    std::string branchId;
};

struct RequestRealmInfoPacket {};
struct RequestMapResyncPacket {};
struct SetPkModePacket { std::string mode = "PEACE"; };
struct JumpToPacket { int targetX = 0; int targetY = 0; };
struct UnitOrderPacket {
    std::vector<std::string> entityIds;
    std::string action = "move";
    int tileX = 0;
    int tileY = 0;
    std::string targetEntityId;
};
struct TipsControlPacket { std::string action = "TOGGLE"; };
struct ClientPluginMessagePacket {
    std::string channel;
    std::unordered_map<std::string, std::string> payload;
};
struct AdminSlashCommandPacket { std::string commandLine; };
struct RequestAdminCatalogPacket {};
struct AdminSaveMapPacket { nlohmann::json map = nlohmann::json::object(); };
struct AdminSaveItemPacket { nlohmann::json item = nlohmann::json::object(); };
struct AdminSaveNpcPacket { nlohmann::json npc = nlohmann::json::object(); };
struct AdminSaveSpellPacket { nlohmann::json spell = nlohmann::json::object(); };
struct AdminSaveShopPacket { nlohmann::json shop = nlohmann::json::object(); };
struct AdminSaveResourcePacket { nlohmann::json resource = nlohmann::json::object(); };
struct AdminSaveGamePacket { nlohmann::json game = nlohmann::json::object(); };
struct AdminSaveActionSkillPacket { nlohmann::json skill = nlohmann::json::object(); };
struct AdminSaveWeaponSetPacket { nlohmann::json weaponSet = nlohmann::json::object(); };
struct AdminSetModulesPacket { std::vector<std::string> disabled; };
struct AdminSaveClassPacket { nlohmann::json classDefinition = nlohmann::json::object(); };
struct AdminSaveRecipePacket { nlohmann::json recipe = nlohmann::json::object(); };
struct AdminSaveQuestPacket { nlohmann::json quest = nlohmann::json::object(); };
struct AdminSaveEventPacket { nlohmann::json event = nlohmann::json::object(); };
struct AdminTestEventPacket {
    int eventId = 0;
    nlohmann::json commands = nlohmann::json::array();
};
struct AdminSaveCommonEventPacket { nlohmann::json commonEvent = nlohmann::json::object(); };
struct AdminSaveAnimationPacket { nlohmann::json animation = nlohmann::json::object(); };
struct AdminSaveTilesetPacket { nlohmann::json tileset = nlohmann::json::object(); };
struct AdminImportArtPacket {
    std::string kind;
    std::string assetId;
    std::string pngBase64;
};

using ClientPacket = std::variant<
    AuthenticatePacket,
    ResumeSessionPacket,
    ChooseCharacterPacket,
    CreateCharacterPacket,
    DeleteCharacterPacket,
    UpdateAppearancePacket,
    EquipUltimatePacket,
    MoveInputPacket,
    FaceDirectionPacket,
    AttackPacket,
    InteractPacket,
    PickupPacket,
    UseInventorySlotPacket,
    DropInventorySlotPacket,
    SortInventoryPacket,
    UnequipSlotPacket,
    AllocateStatPointPacket,
    ShopBuyPacket,
    ShopSellPacket,
    CastSpellPacket,
    CraftRecipePacket,
    BankDepositPacket,
    BankWithdrawPacket,
    SetHotbarSlotPacket,
    ShopBuybackPacket,
    SwapInventorySlotsPacket,
    MergeGearPacket,
    SelectDialogueChoicePacket,
    SendChatPacket,
    PingPacket,
    RequestWorldMapPacket,
    CustomActionPacket,
    PartyActionPacket,
    GuildActionPacket,
    FriendActionPacket,
    IgnoreActionPacket,
    MailActionPacket,
    SendMailPacket,
    TradeActionPacket,
    MarketActionPacket,
    GuildBankDepositPacket,
    GuildBankWithdrawPacket,
    GuildBankUpgradePacket,
    GuildBankSetAccessPacket,
    SubmitTextInputPacket,
    PluginActionPacket,
    PluginWindowClosedPacket,
    SetTrainingFocusPacket,
    FuelOfflineTrainingPacket,
    ClearOfflineTrainingFuelPacket,
    ToggleAfkTrainingPacket,
    LifeskillActionPacket,
    RequestRealmInfoPacket,
    RequestMapResyncPacket,
    SetPkModePacket,
    JumpToPacket,
    UnitOrderPacket,
    TipsControlPacket,
    ClientPluginMessagePacket,
    AdminSlashCommandPacket,
    RequestAdminCatalogPacket,
    AdminSaveMapPacket,
    AdminSaveItemPacket,
    AdminSaveNpcPacket,
    AdminSaveSpellPacket,
    AdminSaveShopPacket,
    AdminSaveResourcePacket,
    AdminSaveGamePacket,
    AdminSaveActionSkillPacket,
    AdminSaveWeaponSetPacket,
    AdminSetModulesPacket,
    AdminSaveClassPacket,
    AdminSaveRecipePacket,
    AdminSaveQuestPacket,
    AdminSaveEventPacket,
    AdminTestEventPacket,
    AdminSaveCommonEventPacket,
    AdminSaveAnimationPacket,
    AdminSaveTilesetPacket,
    AdminImportArtPacket
>;

} // namespace morgana::protocol::inline client_wire
