#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/item/GearRules.hpp"
#include "morgana/domain/item/ItemRolls.hpp"
#include "morgana/domain/item/PaperdollComposition.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::item {

// Exact ordinal order matches Kotlin ItemType (used by Inventory::sorted).
enum class ItemType {
    WEAPON, SHIELD, HELMET, ARMOR, BOOTS, RING, AMULET, TOOL, AMMO,
    CONSUMABLE, SPELL_SCROLL, KEY, CURRENCY, MATERIAL, QUEST,
};

enum class ToolType { NONE, HATCHET, PICKAXE, FISHING_ROD };
enum class WeaponStyle { MELEE, RANGED_BOW, MAGIC_STAFF };

inline PaperdollSlot defaultPaperdollSlotFor(const EquipmentSlot& slot) noexcept {
    if (slot.id == "WEAPON") return PaperdollSlot::MAIN_HAND;
    if (slot.id == "TOOL") return PaperdollSlot::TOOL;
    if (slot.id == "SHIELD") return PaperdollSlot::OFF_HAND;
    if (slot.id == "HELMET") return PaperdollSlot::HEAD;
    if (slot.id == "ARMOR") return PaperdollSlot::TORSO;
    if (slot.id == "GLOVES") return PaperdollSlot::HANDS;
    if (slot.id == "BOOTS") return PaperdollSlot::FEET;
    if (slot.id == "AMMO" || slot.id == "CLOAK") return PaperdollSlot::BACK;
    if (slot.id == "MOUNT") return PaperdollSlot::MOUNT;
    return PaperdollSlot::ACCESSORY;
}

inline const std::vector<EquipmentSlot>& classicEquipmentSlots() {
    static const std::vector<EquipmentSlot> kClassic = {
        {"WEAPON"}, {"SHIELD"}, {"HELMET"}, {"ARMOR"}, {"BOOTS"},
        {"RING"}, {"AMULET"}, {"TOOL"}, {"AMMO"}
    };
    return kClassic;
}

inline bool isClassicEquipmentSlot(const EquipmentSlot& slot) {
    for (const auto& c : classicEquipmentSlots()) {
        if (c == slot) return true;
    }
    return false;
}

struct GemEffect {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.GemEffect"; }

    std::map<std::string, int> attributeBonuses;
    int attackDamage = 0;
    int armorDefense = 0;
    int xpPercent = 0;

    bool isEmpty() const noexcept {
        return attributeBonuses.empty() && attackDamage == 0 && armorDefense == 0 && xpPercent == 0;
    }

    bool operator==(const GemEffect&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("attributeBonuses", &GemEffect::attributeBonuses),
            schema::field("attackDamage", &GemEffect::attackDamage),
            schema::field("armorDefense", &GemEffect::armorDefense),
            schema::field("xpPercent", &GemEffect::xpPercent)
        );
    }
};

struct UpgradeCost {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.UpgradeCost"; }

    std::map<int, int> materials;
    int gold = 0;

    bool operator==(const UpgradeCost&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("materials", &UpgradeCost::materials),
            schema::field("gold", &UpgradeCost::gold)
        );
    }
};

struct ItemDefinition {
    static constexpr int kContentSchemaVersion = 2;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.ItemDefinition"; }

    int id = 0;
    std::string name;
    std::string description;
    ItemType type = ItemType::MATERIAL;
    int iconId = 1;
    int paperdollSpriteId = 0;
    int paperdollOffHandSpriteId = 0;
    bool stackable = false;
    int maxStack = 1;
    int price = 10;
    bool boundOnPickup = false;
    int levelReq = 1;
    std::set<int> classReqIds;
    int promotionReq = 0;
    std::map<std::string, int> attributeReq;
    std::map<std::string, int> attributeBonuses;
    std::map<std::string, int> vitalMaxBonuses;
    std::map<std::string, int> restore;
    int attackDamage = 0;
    int armorDefense = 0;
    int attackSpeedTicks = 12;
    int rangeTiles = 1;
    WeaponStyle weaponStyle = WeaponStyle::MELEE;
    std::string weaponType;
    bool twoHanded = false;
    int projectileSpriteId = 0;
    int requiredAmmoItemId = 0;
    ToolType toolType = ToolType::NONE;
    int teachSpellId = 0;
    int warpMapId = 0;
    int warpX = 0;
    int warpY = 0;
    bool townGate = false;
    int adoptPetNpcId = 0;
    std::string placesObject;
    int mountSpeedPercent = 0;
    int trainingTier = 0;
    int trainingMinutes = 0;
    int trainingCapMinutes = 0;
    std::optional<stats::StatusEffectType> statusEffectToApply = std::nullopt;
    int statusEffectMagnitude = 0;
    int statusEffectDurationTicks = 0;
    int animationId = 0;
    std::string dropSoundId;
    bool broadcastOnDrop = false;
    bool highlightOnGround = false;
    std::optional<std::string> dropHighlightColorHex = std::nullopt;
    std::string equipSlot;
    std::optional<PaperdollSlot> paperdollSlot = std::nullopt;
    std::optional<std::string> paperdollTintHex = std::nullopt;
    std::map<int, std::string> paperdollClassTints;
    std::set<PaperdollSlot> paperdollHidesSlots;
    bool rollAffixes = true;
    std::optional<GemEffect> gem = std::nullopt;
    int nextTierItemId = 0;
    int sockets = 0;
    std::optional<UpgradeCost> upgradeCost = std::nullopt;
    std::vector<RolledAffix> fixedAffixes;
    bool unique = false;
    int expandInventorySlots = 0;
    int expandBankSlots = 0;
    std::vector<int> grantedActionSkillIds;
    int skillLearnUses = 0;
    int schemaVersion = kContentSchemaVersion;

    std::optional<EquipmentSlot> equipmentSlotOrNull() const;
    bool canDualWield() const noexcept;
    bool isEffectivelyStackable() const noexcept;
    int effectiveMaxStack() const noexcept;
    std::vector<int> freshSockets() const;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ItemDefinition::id),
            schema::field("name", &ItemDefinition::name),
            schema::field("description", &ItemDefinition::description),
            schema::field("type", &ItemDefinition::type),
            schema::field("iconId", &ItemDefinition::iconId),
            schema::field("paperdollSpriteId", &ItemDefinition::paperdollSpriteId),
            schema::field("paperdollOffHandSpriteId", &ItemDefinition::paperdollOffHandSpriteId),
            schema::field("stackable", &ItemDefinition::stackable),
            schema::field("maxStack", &ItemDefinition::maxStack),
            schema::field("price", &ItemDefinition::price),
            schema::field("boundOnPickup", &ItemDefinition::boundOnPickup),
            schema::field("levelReq", &ItemDefinition::levelReq),
            schema::field("classReqIds", &ItemDefinition::classReqIds),
            schema::field("promotionReq", &ItemDefinition::promotionReq),
            schema::field("attributeReq", &ItemDefinition::attributeReq),
            schema::field("attributeBonuses", &ItemDefinition::attributeBonuses),
            schema::field("vitalMaxBonuses", &ItemDefinition::vitalMaxBonuses),
            schema::field("restore", &ItemDefinition::restore),
            schema::field("attackDamage", &ItemDefinition::attackDamage),
            schema::field("armorDefense", &ItemDefinition::armorDefense),
            schema::field("attackSpeedTicks", &ItemDefinition::attackSpeedTicks),
            schema::field("rangeTiles", &ItemDefinition::rangeTiles),
            schema::field("weaponStyle", &ItemDefinition::weaponStyle),
            schema::field("weaponType", &ItemDefinition::weaponType),
            schema::field("twoHanded", &ItemDefinition::twoHanded),
            schema::field("projectileSpriteId", &ItemDefinition::projectileSpriteId),
            schema::field("requiredAmmoItemId", &ItemDefinition::requiredAmmoItemId),
            schema::field("toolType", &ItemDefinition::toolType),
            schema::field("teachSpellId", &ItemDefinition::teachSpellId),
            schema::field("warpMapId", &ItemDefinition::warpMapId),
            schema::field("warpX", &ItemDefinition::warpX),
            schema::field("warpY", &ItemDefinition::warpY),
            schema::field("townGate", &ItemDefinition::townGate),
            schema::field("adoptPetNpcId", &ItemDefinition::adoptPetNpcId),
            schema::field("placesObject", &ItemDefinition::placesObject),
            schema::field("mountSpeedPercent", &ItemDefinition::mountSpeedPercent),
            schema::field("trainingTier", &ItemDefinition::trainingTier),
            schema::field("trainingMinutes", &ItemDefinition::trainingMinutes),
            schema::field("trainingCapMinutes", &ItemDefinition::trainingCapMinutes),
            schema::field("statusEffectToApply", &ItemDefinition::statusEffectToApply),
            schema::field("statusEffectMagnitude", &ItemDefinition::statusEffectMagnitude),
            schema::field("statusEffectDurationTicks", &ItemDefinition::statusEffectDurationTicks),
            schema::field("animationId", &ItemDefinition::animationId),
            schema::field("dropSoundId", &ItemDefinition::dropSoundId),
            schema::field("broadcastOnDrop", &ItemDefinition::broadcastOnDrop),
            schema::field("highlightOnGround", &ItemDefinition::highlightOnGround),
            schema::field("dropHighlightColorHex", &ItemDefinition::dropHighlightColorHex),
            schema::field("equipSlot", &ItemDefinition::equipSlot),
            schema::field("paperdollSlot", &ItemDefinition::paperdollSlot),
            schema::field("paperdollTintHex", &ItemDefinition::paperdollTintHex),
            schema::field("paperdollClassTints", &ItemDefinition::paperdollClassTints),
            schema::field("paperdollHidesSlots", &ItemDefinition::paperdollHidesSlots),
            schema::field("rollAffixes", &ItemDefinition::rollAffixes),
            schema::field("gem", &ItemDefinition::gem),
            schema::field("nextTierItemId", &ItemDefinition::nextTierItemId),
            schema::field("sockets", &ItemDefinition::sockets),
            schema::field("upgradeCost", &ItemDefinition::upgradeCost),
            schema::field("fixedAffixes", &ItemDefinition::fixedAffixes),
            schema::field("unique", &ItemDefinition::unique),
            schema::field("expandInventorySlots", &ItemDefinition::expandInventorySlots),
            schema::field("expandBankSlots", &ItemDefinition::expandBankSlots),
            schema::field("grantedActionSkillIds", &ItemDefinition::grantedActionSkillIds),
            schema::field("skillLearnUses", &ItemDefinition::skillLearnUses),
            schema::field("schemaVersion", &ItemDefinition::schemaVersion)
        );
    }
};

struct ItemStack {
    static constexpr int kMaxPlus = 12;
    static constexpr int kMaxSockets = 6;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.ItemStack"; }

    int itemId = 0;
    int amount = 1;
    int durability = 100;
    std::optional<ItemRolls> rolls = std::nullopt;
    int plus = 0;
    int compositionPoints = 0;
    std::vector<int> sockets;

    void validate() const;
    bool operator==(const ItemStack&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("itemId", &ItemStack::itemId),
            schema::field("amount", &ItemStack::amount),
            schema::field("durability", &ItemStack::durability),
            schema::field("rolls", &ItemStack::rolls),
            schema::field("plus", &ItemStack::plus),
            schema::field("compositionPoints", &ItemStack::compositionPoints),
            schema::field("sockets", &ItemStack::sockets)
        );
    }
};

struct InventoryMutationResult;

struct Inventory {
    static constexpr int kDefaultMaxSlots = 24;
    static constexpr int kDefaultBankSlots = 48;
    static constexpr int kMaxSlotsLimit = 200;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.Inventory"; }

    int maxSlots = kDefaultMaxSlots;
    std::vector<std::optional<ItemStack>> slots;

    Inventory();
    explicit Inventory(int maxSlotsIn);
    Inventory(int maxSlotsIn, std::vector<std::optional<ItemStack>> slotsIn);

    void postFromJson(const schema::Json& j);

    std::optional<ItemStack> getSlot(int index) const noexcept;
    Inventory expand(int extraSlots, int cap) const;
    int totalCountOf(int itemId) const noexcept;
    bool hasItem(int itemId, int minAmount = 1) const noexcept;

    InventoryMutationResult addItem(const ItemDefinition& itemDef, int amount) const;
    InventoryMutationResult addStack(const ItemDefinition& itemDef, const ItemStack& stack) const;
    std::optional<std::pair<Inventory, ItemStack>> removeFromSlot(int slotIndex, int amount = 1) const;
    std::optional<Inventory> removeByItemId(int itemId, int amount = 1) const;
    std::optional<Inventory> removeFromSlotByItem(int index, int itemId, int amount = 1) const;
    Inventory swapSlots(int fromIndex, int toIndex) const;
    int roomFor(const ItemDefinition& itemDef) const noexcept;
    Inventory grownTo(int size) const;
    Inventory sorted(const std::map<int, ItemDefinition>& items) const;

    bool operator==(const Inventory&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("maxSlots", &Inventory::maxSlots),
            schema::field("slots", &Inventory::slots)
        );
    }
};

struct InventoryMutationResult {
    Inventory updatedInventory;
    int addedAmount = 0;
    int overflowAmount = 0;
};

struct EquipmentLoadout {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.EquipmentLoadout"; }

    std::map<EquipmentSlot, ItemStack> equipped;

    std::optional<ItemStack> getEquipped(const EquipmentSlot& slot) const;
    int mountSpeedPercent(const std::map<int, ItemDefinition>& items) const;
    std::vector<ItemStack> active() const;
    int shareOf(const ItemStack& stack, const GearRules& rules = GearRules::defaults()) const noexcept;
    int scaled(int value, const ItemStack& stack, const GearRules& rules) const noexcept;
    std::optional<ItemStack> getActive(const EquipmentSlot& slot, const GearRules& rules = GearRules::defaults()) const;
    int weaponBaseDamage(const ItemStack* stack, const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;

    std::map<std::string, int> totalAttributeBonuses(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int totalGemXpPercent(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int socketedGemCount() const noexcept;
    int totalArmorDefense(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int64_t totalVitalMaxBonuses(std::string_view vitalId, const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;

    int rolledAttackDamage(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    std::optional<ItemStack> getActiveOffHandWeapon(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int weaponDamageOf(const ItemStack& stack, const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;

    int rolledStatTotal(AffixStat stat, const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int totalCritBonusBp(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int totalDodgeBonusBp(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int totalLifeLeechPercent(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;
    int totalMagicFindPercent(const std::map<int, ItemDefinition>& items, const GearRules& rules = GearRules::defaults()) const;

    std::vector<int> paperdollLayers(const std::map<int, ItemDefinition>& items) const;
    std::vector<PaperdollLayer> resolvedPaperdollLayers(const std::map<int, ItemDefinition>& items,
                                                        int classId = 0,
                                                        const std::optional<std::string>& topRarityId = std::nullopt) const;

    bool operator==(const EquipmentLoadout&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("equipped", &EquipmentLoadout::equipped)
        );
    }
};

std::vector<PaperdollLayer> resolveCharacterLayers(
    const std::vector<PaperdollLayer>& baseLayers,
    const EquipmentLoadout& equipment,
    const std::map<int, ItemDefinition>& items,
    spatial::Direction direction = spatial::Direction::DOWN,
    int classId = 0,
    const std::optional<std::string>& topRarityId = std::nullopt);

} // namespace morgana::domain::item

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::item::ItemType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.item.ItemType"; }
    struct Entry {
        const char* name;
        morgana::domain::item::ItemType value;
    };
    static constexpr std::array<Entry, 15> entries() noexcept {
        using T = morgana::domain::item::ItemType;
        return {{
            {"WEAPON", T::WEAPON}, {"SHIELD", T::SHIELD}, {"HELMET", T::HELMET},
            {"ARMOR", T::ARMOR}, {"BOOTS", T::BOOTS}, {"RING", T::RING},
            {"AMULET", T::AMULET}, {"TOOL", T::TOOL}, {"AMMO", T::AMMO},
            {"CONSUMABLE", T::CONSUMABLE}, {"SPELL_SCROLL", T::SPELL_SCROLL},
            {"KEY", T::KEY}, {"CURRENCY", T::CURRENCY}, {"MATERIAL", T::MATERIAL},
            {"QUEST", T::QUEST},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::item::ToolType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.item.ToolType"; }
    struct Entry {
        const char* name;
        morgana::domain::item::ToolType value;
    };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using T = morgana::domain::item::ToolType;
        return {{{"NONE", T::NONE}, {"HATCHET", T::HATCHET}, {"PICKAXE", T::PICKAXE}, {"FISHING_ROD", T::FISHING_ROD}}};
    }
};

template <>
struct EnumTraits<morgana::domain::item::WeaponStyle> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.item.WeaponStyle"; }
    struct Entry {
        const char* name;
        morgana::domain::item::WeaponStyle value;
    };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using W = morgana::domain::item::WeaponStyle;
        return {{{"MELEE", W::MELEE}, {"RANGED_BOW", W::RANGED_BOW}, {"MAGIC_STAFF", W::MAGIC_STAFF}}};
    }
};

} // namespace morgana::domain::schema
