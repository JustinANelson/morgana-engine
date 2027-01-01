#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/NpcExtras.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::content {

struct ContentSchema {
    static constexpr int kCurrentVersion = 2;
};

enum class AbilityTerminology {
    SPELLS,
    SKILLS,
};

struct AbilityTerminologyLabels {
    const char* pluralLabel;
    const char* singularLabel;
    const char* windowTitle;
    const char* touchShortLabel;
    const char* levelPrefix;
};

inline constexpr AbilityTerminologyLabels abilityTerminologyLabels(AbilityTerminology t) noexcept {
    switch (t) {
        case AbilityTerminology::SPELLS:
            return {"Spells", "Spell", "Spellbook", "Spl", "Spell Lv"};
        case AbilityTerminology::SKILLS:
            return {"Skills", "Skill", "Skills", "Skl", "Skill Lv"};
    }
    return {"Spells", "Spell", "Spellbook", "Spl", "Spell Lv"};
}

struct ClassDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ClassDefinition"; }

    int id = 0;
    std::string name;
    std::string description;
    std::vector<int> spriteIds = {1};
    std::map<std::string, int> baseAttributes;
    int statPointsPerLevel = 3;
    std::map<std::string, int> autoStatGrowthPerLevel;
    int startMapId = 1;
    int startX = 12;
    int startY = 9;
    std::vector<item::ItemStack> startingItems;
    bool autoEquipStartingItems = false;
    std::vector<int> startingSpellIds;
    AbilityTerminology abilityTerminology = AbilityTerminology::SPELLS;
    int schemaVersion = ContentSchema::kCurrentVersion;

    bool operator==(const ClassDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ClassDefinition::id),
            schema::field("name", &ClassDefinition::name),
            schema::field("description", &ClassDefinition::description),
            schema::field("spriteIds", &ClassDefinition::spriteIds),
            schema::field("baseAttributes", &ClassDefinition::baseAttributes),
            schema::field("statPointsPerLevel", &ClassDefinition::statPointsPerLevel),
            schema::field("autoStatGrowthPerLevel", &ClassDefinition::autoStatGrowthPerLevel),
            schema::field("startMapId", &ClassDefinition::startMapId),
            schema::field("startX", &ClassDefinition::startX),
            schema::field("startY", &ClassDefinition::startY),
            schema::field("startingItems", &ClassDefinition::startingItems),
            schema::field("autoEquipStartingItems", &ClassDefinition::autoEquipStartingItems),
            schema::field("startingSpellIds", &ClassDefinition::startingSpellIds),
            schema::field("abilityTerminology", &ClassDefinition::abilityTerminology),
            schema::field("schemaVersion", &ClassDefinition::schemaVersion)
        );
    }
};

enum class NpcBehavior {
    PASSIVE,
    ATTACK_ON_SIGHT,
    GUARD,
    SHOPKEEPER,
    BANKER,
    GUILD_BANKER,
    QUEST_GIVER,
    FRIENDLY_ROAM,
};

struct NpcDropEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.NpcDropEntry"; }

    int itemId = 0;
    int minAmount = 1;
    int maxAmount = 1;
    int chanceBasisPoints = 5000;
    int chancePerMillion = 0;

    int64_t chancePpm() const noexcept {
        return chancePerMillion > 0 ? static_cast<int64_t>(chancePerMillion)
                                    : static_cast<int64_t>(chanceBasisPoints) * 100LL;
    }

    bool operator==(const NpcDropEntry&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("itemId", &NpcDropEntry::itemId),
            schema::field("minAmount", &NpcDropEntry::minAmount),
            schema::field("maxAmount", &NpcDropEntry::maxAmount),
            schema::field("chanceBasisPoints", &NpcDropEntry::chanceBasisPoints),
            schema::field("chancePerMillion", &NpcDropEntry::chancePerMillion)
        );
    }
};

struct NpcDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.NpcDefinition"; }

    int id = 0;
    std::string name;
    std::string title;
    int spriteId = 1;
    NpcBehavior behavior = NpcBehavior::PASSIVE;
    int level = 1;
    std::map<std::string, int> attributes;
    std::map<std::string, int> vitals;
    int attackDamage = 6;
    int attackSpeedTicks = 16;
    int moveSpeedTicks = 10;
    int aggroRangeTiles = 5;
    int leashRangeTiles = 10;
    int64_t xpReward = 25;
    std::vector<NpcDropEntry> drops;
    std::vector<int> spellIds;
    int shopId = 0;
    int eventId = 0;
    std::string chatGreeting;
    int animationId = 0;
    std::string guildWarRole;
    std::optional<BossEncounter> encounter = std::nullopt;
    std::optional<PetTraits> pet = std::nullopt;
    std::optional<CompanionTraits> companion = std::nullopt;
    std::string visibleVariable;
    int telegraphTicks = 0;
    std::string telegraphKind = "slam";
    int telegraphRadiusPixels = 48;
    int telegraphLengthPixels = 0;
    int telegraphRangeTiles = 1;
    int telegraphDamagePercent = 100;
    std::optional<NpcAura> aura = std::nullopt;
    int footprintWidth = 1;
    int footprintHeight = 1;
    int schemaVersion = ContentSchema::kCurrentVersion;

    std::vector<spatial::TileCoord> footprintTiles(int anchorX, int anchorY) const;
    bool occupies(int anchorX, int anchorY, int x, int y) const noexcept;
    std::pair<float, float> footprintCenterPixels(float anchorPx, float anchorPy, int tileSize) const noexcept;
    float extraRadiusPixels(int tileSize) const noexcept;

    bool operator==(const NpcDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &NpcDefinition::id),
            schema::field("name", &NpcDefinition::name),
            schema::field("title", &NpcDefinition::title),
            schema::field("spriteId", &NpcDefinition::spriteId),
            schema::field("behavior", &NpcDefinition::behavior),
            schema::field("level", &NpcDefinition::level),
            schema::field("attributes", &NpcDefinition::attributes),
            schema::field("vitals", &NpcDefinition::vitals),
            schema::field("attackDamage", &NpcDefinition::attackDamage),
            schema::field("attackSpeedTicks", &NpcDefinition::attackSpeedTicks),
            schema::field("moveSpeedTicks", &NpcDefinition::moveSpeedTicks),
            schema::field("aggroRangeTiles", &NpcDefinition::aggroRangeTiles),
            schema::field("leashRangeTiles", &NpcDefinition::leashRangeTiles),
            schema::field("xpReward", &NpcDefinition::xpReward),
            schema::field("drops", &NpcDefinition::drops),
            schema::field("spellIds", &NpcDefinition::spellIds),
            schema::field("shopId", &NpcDefinition::shopId),
            schema::field("eventId", &NpcDefinition::eventId),
            schema::field("chatGreeting", &NpcDefinition::chatGreeting),
            schema::field("animationId", &NpcDefinition::animationId),
            schema::field("guildWarRole", &NpcDefinition::guildWarRole),
            schema::field("encounter", &NpcDefinition::encounter),
            schema::field("pet", &NpcDefinition::pet),
            schema::field("companion", &NpcDefinition::companion),
            schema::field("visibleVariable", &NpcDefinition::visibleVariable),
            schema::field("telegraphTicks", &NpcDefinition::telegraphTicks),
            schema::field("telegraphKind", &NpcDefinition::telegraphKind),
            schema::field("telegraphRadiusPixels", &NpcDefinition::telegraphRadiusPixels),
            schema::field("telegraphLengthPixels", &NpcDefinition::telegraphLengthPixels),
            schema::field("telegraphRangeTiles", &NpcDefinition::telegraphRangeTiles),
            schema::field("telegraphDamagePercent", &NpcDefinition::telegraphDamagePercent),
            schema::field("aura", &NpcDefinition::aura),
            schema::field("footprintWidth", &NpcDefinition::footprintWidth),
            schema::field("footprintHeight", &NpcDefinition::footprintHeight),
            schema::field("schemaVersion", &NpcDefinition::schemaVersion)
        );
    }
};

enum class SpellTargetType {
    SELF,
    SINGLE_TARGET,
    DIRECTIONAL_PROJECTILE,
    AOE_SELF_CENTERED,
    AOE_TARGET_CENTERED,
    GROUND_AOE,
    WARP,
};

struct SpellDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SpellDefinition"; }

    int id = 0;
    std::string name;
    std::string description;
    int iconId = 1;
    SpellTargetType targetType = SpellTargetType::SINGLE_TARGET;
    int levelReq = 1;
    std::set<int> classReqIds;
    std::set<std::string> weaponTypeReqs;
    int weaponProficiencyLevelReq = 0;
    std::map<std::string, int> costs;
    bool scales = true;
    int castTimeTicks = 0;
    int cooldownTicks = 40;
    int rangeTiles = 6;
    int aoeRadiusTiles = 0;
    int basePower = 15;
    bool isHealing = false;
    int projectileSpriteId = 0;
    bool pierce = false;
    int animationId = 1;
    std::optional<stats::StatusEffectType> statusEffectType = std::nullopt;
    int statusMagnitude = 0;
    int statusDurationTicks = 0;
    int warpMapId = 0;
    int warpX = 0;
    int warpY = 0;
    int maxTargets = 0;
    bool allyTargetable = false;
    bool groupTarget = false;
    bool cleanses = false;
    int rebirthReq = 0;
    int promotionReq = 0;
    int killExtendTicks = 0;
    int revivePercent = 0;
    int hitCount = 1;
    int maxHitCount = 0;
    int baseDamagePercent = 0;
    int baseDamagePercentPerLevel = 0;
    int powerPercentPerLevel = 0;
    int maxSpellLevel = 9;
    int castsPerLevel = 10;
    int schemaVersion = ContentSchema::kCurrentVersion;

    int effectiveHitCount(int spellLevel) const noexcept;

    bool operator==(const SpellDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &SpellDefinition::id),
            schema::field("name", &SpellDefinition::name),
            schema::field("description", &SpellDefinition::description),
            schema::field("iconId", &SpellDefinition::iconId),
            schema::field("targetType", &SpellDefinition::targetType),
            schema::field("levelReq", &SpellDefinition::levelReq),
            schema::field("classReqIds", &SpellDefinition::classReqIds),
            schema::field("weaponTypeReqs", &SpellDefinition::weaponTypeReqs),
            schema::field("weaponProficiencyLevelReq", &SpellDefinition::weaponProficiencyLevelReq),
            schema::field("costs", &SpellDefinition::costs),
            schema::field("scales", &SpellDefinition::scales),
            schema::field("castTimeTicks", &SpellDefinition::castTimeTicks),
            schema::field("cooldownTicks", &SpellDefinition::cooldownTicks),
            schema::field("rangeTiles", &SpellDefinition::rangeTiles),
            schema::field("aoeRadiusTiles", &SpellDefinition::aoeRadiusTiles),
            schema::field("basePower", &SpellDefinition::basePower),
            schema::field("isHealing", &SpellDefinition::isHealing),
            schema::field("projectileSpriteId", &SpellDefinition::projectileSpriteId),
            schema::field("pierce", &SpellDefinition::pierce),
            schema::field("animationId", &SpellDefinition::animationId),
            schema::field("statusEffectType", &SpellDefinition::statusEffectType),
            schema::field("statusMagnitude", &SpellDefinition::statusMagnitude),
            schema::field("statusDurationTicks", &SpellDefinition::statusDurationTicks),
            schema::field("warpMapId", &SpellDefinition::warpMapId),
            schema::field("warpX", &SpellDefinition::warpX),
            schema::field("warpY", &SpellDefinition::warpY),
            schema::field("maxTargets", &SpellDefinition::maxTargets),
            schema::field("allyTargetable", &SpellDefinition::allyTargetable),
            schema::field("groupTarget", &SpellDefinition::groupTarget),
            schema::field("cleanses", &SpellDefinition::cleanses),
            schema::field("rebirthReq", &SpellDefinition::rebirthReq),
            schema::field("promotionReq", &SpellDefinition::promotionReq),
            schema::field("killExtendTicks", &SpellDefinition::killExtendTicks),
            schema::field("revivePercent", &SpellDefinition::revivePercent),
            schema::field("hitCount", &SpellDefinition::hitCount),
            schema::field("maxHitCount", &SpellDefinition::maxHitCount),
            schema::field("baseDamagePercent", &SpellDefinition::baseDamagePercent),
            schema::field("baseDamagePercentPerLevel", &SpellDefinition::baseDamagePercentPerLevel),
            schema::field("powerPercentPerLevel", &SpellDefinition::powerPercentPerLevel),
            schema::field("maxSpellLevel", &SpellDefinition::maxSpellLevel),
            schema::field("castsPerLevel", &SpellDefinition::castsPerLevel),
            schema::field("schemaVersion", &SpellDefinition::schemaVersion)
        );
    }
};

struct ShopEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ShopEntry"; }

    int itemId = 0;
    int amount = 1;
    int currencyItemId = 1;
    int priceOverride = 0;

    bool operator==(const ShopEntry&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("itemId", &ShopEntry::itemId),
            schema::field("amount", &ShopEntry::amount),
            schema::field("currencyItemId", &ShopEntry::currencyItemId),
            schema::field("priceOverride", &ShopEntry::priceOverride)
        );
    }
};

struct ShopDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ShopDefinition"; }

    int id = 0;
    std::string name;
    int buyRatePercent = 100;
    int sellRatePercent = 50;
    int currencyItemId = 1;
    std::vector<ShopEntry> entries;
    int schemaVersion = ContentSchema::kCurrentVersion;

    bool operator==(const ShopDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ShopDefinition::id),
            schema::field("name", &ShopDefinition::name),
            schema::field("buyRatePercent", &ShopDefinition::buyRatePercent),
            schema::field("sellRatePercent", &ShopDefinition::sellRatePercent),
            schema::field("currencyItemId", &ShopDefinition::currencyItemId),
            schema::field("entries", &ShopDefinition::entries),
            schema::field("schemaVersion", &ShopDefinition::schemaVersion)
        );
    }
};

enum class ResourceCategory {
    TREE,
    ORE_VEIN,
    FISHING_SPOT,
    HERB_PATCH,
};

struct ResourceDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ResourceDefinition"; }

    int id = 0;
    std::string name;
    ResourceCategory category = ResourceCategory::TREE;
    int intactSpriteId = 1;
    int depletedSpriteId = 2;
    item::ToolType requiredTool = item::ToolType::HATCHET;
    int rewardItemId = 1;
    int minYield = 1;
    int maxYield = 2;
    int maxHealth = 3;
    int respawnTicks = 160;
    int64_t xpReward = 15;
    std::string emptyMessage = "There is nothing left to harvest right now.";
    std::string successMessage = "You harvest resources!";
    std::string swingText = "Chop!";
    std::vector<NpcDropEntry> bonusDrops;
    int animationId = 0;
    int schemaVersion = ContentSchema::kCurrentVersion;

    bool operator==(const ResourceDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ResourceDefinition::id),
            schema::field("name", &ResourceDefinition::name),
            schema::field("category", &ResourceDefinition::category),
            schema::field("intactSpriteId", &ResourceDefinition::intactSpriteId),
            schema::field("depletedSpriteId", &ResourceDefinition::depletedSpriteId),
            schema::field("requiredTool", &ResourceDefinition::requiredTool),
            schema::field("rewardItemId", &ResourceDefinition::rewardItemId),
            schema::field("minYield", &ResourceDefinition::minYield),
            schema::field("maxYield", &ResourceDefinition::maxYield),
            schema::field("maxHealth", &ResourceDefinition::maxHealth),
            schema::field("respawnTicks", &ResourceDefinition::respawnTicks),
            schema::field("xpReward", &ResourceDefinition::xpReward),
            schema::field("emptyMessage", &ResourceDefinition::emptyMessage),
            schema::field("successMessage", &ResourceDefinition::successMessage),
            schema::field("swingText", &ResourceDefinition::swingText),
            schema::field("bonusDrops", &ResourceDefinition::bonusDrops),
            schema::field("animationId", &ResourceDefinition::animationId),
            schema::field("schemaVersion", &ResourceDefinition::schemaVersion)
        );
    }
};

struct RecipeIngredient {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.RecipeIngredient"; }

    int itemId = 0;
    int amount = 1;

    bool operator==(const RecipeIngredient&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("itemId", &RecipeIngredient::itemId),
            schema::field("amount", &RecipeIngredient::amount)
        );
    }
};

enum class CraftingStationType {
    ANYWHERE,
    ANVIL,
    ALCHEMY_TABLE,
    COOKING_FIRE,
    WORKBENCH,
};

struct RecipeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.RecipeDefinition"; }

    int id = 0;
    std::string name;
    CraftingStationType stationType = CraftingStationType::ANYWHERE;
    int levelReq = 1;
    std::vector<RecipeIngredient> ingredients;
    int outputItemId = 0;
    int outputAmount = 1;
    int64_t xpReward = 20;
    std::string professionId;
    std::string branchId;
    int requiredProfessionLevel = 0;
    bool bonusEligible = true;
    int schemaVersion = ContentSchema::kCurrentVersion;

    bool operator==(const RecipeDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &RecipeDefinition::id),
            schema::field("name", &RecipeDefinition::name),
            schema::field("stationType", &RecipeDefinition::stationType),
            schema::field("levelReq", &RecipeDefinition::levelReq),
            schema::field("ingredients", &RecipeDefinition::ingredients),
            schema::field("outputItemId", &RecipeDefinition::outputItemId),
            schema::field("outputAmount", &RecipeDefinition::outputAmount),
            schema::field("xpReward", &RecipeDefinition::xpReward),
            schema::field("professionId", &RecipeDefinition::professionId),
            schema::field("branchId", &RecipeDefinition::branchId),
            schema::field("requiredProfessionLevel", &RecipeDefinition::requiredProfessionLevel),
            schema::field("bonusEligible", &RecipeDefinition::bonusEligible),
            schema::field("schemaVersion", &RecipeDefinition::schemaVersion)
        );
    }
};

struct AnimationDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.AnimationDefinition"; }

    int id = 0;
    std::string name;
    int spriteSheetId = 1;
    int frameCount = 5;
    int frameDurationMs = 80;
    std::string soundId;
    bool renderAboveEntities = true;
    int schemaVersion = ContentSchema::kCurrentVersion;

    bool operator==(const AnimationDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &AnimationDefinition::id),
            schema::field("name", &AnimationDefinition::name),
            schema::field("spriteSheetId", &AnimationDefinition::spriteSheetId),
            schema::field("frameCount", &AnimationDefinition::frameCount),
            schema::field("frameDurationMs", &AnimationDefinition::frameDurationMs),
            schema::field("soundId", &AnimationDefinition::soundId),
            schema::field("renderAboveEntities", &AnimationDefinition::renderAboveEntities),
            schema::field("schemaVersion", &AnimationDefinition::schemaVersion)
        );
    }
};

} // namespace morgana::domain::content

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::content::AbilityTerminology> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.AbilityTerminology"; }
    struct Entry { const char* name; morgana::domain::content::AbilityTerminology value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using T = morgana::domain::content::AbilityTerminology;
        return {{{"SPELLS", T::SPELLS}, {"SKILLS", T::SKILLS}}};
    }
};

template <>
struct EnumTraits<morgana::domain::content::NpcBehavior> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.NpcBehavior"; }
    struct Entry { const char* name; morgana::domain::content::NpcBehavior value; };
    static constexpr std::array<Entry, 8> entries() noexcept {
        using B = morgana::domain::content::NpcBehavior;
        return {{
            {"PASSIVE", B::PASSIVE}, {"ATTACK_ON_SIGHT", B::ATTACK_ON_SIGHT},
            {"GUARD", B::GUARD}, {"SHOPKEEPER", B::SHOPKEEPER},
            {"BANKER", B::BANKER}, {"GUILD_BANKER", B::GUILD_BANKER},
            {"QUEST_GIVER", B::QUEST_GIVER}, {"FRIENDLY_ROAM", B::FRIENDLY_ROAM},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::content::SpellTargetType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.SpellTargetType"; }
    struct Entry { const char* name; morgana::domain::content::SpellTargetType value; };
    static constexpr std::array<Entry, 7> entries() noexcept {
        using T = morgana::domain::content::SpellTargetType;
        return {{
            {"SELF", T::SELF}, {"SINGLE_TARGET", T::SINGLE_TARGET},
            {"DIRECTIONAL_PROJECTILE", T::DIRECTIONAL_PROJECTILE},
            {"AOE_SELF_CENTERED", T::AOE_SELF_CENTERED},
            {"AOE_TARGET_CENTERED", T::AOE_TARGET_CENTERED},
            {"GROUND_AOE", T::GROUND_AOE}, {"WARP", T::WARP},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::content::ResourceCategory> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.ResourceCategory"; }
    struct Entry { const char* name; morgana::domain::content::ResourceCategory value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using C = morgana::domain::content::ResourceCategory;
        return {{{"TREE", C::TREE}, {"ORE_VEIN", C::ORE_VEIN}, {"FISHING_SPOT", C::FISHING_SPOT}, {"HERB_PATCH", C::HERB_PATCH}}};
    }
};

template <>
struct EnumTraits<morgana::domain::content::CraftingStationType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.CraftingStationType"; }
    struct Entry { const char* name; morgana::domain::content::CraftingStationType value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using S = morgana::domain::content::CraftingStationType;
        return {{
            {"ANYWHERE", S::ANYWHERE}, {"ANVIL", S::ANVIL},
            {"ALCHEMY_TABLE", S::ALCHEMY_TABLE}, {"COOKING_FIRE", S::COOKING_FIRE},
            {"WORKBENCH", S::WORKBENCH},
        }};
    }
};

} // namespace morgana::domain::schema
