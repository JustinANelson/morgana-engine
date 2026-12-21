#include "protocol/Packets.hpp"

#include <algorithm>

namespace morgana::protocol {

std::string toString(Direction d) {
    switch (d) {
        case Direction::DOWN: return "DOWN";
        case Direction::LEFT: return "LEFT";
        case Direction::RIGHT: return "RIGHT";
        case Direction::UP: return "UP";
        case Direction::UP_LEFT: return "UP_LEFT";
        case Direction::UP_RIGHT: return "UP_RIGHT";
        case Direction::DOWN_LEFT: return "DOWN_LEFT";
        case Direction::DOWN_RIGHT: return "DOWN_RIGHT";
    }
    return "DOWN";
}

Direction directionFromString(const std::string& s) {
    if (s == "LEFT") return Direction::LEFT;
    if (s == "RIGHT") return Direction::RIGHT;
    if (s == "UP") return Direction::UP;
    if (s == "UP_LEFT") return Direction::UP_LEFT;
    if (s == "UP_RIGHT") return Direction::UP_RIGHT;
    if (s == "DOWN_LEFT") return Direction::DOWN_LEFT;
    if (s == "DOWN_RIGHT") return Direction::DOWN_RIGHT;
    return Direction::DOWN;
}

Direction primaryCardinal(Direction d) {
    switch (d) {
        case Direction::UP_LEFT:
        case Direction::UP_RIGHT:
            return Direction::UP;
        case Direction::DOWN_LEFT:
        case Direction::DOWN_RIGHT:
            return Direction::DOWN;
        default:
            return d;
    }
}

std::string toString(PaperdollSlot s) {
    switch (s) {
        case PaperdollSlot::MOUNT: return "MOUNT";
        case PaperdollSlot::BACK: return "BACK";
        case PaperdollSlot::BODY: return "BODY";
        case PaperdollSlot::EYES: return "EYES";
        case PaperdollSlot::FEET: return "FEET";
        case PaperdollSlot::LEGS: return "LEGS";
        case PaperdollSlot::TORSO: return "TORSO";
        case PaperdollSlot::HANDS: return "HANDS";
        case PaperdollSlot::HAIR: return "HAIR";
        case PaperdollSlot::ACCESSORY: return "ACCESSORY";
        case PaperdollSlot::HEAD: return "HEAD";
        case PaperdollSlot::OFF_HAND: return "OFF_HAND";
        case PaperdollSlot::MAIN_HAND: return "MAIN_HAND";
        case PaperdollSlot::TOOL: return "TOOL";
    }
    return "BODY";
}

PaperdollSlot paperdollSlotFromString(const std::string& s) {
    if (s == "MOUNT") return PaperdollSlot::MOUNT;
    if (s == "BACK") return PaperdollSlot::BACK;
    if (s == "EYES") return PaperdollSlot::EYES;
    if (s == "FEET") return PaperdollSlot::FEET;
    if (s == "LEGS") return PaperdollSlot::LEGS;
    if (s == "TORSO") return PaperdollSlot::TORSO;
    if (s == "HANDS") return PaperdollSlot::HANDS;
    if (s == "HAIR") return PaperdollSlot::HAIR;
    if (s == "ACCESSORY") return PaperdollSlot::ACCESSORY;
    if (s == "HEAD") return PaperdollSlot::HEAD;
    if (s == "OFF_HAND") return PaperdollSlot::OFF_HAND;
    if (s == "MAIN_HAND") return PaperdollSlot::MAIN_HAND;
    if (s == "TOOL") return PaperdollSlot::TOOL;
    return PaperdollSlot::BODY;
}

// ---- CharacterAppearanceCatalog ----

CharacterAppearanceChoice CharacterAppearanceCatalog::defaultChoice() const {
    return CharacterAppearanceChoice{
        skinTones.empty() ? "" : skinTones.front().id,
        hairStyles.empty() ? "" : hairStyles.front().id,
        hairColors.empty() ? "" : hairColors.front().id,
        shirtStyles.empty() ? "" : shirtStyles.front().id,
        shirtColors.empty() ? "" : shirtColors.front().id,
        pantsStyles.empty() ? "" : pantsStyles.front().id,
        pantsColors.empty() ? "" : pantsColors.front().id,
        eyeColors.empty() ? "" : eyeColors.front().id
    };
}

CharacterAppearanceChoice CharacterAppearanceCatalog::normalize(const CharacterAppearanceChoice& c) const {
    auto pickColor = [](const std::vector<AppearanceColorOption>& list, const std::string& id) -> std::string {
        for (const auto& o : list) if (o.id == id) return o.id;
        return list.empty() ? "" : list.front().id;
    };
    auto pickLayer = [](const std::vector<AppearanceLayerOption>& list, const std::string& id) -> std::string {
        for (const auto& o : list) if (o.id == id) return o.id;
        return list.empty() ? "" : list.front().id;
    };
    return CharacterAppearanceChoice{
        pickColor(skinTones, c.skinColorId),
        pickLayer(hairStyles, c.hairStyleId),
        pickColor(hairColors, c.hairColorId),
        pickLayer(shirtStyles, c.shirtStyleId),
        pickColor(shirtColors, c.shirtColorId),
        pickLayer(pantsStyles, c.pantsStyleId),
        pickColor(pantsColors, c.pantsColorId),
        pickColor(eyeColors, c.eyeColorId)
    };
}

std::vector<PaperdollLayer> CharacterAppearanceCatalog::resolveBaseLayers(
    const std::optional<CharacterAppearanceChoice>& choice
) const {
    const auto norm = choice.has_value() ? normalize(*choice) : defaultChoice();
    std::vector<PaperdollLayer> out;

    auto findColorHex = [](const std::vector<AppearanceColorOption>& list, const std::string& id) -> std::optional<std::string> {
        for (const auto& o : list) if (o.id == id) return o.hex;
        return std::nullopt;
    };
    auto findLayerSprite = [](const std::vector<AppearanceLayerOption>& list, const std::string& id) -> int {
        for (const auto& o : list) if (o.id == id) return o.spriteId;
        return 0;
    };

    if (bodySpriteId > 0) {
        out.push_back(PaperdollLayer{PaperdollSlot::BODY, bodySpriteId, findColorHex(skinTones, norm.skinColorId), {}, false});
    }
    if (eyeSpriteId > 0) {
        out.push_back(PaperdollLayer{PaperdollSlot::EYES, eyeSpriteId, findColorHex(eyeColors, norm.eyeColorId), {}, false});
    }
    if (int pantsId = findLayerSprite(pantsStyles, norm.pantsStyleId); pantsId > 0) {
        out.push_back(PaperdollLayer{PaperdollSlot::LEGS, pantsId, findColorHex(pantsColors, norm.pantsColorId), {}, false});
    }
    if (int shirtId = findLayerSprite(shirtStyles, norm.shirtStyleId); shirtId > 0) {
        out.push_back(PaperdollLayer{PaperdollSlot::TORSO, shirtId, findColorHex(shirtColors, norm.shirtColorId), {}, false});
    }
    if (int hairId = findLayerSprite(hairStyles, norm.hairStyleId); hairId > 0) {
        out.push_back(PaperdollLayer{PaperdollSlot::HAIR, hairId, findColorHex(hairColors, norm.hairColorId), {}, false});
    }
    return out;
}

// ---- JSON Serialization ----

static void from_json_color(const nlohmann::json& j, AppearanceColorOption& o) {
    o.id = j.value("id", "");
    o.name = j.value("name", "");
    o.hex = j.value("hex", "#ffffff");
}

static void from_json_layer(const nlohmann::json& j, AppearanceLayerOption& o) {
    o.id = j.value("id", "");
    o.name = j.value("name", "");
    o.spriteId = j.value("spriteId", 0);
}

void from_json(const nlohmann::json& j, CharacterAppearanceChoice& out) {
    out.skinColorId = j.value("skinColorId", "");
    out.hairStyleId = j.value("hairStyleId", "");
    out.hairColorId = j.value("hairColorId", "");
    out.shirtStyleId = j.value("shirtStyleId", "");
    out.shirtColorId = j.value("shirtColorId", "");
    out.pantsStyleId = j.value("pantsStyleId", "");
    out.pantsColorId = j.value("pantsColorId", "");
    out.eyeColorId = j.value("eyeColorId", "");
}

void to_json(nlohmann::json& j, const CharacterAppearanceChoice& in) {
    j = nlohmann::json{
        {"skinColorId", in.skinColorId},
        {"hairStyleId", in.hairStyleId},
        {"hairColorId", in.hairColorId},
        {"shirtStyleId", in.shirtStyleId},
        {"shirtColorId", in.shirtColorId},
        {"pantsStyleId", in.pantsStyleId},
        {"pantsColorId", in.pantsColorId},
        {"eyeColorId", in.eyeColorId}
    };
}

void from_json(const nlohmann::json& j, CharacterAppearanceCatalog& out) {
    out.bodySpriteId = j.value("bodySpriteId", 0);
    out.eyeSpriteId = j.value("eyeSpriteId", 0);
    auto readColors = [&](const char* key, std::vector<AppearanceColorOption>& dst) {
        dst.clear();
        if (j.contains(key) && j[key].is_array()) {
            for (const auto& item : j[key]) {
                AppearanceColorOption opt;
                from_json_color(item, opt);
                dst.push_back(std::move(opt));
            }
        }
    };
    auto readLayers = [&](const char* key, std::vector<AppearanceLayerOption>& dst) {
        dst.clear();
        if (j.contains(key) && j[key].is_array()) {
            for (const auto& item : j[key]) {
                AppearanceLayerOption opt;
                from_json_layer(item, opt);
                dst.push_back(std::move(opt));
            }
        }
    };
    readColors("skinTones", out.skinTones);
    readColors("eyeColors", out.eyeColors);
    readLayers("hairStyles", out.hairStyles);
    readColors("hairColors", out.hairColors);
    readLayers("shirtStyles", out.shirtStyles);
    readColors("shirtColors", out.shirtColors);
    readLayers("pantsStyles", out.pantsStyles);
    readColors("pantsColors", out.pantsColors);
}

std::string encodeClientJson(const ClientPacket& packet) {
    nlohmann::json j = std::visit([](const auto& p) -> nlohmann::json {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, AuthenticatePacket>) {
            return {
                {"pkt", "c_auth"},
                {"username", p.username},
                {"password", p.password},
                {"registerIfNew", p.registerIfNew},
                {"requestedClassId", p.requestedClassId},
                {"requestedSpriteId", p.requestedSpriteId},
                {"protocolVersion", p.protocolVersion},
                {"capabilities", p.capabilities}
            };
        } else if constexpr (std::is_same_v<T, ResumeSessionPacket>) {
            return {
                {"pkt", "c_resume"},
                {"token", p.token},
                {"protocolVersion", p.protocolVersion},
                {"capabilities", p.capabilities}
            };
        } else if constexpr (std::is_same_v<T, ChooseCharacterPacket>) {
            return {{"pkt", "c_choose_character"}, {"characterId", p.characterId}};
        } else if constexpr (std::is_same_v<T, CreateCharacterPacket>) {
            nlohmann::json obj = {
                {"pkt", "c_create_character"},
                {"name", p.name},
                {"classId", p.classId},
                {"spriteId", p.spriteId}
            };
            if (p.appearance.has_value()) obj["appearance"] = *p.appearance;
            return obj;
        } else if constexpr (std::is_same_v<T, DeleteCharacterPacket>) {
            return {{"pkt", "c_delete_character"}, {"characterId", p.characterId}, {"confirmName", p.confirmName}};
        } else if constexpr (std::is_same_v<T, UpdateAppearancePacket>) {
            return {{"pkt", "c_update_appearance"}, {"appearance", p.appearance}};
        } else if constexpr (std::is_same_v<T, EquipUltimatePacket>) {
            return {{"pkt", "c_equip_ultimate"}, {"skillId", p.skillId}};
        } else if constexpr (std::is_same_v<T, MoveInputPacket>) {
            return {
                {"pkt", "c_move"},
                {"direction", toString(p.direction)},
                {"mode", p.mode == MovementMode::SUB_TILE ? "SUB_TILE" : "GRID_LOCKED"},
                {"deltaPixelsX", p.deltaPixelsX},
                {"deltaPixelsY", p.deltaPixelsY},
                {"seq", p.seq}
            };
        } else if constexpr (std::is_same_v<T, FaceDirectionPacket>) {
            return {{"pkt", "c_face"}, {"direction", toString(p.direction)}};
        } else if constexpr (std::is_same_v<T, AttackPacket>) {
            return {{"pkt", "c_attack"}};
        } else if constexpr (std::is_same_v<T, InteractPacket>) {
            return {{"pkt", "c_interact"}};
        } else if constexpr (std::is_same_v<T, PickupPacket>) {
            return {{"pkt", "c_pickup"}};
        } else if constexpr (std::is_same_v<T, UseInventorySlotPacket>) {
            return {{"pkt", "c_use_slot"}, {"slotIndex", p.slotIndex}};
        } else if constexpr (std::is_same_v<T, DropInventorySlotPacket>) {
            return {{"pkt", "c_drop_slot"}, {"slotIndex", p.slotIndex}, {"amount", p.amount}};
        } else if constexpr (std::is_same_v<T, SortInventoryPacket>) {
            return {{"pkt", "c_sort_inventory"}};
        } else if constexpr (std::is_same_v<T, UnequipSlotPacket>) {
            return {{"pkt", "c_unequip"}, {"slot", p.slot}};
        } else if constexpr (std::is_same_v<T, AllocateStatPointPacket>) {
            return {{"pkt", "c_alloc_stat"}, {"attributeId", p.attributeId}};
        } else if constexpr (std::is_same_v<T, ShopBuyPacket>) {
            return {{"pkt", "c_shop_buy"}, {"shopId", p.shopId}, {"entryIndex", p.entryIndex}, {"quantity", p.quantity}};
        } else if constexpr (std::is_same_v<T, ShopSellPacket>) {
            return {{"pkt", "c_shop_sell"}, {"shopId", p.shopId}, {"inventorySlotIndex", p.inventorySlotIndex}, {"quantity", p.quantity}};
        } else if constexpr (std::is_same_v<T, CastSpellPacket>) {
            nlohmann::json obj = {
                {"pkt", "c_cast"},
                {"spellId", p.spellId},
                {"targetTileX", p.targetTileX},
                {"targetTileY", p.targetTileY}
            };
            if (!p.targetEntityId.empty()) obj["targetEntityId"] = p.targetEntityId;
            return obj;
        } else if constexpr (std::is_same_v<T, CraftRecipePacket>) {
            return {{"pkt", "c_craft"}, {"recipeId", p.recipeId}};
        } else if constexpr (std::is_same_v<T, BankDepositPacket>) {
            return {{"pkt", "c_bank_deposit"}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}};
        } else if constexpr (std::is_same_v<T, BankWithdrawPacket>) {
            return {{"pkt", "c_bank_withdraw"}, {"bankSlotIndex", p.bankSlotIndex}, {"amount", p.amount}};
        } else if constexpr (std::is_same_v<T, SetHotbarSlotPacket>) {
            return {{"pkt", "c_hotbar"}, {"hotbarIndex", p.hotbarIndex}, {"type", p.type}, {"targetId", p.targetId}};
        } else if constexpr (std::is_same_v<T, ShopBuybackPacket>) {
            return {{"pkt", "c_shop_buyback"}, {"shopId", p.shopId}, {"entryIndex", p.entryIndex}};
        } else if constexpr (std::is_same_v<T, SwapInventorySlotsPacket>) {
            return {{"pkt", "c_swap_slots"}, {"fromSlot", p.fromSlot}, {"toSlot", p.toSlot}};
        } else if constexpr (std::is_same_v<T, MergeGearPacket>) {
            return {{"pkt", "c_merge_gear"}, {"targetSlotIndex", p.targetSlotIndex}, {"materialSlotIndex", p.materialSlotIndex}};
        } else if constexpr (std::is_same_v<T, SelectDialogueChoicePacket>) {
            return {{"pkt", "c_dialogue_choice"}, {"eventId", p.eventId}, {"choiceIndex", p.choiceIndex}};
        } else if constexpr (std::is_same_v<T, SendChatPacket>) {
            return {{"pkt", "c_chat"}, {"channel", p.channel}, {"message", p.message}};
        } else if constexpr (std::is_same_v<T, RequestWorldMapPacket>) {
            return {{"pkt", "c_world_map"}};
        } else if constexpr (std::is_same_v<T, CustomActionPacket>) {
            return {{"pkt", "c_action"}, {"actionId", p.actionId}, {"params", p.params}};
        } else if constexpr (std::is_same_v<T, PartyActionPacket>) {
            nlohmann::json obj = {{"pkt", "c_party"}, {"action", p.action}};
            if (!p.targetPlayerName.empty()) obj["targetPlayerName"] = p.targetPlayerName;
            return obj;
        } else if constexpr (std::is_same_v<T, GuildActionPacket>) {
            nlohmann::json obj = {{"pkt", "c_guild"}, {"action", p.action}};
            if (!p.primaryArg.empty()) obj["primaryArg"] = p.primaryArg;
            if (!p.secondaryArg.empty()) obj["secondaryArg"] = p.secondaryArg;
            return obj;
        } else if constexpr (std::is_same_v<T, FriendActionPacket>) {
            nlohmann::json obj = {{"pkt", "c_friend"}, {"action", p.action}};
            if (!p.name.empty()) obj["name"] = p.name;
            return obj;
        } else if constexpr (std::is_same_v<T, IgnoreActionPacket>) {
            nlohmann::json obj = {{"pkt", "c_ignore"}, {"action", p.action}};
            if (!p.name.empty()) obj["name"] = p.name;
            return obj;
        } else if constexpr (std::is_same_v<T, MailActionPacket>) {
            nlohmann::json obj = {{"pkt", "c_mail"}, {"action", p.action}};
            if (!p.mailId.empty()) obj["mailId"] = p.mailId;
            return obj;
        } else if constexpr (std::is_same_v<T, SendMailPacket>) {
            return {
                {"pkt", "c_mail_send"},
                {"recipientName", p.recipientName},
                {"subject", p.subject},
                {"body", p.body},
                {"inventorySlotIndex", p.inventorySlotIndex},
                {"amount", p.amount}
            };
        } else if constexpr (std::is_same_v<T, TradeActionPacket>) {
            nlohmann::json obj = {
                {"pkt", "c_trade"},
                {"action", p.action},
                {"inventorySlotIndex", p.inventorySlotIndex},
                {"amount", p.amount}
            };
            if (!p.targetPlayerName.empty()) obj["targetPlayerName"] = p.targetPlayerName;
            return obj;
        } else if constexpr (std::is_same_v<T, MarketActionPacket>) {
            nlohmann::json obj = {
                {"pkt", "c_market"},
                {"action", p.action},
                {"inventorySlotIndex", p.inventorySlotIndex},
                {"amount", p.amount},
                {"price", p.price}
            };
            if (!p.listingId.empty()) obj["listingId"] = p.listingId;
            return obj;
        } else if constexpr (std::is_same_v<T, GuildBankDepositPacket>) {
            return {{"pkt", "c_guild_bank_deposit"}, {"inventorySlotIndex", p.inventorySlotIndex}, {"amount", p.amount}, {"tab", p.tab}};
        } else if constexpr (std::is_same_v<T, GuildBankWithdrawPacket>) {
            return {{"pkt", "c_guild_bank_withdraw"}, {"bankSlotIndex", p.bankSlotIndex}, {"amount", p.amount}};
        } else if constexpr (std::is_same_v<T, GuildBankUpgradePacket>) {
            return {{"pkt", "c_guild_bank_upgrade"}};
        } else if constexpr (std::is_same_v<T, GuildBankSetAccessPacket>) {
            return {{"pkt", "c_guild_bank_access"}, {"rank", p.rank}};
        } else if constexpr (std::is_same_v<T, SubmitTextInputPacket>) {
            return {{"pkt", "c_text_input"}, {"eventId", p.eventId}, {"value", p.value}, {"cancelled", p.cancelled}};
        } else if constexpr (std::is_same_v<T, PluginActionPacket>) {
            return {{"pkt", "c_plugin_action"}, {"windowId", p.windowId}, {"buttonId", p.buttonId}, {"values", p.values}};
        } else if constexpr (std::is_same_v<T, PluginWindowClosedPacket>) {
            return {{"pkt", "c_plugin_window_closed"}, {"windowId", p.windowId}};
        } else if constexpr (std::is_same_v<T, SetTrainingFocusPacket>) {
            return {{"pkt", "c_training_focus"}, {"focusKind", p.focusKind}, {"focusId", p.focusId}};
        } else if constexpr (std::is_same_v<T, FuelOfflineTrainingPacket>) {
            return {{"pkt", "c_training_fuel"}, {"slotIndex", p.slotIndex}, {"amount", p.amount}};
        } else if constexpr (std::is_same_v<T, ClearOfflineTrainingFuelPacket>) {
            return {{"pkt", "c_training_clear"}};
        } else if constexpr (std::is_same_v<T, ToggleAfkTrainingPacket>) {
            return {{"pkt", "c_training_afk"}, {"active", p.active}};
        } else if constexpr (std::is_same_v<T, LifeskillActionPacket>) {
            return {{"pkt", "c_lifeskill_action"}, {"action", p.action}, {"branchId", p.branchId}};
        } else if constexpr (std::is_same_v<T, RequestRealmInfoPacket>) {
            return {{"pkt", "c_realm_info"}};
        } else if constexpr (std::is_same_v<T, RequestMapResyncPacket>) {
            return {{"pkt", "c_map_resync"}};
        } else if constexpr (std::is_same_v<T, SetPkModePacket>) {
            return {{"pkt", "c_set_pk_mode"}, {"mode", p.mode}};
        } else if constexpr (std::is_same_v<T, JumpToPacket>) {
            return {{"pkt", "c_jump_to"}, {"targetX", p.targetX}, {"targetY", p.targetY}};
        } else if constexpr (std::is_same_v<T, TipsControlPacket>) {
            return {{"pkt", "c_tips"}, {"action", p.action}};
        } else if constexpr (std::is_same_v<T, ClientPluginMessagePacket>) {
            return {{"pkt", "c_plugin_msg"}, {"channel", p.channel}, {"payload", p.payload}};
        } else if constexpr (std::is_same_v<T, AdminSlashCommandPacket>) {
            return {{"pkt", "c_admin_cmd"}, {"commandLine", p.commandLine}};
        } else if constexpr (std::is_same_v<T, RequestAdminCatalogPacket>) {
            return {{"pkt", "c_admin_req_catalog"}};
        } else if constexpr (std::is_same_v<T, AdminSaveMapPacket>) {
            return {{"pkt", "c_admin_save_map"}, {"map", p.map}};
        } else if constexpr (std::is_same_v<T, AdminSaveItemPacket>) {
            return {{"pkt", "c_admin_save_item"}, {"item", p.item}};
        } else if constexpr (std::is_same_v<T, AdminSaveNpcPacket>) {
            return {{"pkt", "c_admin_save_npc"}, {"npc", p.npc}};
        } else if constexpr (std::is_same_v<T, AdminSaveSpellPacket>) {
            return {{"pkt", "c_admin_save_spell"}, {"spell", p.spell}};
        } else if constexpr (std::is_same_v<T, AdminSaveShopPacket>) {
            return {{"pkt", "c_admin_save_shop"}, {"shop", p.shop}};
        } else if constexpr (std::is_same_v<T, AdminSaveResourcePacket>) {
            return {{"pkt", "c_admin_save_resource"}, {"resource", p.resource}};
        } else if constexpr (std::is_same_v<T, AdminSaveGamePacket>) {
            return {{"pkt", "c_admin_save_game"}, {"game", p.game}};
        } else if constexpr (std::is_same_v<T, AdminSaveActionSkillPacket>) {
            return {{"pkt", "c_admin_save_action_skill"}, {"skill", p.skill}};
        } else if constexpr (std::is_same_v<T, AdminSaveWeaponSetPacket>) {
            return {{"pkt", "c_admin_save_weapon_set"}, {"weaponSet", p.weaponSet}};
        } else if constexpr (std::is_same_v<T, AdminSetModulesPacket>) {
            return {{"pkt", "c_admin_set_modules"}, {"disabled", p.disabled}};
        } else if constexpr (std::is_same_v<T, AdminSaveClassPacket>) {
            return {{"pkt", "c_admin_save_class"}, {"classDefinition", p.classDefinition}};
        } else if constexpr (std::is_same_v<T, AdminSaveRecipePacket>) {
            return {{"pkt", "c_admin_save_recipe"}, {"recipe", p.recipe}};
        } else if constexpr (std::is_same_v<T, AdminSaveQuestPacket>) {
            return {{"pkt", "c_admin_save_quest"}, {"quest", p.quest}};
        } else if constexpr (std::is_same_v<T, AdminSaveEventPacket>) {
            return {{"pkt", "c_admin_save_event"}, {"event", p.event}};
        } else if constexpr (std::is_same_v<T, AdminTestEventPacket>) {
            return {{"pkt", "c_admin_test_event"}, {"eventId", p.eventId}, {"commands", p.commands}};
        } else if constexpr (std::is_same_v<T, AdminSaveCommonEventPacket>) {
            return {{"pkt", "c_admin_save_common_event"}, {"commonEvent", p.commonEvent}};
        } else if constexpr (std::is_same_v<T, AdminSaveAnimationPacket>) {
            return {{"pkt", "c_admin_save_animation"}, {"animation", p.animation}};
        } else if constexpr (std::is_same_v<T, AdminSaveTilesetPacket>) {
            return {{"pkt", "c_admin_save_tileset"}, {"tileset", p.tileset}};
        } else if constexpr (std::is_same_v<T, AdminImportArtPacket>) {
            return {{"pkt", "c_admin_import_art"}, {"kind", p.kind}, {"assetId", p.assetId}, {"pngBase64", p.pngBase64}};
        } else {
            return {{"pkt", "c_ping"}, {"clientTimestampMs", p.clientTimestampMs}};
        }
    }, packet);
    return j.dump();
}

bool isCborPayload(const std::string& payload) {
    if (payload.empty()) return false;
    const auto first = static_cast<unsigned char>(payload[0]);
    return first >= 0xA0 && first <= 0xBF;
}

nlohmann::json parseServerPayload(const std::string& payload) {
    if (isCborPayload(payload)) return nlohmann::json::from_cbor(payload);
    return nlohmann::json::parse(payload);
}

ServerPacket decodeServerJson(const std::string& payload) {
    const auto j = parseServerPayload(payload);
    const std::string pkt = j.value("pkt", "unknown");

    if (pkt == "s_auth_res" || pkt == "s_auth_result") {
        AuthResultPacket p;
        p.success = j.value("success", false);
        p.message = j.value("message", "");
        p.serverProtocolVersion = j.value("serverProtocolVersion", 0);
        if (j.contains("resumeToken") && j["resumeToken"].is_string()) {
            p.resumeToken = j["resumeToken"].get<std::string>();
        }
        if (j.contains("character") && j["character"].is_object()) {
            p.characterId = j["character"].value("id", "");
        } else {
            p.characterId = j.value("characterId", "");
        }
        if (j.contains("gameDefinition") && j["gameDefinition"].is_object()) p.gameDefinition = j["gameDefinition"];
        if (j.contains("catalog") && j["catalog"].is_object()) p.catalog = j["catalog"];
        if (j.contains("assetManifest") && j["assetManifest"].is_object()) p.assetManifest = j["assetManifest"];
        if (j.contains("assetBaseUrl") && j["assetBaseUrl"].is_string()) p.assetBaseUrl = j["assetBaseUrl"].get<std::string>();
        if (j.contains("capabilities") && j["capabilities"].is_array()) {
            for (const auto& capability : j["capabilities"]) p.assetBatch = p.assetBatch || capability == "asset_batch";
        }
        return p;
    }
    if (pkt == "s_session_end") {
        return SessionEndedPacket{j.value("reason", ""), j.value("resumable", false)};
    }
    if (pkt == "s_character_list") {
        CharacterListPacket p;
        p.maxCharacters = j.value("maxCharacters", 3);
        p.message = j.value("message", "");
        p.gameName = j.value("gameName", "");
        if (j.contains("sprites") && j["sprites"].is_object()) p.sprites = j["sprites"];
        if (j.contains("assetManifest") && j["assetManifest"].is_object()) p.assetManifest = j["assetManifest"];
        if (j.contains("assetBaseUrl") && j["assetBaseUrl"].is_string()) p.assetBaseUrl = j["assetBaseUrl"].get<std::string>();
        p.assetBatch = j.value("assetBatch", false);
        if (j.contains("characters") && j["characters"].is_array()) {
            for (const auto& c : j["characters"]) {
                p.characters.push_back(CharacterSlot{
                    c.value("id", ""),
                    c.value("name", ""),
                    c.value("classId", 1),
                    c.value("className", "Adventurer"),
                    c.value("level", 1),
                    c.value("spriteId", 1)
                });
            }
        }
        if (j.contains("classes") && j["classes"].is_array()) {
            for (const auto& cl : j["classes"]) {
                p.classes.push_back(RealmClassSummary{
                    cl.value("id", 1),
                    cl.value("name", ""),
                    cl.value("description", ""),
                    cl.value("spriteId", 1)
                });
            }
        }
        if (j.contains("appearance") && j["appearance"].is_object()) {
            CharacterAppearanceCatalog cat;
            from_json(j["appearance"], cat);
            p.appearance = std::move(cat);
        }
        return p;
    }
    if (pkt == "s_chat") {
        ChatBroadcastPacket p;
        p.channel = j.value("channel", "MAP");
        p.senderEntityId = j.value("senderEntityId", "");
        p.senderName = j.value("senderName", "");
        p.message = j.value("message", "");
        p.showOverheadBubble = j.value("showOverheadBubble", true);
        p.colorHex = j.value("colorHex", "#e8eefc");
        if (j.contains("notice") && j["notice"].is_string()) {
            p.notice = j["notice"].get<std::string>();
        }
        return p;
    }
    if (pkt == "s_pong") {
        PongPacket p;
        p.clientTimestampMs = j.value("clientTimestampMs", j.value("clientTimeMs", 0LL));
        p.serverTick = j.value("serverTick", j.value("serverTimeMs", 0LL));
        p.healthy = j.value("healthy", true);
        if (j.contains("degradedSystems") && j["degradedSystems"].is_array()) {
            for (const auto& s : j["degradedSystems"]) {
                if (s.is_string()) p.degradedSystems.push_back(s.get<std::string>());
            }
        }
        return p;
    }

    auto parsePos = [](const nlohmann::json& jp) -> WorldPosition {
        WorldPosition pos;
        if (!jp.is_object()) return pos;
        pos.mapId = jp.value("mapId", 0);
        pos.tileX = jp.value("tileX", 0);
        pos.tileY = jp.value("tileY", 0);
        pos.direction = directionFromString(jp.value("direction", "DOWN"));
        pos.zLevel = jp.value("zLevel", 0);
        if (jp.contains("pixelX") && jp.contains("pixelY")) {
            pos.subPixel = true;
            pos.pixelX = jp.value("pixelX", 0.0f);
            pos.pixelY = jp.value("pixelY", 0.0f);
        } else {
            pos.subPixel = false;
            pos.pixelX = static_cast<float>(pos.tileX) * 32.0f;
            pos.pixelY = static_cast<float>(pos.tileY) * 32.0f;
        }
        return pos;
    };

    auto parseLayer = [](const nlohmann::json& jl) -> PaperdollLayer {
        PaperdollLayer l;
        l.slot = paperdollSlotFromString(jl.value("slot", "BODY"));
        l.spriteId = jl.value("spriteId", 0);
        if (jl.contains("tintHex") && jl["tintHex"].is_string()) {
            l.tintHex = jl["tintHex"].get<std::string>();
        }
        l.glow = jl.value("glow", false);
        if (jl.contains("hidesSlots") && jl["hidesSlots"].is_array()) {
            for (const auto& hs : jl["hidesSlots"]) {
                if (hs.is_string()) l.hidesSlots.push_back(paperdollSlotFromString(hs.get<std::string>()));
            }
        }
        return l;
    };

    auto parsePublicPlayer = [&](const nlohmann::json& jp) -> PublicPlayerSnapshot {
        PublicPlayerSnapshot pl;
        pl.characterId = jp.value("characterId", "");
        pl.name = jp.value("name", "");
        pl.level = jp.value("level", 1);
        pl.spriteId = jp.value("spriteId", 1);
        if (jp.contains("position")) pl.position = parsePos(jp["position"]);
        if (jp.contains("vitals") && jp["vitals"].is_object() && jp["vitals"].contains("hp")) {
            const auto& hpv = jp["vitals"]["hp"];
            pl.hp = hpv.value("cur", hpv.value("current", 0));
            pl.maxHp = hpv.value("max", 0);
        }
        pl.isGhost = jp.value("isGhost", false);
        if (jp.contains("castingSpellId") && jp["castingSpellId"].is_number_integer()) {
            pl.castingSpellId = jp["castingSpellId"].get<int>();
        }
        pl.castTotalTicks = jp.value("castTotalTicks", 0);
        pl.castRemainingTicks = jp.value("castRemainingTicks", 0);
        if (jp.contains("paperdollLayers") && jp["paperdollLayers"].is_array()) {
            for (const auto& jl : jp["paperdollLayers"]) pl.paperdollLayers.push_back(parseLayer(jl));
        }
        return pl;
    };

    auto parseNpc = [&](const nlohmann::json& jn) -> MapNpcInstance {
        MapNpcInstance n;
        n.instanceId = jn.value("instanceId", "");
        n.npcId = jn.value("npcId", 0);
        n.name = jn.value("displayName", "");
        if (n.name.empty()) n.name = jn.value("name", "");
        n.spriteId = jn.value("spriteId", 0);
        n.tileX = jn.value("tileX", 0);
        n.tileY = jn.value("tileY", 0);
        n.direction = directionFromString(jn.value("direction", "DOWN"));
        n.hp = jn.value("hp", 100);
        n.maxHp = jn.value("maxHp", 100);
        if (jn.contains("vitals") && jn["vitals"].is_object() && !jn["vitals"].empty()) {
            const auto& v = jn["vitals"];
            const nlohmann::json* lifeObj = nullptr;
            if (v.contains("hp") && v["hp"].is_object()) {
                lifeObj = &v["hp"];
            } else {
                for (const auto& [_, val] : v.items()) {
                    if (val.is_object()) { lifeObj = &val; break; }
                }
            }
            if (lifeObj) {
                // The server leaves out a field holding its default (VitalState.cur/max default 0), so a missing
                // "cur" is a dead monster at 0, not the legacy fallback.
                n.hp = lifeObj->value("cur", lifeObj->value("current", 0));
                n.maxHp = lifeObj->value("max", 0);
            }
        }
        const long long respawnAt = jn.value("respawnAtTick", 0LL);
        n.alive = jn.contains("alive") ? jn.value("alive", true) : (n.hp > 0 && respawnAt == 0LL);
        n.subPixel = jn.value("subPixel", false);
        n.pixelX = jn.value("pixelX", 0.0f);
        n.pixelY = jn.value("pixelY", 0.0f);
        if (jn.contains("scale") && jn["scale"].is_object()) n.levelBonus = jn["scale"].value("levelBonus", 0);
        if (jn.contains("ownerId") && jn["ownerId"].is_string()) n.ownerId = jn["ownerId"].get<std::string>();
        return n;
    };

    auto parseNpcMoved = [&](const nlohmann::json& jn) -> NpcMoved {
        NpcMoved m;
        m.instanceId = jn.value("i", "");
        m.tileX = jn.value("x", 0);
        m.tileY = jn.value("y", 0);
        m.direction = directionFromString(jn.value("d", "DOWN"));
        m.subPixel = jn.value("s", false);
        m.pixelX = jn.value("px", 0.0f);
        m.pixelY = jn.value("py", 0.0f);
        m.mapId = jn.value("m", 0);
        return m;
    };

    auto parsePlayerMoved = [&](const nlohmann::json& jp) -> PlayerMoved {
        PlayerMoved m;
        m.characterId = jp.value("c", "");
        if (jp.contains("p")) m.position = parsePos(jp["p"]);
        m.mapId = jp.value("m", 0);
        return m;
    };

    auto parseGroundItem = [&](const nlohmann::json& jg) -> GroundItem {
        GroundItem gi;
        gi.instanceId = jg.value("instanceId", "");
        gi.tileX = jg.value("tileX", 0);
        gi.tileY = jg.value("tileY", 0);
        if (jg.contains("stack") && jg["stack"].is_object()) {
            gi.itemId = jg["stack"].value("itemId", 0);
            gi.quantity = jg["stack"].value("amount", jg["stack"].value("quantity", 1));
        } else {
            gi.itemId = jg.value("itemId", 0);
            gi.quantity = jg.value("amount", jg.value("quantity", 1));
        }
        return gi;
    };

    auto parseProjectile = [&](const nlohmann::json& jp) -> MapProjectile {
        MapProjectile pr;
        pr.projectileId = jp.value("projectileId", "");
        pr.tileX = jp.value("currentTileX", jp.value("tileX", 0));
        pr.tileY = jp.value("currentTileY", jp.value("tileY", 0));
        pr.spriteId = jp.value("spriteId", 0);
        pr.direction = directionFromString(jp.value("direction", "DOWN"));
        pr.free = jp.value("free", false);
        pr.px = jp.value("px", 0.0f);
        pr.py = jp.value("py", 0.0f);
        pr.vx = jp.value("vx", 0.0f);
        pr.vy = jp.value("vy", 0.0f);
        pr.remainingPixels = jp.value("remainingPixels", 0.0f);
        return pr;
    };

    auto parseResource = [&](const nlohmann::json& jr) -> MapResourceState {
        MapResourceState r;
        r.mapId = jr.value("mapId", 0);
        r.tileX = jr.value("tileX", 0);
        r.tileY = jr.value("tileY", 0);
        r.resourceId = jr.value("resourceId", 0);
        r.currentHealth = jr.value("currentHealth", 0);
        r.depleted = jr.value("depleted", false);
        return r;
    };

    auto parseOrb = [&](const nlohmann::json& jo) -> HealthOrb {
        HealthOrb o;
        o.id = jo.value("id", "");
        o.x = jo.value("x", 0.0f);
        o.y = jo.value("y", 0.0f);
        o.healPercent = jo.value("healPercent", 0);
        return o;
    };

    auto parseWorldObject = [&](const nlohmann::json& jw) -> WorldObject {
        WorldObject w;
        w.id = jw.value("id", "");
        w.kind = jw.value("kind", "");
        w.mapId = jw.value("mapId", 0);
        w.tileX = jw.value("tileX", 0);
        w.tileY = jw.value("tileY", 0);
        w.hp = jw.value("hp", 0);
        if (jw.contains("createdAtTick") && jw["createdAtTick"].is_number_integer()) w.createdAtTick = jw["createdAtTick"].get<long long>();
        if (jw.contains("data") && jw["data"].is_object()) {
            for (const auto& [key, value] : jw["data"].items()) {
                if (value.is_string()) w.data[key] = value.get<std::string>();
            }
        }
        return w;
    };

    if (pkt == "s_map_snapshot") {
        MapStateSnapshotPacket p;
        if (j.contains("activeMap") && j["activeMap"].is_object()) {
            p.activeMapId = j["activeMap"].value("id", 0);
        } else if (j.contains("mapRefs") && j["mapRefs"].is_array() && !j["mapRefs"].empty()) {
            const auto& mr = j["mapRefs"][0];
            p.activeMapId = mr.value("id", mr.value("mapId", 0));
        }
        p.serverTick = j.value("serverTick", 0LL);
        if (j.contains("activeMap") && j["activeMap"].is_object()) p.maps.push_back(j["activeMap"]);
        if (j.contains("neighborMaps") && j["neighborMaps"].is_object()) {
            for (const auto& [id, neighbor] : j["neighborMaps"].items()) {
                if (neighbor.is_object()) p.maps.push_back(neighbor);
            }
        }
        if (j.contains("neighborOffsets") && j["neighborOffsets"].is_object()) {
            for (const auto& [midStr, jo] : j["neighborOffsets"].items()) {
                if (!jo.is_object()) continue;
                const int mid = std::atoi(midStr.c_str());
                const int ox = jo.contains("x") ? jo.value("x", 0) : jo.value("dx", 0);
                const int oy = jo.contains("y") ? jo.value("y", 0) : jo.value("dy", 0);
                if (mid > 0 && (ox != 0 || oy != 0)) p.neighborOffsets[mid] = TileOffset{ox, oy};
            }
        }
        if (j.contains("players") && j["players"].is_array()) {
            for (const auto& jp : j["players"]) p.players.push_back(parsePublicPlayer(jp));
        }
        if (j.contains("npcs") && j["npcs"].is_array()) {
            for (const auto& jn : j["npcs"]) p.npcs.push_back(parseNpc(jn));
        }
        if (j.contains("groundItems") && j["groundItems"].is_array()) {
            for (const auto& jg : j["groundItems"]) p.groundItems.push_back(parseGroundItem(jg));
        }
        if (j.contains("projectiles") && j["projectiles"].is_array()) {
            for (const auto& jp : j["projectiles"]) p.projectiles.push_back(parseProjectile(jp));
        }
        if (j.contains("resources") && j["resources"].is_array()) {
            for (const auto& jr : j["resources"]) p.resources.push_back(parseResource(jr));
        }
        if (j.contains("worldObjects") && j["worldObjects"].is_array()) {
            for (const auto& jw : j["worldObjects"]) p.worldObjects.push_back(parseWorldObject(jw));
        }
        return p;
    }
    if (pkt == "s_char_sync") {
        CharacterSyncPacket p;
        p.ackMoveSeq = j.value("ackMoveSeq", 0);
        if (j.contains("xpToNext") && j["xpToNext"].is_number_integer()) p.xpToNext = j["xpToNext"].get<long long>();
        if (j.contains("character") && j["character"].is_object()) {
            const auto& c = j["character"];
            p.characterId = c.value("id", "");
            p.name = c.value("name", "");
            p.classId = c.value("classId", 1);
            p.level = c.value("level", 1);
            p.xp = c.value("xp", 0LL);
            p.spriteId = c.value("spriteId", 1);
            if (c.contains("position")) p.position = parsePos(c["position"]);
            if (c.contains("vitals") && c["vitals"].is_object()) {
                for (const auto& [vid, vv] : c["vitals"].items()) {
                    if (!vv.is_object()) continue;
                    VitalValue val;
                    val.cur = vv.value("cur", vv.value("current", 0));
                    val.max = vv.value("max", 0);
                    p.vitals[vid] = val;
                }
                if (c["vitals"].contains("hp")) {
                    const auto& hpv = c["vitals"]["hp"];
                    p.hp = hpv.value("cur", hpv.value("current", 0));
                    p.maxHp = hpv.value("max", 0);
                }
                if (c["vitals"].contains("mp")) {
                    const auto& mpv = c["vitals"]["mp"];
                    p.mp = mpv.value("cur", mpv.value("current", 0));
                    p.maxMp = mpv.value("max", 0);
                }
                if (c["vitals"].contains("stamina")) {
                    const auto& stv = c["vitals"]["stamina"];
                    p.stamina = stv.value("cur", stv.value("current", 0));
                    p.maxStamina = stv.value("max", 0);
                }
            }
            p.unspentStatPoints = c.value("unspentStatPoints", 0);
            p.isGhost = c.value("isGhost", false);
            if (c.contains("variables") && c["variables"].is_object()) {
                for (const auto& [k, v] : c["variables"].items()) if (v.is_number_integer()) p.variables[k] = v.get<int>();
            }
            if (c.contains("switches") && c["switches"].is_object()) {
                for (const auto& [k, v] : c["switches"].items()) if (v.is_boolean()) p.switches[k] = v.get<bool>();
            }
            if (c.contains("stringVariables") && c["stringVariables"].is_object()) {
                for (const auto& [k, v] : c["stringVariables"].items()) if (v.is_string()) p.stringVariables[k] = v.get<std::string>();
            }
            if (c.contains("castingSpellId") && c["castingSpellId"].is_number_integer()) {
                p.castingSpellId = c["castingSpellId"].get<int>();
            }
            p.castTotalTicks = c.value("castTotalTicks", 0);
            p.castFinishTick = c.value("castFinishTick", 0LL);
            if (c.contains("attributes") && c["attributes"].is_object()) {
                for (const auto& [k, v] : c["attributes"].items()) {
                    if (v.is_number_integer()) p.attributes[k] = v.get<int>();
                }
            }
            auto parseInvSlot = [](const nlohmann::json& js) -> InventorySlot {
                InventorySlot slot;
                slot.itemId = js.value("itemId", 0);
                slot.amount = js.value("amount", 1);
                slot.plus = js.value("plus", 0);
                slot.compositionPoints = js.value("compositionPoints", 0);
                if (js.contains("rolls") && js["rolls"].is_object()) {
                    const auto& jr = js["rolls"];
                    if (jr.contains("rarity") && jr["rarity"].is_string()) {
                        slot.rarity = jr["rarity"].get<std::string>();
                    }
                    if (jr.contains("affixes") && jr["affixes"].is_array()) {
                        for (const auto& ja : jr["affixes"]) {
                            if (!ja.is_object()) continue;
                            RolledAffix ra;
                            ra.id = ja.value("id", "");
                            ra.stat = ja.value("stat", "");
                            ra.statId = ja.value("statId", "");
                            ra.value = ja.value("value", 0);
                            if (!ra.stat.empty() && ra.value != 0) slot.affixes.push_back(std::move(ra));
                        }
                    }
                }
                if (js.contains("sockets") && js["sockets"].is_array()) {
                    for (const auto& jso : js["sockets"]) {
                        if (jso.is_number_integer()) slot.sockets.push_back(jso.get<int>());
                    }
                }
                return slot;
            };
            if (c.contains("equipment") && c["equipment"].is_object() &&
                c["equipment"].contains("equipped") && c["equipment"]["equipped"].is_object()) {
                for (const auto& [slotId, js] : c["equipment"]["equipped"].items()) {
                    if (js.is_object()) {
                        p.equipped[slotId] = parseInvSlot(js);
                    }
                }
            }
            if (c.contains("hotbar") && c["hotbar"].is_array()) {
                for (const auto& jh : c["hotbar"]) {
                    if (jh.is_object()) {
                        HotbarSlot hs;
                        hs.index = jh.value("index", 0);
                        hs.type = jh.value("type", "NONE");
                        hs.targetId = jh.value("targetId", 0);
                        p.hotbar.push_back(std::move(hs));
                    }
                }
            }
            if (c.contains("knownSpellIds") && c["knownSpellIds"].is_array()) {
                for (const auto& jid : c["knownSpellIds"]) {
                    if (jid.is_number_integer()) p.knownSpellIds.push_back(jid.get<int>());
                }
            }
            if (c.contains("weaponProficiencyLevels") && c["weaponProficiencyLevels"].is_object()) {
                for (const auto& [k, v] : c["weaponProficiencyLevels"].items()) {
                    if (v.is_number_integer()) p.weaponProficiencyLevels[k] = v.get<int>();
                }
            }
            if (c.contains("equipmentProficiencyLevels") && c["equipmentProficiencyLevels"].is_object()) {
                for (const auto& [k, v] : c["equipmentProficiencyLevels"].items()) {
                    if (v.is_number_integer()) p.equipmentProficiencyLevels[k] = v.get<int>();
                }
            }
            if (c.contains("learnedUltimateSkillIds") && c["learnedUltimateSkillIds"].is_array()) {
                for (const auto& jid : c["learnedUltimateSkillIds"]) {
                    if (jid.is_number_integer()) p.learnedUltimateSkillIds.push_back(jid.get<int>());
                }
            }
            if (c.contains("learnedItemSkillIds") && c["learnedItemSkillIds"].is_array()) {
                for (const auto& jid : c["learnedItemSkillIds"]) {
                    if (jid.is_number_integer()) p.learnedItemSkillIds.push_back(jid.get<int>());
                }
            }
            p.equippedUltimateSkillId = c.value("equippedUltimateSkillId", 0);
            if (c.contains("quests") && c["quests"].is_object()) {
                for (const auto& [qidStr, jq] : c["quests"].items()) {
                    if (!jq.is_object()) continue;
                    PlayerQuestState qs;
                    qs.questId = jq.value("questId", std::atoi(qidStr.c_str()));
                    qs.status = jq.value("status", "IN_PROGRESS");
                    if (jq.contains("objectiveCounts") && jq["objectiveCounts"].is_array()) {
                        for (const auto& jc : jq["objectiveCounts"]) {
                            if (jc.is_number_integer()) qs.objectiveCounts.push_back(jc.get<int>());
                        }
                    }
                    if (qs.questId > 0) p.quests[qs.questId] = std::move(qs);
                }
            }
            if (c.contains("paperdollBaseLayers") && c["paperdollBaseLayers"].is_array()) {
                for (const auto& jl : c["paperdollBaseLayers"]) p.paperdollBaseLayers.push_back(parseLayer(jl));
            } else if (c.contains("paperdollLayers") && c["paperdollLayers"].is_array()) {
                for (const auto& jl : c["paperdollLayers"]) p.paperdollBaseLayers.push_back(parseLayer(jl));
            }
            if (c.contains("inventory") && c["inventory"].is_object() &&
                c["inventory"].contains("slots") && c["inventory"]["slots"].is_array()) {
                for (const auto& js : c["inventory"]["slots"]) {
                    if (js.is_object()) {
                        p.inventorySlots.push_back(parseInvSlot(js));
                    } else {
                        p.inventorySlots.push_back(std::nullopt);
                    }
                }
            }
            if (c.contains("bank") && c["bank"].is_object() &&
                c["bank"].contains("slots") && c["bank"]["slots"].is_array()) {
                for (const auto& js : c["bank"]["slots"]) {
                    if (js.is_object()) {
                        p.bankSlots.push_back(parseInvSlot(js));
                    } else {
                        p.bankSlots.push_back(std::nullopt);
                    }
                }
            }
        }
        return p;
    }
    if (pkt == "s_player_moved") {
        PlayerUpdatedPacket p;
        if (j.contains("player")) p.player = parsePublicPlayer(j["player"]);
        return p;
    }
    if (pkt == "s_player_left") {
        return PlayerLeftMapPacket{j.value("characterId", ""), j.value("mapId", 0)};
    }
    if (pkt == "s_spectate") {
        SpectateTargetPacket p;
        if (j.contains("characterId") && j["characterId"].is_string()) p.characterId = j["characterId"].get<std::string>();
        return p;
    }
    if (pkt == "s_npc_sync") {
        NpcUpdatedPacket p;
        if (j.contains("npc")) p.npc = parseNpc(j["npc"]);
        return p;
    }
    if (pkt == "s_npc_pos") {
        return NpcMovedPacket{parseNpcMoved(j)};
    }
    if (pkt == "s_player_pos") {
        return PlayerMovedPacket{parsePlayerMoved(j)};
    }
    if (pkt == "s_moves") {
        EntityMovesPacket p;
        if (j.contains("n") && j["n"].is_array()) {
            for (const auto& jn : j["n"]) p.npcs.push_back(parseNpcMoved(jn));
        }
        if (j.contains("p") && j["p"].is_array()) {
            for (const auto& jp : j["p"]) p.players.push_back(parsePlayerMoved(jp));
        }
        return p;
    }
    if (pkt == "s_float_text") {
        FloatingTextPacket p;
        p.mapId = j.value("mapId", 0);
        p.tileX = j.value("tileX", 0);
        p.tileY = j.value("tileY", 0);
        p.text = j.value("text", "");
        p.colorHex = j.value("colorHex", "#ff5555");
        return p;
    }
    if (pkt == "s_ground_items") {
        GroundItemsUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("items") && j["items"].is_array()) {
            for (const auto& jg : j["items"]) p.items.push_back(parseGroundItem(jg));
        }
        return p;
    }
    if (pkt == "s_projectiles") {
        ProjectilesUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("projectiles") && j["projectiles"].is_array()) {
            for (const auto& jp : j["projectiles"]) p.projectiles.push_back(parseProjectile(jp));
        }
        return p;
    }
    if (pkt == "s_proj_delta") {
        ProjectilesDeltaPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("upserted") && j["upserted"].is_array()) {
            for (const auto& jp : j["upserted"]) p.upserted.push_back(parseProjectile(jp));
        }
        if (j.contains("removedIds") && j["removedIds"].is_array()) {
            for (const auto& rid : j["removedIds"]) {
                if (rid.is_string()) p.removedIds.push_back(rid.get<std::string>());
            }
        }
        return p;
    }
    if (pkt == "s_open_ui") {
        OpenUiWindowPacket p;
        p.windowType = j.value("windowType", "");
        p.shopId = j.value("shopId", 0);
        p.stationType = j.value("stationType", "ANYWHERE");
        p.eventId = j.value("eventId", 0);
        p.speakerName = j.value("speakerName", "");
        p.dialogueText = j.value("dialogueText", "");
        if (j.contains("choiceLabels") && j["choiceLabels"].is_array()) {
            for (const auto& lbl : j["choiceLabels"]) {
                if (lbl.is_string()) p.choiceLabels.push_back(lbl.get<std::string>());
            }
        }
        return p;
    }
    if (pkt == "s_spell_cooldown") {
        SpellCooldownPacket p;
        p.spellId = j.value("spellId", 0);
        p.durationTicks = j.value("durationTicks", 0);
        return p;
    }
    if (pkt == "s_play_sound") {
        return PlaySoundPacket{j.value("soundId", "")};
    }
    if (pkt == "s_play_music") {
        PlayMusicPacket p;
        p.trackId = j.value("trackId", "");
        p.fadeMs = j.value("fadeMs", 1200);
        p.restoreDefault = j.value("restoreDefault", false);
        return p;
    }
    if (pkt == "s_play_ambient") {
        PlayAmbientPacket p;
        p.trackId = j.value("trackId", "");
        p.fadeMs = j.value("fadeMs", 1200);
        p.restoreDefault = j.value("restoreDefault", false);
        return p;
    }
    if (pkt == "s_play_anim") {
        TriggerAnimationPacket p;
        p.mapId = j.value("mapId", 0);
        p.tileX = j.value("tileX", 0);
        p.tileY = j.value("tileY", 0);
        p.animationId = j.value("animationId", 0);
        p.soundId = j.value("soundId", "");
        if (j.contains("casterEntityId") && j["casterEntityId"].is_string()) {
            p.casterEntityId = j["casterEntityId"].get<std::string>();
        }
        return p;
    }
    if (pkt == "s_boss_telegraph") {
        BossTelegraphPacket p;
        p.mapId = j.value("mapId", 0);
        p.centerX = j.value("centerX", 0);
        p.centerY = j.value("centerY", 0);
        p.radius = j.value("radius", 0);
        p.windUpTicks = j.value("windUpTicks", 0);
        p.label = j.value("label", "");
        return p;
    }
    if (pkt == "s_skill_fx") {
        SkillEffectPacket p;
        p.mapId = j.value("mapId", 0);
        p.effect = j.value("effect", "");
        p.fromX = j.value("fromX", 0.0f);
        p.fromY = j.value("fromY", 0.0f);
        p.toX = j.value("toX", 0.0f);
        p.toY = j.value("toY", 0.0f);
        p.radius = j.value("radius", 0.0f);
        p.spanTicks = j.value("spanTicks", 10);
        return p;
    }
    if (pkt == "s_momentum") {
        return MomentumPacket{j.value("momentum", 0), j.value("empoweredTicks", 0)};
    }
    if (pkt == "s_orbs") {
        HealthOrbsUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("orbs") && j["orbs"].is_array()) {
            for (const auto& jo : j["orbs"]) p.orbs.push_back(parseOrb(jo));
        }
        return p;
    }
    if (pkt == "s_resource_sync") {
        ResourceNodeUpdatedPacket p;
        if (j.contains("resource") && j["resource"].is_object()) {
            p.resource = parseResource(j["resource"]);
        }
        return p;
    }
    if (pkt == "s_tip") {
        return TipPacket{j.value("id", ""), j.value("title", ""), j.value("text", "")};
    }
    if (pkt == "s_world_objects") {
        WorldObjectsUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("upserted") && j["upserted"].is_array()) {
            for (const auto& jw : j["upserted"]) p.upserted.push_back(parseWorldObject(jw));
        }
        if (j.contains("removedIds") && j["removedIds"].is_array()) {
            for (const auto& rid : j["removedIds"]) {
                if (rid.is_string()) p.removedIds.push_back(rid.get<std::string>());
            }
        }
        return p;
    }
    if (pkt == "s_shop_buyback") {
        ShopBuybackUpdatedPacket p;
        p.shopId = j.value("shopId", 0);
        if (j.contains("entries") && j["entries"].is_array()) {
            for (const auto& je : j["entries"]) {
                ShopBuybackEntry be;
                if (je.contains("stack") && je["stack"].is_object()) {
                    const auto& js = je["stack"];
                    be.stack.itemId = js.value("itemId", 0);
                    be.stack.amount = js.value("amount", 1);
                    be.stack.plus = js.value("plus", 0);
                }
                be.price = je.value("price", 0);
                p.entries.push_back(be);
            }
        }
        return p;
    }
    if (pkt == "s_admin_map_updated" && j.contains("map")) {
        return MapDefinitionUpdatedPacket{j["map"]};
    }
    if (pkt == "s_admin_catalog_updated" && j.contains("catalog")) {
        return ContentCatalogUpdatedPacket{j["catalog"]};
    }
    if (pkt == "s_admin_art_updated" && j.contains("manifest") && j.contains("entry")) {
        return GameArtUpdatedPacket{j["manifest"], j["entry"].value("path", ""), j.value("pngBase64", "")};
    }
    if (pkt == "s_map_tiles") {
        MapTilesChangedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("changes") && j["changes"].is_array()) {
            static const char* kLayerKeys[5] = {"GROUND", "MASK_1", "MASK_2", "FRINGE_1", "FRINGE_2"};
            for (const auto& jc : j["changes"]) {
                TileChange tc;
                tc.x = jc.value("x", 0);
                tc.y = jc.value("y", 0);
                if (jc.contains("cell") && jc["cell"].is_object()) {
                    const auto& cell = jc["cell"];
                    const auto blocks = [](const nlohmann::json& attr) {
                        if (!attr.is_object()) return false;
                        const std::string t = attr.value("pkt", attr.value("_type", attr.value("type", "none")));
                        return t == "blocked" || t == "resource_node";
                    };
                    if (cell.contains("attribute")) tc.blocked = blocks(cell["attribute"]);
                    if (cell.contains("extraAttributes") && cell["extraAttributes"].is_array()) {
                        for (const auto& extra : cell["extraAttributes"]) tc.blocked = tc.blocked || blocks(extra);
                    }
                    if (cell.contains("layers") && cell["layers"].is_object()) {
                        const auto& ls = cell["layers"];
                        for (int li = 0; li < 5; ++li) {
                            if (ls.contains(kLayerKeys[li]) && ls[kLayerKeys[li]].is_object()) {
                                const auto& jt = ls[kLayerKeys[li]];
                                const int tid = jt.value("tilesetId", 0);
                                if (tid > 0) {
                                    tc.layers[static_cast<std::size_t>(li)] = TileLayerRef{
                                        tid, jt.value("srcTileX", 0), jt.value("srcTileY", 0)
                                    };
                                }
                            }
                        }
                    }
                }
                p.changes.push_back(std::move(tc));
            }
        }
        return p;
    }
    if (pkt == "s_quest_guides") {
        QuestGuidesPacket p;
        if (j.contains("guides") && j["guides"].is_array()) {
            for (const auto& jg : j["guides"]) {
                QuestGuide qg;
                qg.questId = jg.value("questId", 0);
                qg.objectiveIndex = jg.value("objectiveIndex", 0);
                qg.mapId = jg.value("mapId", 0);
                qg.tileX = jg.value("tileX", 0);
                qg.tileY = jg.value("tileY", 0);
                qg.targetMapName = jg.value("targetMapName", "");
                qg.viaMapName = jg.value("viaMapName", "");
                qg.kind = jg.value("kind", "OBJECTIVE");
                qg.label = jg.value("label", "");
                p.guides.push_back(std::move(qg));
            }
        }
        if (j.contains("npcMarkers") && j["npcMarkers"].is_object()) {
            for (const auto& [k, v] : j["npcMarkers"].items()) {
                if (v.is_string()) {
                    try {
                        p.npcMarkers[std::stoi(k)] = v.get<std::string>();
                    } catch (...) {}
                }
            }
        }
        return p;
    }
    if (pkt == "s_world_map") {
        WorldMapDetailPacket p;
        if (j.contains("maps") && j["maps"].is_array()) {
            for (const auto& jm : j["maps"]) {
                const int mid = jm.value("mapId", 0);
                if (mid > 0) p.exploredMapIds.push_back(mid);
            }
        }
        if (j.contains("overview") && j["overview"].is_array()) {
            for (const auto& jo : j["overview"]) {
                WorldMapOverviewEntry oe;
                oe.mapId = jo.value("mapId", 0);
                oe.name = jo.value("name", "");
                oe.gridX = jo.value("gridX", 0);
                oe.gridY = jo.value("gridY", 0);
                oe.minLevel = jo.value("minLevel", 0);
                oe.maxLevel = jo.value("maxLevel", 0);
                if (jo.contains("hubName") && jo["hubName"].is_string()) {
                    oe.hubName = jo["hubName"].get<std::string>();
                }
                p.overview.push_back(std::move(oe));
            }
        }
        return p;
    }
    if (pkt == "s_explored") {
        ExplorationPacket p;
        if (j.contains("maps") && j["maps"].is_array()) {
            for (const auto& jm : j["maps"]) {
                const int mid = jm.value("mapId", 0);
                if (mid > 0) p.exploredMapIds.push_back(mid);
            }
        }
        return p;
    }
    if (pkt == "s_explored_map") {
        ExplorationUpdatePacket p;
        if (j.contains("map") && j["map"].is_object()) {
            p.mapId = j["map"].value("mapId", 0);
        }
        return p;
    }
    if (pkt == "s_skill_cooldown") {
        return ActionSkillCooldownPacket{j.value("skillId", 0), j.value("durationTicks", 0)};
    }
    if (pkt == "s_seam_view") {
        SeamViewPacket p;
        if (j.contains("maps") && j["maps"].is_array()) {
            for (const auto& jm : j["maps"]) {
                NeighborMapEntities nme;
                nme.mapId = jm.value("mapId", 0);
                if (jm.contains("npcs") && jm["npcs"].is_array()) {
                    for (const auto& jn : jm["npcs"]) nme.npcs.push_back(parseNpc(jn));
                }
                if (jm.contains("players") && jm["players"].is_array()) {
                    for (const auto& jp : jm["players"]) nme.players.push_back(parsePublicPlayer(jp));
                }
                if (jm.contains("groundItems") && jm["groundItems"].is_array()) {
                    for (const auto& jg : jm["groundItems"]) nme.groundItems.push_back(parseGroundItem(jg));
                }
                if (jm.contains("resources") && jm["resources"].is_array()) {
                    for (const auto& jr : jm["resources"]) nme.resources.push_back(parseResource(jr));
                }
                p.maps.push_back(std::move(nme));
            }
        }
        return p;
    }
    if (pkt == "s_party_sync") {
        PartyUpdatedPacket p;
        if (j.contains("party") && j["party"].is_object()) {
            const auto& jp = j["party"];
            PartyState ps;
            ps.partyId = jp.value("partyId", "");
            ps.leaderCharacterId = jp.value("leaderCharacterId", "");
            ps.shareXp = jp.value("shareXp", true);
            if (jp.contains("memberCharacterIds") && jp["memberCharacterIds"].is_array()) {
                for (const auto& mid : jp["memberCharacterIds"]) {
                    if (mid.is_string()) ps.memberCharacterIds.push_back(mid.get<std::string>());
                }
            }
            p.party = std::move(ps);
        }
        return p;
    }
    if (pkt == "s_guild_sync") {
        GuildUpdatedPacket p;
        if (j.contains("guild") && j["guild"].is_object()) {
            const auto& jg = j["guild"];
            GuildSummary gs;
            gs.id = jg.value("id", "");
            gs.name = jg.value("name", "");
            gs.tag = jg.value("tag", "");
            gs.founderCharacterId = jg.value("founderCharacterId", "");
            gs.motd = jg.value("motd", "");
            gs.holdsGuildArea = jg.value("holdsGuildArea", false);
            if (jg.contains("memberRanks") && jg["memberRanks"].is_object()) {
                for (const auto& [cid, r] : jg["memberRanks"].items()) {
                    if (r.is_string()) gs.memberRanks[cid] = r.get<std::string>();
                }
            }
            gs.bankWithdrawRank = jg.value("bankWithdrawRank", "");
            if (jg.contains("bank") && jg["bank"].is_object() &&
                jg["bank"].contains("slots") && jg["bank"]["slots"].is_array()) {
                for (const auto& js : jg["bank"]["slots"]) {
                    if (js.is_object()) {
                        InventorySlot slot;
                        slot.itemId = js.value("itemId", 0);
                        slot.amount = js.value("amount", 1);
                        slot.plus = js.value("plus", 0);
                        gs.bankSlots.push_back(slot);
                    } else {
                        gs.bankSlots.push_back(std::nullopt);
                    }
                }
            }
            if (jg.contains("bankLog") && jg["bankLog"].is_array()) {
                for (const auto& jl : jg["bankLog"]) {
                    if (jl.is_string()) gs.bankLog.push_back(jl.get<std::string>());
                }
            }
            p.guild = std::move(gs);
        }
        return p;
    }
    if (pkt == "s_guild_roster") {
        GuildRosterPacket p;
        if (j.contains("members") && j["members"].is_array()) {
            for (const auto& jm : j["members"]) {
                GuildMemberEntry gm;
                gm.name = jm.value("name", "");
                gm.rank = jm.value("rank", "MEMBER");
                gm.online = jm.value("online", false);
                gm.level = jm.value("level", 1);
                p.members.push_back(std::move(gm));
            }
        }
        return p;
    }
    if (pkt == "s_friends") {
        FriendListPacket p;
        if (j.contains("friends") && j["friends"].is_array()) {
            for (const auto& jf : j["friends"]) {
                FriendEntry fe;
                fe.name = jf.value("name", "");
                fe.online = jf.value("online", false);
                fe.level = jf.value("level", 1);
                fe.mapId = jf.value("mapId", 0);
                p.friends.push_back(std::move(fe));
            }
        }
        return p;
    }
    if (pkt == "s_ignore") {
        IgnoreListPacket p;
        if (j.contains("names") && j["names"].is_array()) {
            for (const auto& jn : j["names"]) {
                if (jn.is_string()) p.names.push_back(jn.get<std::string>());
            }
        }
        return p;
    }
    if (pkt == "s_mail_inbox") {
        MailInboxPacket p;
        if (j.contains("messages") && j["messages"].is_array()) {
            for (const auto& jm : j["messages"]) {
                MailMessage mm;
                mm.id = jm.value("id", "");
                mm.senderName = jm.value("senderName", "");
                mm.recipientCharacterId = jm.value("recipientCharacterId", "");
                mm.subject = jm.value("subject", "");
                mm.body = jm.value("body", "");
                if (jm.contains("attachedItem") && jm["attachedItem"].is_object()) {
                    const auto& ji = jm["attachedItem"];
                    InventorySlot slot;
                    slot.itemId = ji.value("itemId", 0);
                    slot.amount = ji.value("amount", 1);
                    slot.plus = ji.value("plus", 0);
                    mm.attachedItem = slot;
                }
                mm.read = jm.value("read", false);
                mm.claimed = jm.value("claimed", false);
                mm.sentAtTick = jm.value("sentAtTick", 0LL);
                p.messages.push_back(std::move(mm));
            }
        }
        return p;
    }
    if (pkt == "s_trade_sync") {
        TradeUpdatedPacket p;
        if (j.contains("session") && j["session"].is_object()) {
            const auto& js = j["session"];
            TradeSessionState ts;
            ts.sessionId = js.value("sessionId", "");
            ts.initiatorId = js.value("initiatorId", "");
            ts.partnerId = js.value("partnerId", "");
            ts.initiatorLocked = js.value("initiatorLocked", false);
            ts.partnerLocked = js.value("partnerLocked", false);
            ts.initiatorConfirmed = js.value("initiatorConfirmed", false);
            ts.partnerConfirmed = js.value("partnerConfirmed", false);
            auto parseOffer = [](const nlohmann::json& arr, std::vector<InventorySlot>& out) {
                if (!arr.is_array()) return;
                for (const auto& ji : arr) {
                    if (ji.is_object()) {
                        out.push_back(InventorySlot{ji.value("itemId", 0), ji.value("amount", 1), ji.value("plus", 0)});
                    }
                }
            };
            if (js.contains("initiatorOffer")) parseOffer(js["initiatorOffer"], ts.initiatorOffer);
            if (js.contains("partnerOffer")) parseOffer(js["partnerOffer"], ts.partnerOffer);
            p.session = std::move(ts);
        }
        return p;
    }
    if (pkt == "s_market") {
        MarketListingsPacket p;
        if (j.contains("listings") && j["listings"].is_array()) {
            for (const auto& jl : j["listings"]) {
                MarketListing ml;
                ml.id = jl.value("id", "");
                ml.sellerCharacterId = jl.value("sellerCharacterId", "");
                ml.sellerName = jl.value("sellerName", "");
                ml.priceCurrencyAmount = jl.value("priceCurrencyAmount", 0);
                ml.createdAtTick = jl.value("createdAtTick", 0LL);
                if (jl.contains("item") && jl["item"].is_object()) {
                    const auto& ji = jl["item"];
                    ml.item = InventorySlot{ji.value("itemId", 0), ji.value("amount", 1), ji.value("plus", 0)};
                }
                p.listings.push_back(std::move(ml));
            }
        }
        return p;
    }
    if (pkt == "s_stall_view") {
        StallViewedPacket p;
        if (j.contains("view") && j["view"].is_object()) {
            const auto& jv = j["view"];
            p.view.ownerName = jv.value("ownerName", "");
            p.view.title = jv.value("title", "");
            p.view.own = jv.value("own", false);
            p.view.open = jv.value("open", false);
            if (jv.contains("goods") && jv["goods"].is_array()) {
                for (const auto& jg : jv["goods"]) {
                    StallGood sg;
                    sg.number = jg.value("number", 0);
                    sg.itemId = jg.value("itemId", 0);
                    sg.plus = jg.value("plus", 0);
                    sg.amount = jg.value("amount", 1);
                    sg.unitPrice = jg.value("unitPrice", 0);
                    p.view.goods.push_back(sg);
                }
            }
        }
        return p;
    }
    if (pkt == "s_text_input") {
        TextInputPromptPacket p;
        p.eventId = j.value("eventId", 0);
        p.prompt = j.value("prompt", "");
        p.isNumeric = j.value("isNumeric", false);
        p.defaultValue = j.value("defaultValue", "");
        p.maxLength = j.value("maxLength", 64);
        return p;
    }
    if (pkt == "s_plugin_window") {
        PluginWindowPacket p;
        if (j.contains("window") && j["window"].is_object()) {
            const auto& jw = j["window"];
            p.window.id = jw.value("id", "");
            p.window.title = jw.value("title", "");
            if (jw.contains("lines") && jw["lines"].is_array()) {
                for (const auto& jl : jw["lines"]) {
                    if (jl.is_string()) p.window.lines.push_back(jl.get<std::string>());
                }
            }
            if (jw.contains("rows") && jw["rows"].is_array()) {
                for (const auto& jr : jw["rows"]) {
                    p.window.rows.push_back(PluginWindowRow{jr.value("label", ""), jr.value("value", ""), jr.value("action", "")});
                }
            }
            if (jw.contains("buttons") && jw["buttons"].is_array()) {
                for (const auto& jb : jw["buttons"]) {
                    p.window.buttons.push_back(PluginWindowButton{jb.value("id", ""), jb.value("label", ""), jb.value("enabled", true)});
                }
            }
            if (jw.contains("inputs") && jw["inputs"].is_array()) {
                for (const auto& ji : jw["inputs"]) {
                    p.window.inputs.push_back(PluginWindowInput{
                        ji.value("id", ""),
                        ji.value("label", ""),
                        ji.value("hint", ""),
                        ji.value("initial", ""),
                        ji.value("maxLength", 100)
                    });
                }
            }
        }
        return p;
    }
    if (pkt == "s_plugin_window_close") {
        return PluginWindowClosePacket{j.value("windowId", "")};
    }
    if (pkt == "s_show_picture") {
        return ShowPicturePacket{j.value("pictureId", ""), j.value("title", ""), j.value("durationTicks", 0)};
    }
    if (pkt == "s_offline_training_report") {
        OfflineTrainingReportPacket p;
        p.minutesTrained = j.value("minutesTrained", 0);
        p.focusKind = j.value("focusKind", "");
        p.focusId = j.value("focusId", "");
        p.focusName = j.value("focusName", "");
        p.hitsAwarded = j.value("hitsAwarded", 0);
        p.startLevel = j.value("startLevel", 0);
        p.endLevel = j.value("endLevel", 0);
        p.remainingFuelSeconds = j.value("remainingFuelSeconds", 0);
        return p;
    }
    if (pkt == "s_realm_info") {
        RealmInfoPacket p;
        p.gameId = j.value("gameId", "");
        p.gameName = j.value("gameName", "");
        if (j.contains("classes") && j["classes"].is_array()) {
            for (const auto& cl : j["classes"]) {
                p.classes.push_back(RealmClassSummary{
                    cl.value("id", 1),
                    cl.value("name", ""),
                    cl.value("description", ""),
                    cl.value("spriteId", 1)
                });
            }
        }
        return p;
    }
    if (pkt == "s_plugin_msg") {
        ServerPluginMessagePacket p;
        p.channel = j.value("channel", "");
        if (j.contains("payload") && j["payload"].is_object()) {
            for (const auto& [k, v] : j["payload"].items()) {
                if (v.is_string()) p.payload[k] = v.get<std::string>();
            }
        }
        return p;
    }
    return UnknownServerPacket{pkt, payload};
}

} // namespace morgana::protocol
