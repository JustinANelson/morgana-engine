#include "protocol/Packets.hpp"

#include <algorithm>

namespace morgana::protocol::inline client_wire {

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
        } else if constexpr (std::is_same_v<T, UnitOrderPacket>) {
            return {{"pkt", "c_unit_order"}, {"entityIds", p.entityIds}, {"action", p.action}, {"tileX", p.tileX}, {"tileY", p.tileY}, {"targetEntityId", p.targetEntityId}};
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

} // namespace morgana::protocol::inline client_wire
