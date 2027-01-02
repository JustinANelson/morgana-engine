#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/protocol/PackedMap.hpp"

#include <stdexcept>
#include <string>
#include <variant>

namespace morgana::protocol {

namespace {

using namespace morgana::domain;
using nlohmann::json;

template <typename T>
void readReq(const json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it == j.end()) throw std::runtime_error(std::string("Missing required client packet field '") + key + "'");
    out = schema::fromJson<T>(*it);
}

template <typename T>
void readOpt(const json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it != j.end()) out = schema::fromJson<T>(*it);
}

template <typename T>
void readNullable(const json& j, const char* key, std::optional<T>& out) {
    auto it = j.find(key);
    if (it == j.end()) return;
    out = it->is_null() ? std::nullopt : std::optional<T>(schema::fromJson<T>(*it));
}

template <typename T>
json toJ(const T& v) { return schema::toJson(v); }

json encodeClient(const client_pkt::Unknown& p) {
    return {{"pkt", p.kWireType}, {"rawType", p.rawType}, {"rawPayload", p.rawPayload}};
}
json encodeClient(const client_pkt::Authenticate& p) {
    return {{"pkt", p.kWireType}, {"username", p.username}, {"password", p.password},
            {"registerIfNew", p.registerIfNew}, {"requestedClassId", p.requestedClassId},
            {"requestedSpriteId", p.requestedSpriteId}, {"protocolVersion", p.protocolVersion},
            {"capabilities", toJ(p.capabilities)}};
}
json encodeClient(const client_pkt::ResumeSession& p) {
    return {{"pkt", p.kWireType}, {"token", p.token}, {"protocolVersion", p.protocolVersion},
            {"capabilities", toJ(p.capabilities)}};
}
json encodeClient(const client_pkt::Ping& p) { return {{"pkt", p.kWireType}, {"clientTimestampMs", p.clientTimestampMs}}; }
json encodeClient(const client_pkt::RequestRealmInfo& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::RequestMapResync& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::RequestWorldMap& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::MoveInput& p) {
    return {{"pkt", p.kWireType}, {"direction", toJ(p.direction)}, {"mode", toJ(p.mode)},
            {"deltaPixelsX", p.deltaPixelsX}, {"deltaPixelsY", p.deltaPixelsY}, {"seq", p.seq}};
}
json encodeClient(const client_pkt::FaceDirection& p) { return {{"pkt", p.kWireType}, {"direction", toJ(p.direction)}}; }
json encodeClient(const client_pkt::Attack& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::CastSpell& p) {
    return {{"pkt", p.kWireType}, {"spellId", p.spellId}, {"targetEntityId", toJ(p.targetEntityId)},
            {"targetTileX", p.targetTileX}, {"targetTileY", p.targetTileY}};
}
json encodeClient(const client_pkt::CustomAction& p) { return {{"pkt", p.kWireType}, {"actionId", p.actionId}, {"params", toJ(p.params)}}; }
json encodeClient(const client_pkt::InteractFacing& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::PickupGroundItem& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::UseInventorySlot& p) { return {{"pkt", p.kWireType}, {"slotIndex", p.slotIndex}}; }
json encodeClient(const client_pkt::DropInventorySlot& p) { return {{"pkt", p.kWireType}, {"slotIndex", p.slotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::SwapInventorySlots& p) { return {{"pkt", p.kWireType}, {"fromSlot", p.fromSlot}, {"toSlot", p.toSlot}}; }
json encodeClient(const client_pkt::MergeGear& p) { return {{"pkt", p.kWireType}, {"targetSlotIndex", p.targetSlotIndex}, {"materialSlotIndex", p.materialSlotIndex}}; }
json encodeClient(const client_pkt::SortInventory& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::UnequipSlot& p) { return {{"pkt", p.kWireType}, {"slot", toJ(p.slot)}}; }
json encodeClient(const client_pkt::AllocateStatPoint& p) { return {{"pkt", p.kWireType}, {"attributeId", p.attributeId}}; }
json encodeClient(const client_pkt::SetPkMode& p) { return {{"pkt", p.kWireType}, {"mode", toJ(p.mode)}}; }
json encodeClient(const client_pkt::JumpTo& p) { return {{"pkt", p.kWireType}, {"targetX", p.targetX}, {"targetY", p.targetY}}; }
json encodeClient(const client_pkt::UnitOrder& p) {
    return {{"pkt", p.kWireType}, {"entityIds", toJ(p.entityIds)}, {"action", p.action},
            {"tileX", p.tileX}, {"tileY", p.tileY}, {"targetEntityId", p.targetEntityId}};
}
json encodeClient(const client_pkt::SetHotbarSlot& p) { return {{"pkt", p.kWireType}, {"hotbarIndex", p.hotbarIndex}, {"type", toJ(p.type)}, {"targetId", p.targetId}}; }
json encodeClient(const client_pkt::SendChat& p) { return {{"pkt", p.kWireType}, {"channel", toJ(p.channel)}, {"message", p.message}, {"targetPlayerName", p.targetPlayerName}}; }
json encodeClient(const client_pkt::ShopBuy& p) { return {{"pkt", p.kWireType}, {"shopId", p.shopId}, {"entryIndex", p.entryIndex}, {"quantity", p.quantity}}; }
json encodeClient(const client_pkt::ShopSell& p) { return {{"pkt", p.kWireType}, {"shopId", p.shopId}, {"inventorySlotIndex", p.inventorySlotIndex}, {"quantity", p.quantity}, {"slotIndices", toJ(p.slotIndices)}}; }
json encodeClient(const client_pkt::ShopBuyback& p) { return {{"pkt", p.kWireType}, {"shopId", p.shopId}, {"entryIndex", p.entryIndex}}; }
json encodeClient(const client_pkt::BankDeposit& p) { return {{"pkt", p.kWireType}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::BankWithdraw& p) { return {{"pkt", p.kWireType}, {"bankSlotIndex", p.bankSlotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::GuildBankDeposit& p) { return {{"pkt", p.kWireType}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}, {"tab", p.tab}}; }
json encodeClient(const client_pkt::GuildBankUpgrade& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::GuildBankWithdraw& p) { return {{"pkt", p.kWireType}, {"bankSlotIndex", p.bankSlotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::GuildBankSetAccess& p) { return {{"pkt", p.kWireType}, {"rank", p.rank}}; }
json encodeClient(const client_pkt::CraftRecipe& p) { return {{"pkt", p.kWireType}, {"recipeId", p.recipeId}}; }
json encodeClient(const client_pkt::SelectDialogueChoice& p) { return {{"pkt", p.kWireType}, {"eventId", p.eventId}, {"choiceIndex", p.choiceIndex}}; }
json encodeClient(const client_pkt::SubmitTextInput& p) { return {{"pkt", p.kWireType}, {"eventId", p.eventId}, {"value", p.value}, {"cancelled", p.cancelled}}; }
json encodeClient(const client_pkt::PartyAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"targetPlayerName", p.targetPlayerName}}; }
json encodeClient(const client_pkt::GuildAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"primaryArg", p.primaryArg}, {"secondaryArg", p.secondaryArg}}; }
json encodeClient(const client_pkt::SendMail& p) { return {{"pkt", p.kWireType}, {"recipientName", p.recipientName}, {"subject", p.subject}, {"body", p.body}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::MarketAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"listingId", p.listingId}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}, {"price", p.price}}; }
json encodeClient(const client_pkt::IgnoreAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"name", p.name}}; }
json encodeClient(const client_pkt::FriendAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"name", p.name}}; }
json encodeClient(const client_pkt::MailAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"mailId", p.mailId}}; }
json encodeClient(const client_pkt::TradeAction& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}, {"targetPlayerName", p.targetPlayerName}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::AdminSlashCommand& p) { return {{"pkt", p.kWireType}, {"commandLine", p.commandLine}}; }
json encodeClient(const client_pkt::RequestAdminCatalog& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::SaveMapDefinition& p) { return {{"pkt", p.kWireType}, {"map", PackedMap::pack(p.map)}}; }
json encodeClient(const client_pkt::SaveItemDefinition& p) { return {{"pkt", p.kWireType}, {"item", toJ(p.item)}}; }
json encodeClient(const client_pkt::SaveNpcDefinition& p) { return {{"pkt", p.kWireType}, {"npc", toJ(p.npc)}}; }
json encodeClient(const client_pkt::SaveSpellDefinition& p) { return {{"pkt", p.kWireType}, {"spell", toJ(p.spell)}}; }
json encodeClient(const client_pkt::SaveShopDefinition& p) { return {{"pkt", p.kWireType}, {"shop", toJ(p.shop)}}; }
json encodeClient(const client_pkt::SaveResourceDefinition& p) { return {{"pkt", p.kWireType}, {"resource", toJ(p.resource)}}; }
json encodeClient(const client_pkt::SaveGameDefinition& p) { return {{"pkt", p.kWireType}, {"game", toJ(p.game)}}; }
json encodeClient(const client_pkt::SaveActionSkillDefinition& p) { return {{"pkt", p.kWireType}, {"skill", toJ(p.skill)}}; }
json encodeClient(const client_pkt::SaveWeaponSetDefinition& p) { return {{"pkt", p.kWireType}, {"weaponSet", toJ(p.weaponSet)}}; }
json encodeClient(const client_pkt::SetModules& p) { return {{"pkt", p.kWireType}, {"disabled", toJ(p.disabled)}}; }
json encodeClient(const client_pkt::SaveClassDefinition& p) { return {{"pkt", p.kWireType}, {"classDefinition", toJ(p.classDefinition)}}; }
json encodeClient(const client_pkt::SaveRecipeDefinition& p) { return {{"pkt", p.kWireType}, {"recipe", toJ(p.recipe)}}; }
json encodeClient(const client_pkt::SaveQuestDefinition& p) { return {{"pkt", p.kWireType}, {"quest", toJ(p.quest)}}; }
json encodeClient(const client_pkt::SaveEventDefinition& p) { return {{"pkt", p.kWireType}, {"event", toJ(p.event)}}; }
json encodeClient(const client_pkt::TestEventCommands& p) { return {{"pkt", p.kWireType}, {"eventId", p.eventId}, {"commands", toJ(p.commands)}}; }
json encodeClient(const client_pkt::SaveCommonEventDefinition& p) { return {{"pkt", p.kWireType}, {"commonEvent", toJ(p.commonEvent)}}; }
json encodeClient(const client_pkt::SaveAnimationDefinition& p) { return {{"pkt", p.kWireType}, {"animation", toJ(p.animation)}}; }
json encodeClient(const client_pkt::SaveTilesetDefinition& p) { return {{"pkt", p.kWireType}, {"tileset", toJ(p.tileset)}}; }
json encodeClient(const client_pkt::ImportGameArt& p) { return {{"pkt", p.kWireType}, {"kind", toJ(p.kind)}, {"assetId", p.assetId}, {"pngBase64", p.pngBase64}}; }
json encodeClient(const client_pkt::TipsControl& p) { return {{"pkt", p.kWireType}, {"action", toJ(p.action)}}; }
json encodeClient(const client_pkt::PluginMessage& p) { return {{"pkt", p.kWireType}, {"channel", p.channel}, {"payload", toJ(p.payload)}}; }
json encodeClient(const client_pkt::PluginAction& p) { return {{"pkt", p.kWireType}, {"windowId", p.windowId}, {"buttonId", p.buttonId}, {"values", toJ(p.values)}}; }
json encodeClient(const client_pkt::PluginWindowClosed& p) { return {{"pkt", p.kWireType}, {"windowId", p.windowId}}; }
json encodeClient(const client_pkt::ChooseCharacter& p) { return {{"pkt", p.kWireType}, {"characterId", p.characterId}}; }
json encodeClient(const client_pkt::CreateCharacter& p) { return {{"pkt", p.kWireType}, {"name", p.name}, {"classId", p.classId}, {"spriteId", p.spriteId}, {"appearance", toJ(p.appearance)}}; }
json encodeClient(const client_pkt::UpdateAppearance& p) { return {{"pkt", p.kWireType}, {"appearance", toJ(p.appearance)}}; }
json encodeClient(const client_pkt::EquipUltimate& p) { return {{"pkt", p.kWireType}, {"skillId", p.skillId}}; }
json encodeClient(const client_pkt::DeleteCharacter& p) { return {{"pkt", p.kWireType}, {"characterId", p.characterId}, {"confirmName", p.confirmName}}; }
json encodeClient(const client_pkt::SetTrainingFocus& p) { return {{"pkt", p.kWireType}, {"focusKind", p.focusKind}, {"focusId", p.focusId}}; }
json encodeClient(const client_pkt::FuelOfflineTraining& p) { return {{"pkt", p.kWireType}, {"slotIndex", p.slotIndex}, {"amount", p.amount}}; }
json encodeClient(const client_pkt::ClearOfflineTrainingFuel& p) { return {{"pkt", p.kWireType}}; }
json encodeClient(const client_pkt::ToggleAfkTraining& p) { return {{"pkt", p.kWireType}, {"active", p.active}}; }
json encodeClient(const client_pkt::LifeskillAction& p) { return {{"pkt", p.kWireType}, {"action", p.action}, {"branchId", p.branchId}}; }

} // namespace

json clientPacketToJson(const ClientPacket& packet) {
    return std::visit([](const auto& p) { return encodeClient(p); }, packet);
}

ClientPacket clientPacketFromJson(const json& j) {
    if (!j.is_object()) throw std::runtime_error("Expected JSON object for ClientPacket");
    auto it = j.find("pkt");
    if (it == j.end() || !it->is_string()) {
        return client_pkt::Unknown{"unknown", j.dump()};
    }
    const std::string t = it->get<std::string>();
    namespace cp = client_pkt;

    if (t == cp::Unknown::kWireType) { cp::Unknown p; readOpt(j, "rawType", p.rawType); readOpt(j, "rawPayload", p.rawPayload); return p; }
    if (t == cp::Authenticate::kWireType) {
        cp::Authenticate p; readReq(j, "username", p.username); readReq(j, "password", p.password);
        readOpt(j, "registerIfNew", p.registerIfNew); readOpt(j, "requestedClassId", p.requestedClassId);
        readOpt(j, "requestedSpriteId", p.requestedSpriteId); readOpt(j, "protocolVersion", p.protocolVersion);
        readOpt(j, "capabilities", p.capabilities); return p;
    }
    if (t == cp::ResumeSession::kWireType) {
        cp::ResumeSession p; readReq(j, "token", p.token); readOpt(j, "protocolVersion", p.protocolVersion);
        readOpt(j, "capabilities", p.capabilities); return p;
    }
    if (t == cp::Ping::kWireType) { cp::Ping p; readReq(j, "clientTimestampMs", p.clientTimestampMs); return p; }
    if (t == cp::RequestRealmInfo::kWireType) return cp::RequestRealmInfo{};
    if (t == cp::RequestMapResync::kWireType) return cp::RequestMapResync{};
    if (t == cp::RequestWorldMap::kWireType) return cp::RequestWorldMap{};
    if (t == cp::MoveInput::kWireType) {
        cp::MoveInput p; readReq(j, "direction", p.direction); readOpt(j, "mode", p.mode);
        readOpt(j, "deltaPixelsX", p.deltaPixelsX); readOpt(j, "deltaPixelsY", p.deltaPixelsY); readOpt(j, "seq", p.seq); return p;
    }
    if (t == cp::FaceDirection::kWireType) { cp::FaceDirection p; readReq(j, "direction", p.direction); return p; }
    if (t == cp::Attack::kWireType) return cp::Attack{};
    if (t == cp::CastSpell::kWireType) {
        cp::CastSpell p; readReq(j, "spellId", p.spellId); readNullable(j, "targetEntityId", p.targetEntityId);
        readOpt(j, "targetTileX", p.targetTileX); readOpt(j, "targetTileY", p.targetTileY); return p;
    }
    if (t == cp::CustomAction::kWireType) { cp::CustomAction p; readReq(j, "actionId", p.actionId); readOpt(j, "params", p.params); return p; }
    if (t == cp::InteractFacing::kWireType) return cp::InteractFacing{};
    if (t == cp::PickupGroundItem::kWireType) return cp::PickupGroundItem{};
    if (t == cp::UseInventorySlot::kWireType) { cp::UseInventorySlot p; readReq(j, "slotIndex", p.slotIndex); return p; }
    if (t == cp::DropInventorySlot::kWireType) { cp::DropInventorySlot p; readReq(j, "slotIndex", p.slotIndex); readOpt(j, "amount", p.amount); return p; }
    if (t == cp::SwapInventorySlots::kWireType) { cp::SwapInventorySlots p; readReq(j, "fromSlot", p.fromSlot); readReq(j, "toSlot", p.toSlot); return p; }
    if (t == cp::MergeGear::kWireType) { cp::MergeGear p; readReq(j, "targetSlotIndex", p.targetSlotIndex); readReq(j, "materialSlotIndex", p.materialSlotIndex); return p; }
    if (t == cp::SortInventory::kWireType) return cp::SortInventory{};
    if (t == cp::UnequipSlot::kWireType) { cp::UnequipSlot p; readReq(j, "slot", p.slot); return p; }
    if (t == cp::AllocateStatPoint::kWireType) { cp::AllocateStatPoint p; readReq(j, "attributeId", p.attributeId); return p; }
    if (t == cp::SetPkMode::kWireType) { cp::SetPkMode p; readReq(j, "mode", p.mode); return p; }
    if (t == cp::JumpTo::kWireType) { cp::JumpTo p; readReq(j, "targetX", p.targetX); readReq(j, "targetY", p.targetY); return p; }
    if (t == cp::UnitOrder::kWireType) {
        cp::UnitOrder p; readReq(j, "entityIds", p.entityIds); readOpt(j, "action", p.action);
        readOpt(j, "tileX", p.tileX); readOpt(j, "tileY", p.tileY); readOpt(j, "targetEntityId", p.targetEntityId); return p;
    }
    if (t == cp::SetHotbarSlot::kWireType) { cp::SetHotbarSlot p; readReq(j, "hotbarIndex", p.hotbarIndex); readReq(j, "type", p.type); readReq(j, "targetId", p.targetId); return p; }
    if (t == cp::SendChat::kWireType) { cp::SendChat p; readOpt(j, "channel", p.channel); readReq(j, "message", p.message); readOpt(j, "targetPlayerName", p.targetPlayerName); return p; }
    if (t == cp::ShopBuy::kWireType) { cp::ShopBuy p; readReq(j, "shopId", p.shopId); readReq(j, "entryIndex", p.entryIndex); readOpt(j, "quantity", p.quantity); return p; }
    if (t == cp::ShopSell::kWireType) { cp::ShopSell p; readReq(j, "shopId", p.shopId); readOpt(j, "inventorySlotIndex", p.inventorySlotIndex); readOpt(j, "quantity", p.quantity); readOpt(j, "slotIndices", p.slotIndices); return p; }
    if (t == cp::ShopBuyback::kWireType) { cp::ShopBuyback p; readReq(j, "shopId", p.shopId); readReq(j, "entryIndex", p.entryIndex); return p; }
    if (t == cp::BankDeposit::kWireType) { cp::BankDeposit p; readReq(j, "inventorySlotIndex", p.inventorySlotIndex); readOpt(j, "amount", p.amount); return p; }
    if (t == cp::BankWithdraw::kWireType) { cp::BankWithdraw p; readReq(j, "bankSlotIndex", p.bankSlotIndex); readOpt(j, "amount", p.amount); return p; }
    if (t == cp::GuildBankDeposit::kWireType) { cp::GuildBankDeposit p; readReq(j, "inventorySlotIndex", p.inventorySlotIndex); readOpt(j, "amount", p.amount); readOpt(j, "tab", p.tab); return p; }
    if (t == cp::GuildBankUpgrade::kWireType) return cp::GuildBankUpgrade{};
    if (t == cp::GuildBankWithdraw::kWireType) { cp::GuildBankWithdraw p; readReq(j, "bankSlotIndex", p.bankSlotIndex); readOpt(j, "amount", p.amount); return p; }
    if (t == cp::GuildBankSetAccess::kWireType) { cp::GuildBankSetAccess p; readReq(j, "rank", p.rank); return p; }
    if (t == cp::CraftRecipe::kWireType) { cp::CraftRecipe p; readReq(j, "recipeId", p.recipeId); return p; }
    if (t == cp::SelectDialogueChoice::kWireType) { cp::SelectDialogueChoice p; readReq(j, "eventId", p.eventId); readReq(j, "choiceIndex", p.choiceIndex); return p; }
    if (t == cp::SubmitTextInput::kWireType) { cp::SubmitTextInput p; readReq(j, "eventId", p.eventId); readOpt(j, "value", p.value); readOpt(j, "cancelled", p.cancelled); return p; }
    if (t == cp::PartyAction::kWireType) { cp::PartyAction p; readReq(j, "action", p.action); readOpt(j, "targetPlayerName", p.targetPlayerName); return p; }
    if (t == cp::GuildAction::kWireType) { cp::GuildAction p; readReq(j, "action", p.action); readOpt(j, "primaryArg", p.primaryArg); readOpt(j, "secondaryArg", p.secondaryArg); return p; }
    if (t == cp::SendMail::kWireType) {
        cp::SendMail p; readReq(j, "recipientName", p.recipientName); readReq(j, "subject", p.subject);
        readOpt(j, "body", p.body); readOpt(j, "inventorySlotIndex", p.inventorySlotIndex); readOpt(j, "amount", p.amount); return p;
    }
    if (t == cp::MarketAction::kWireType) {
        cp::MarketAction p; readReq(j, "action", p.action); readOpt(j, "listingId", p.listingId);
        readOpt(j, "inventorySlotIndex", p.inventorySlotIndex); readOpt(j, "amount", p.amount); readOpt(j, "price", p.price); return p;
    }
    if (t == cp::IgnoreAction::kWireType) { cp::IgnoreAction p; readReq(j, "action", p.action); readOpt(j, "name", p.name); return p; }
    if (t == cp::FriendAction::kWireType) { cp::FriendAction p; readReq(j, "action", p.action); readOpt(j, "name", p.name); return p; }
    if (t == cp::MailAction::kWireType) { cp::MailAction p; readReq(j, "action", p.action); readOpt(j, "mailId", p.mailId); return p; }
    if (t == cp::TradeAction::kWireType) {
        cp::TradeAction p; readReq(j, "action", p.action); readOpt(j, "targetPlayerName", p.targetPlayerName);
        readOpt(j, "inventorySlotIndex", p.inventorySlotIndex); readOpt(j, "amount", p.amount); return p;
    }
    if (t == cp::AdminSlashCommand::kWireType) { cp::AdminSlashCommand p; readReq(j, "commandLine", p.commandLine); return p; }
    if (t == cp::RequestAdminCatalog::kWireType) return cp::RequestAdminCatalog{};
    if (t == cp::SaveMapDefinition::kWireType) {
        auto mit = j.find("map");
        if (mit == j.end()) throw std::runtime_error("Missing required client packet field 'map'");
        return cp::SaveMapDefinition{PackedMap::unpack(*mit)};
    }
    if (t == cp::SaveItemDefinition::kWireType) { cp::SaveItemDefinition p; readReq(j, "item", p.item); return p; }
    if (t == cp::SaveNpcDefinition::kWireType) { cp::SaveNpcDefinition p; readReq(j, "npc", p.npc); return p; }
    if (t == cp::SaveSpellDefinition::kWireType) { cp::SaveSpellDefinition p; readReq(j, "spell", p.spell); return p; }
    if (t == cp::SaveShopDefinition::kWireType) { cp::SaveShopDefinition p; readReq(j, "shop", p.shop); return p; }
    if (t == cp::SaveResourceDefinition::kWireType) { cp::SaveResourceDefinition p; readReq(j, "resource", p.resource); return p; }
    if (t == cp::SaveGameDefinition::kWireType) { cp::SaveGameDefinition p; readReq(j, "game", p.game); return p; }
    if (t == cp::SaveActionSkillDefinition::kWireType) { cp::SaveActionSkillDefinition p; readReq(j, "skill", p.skill); return p; }
    if (t == cp::SaveWeaponSetDefinition::kWireType) { cp::SaveWeaponSetDefinition p; readReq(j, "weaponSet", p.weaponSet); return p; }
    if (t == cp::SetModules::kWireType) { cp::SetModules p; readReq(j, "disabled", p.disabled); return p; }
    if (t == cp::SaveClassDefinition::kWireType) { cp::SaveClassDefinition p; readReq(j, "classDefinition", p.classDefinition); return p; }
    if (t == cp::SaveRecipeDefinition::kWireType) { cp::SaveRecipeDefinition p; readReq(j, "recipe", p.recipe); return p; }
    if (t == cp::SaveQuestDefinition::kWireType) { cp::SaveQuestDefinition p; readReq(j, "quest", p.quest); return p; }
    if (t == cp::SaveEventDefinition::kWireType) { cp::SaveEventDefinition p; readReq(j, "event", p.event); return p; }
    if (t == cp::TestEventCommands::kWireType) { cp::TestEventCommands p; readReq(j, "eventId", p.eventId); readReq(j, "commands", p.commands); return p; }
    if (t == cp::SaveCommonEventDefinition::kWireType) { cp::SaveCommonEventDefinition p; readReq(j, "commonEvent", p.commonEvent); return p; }
    if (t == cp::SaveAnimationDefinition::kWireType) { cp::SaveAnimationDefinition p; readReq(j, "animation", p.animation); return p; }
    if (t == cp::SaveTilesetDefinition::kWireType) { cp::SaveTilesetDefinition p; readReq(j, "tileset", p.tileset); return p; }
    if (t == cp::ImportGameArt::kWireType) { cp::ImportGameArt p; readReq(j, "kind", p.kind); readReq(j, "assetId", p.assetId); readReq(j, "pngBase64", p.pngBase64); return p; }
    if (t == cp::TipsControl::kWireType) { cp::TipsControl p; readReq(j, "action", p.action); return p; }
    if (t == cp::PluginMessage::kWireType) { cp::PluginMessage p; readReq(j, "channel", p.channel); readOpt(j, "payload", p.payload); return p; }
    if (t == cp::PluginAction::kWireType) { cp::PluginAction p; readReq(j, "windowId", p.windowId); readReq(j, "buttonId", p.buttonId); readOpt(j, "values", p.values); return p; }
    if (t == cp::PluginWindowClosed::kWireType) { cp::PluginWindowClosed p; readReq(j, "windowId", p.windowId); return p; }
    if (t == cp::ChooseCharacter::kWireType) { cp::ChooseCharacter p; readReq(j, "characterId", p.characterId); return p; }
    if (t == cp::CreateCharacter::kWireType) {
        cp::CreateCharacter p; readReq(j, "name", p.name); readOpt(j, "classId", p.classId);
        readOpt(j, "spriteId", p.spriteId); readNullable(j, "appearance", p.appearance); return p;
    }
    if (t == cp::UpdateAppearance::kWireType) { cp::UpdateAppearance p; readReq(j, "appearance", p.appearance); return p; }
    if (t == cp::EquipUltimate::kWireType) { cp::EquipUltimate p; readReq(j, "skillId", p.skillId); return p; }
    if (t == cp::DeleteCharacter::kWireType) { cp::DeleteCharacter p; readReq(j, "characterId", p.characterId); readReq(j, "confirmName", p.confirmName); return p; }
    if (t == cp::SetTrainingFocus::kWireType) { cp::SetTrainingFocus p; readReq(j, "focusKind", p.focusKind); readReq(j, "focusId", p.focusId); return p; }
    if (t == cp::FuelOfflineTraining::kWireType) { cp::FuelOfflineTraining p; readReq(j, "slotIndex", p.slotIndex); readOpt(j, "amount", p.amount); return p; }
    if (t == cp::ClearOfflineTrainingFuel::kWireType) return cp::ClearOfflineTrainingFuel{};
    if (t == cp::ToggleAfkTraining::kWireType) { cp::ToggleAfkTraining p; readReq(j, "active", p.active); return p; }
    if (t == cp::LifeskillAction::kWireType) { cp::LifeskillAction p; readReq(j, "action", p.action); readReq(j, "branchId", p.branchId); return p; }

    return cp::Unknown{t, j.dump()};
}

} // namespace morgana::protocol
