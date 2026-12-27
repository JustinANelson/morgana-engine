#include "editor/ContentFormSession.hpp"
#include "world/MapData.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace morgana::editor {

const std::vector<ContentKindMeta>& allContentKinds() {
    static const std::vector<ContentKindMeta> kKinds = {
        {ContentKind::ITEM,         "Items",         "items",         "items",         "item_",         "c_admin_save_item",         "item",            false},
        {ContentKind::NPC,          "NPCs",          "npcs",          "npcs",          "npc_",          "c_admin_save_npc",          "npc",             false},
        {ContentKind::SPELL,        "Spells",        "spells",        "spells",        "spell_",        "c_admin_save_spell",        "spell",           false},
        {ContentKind::QUEST,        "Quests",        "quests",        "quests",        "quest_",        "c_admin_save_quest",        "quest",           false},
        {ContentKind::SHOP,         "Shops",         "shops",         "shops",         "shop_",         "c_admin_save_shop",         "shop",            false},
        {ContentKind::RECIPE,       "Recipes",       "recipes",       "recipes",       "recipe_",       "c_admin_save_recipe",       "recipe",          false},
        {ContentKind::RESOURCE,     "Resources",     "resources",     "resources",     "resource_",     "c_admin_save_resource",     "resource",        false},
        {ContentKind::CLASS,        "Classes",       "classes",       "classes",       "class_",        "c_admin_save_class",        "classDefinition", false},
        {ContentKind::ANIMATION,    "Animations",    "animations",    "animations",    "anim_",         "c_admin_save_animation",    "animation",       false},
        {ContentKind::ACTION_SKILL, "Action Skills", "action_skills", "actionSkills",  "action_skill_", "c_admin_save_action_skill", "skill",           false},
        {ContentKind::WEAPON_SET,   "Weapon Sets",   "weapon_sets",   "weaponSets",    "weapon_set_",   "c_admin_save_weapon_set",   "weaponSet",       false},
        {ContentKind::TILESET,      "Tilesets",      "tilesets",      "tilesets",      "tileset_",      "c_admin_save_tileset",      "tileset",         false},
        {ContentKind::GAME_RULES,   "Game Rules",    "",              "",              "game",          "c_admin_save_game",         "game",            true},
        {ContentKind::MODULES,      "Modules",       "",              "",              "",              "c_admin_set_modules",       "disabled",        true},
    };
    return kKinds;
}

const ContentKindMeta& contentKindMeta(ContentKind kind) {
    const auto& all = allContentKinds();
    for (const auto& m : all) {
        if (m.kind == kind) return m;
    }
    return all.front();
}

const std::vector<const char*>& builtinModuleKeys() {
    static const std::vector<const char*> kModules = {
        "parties", "guilds", "trading", "crafting", "projectiles",
        "subTileMovement", "softSeams", "instancing", "rolePlayChat", "friends",
        "exploration", "ignore", "market", "mail", "rebirth",
        "promotion", "arena", "guildWar", "guildBank", "guildDonations",
        "pets", "companions", "stalls", "durability", "gearUpgrades",
        "respec", "threat", "bossEncounters", "luaPlugins", "runLifecycle",
        "boons", "skillTrees", "worldState", "territory", "farming",
        "npcSchedules", "worldFlags", "relationships", "combatStance", "scheduler",
        "zLevels", "grapple", "bounties", "housing", "turnEngine",
        "kinematicPhysics", "swarm", "masteryTraining", "lifeskillMastery"
    };
    return kModules;
}

const std::vector<FieldSpec>& fieldsForKind(ContentKind kind) {
    static const std::vector<FieldSpec> kItemFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Item"},
        {"description", "Description", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"type", "Type", FieldType::ENUM, {"WEAPON", "SHIELD", "HELMET", "ARMOR", "BOOTS", "RING", "AMULET", "TOOL", "AMMO", "CONSUMABLE", "SPELL_SCROLL", "KEY", "CURRENCY", "MATERIAL", "QUEST"}, 0, 0.0f, false, "MATERIAL"},
        {"iconId", "Icon ID", FieldType::INT, {}, 1},
        {"price", "Price", FieldType::INT, {}, 10},
        {"levelReq", "Level Req", FieldType::INT, {}, 1},
        {"stackable", "Stackable", FieldType::BOOL, {}, 0, 0.0f, false},
        {"maxStack", "Max Stack", FieldType::INT, {}, 1},
        {"attackDamage", "Attack Damage", FieldType::INT, {}, 0},
        {"armorDefense", "Armor Defense", FieldType::INT, {}, 0},
        {"attackSpeedTicks", "Atk Speed Ticks", FieldType::INT, {}, 12},
        {"rangeTiles", "Range Tiles", FieldType::INT, {}, 1},
        {"weaponStyle", "Weapon Style", FieldType::ENUM, {"MELEE", "RANGED_BOW", "MAGIC_STAFF"}, 0, 0.0f, false, "MELEE"},
        {"weaponType", "Weapon Type", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"twoHanded", "Two Handed", FieldType::BOOL, {}, 0, 0.0f, false},
        {"toolType", "Tool Type", FieldType::ENUM, {"NONE", "HATCHET", "PICKAXE", "FISHING_ROD"}, 0, 0.0f, false, "NONE"},
        {"equipSlot", "Equip Slot", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"projectileSpriteId", "Projectile Sprite", FieldType::INT, {}, 0},
        {"requiredAmmoItemId", "Required Ammo ID", FieldType::INT, {}, 0},
        {"paperdollSlot", "Paperdoll Slot", FieldType::ENUM, {"BODY", "EYES", "HAIR", "FEET", "LEGS", "TORSO", "BACK", "HEAD", "MAIN_HAND", "OFF_HAND", "ACCESSORY", "HANDS", "TOOL", "MOUNT"}, 0, 0.0f, false, "MAIN_HAND"},
        {"paperdollSpriteId", "Paperdoll Sprite", FieldType::INT, {}, 0},
        {"paperdollTintHex", "Tint Hex", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"teachSpellId", "Teach Spell ID", FieldType::INT, {}, 0},
        {"nextTierItemId", "Next Tier Item ID", FieldType::INT, {}, 0},
        {"sockets", "Sockets", FieldType::INT, {}, 0},
        {"boundOnPickup", "Bound On Pickup", FieldType::BOOL, {}, 0, 0.0f, false},
        {"rollAffixes", "Roll Affixes", FieldType::BOOL, {}, 0, 0.0f, true},
    };

    static const std::vector<FieldSpec> kNpcFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New NPC"},
        {"title", "Title", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"spriteId", "Sprite ID", FieldType::INT, {}, 1},
        {"behavior", "Behavior", FieldType::ENUM, {"PASSIVE", "ATTACK_ON_SIGHT", "GUARD", "SHOPKEEPER", "BANKER", "GUILD_BANKER", "QUEST_GIVER", "FRIENDLY_ROAM"}, 0, 0.0f, false, "PASSIVE"},
        {"level", "Level", FieldType::INT, {}, 1},
        {"attackDamage", "Attack Damage", FieldType::INT, {}, 6},
        {"attackSpeedTicks", "Atk Speed Ticks", FieldType::INT, {}, 16},
        {"moveSpeedTicks", "Move Speed Ticks", FieldType::INT, {}, 10},
        {"aggroRangeTiles", "Aggro Range", FieldType::INT, {}, 5},
        {"leashRangeTiles", "Leash Range", FieldType::INT, {}, 10},
        {"xpReward", "XP Reward", FieldType::INT, {}, 25},
        {"shopId", "Shop ID", FieldType::INT, {}, 0},
        {"eventId", "Event ID", FieldType::INT, {}, 0},
        {"chatGreeting", "Chat Greeting", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"animationId", "Animation ID", FieldType::INT, {}, 0},
        {"visibleVariable", "Visible Variable", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"footprintWidth", "Footprint W", FieldType::INT, {}, 1},
        {"footprintHeight", "Footprint H", FieldType::INT, {}, 1},
    };

    static const std::vector<FieldSpec> kSpellFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Spell"},
        {"description", "Description", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"iconId", "Icon ID", FieldType::INT, {}, 1},
        {"targetType", "Target Type", FieldType::ENUM, {"SELF", "SINGLE_TARGET", "DIRECTIONAL_PROJECTILE", "AOE_SELF_CENTERED", "AOE_TARGET_CENTERED", "GROUND_AOE", "WARP"}, 0, 0.0f, false, "SINGLE_TARGET"},
        {"levelReq", "Level Req", FieldType::INT, {}, 1},
        {"scales", "Scales w/ Stats", FieldType::BOOL, {}, 0, 0.0f, true},
        {"castTimeTicks", "Cast Time Ticks", FieldType::INT, {}, 0},
        {"cooldownTicks", "Cooldown Ticks", FieldType::INT, {}, 40},
        {"rangeTiles", "Range Tiles", FieldType::INT, {}, 6},
        {"aoeRadiusTiles", "AoE Radius", FieldType::INT, {}, 0},
        {"basePower", "Base Power", FieldType::INT, {}, 15},
        {"isHealing", "Is Healing", FieldType::BOOL, {}, 0, 0.0f, false},
        {"projectileSpriteId", "Projectile Sprite", FieldType::INT, {}, 0},
        {"pierce", "Pierce", FieldType::BOOL, {}, 0, 0.0f, false},
        {"allyTargetable", "Ally Targetable", FieldType::BOOL, {}, 0, 0.0f, false},
        {"groupTarget", "Group Target", FieldType::BOOL, {}, 0, 0.0f, false},
        {"cleanses", "Cleanses", FieldType::BOOL, {}, 0, 0.0f, false},
        {"revivePercent", "Revive %", FieldType::INT, {}, 0},
        {"animationId", "Animation ID", FieldType::INT, {}, 1},
    };

    static const std::vector<FieldSpec> kQuestFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Quest"},
        {"summary", "Summary", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"levelReq", "Level Req", FieldType::INT, {}, 1},
        {"startText", "Start Text", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"inProgressText", "In Progress Text", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"completionText", "Completion Text", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"repeatable", "Repeatable", FieldType::BOOL, {}, 0, 0.0f, false},
        {"cooldownTicks", "Cooldown Ticks", FieldType::INT, {}, 0},
    };

    static const std::vector<FieldSpec> kShopFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Shop"},
        {"buyRatePercent", "Buy Rate %", FieldType::INT, {}, 100},
        {"sellRatePercent", "Sell Rate %", FieldType::INT, {}, 50},
        {"currencyItemId", "Currency Item ID", FieldType::INT, {}, 1},
    };

    static const std::vector<FieldSpec> kRecipeFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Recipe"},
        {"stationType", "Station Type", FieldType::ENUM, {"ANYWHERE", "ANVIL", "ALCHEMY_TABLE", "COOKING_FIRE", "WORKBENCH"}, 0, 0.0f, false, "ANVIL"},
        {"levelReq", "Level Req", FieldType::INT, {}, 1},
        {"outputItemId", "Output Item ID", FieldType::INT, {}, 1},
        {"outputAmount", "Output Amount", FieldType::INT, {}, 1},
        {"xpReward", "XP Reward", FieldType::INT, {}, 20},
        {"professionId", "Profession ID", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"branchId", "Branch ID", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"requiredProfessionLevel", "Req Prof Level", FieldType::INT, {}, 0},
        {"bonusEligible", "Bonus Eligible", FieldType::BOOL, {}, 0, 0.0f, true},
    };

    static const std::vector<FieldSpec> kResourceFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Resource"},
        {"category", "Category", FieldType::ENUM, {"TREE", "ORE_VEIN", "FISHING_SPOT", "HERB_PATCH"}, 0, 0.0f, false, "TREE"},
        {"intactSpriteId", "Intact Sprite ID", FieldType::INT, {}, 1},
        {"depletedSpriteId", "Depleted Sprite ID", FieldType::INT, {}, 2},
        {"requiredTool", "Required Tool", FieldType::ENUM, {"NONE", "HATCHET", "PICKAXE", "FISHING_ROD"}, 0, 0.0f, false, "HATCHET"},
        {"rewardItemId", "Reward Item ID", FieldType::INT, {}, 1},
        {"minYield", "Min Yield", FieldType::INT, {}, 1},
        {"maxYield", "Max Yield", FieldType::INT, {}, 2},
        {"maxHealth", "Max Health", FieldType::INT, {}, 3},
        {"respawnTicks", "Respawn Ticks", FieldType::INT, {}, 160},
        {"xpReward", "XP Reward", FieldType::INT, {}, 15},
        {"animationId", "Animation ID", FieldType::INT, {}, 0},
        {"swingText", "Swing Text", FieldType::STRING, {}, 0, 0.0f, false, "Chop!"},
        {"successMessage", "Success Message", FieldType::STRING, {}, 0, 0.0f, false, "You harvest resources!"},
        {"emptyMessage", "Empty Message", FieldType::STRING, {}, 0, 0.0f, false, "There is nothing left to harvest right now."},
    };

    static const std::vector<FieldSpec> kClassFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Class"},
        {"description", "Description", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"statPointsPerLevel", "Stat Pts / Level", FieldType::INT, {}, 3},
        {"startMapId", "Start Map ID", FieldType::INT, {}, 1},
        {"startX", "Start X", FieldType::INT, {}, 12},
        {"startY", "Start Y", FieldType::INT, {}, 9},
        {"autoEquipStartingItems", "Auto-Equip Start", FieldType::BOOL, {}, 0, 0.0f, false},
        {"abilityTerminology", "Ability Term", FieldType::ENUM, {"SPELLS", "SKILLS"}, 0, 0.0f, false, "SPELLS"},
    };

    static const std::vector<FieldSpec> kAnimationFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Animation"},
        {"spriteSheetId", "Sprite Sheet ID", FieldType::INT, {}, 1},
        {"frameCount", "Frame Count", FieldType::INT, {}, 5},
        {"frameDurationMs", "Frame Duration ms", FieldType::INT, {}, 80},
        {"soundId", "Sound ID", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"renderAboveEntities", "Above Entities", FieldType::BOOL, {}, 0, 0.0f, true},
    };

    static const std::vector<FieldSpec> kActionSkillFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Skill"},
        {"shortName", "Short Name", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"description", "Description", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"iconId", "Icon ID", FieldType::INT, {}, 1},
        {"levelReq", "Level Req", FieldType::INT, {}, 1},
        {"weaponProficiencyLevelReq", "Prof Level Req", FieldType::INT, {}, 0},
        {"ultimateStyle", "Ultimate Style", FieldType::STRING, {}, 0, 0.0f, false, ""},
        {"startupTicks", "Startup Ticks", FieldType::INT, {}, 2},
        {"activeTicks", "Active Ticks", FieldType::INT, {}, 2},
        {"recoveryTicks", "Recovery Ticks", FieldType::INT, {}, 6},
        {"cooldownTicks", "Cooldown Ticks", FieldType::INT, {}, 0},
        {"aimLock", "Aim Lock", FieldType::BOOL, {}, 0, 0.0f, true},
    };

    static const std::vector<FieldSpec> kWeaponSetFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Weapon Set"},
        {"description", "Description", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"slot", "Slot", FieldType::ENUM, {"MAIN", "SUB", "AWAKENING"}, 0, 0.0f, false, "MAIN"},
        {"levelReq", "Level Req", FieldType::INT, {}, 1},
        {"inputBufferTicks", "Input Buffer Ticks", FieldType::INT, {}, 6},
    };

    static const std::vector<FieldSpec> kTilesetFields = {
        {"name", "Name", FieldType::STRING, {}, 0, 0.0f, false, "New Tileset"},
        {"defaultMaterial", "Default Material", FieldType::STRING, {}, 0, 0.0f, false, ""},
    };

    static const std::vector<FieldSpec> kGameRulesFields = {
        {"id", "Game ID", FieldType::STRING, {}, 0, 0.0f, false, "game"},
        {"name", "Game Name", FieldType::STRING, {}, 0, 0.0f, false, "Morgana Game"},
        {"description", "Description", FieldType::MULTILINE, {}, 0, 0.0f, false, ""},
        {"tileArtSize", "Tile Art Size", FieldType::INT, {}, 32},
        {"inventorySlots", "Inventory Slots", FieldType::INT, {}, 30},
    };

    static const std::vector<FieldSpec> kEmptyFields;

    switch (kind) {
        case ContentKind::ITEM:         return kItemFields;
        case ContentKind::NPC:          return kNpcFields;
        case ContentKind::SPELL:        return kSpellFields;
        case ContentKind::QUEST:        return kQuestFields;
        case ContentKind::SHOP:         return kShopFields;
        case ContentKind::RECIPE:       return kRecipeFields;
        case ContentKind::RESOURCE:     return kResourceFields;
        case ContentKind::CLASS:        return kClassFields;
        case ContentKind::ANIMATION:    return kAnimationFields;
        case ContentKind::ACTION_SKILL: return kActionSkillFields;
        case ContentKind::WEAPON_SET:   return kWeaponSetFields;
        case ContentKind::TILESET:      return kTilesetFields;
        case ContentKind::GAME_RULES:   return kGameRulesFields;
        case ContentKind::MODULES:      return kEmptyFields;
    }
    return kEmptyFields;
}

nlohmann::json ContentFormSession::makeDefaultDocument(ContentKind kind, int id) {
    if (kind == ContentKind::MODULES) {
        return nlohmann::json{{"disabled", nlohmann::json::array()}};
    }
    nlohmann::json doc = nlohmann::json::object();
    if (!contentKindMeta(kind).isSingleton) {
        doc["id"] = id;
    }
    for (const auto& f : fieldsForKind(kind)) {
        switch (f.type) {
            case FieldType::STRING:
            case FieldType::MULTILINE:
            case FieldType::ENUM:
                doc[f.key] = f.defaultStr ? f.defaultStr : "";
                break;
            case FieldType::INT:
                doc[f.key] = f.defaultInt;
                break;
            case FieldType::FLOAT:
                doc[f.key] = f.defaultFloat;
                break;
            case FieldType::BOOL:
                doc[f.key] = f.defaultBool;
                break;
        }
    }
    if (kind == ContentKind::SHOP) doc["entries"] = nlohmann::json::array();
    if (kind == ContentKind::RECIPE) doc["ingredients"] = nlohmann::json::array();
    if (kind == ContentKind::SPELL) doc["costs"] = nlohmann::json::object();
    if (kind == ContentKind::ACTION_SKILL) doc["costs"] = nlohmann::json::object();
    if (kind == ContentKind::TILESET) {
        doc["tiles"] = nlohmann::json::array();
        doc["autotiles"] = nlohmann::json::array();
    }
    if (kind == ContentKind::QUEST) {
        doc["objectives"] = nlohmann::json::array();
        doc["reward"] = {{"xp", 50}, {"currencyAmount", 25}, {"items", nlohmann::json::array()}, {"teachSpellId", 0}};
    }
    if (kind == ContentKind::WEAPON_SET) {
        doc["classIds"] = nlohmann::json::array();
        doc["entries"] = nlohmann::json::array();
    }
    if (kind == ContentKind::CLASS) {
        doc["spriteIds"] = nlohmann::json::array({1});
        doc["baseAttributes"] = nlohmann::json::object();
        doc["startingItems"] = nlohmann::json::array();
        doc["startingSpellIds"] = nlohmann::json::array();
    }
    if (kind == ContentKind::GAME_RULES) {
        doc["schemaVersion"] = 2;
        doc["vitals"] = nlohmann::json::array({{{"id", "hp"}, {"name", "Health"}, {"short", "HP"}, {"color", "#dc2626"}, {"role", "life"}, {"max", "100"}}});
        doc["progression"] = nlohmann::json::object();
        doc["combat"] = nlohmann::json::object();
    }
    if (!contentKindMeta(kind).isSingleton) {
        doc["schemaVersion"] = 2;
    }
    return doc;
}

void ContentFormSession::load(ContentKind kind, const nlohmann::json& doc) {
    kind_ = kind;
    draft_ = world::rewriteCommandDiscriminator(doc, "_type", "pkt");
    saved_ = draft_;
    savePending = false;
    lastSaveError.clear();
    undoStack_.clear();
    redoStack_.clear();
}

void ContentFormSession::createNew(ContentKind kind, int id) {
    load(kind, makeDefaultDocument(kind, id));
    saved_.reset();
}

void ContentFormSession::loadModules(const std::vector<std::string>& disabledModules) {
    kind_ = ContentKind::MODULES;
    draft_ = nlohmann::json{{"disabled", disabledModules}};
    saved_ = draft_;
    undoStack_.clear();
    redoStack_.clear();
}

void ContentFormSession::clear() {
    draft_.reset();
    saved_.reset();
    savePending = false;
    lastSaveError.clear();
    undoStack_.clear();
    redoStack_.clear();
}

void ContentFormSession::markSaved() {
    if (draft_.has_value()) {
        saved_ = draft_;
    }
    savePending = false;
    lastSaveError.clear();
}

bool ContentFormSession::revert() {
    if (!saved_.has_value()) return false;
    pushUndoSnapshot();
    draft_ = saved_;
    return true;
}

bool ContentFormSession::isDirty() const {
    if (!draft_.has_value()) return false;
    if (!saved_.has_value()) return true;
    return *draft_ != *saved_;
}

int ContentFormSession::draftId() const {
    if (!draft_.has_value() || !draft_->is_object()) return 0;
    return draft_->value("id", 0);
}

void ContentFormSession::pushUndoSnapshot() {
    if (!draft_.has_value()) return;
    if (!undoStack_.empty() && undoStack_.back() == *draft_) return;
    undoStack_.push_back(*draft_);
    while (static_cast<int>(undoStack_.size()) > MAX_HISTORY) {
        undoStack_.pop_front();
    }
    redoStack_.clear();
}

bool ContentFormSession::undo() {
    if (!draft_.has_value() || undoStack_.empty()) return false;
    redoStack_.push_back(*draft_);
    draft_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    return true;
}

bool ContentFormSession::redo() {
    if (!draft_.has_value() || redoStack_.empty()) return false;
    undoStack_.push_back(*draft_);
    draft_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    return true;
}

bool ContentFormSession::setField(const std::string& key, const nlohmann::json& value) {
    if (!draft_.has_value() || !draft_->is_object()) return false;
    if (draft_->contains(key) && (*draft_)[key] == value) return false;
    pushUndoSnapshot();
    (*draft_)[key] = value;
    return true;
}

bool ContentFormSession::isModuleDisabled(const std::string& moduleKey) const {
    if (kind_ != ContentKind::MODULES || !draft_.has_value()) return false;
    if (!draft_->contains("disabled") || !(*draft_)["disabled"].is_array()) return false;
    for (const auto& v : (*draft_)["disabled"]) {
        if (v.is_string() && v.get<std::string>() == moduleKey) return true;
    }
    return false;
}

bool ContentFormSession::setModuleDisabled(const std::string& moduleKey, bool disabled) {
    if (kind_ != ContentKind::MODULES || !draft_.has_value()) return false;
    const bool currently = isModuleDisabled(moduleKey);
    if (currently == disabled) return false;
    pushUndoSnapshot();
    if (!draft_->contains("disabled") || !(*draft_)["disabled"].is_array()) {
        (*draft_)["disabled"] = nlohmann::json::array();
    }
    auto& arr = (*draft_)["disabled"];
    if (disabled) {
        arr.push_back(moduleKey);
    } else {
        nlohmann::json filtered = nlohmann::json::array();
        for (const auto& v : arr) {
            if (!v.is_string() || v.get<std::string>() != moduleKey) filtered.push_back(v);
        }
        arr = std::move(filtered);
    }
    return true;
}

nlohmann::json ContentFormSession::buildSavePacket() const {
    if (!draft_.has_value()) return nlohmann::json::object();
    const auto& meta = contentKindMeta(kind_);
    if (kind_ == ContentKind::MODULES) {
        nlohmann::json dis = (draft_->contains("disabled") && (*draft_)["disabled"].is_array())
            ? (*draft_)["disabled"]
            : nlohmann::json::array();
        return {
            {"pkt", meta.savePacket},
            {meta.payloadKey, dis}
        };
    }
    return {
        {"pkt", meta.savePacket},
        {meta.payloadKey, *draft_}
    };
}

nlohmann::json ContentFormSession::toDiskJson() const {
    if (!draft_.has_value()) return nlohmann::json::object();
    return world::rewriteCommandDiscriminator(*draft_, "pkt", "_type");
}

std::string ContentFormSession::formatDiskPath(const std::string& gameDir) const {
    if (kind_ == ContentKind::MODULES) return "";
    if (kind_ == ContentKind::GAME_RULES) return gameDir + "/game.json";
    const auto& meta = contentKindMeta(kind_);
    std::ostringstream ss;
    ss << gameDir << "/data/" << meta.folderKey << "/" << meta.filePrefix
       << std::setw(3) << std::setfill('0') << draftId() << ".json";
    return ss.str();
}

} // namespace morgana::editor
