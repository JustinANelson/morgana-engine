#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::game {

struct GameDefinition;

struct SkillMasteryProgressMode {
    static constexpr const char* kUses = "USES";
    static constexpr const char* kDamage = "DAMAGE";
};

struct SkillMasteryConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SkillMasteryConfig"; }
    bool enabled = true;
    int maxLevel = 20;
    int usesPerLevel = 20;
    double levelCurveExponent = 1.0;
    int damagePercentPerLevel = 2;
    int softCapLevel = 0;
    int tailDamagePermillePerLevel = 0;
    std::string progressMode = SkillMasteryProgressMode::kUses;
    int progressPerTargetLife = 1000;
    int levelGapBonusPercentPerLevel = 10;
    int maxLevelGapBonusPercent = 50;
    int levelGapPenaltyPercentPerLevel = 15;
    int trivialLevelGap = 6;
    int trainingProgressPerHit = 200;

    int toNext(int level) const noexcept { return MasteryCurve::toNext(usesPerLevel, levelCurveExponent, level); }
    int bonusPermille(int level) const noexcept { return MasteryCurve::bonusPermille(level, damagePercentPerLevel, softCapLevel, tailDamagePermillePerLevel); }
    bool isDamageMode() const noexcept { return progressMode == SkillMasteryProgressMode::kDamage; }
    int levelGapPercent(int playerLevel, int targetLevel) const noexcept;
    int damageProgress(int damageDealt, int targetMaxLife, int playerLevel, int targetLevel) const noexcept;

    bool operator==(const SkillMasteryConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &SkillMasteryConfig::enabled),
            schema::field("maxLevel", &SkillMasteryConfig::maxLevel),
            schema::field("usesPerLevel", &SkillMasteryConfig::usesPerLevel),
            schema::field("levelCurveExponent", &SkillMasteryConfig::levelCurveExponent),
            schema::field("damagePercentPerLevel", &SkillMasteryConfig::damagePercentPerLevel),
            schema::field("softCapLevel", &SkillMasteryConfig::softCapLevel),
            schema::field("tailDamagePermillePerLevel", &SkillMasteryConfig::tailDamagePermillePerLevel),
            schema::field("progressMode", &SkillMasteryConfig::progressMode),
            schema::field("progressPerTargetLife", &SkillMasteryConfig::progressPerTargetLife),
            schema::field("levelGapBonusPercentPerLevel", &SkillMasteryConfig::levelGapBonusPercentPerLevel),
            schema::field("maxLevelGapBonusPercent", &SkillMasteryConfig::maxLevelGapBonusPercent),
            schema::field("levelGapPenaltyPercentPerLevel", &SkillMasteryConfig::levelGapPenaltyPercentPerLevel),
            schema::field("trivialLevelGap", &SkillMasteryConfig::trivialLevelGap),
            schema::field("trainingProgressPerHit", &SkillMasteryConfig::trainingProgressPerHit)
        );
    }
};

struct TrainingConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TrainingConfig"; }
    bool enabled = true;
    int offlineHitsPerMinute = 6;
    int onlineAfkDailyLimitMinutes = 30;
    int onlineAfkHitsPerMinute = 12;
    int onlineAfkIntervalTicks = 100;
    bool operator==(const TrainingConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &TrainingConfig::enabled),
            schema::field("offlineHitsPerMinute", &TrainingConfig::offlineHitsPerMinute),
            schema::field("onlineAfkDailyLimitMinutes", &TrainingConfig::onlineAfkDailyLimitMinutes),
            schema::field("onlineAfkHitsPerMinute", &TrainingConfig::onlineAfkHitsPerMinute),
            schema::field("onlineAfkIntervalTicks", &TrainingConfig::onlineAfkIntervalTicks)
        );
    }
};

struct LifeskillBranchDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.LifeskillBranchDefinition"; }
    std::string id;
    std::string name;
    std::string description;
    int bonusPercentPerLevel = 4;
    int extraHarvestHitAtLevel = 0;
    bool operator==(const LifeskillBranchDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &LifeskillBranchDefinition::id),
            schema::field("name", &LifeskillBranchDefinition::name),
            schema::field("description", &LifeskillBranchDefinition::description),
            schema::field("bonusPercentPerLevel", &LifeskillBranchDefinition::bonusPercentPerLevel),
            schema::field("extraHarvestHitAtLevel", &LifeskillBranchDefinition::extraHarvestHitAtLevel)
        );
    }
};

struct LifeskillDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.LifeskillDefinition"; }
    std::string id;
    std::string name;
    std::string kind = "GATHERING";
    std::vector<std::string> resourceCategories;
    std::vector<std::string> stationTypes;
    std::vector<LifeskillBranchDefinition> branches;
    bool operator==(const LifeskillDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &LifeskillDefinition::id),
            schema::field("name", &LifeskillDefinition::name),
            schema::field("kind", &LifeskillDefinition::kind),
            schema::field("resourceCategories", &LifeskillDefinition::resourceCategories),
            schema::field("stationTypes", &LifeskillDefinition::stationTypes),
            schema::field("branches", &LifeskillDefinition::branches)
        );
    }
};

struct LifeskillMasteryConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.LifeskillMasteryConfig"; }
    bool enabled = true;
    int apprenticeMaxLevel = 5;
    int journeymanMaxLevel = 12;
    int grandmasterMaxLevel = 20;
    int maxJourneymanBranches = 3;
    int maxGrandmasterBranches = 1;
    int actionsPerLevel = 10;
    int apprenticeBonusPercentPerLevel = 2;
    std::vector<LifeskillDefinition> lifeskills;
    const LifeskillDefinition* findLifeskill(std::string_view id) const noexcept;
    std::optional<std::pair<const LifeskillDefinition*, const LifeskillBranchDefinition*>> findBranchWithParent(std::string_view branchId) const noexcept;
    bool operator==(const LifeskillMasteryConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &LifeskillMasteryConfig::enabled),
            schema::field("apprenticeMaxLevel", &LifeskillMasteryConfig::apprenticeMaxLevel),
            schema::field("journeymanMaxLevel", &LifeskillMasteryConfig::journeymanMaxLevel),
            schema::field("grandmasterMaxLevel", &LifeskillMasteryConfig::grandmasterMaxLevel),
            schema::field("maxJourneymanBranches", &LifeskillMasteryConfig::maxJourneymanBranches),
            schema::field("maxGrandmasterBranches", &LifeskillMasteryConfig::maxGrandmasterBranches),
            schema::field("actionsPerLevel", &LifeskillMasteryConfig::actionsPerLevel),
            schema::field("apprenticeBonusPercentPerLevel", &LifeskillMasteryConfig::apprenticeBonusPercentPerLevel),
            schema::field("lifeskills", &LifeskillMasteryConfig::lifeskills)
        );
    }
};

struct EquipmentPassiveCategory {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.EquipmentPassiveCategory"; }
    std::string id;
    std::string name;
    std::vector<std::string> itemTypes;
    int unlockProficiencyLevel = 3;
    std::string passiveName;
    std::string passiveDescription;
    int maxHpPercent = 0;
    int maxMpPercent = 0;
    int armorDefenseBonus = 0;
    int moveSpeedPercent = 0;
    int critChanceBpBonus = 0;
    int attackDamagePercent = 0;
    bool operator==(const EquipmentPassiveCategory&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &EquipmentPassiveCategory::id),
            schema::field("name", &EquipmentPassiveCategory::name),
            schema::field("itemTypes", &EquipmentPassiveCategory::itemTypes),
            schema::field("unlockProficiencyLevel", &EquipmentPassiveCategory::unlockProficiencyLevel),
            schema::field("passiveName", &EquipmentPassiveCategory::passiveName),
            schema::field("passiveDescription", &EquipmentPassiveCategory::passiveDescription),
            schema::field("maxHpPercent", &EquipmentPassiveCategory::maxHpPercent),
            schema::field("maxMpPercent", &EquipmentPassiveCategory::maxMpPercent),
            schema::field("armorDefenseBonus", &EquipmentPassiveCategory::armorDefenseBonus),
            schema::field("moveSpeedPercent", &EquipmentPassiveCategory::moveSpeedPercent),
            schema::field("critChanceBpBonus", &EquipmentPassiveCategory::critChanceBpBonus),
            schema::field("attackDamagePercent", &EquipmentPassiveCategory::attackDamagePercent)
        );
    }
};

struct EquipmentPassivesConfig {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.EquipmentPassivesConfig"; }
    bool enabled = true;
    int maxLevel = 99;
    int progressPerLevel = 250;
    double levelCurveExponent = 1.6;
    std::vector<EquipmentPassiveCategory> categories;
    int toNext(int level) const noexcept { return MasteryCurve::toNext(progressPerLevel, levelCurveExponent, level); }
    bool operator==(const EquipmentPassivesConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &EquipmentPassivesConfig::enabled),
            schema::field("maxLevel", &EquipmentPassivesConfig::maxLevel),
            schema::field("progressPerLevel", &EquipmentPassivesConfig::progressPerLevel),
            schema::field("levelCurveExponent", &EquipmentPassivesConfig::levelCurveExponent),
            schema::field("categories", &EquipmentPassivesConfig::categories)
        );
    }
};

struct EquipmentPassiveBonuses {
    int maxHpPercent = 0;
    int maxMpPercent = 0;
    int armorDefenseBonus = 0;
    int moveSpeedPercent = 0;
    int critChanceBpBonus = 0;
    int attackDamagePercent = 0;
    int vitalMaxPercent(std::string_view vitalId) const noexcept;
    static std::vector<EquipmentPassiveCategory> activeCategories(const entity::CharacterState& player,
                                                                    const GameDefinition& definition,
                                                                    const std::map<int, item::ItemDefinition>& items);
    static EquipmentPassiveBonuses resolve(const entity::CharacterState& player,
                                           const GameDefinition& definition,
                                           const std::map<int, item::ItemDefinition>& items);
    bool operator==(const EquipmentPassiveBonuses&) const = default;
};

struct BoonDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.BoonDefinition"; }
    std::string id;
    std::string name;
    std::string description;
    int maxStacks = 1;
    bool runOnly = true;
    int weight = 100;
    std::map<std::string, int> attributeBonuses;
    int attackDamageBonus = 0;
    int armorDefenseBonus = 0;
    int critChanceBpBonus = 0;
    int lifeLeechPercentBonus = 0;
    bool operator==(const BoonDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &BoonDefinition::id),
            schema::field("name", &BoonDefinition::name),
            schema::field("description", &BoonDefinition::description),
            schema::field("maxStacks", &BoonDefinition::maxStacks),
            schema::field("runOnly", &BoonDefinition::runOnly),
            schema::field("weight", &BoonDefinition::weight),
            schema::field("attributeBonuses", &BoonDefinition::attributeBonuses),
            schema::field("attackDamageBonus", &BoonDefinition::attackDamageBonus),
            schema::field("armorDefenseBonus", &BoonDefinition::armorDefenseBonus),
            schema::field("critChanceBpBonus", &BoonDefinition::critChanceBpBonus),
            schema::field("lifeLeechPercentBonus", &BoonDefinition::lifeLeechPercentBonus)
        );
    }
};

struct SkillNodeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SkillNodeDefinition"; }
    std::string id;
    std::string name;
    std::string description;
    std::set<int> classIds;
    int maxRank = 3;
    int minLevel = 1;
    std::set<std::string> requiresNodes;
    int grantsSpellId = 0;
    std::map<std::string, int> attributeBonuses;
    int attackDamageBonus = 0;
    int armorDefenseBonus = 0;
    int critChanceBpBonus = 0;
    bool operator==(const SkillNodeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &SkillNodeDefinition::id),
            schema::field("name", &SkillNodeDefinition::name),
            schema::field("description", &SkillNodeDefinition::description),
            schema::field("classIds", &SkillNodeDefinition::classIds),
            schema::field("maxRank", &SkillNodeDefinition::maxRank),
            schema::field("minLevel", &SkillNodeDefinition::minLevel),
            schema::field("requires", &SkillNodeDefinition::requiresNodes),
            schema::field("grantsSpellId", &SkillNodeDefinition::grantsSpellId),
            schema::field("attributeBonuses", &SkillNodeDefinition::attributeBonuses),
            schema::field("attackDamageBonus", &SkillNodeDefinition::attackDamageBonus),
            schema::field("armorDefenseBonus", &SkillNodeDefinition::armorDefenseBonus),
            schema::field("critChanceBpBonus", &SkillNodeDefinition::critChanceBpBonus)
        );
    }
};

struct SkillTreeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SkillTreeDefinition"; }
    bool enabled = true;
    int pointsPerLevel = 1;
    std::vector<SkillNodeDefinition> nodes;
    bool operator==(const SkillTreeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &SkillTreeDefinition::enabled),
            schema::field("pointsPerLevel", &SkillTreeDefinition::pointsPerLevel),
            schema::field("nodes", &SkillTreeDefinition::nodes)
        );
    }
};

struct BuildBonuses {
    static constexpr const char* kBoonVarPrefix = "boon:";
    static constexpr const char* kSkillVarPrefix = "skill:";
    static int boonStacks(const entity::CharacterState& ch, std::string_view boonId);
    static int skillRank(const entity::CharacterState& ch, std::string_view nodeId);
    static int spentSkillPoints(const entity::CharacterState& ch, const SkillTreeDefinition& tree);
    static int availableSkillPoints(const entity::CharacterState& ch, const SkillTreeDefinition& tree);
    static std::map<std::string, int> attributeBonuses(const entity::CharacterState& ch, const GameDefinition& def);
    static int attackDamageBonus(const entity::CharacterState& ch, const GameDefinition& def);
    static int armorDefenseBonus(const entity::CharacterState& ch, const GameDefinition& def);
    static int critChanceBpBonus(const entity::CharacterState& ch, const GameDefinition& def);
    static int lifeLeechPercentBonus(const entity::CharacterState& ch, const GameDefinition& def);
};

struct NobilityRank {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.NobilityRank"; }
    std::string id;
    std::string name;
    int minDonation = 0;
    int battlePower = 0;
    bool operator==(const NobilityRank&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &NobilityRank::id),
            schema::field("name", &NobilityRank::name),
            schema::field("minDonation", &NobilityRank::minDonation),
            schema::field("battlePower", &NobilityRank::battlePower)
        );
    }
};

struct NobilityDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.NobilityDefinition"; }
    bool enabled = true;
    std::string donationVariable = "nobility_donated";
    std::vector<NobilityRank> ranks;
    const NobilityRank* rankFor(int donated) const noexcept;
    const NobilityRank* nextRank(int donated) const noexcept;
    int donated(const entity::CharacterState& ch) const;
    const NobilityRank* rankOf(const entity::CharacterState& ch) const;
    bool operator==(const NobilityDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &NobilityDefinition::enabled),
            schema::field("donationVariable", &NobilityDefinition::donationVariable),
            schema::field("ranks", &NobilityDefinition::ranks)
        );
    }
};

struct BattlePowerDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.BattlePowerDefinition"; }
    bool enabled = true;
    int perLevel = 1;
    int perItemLevel = 0;
    int perPlus = 1;
    int perGem = 0;
    std::map<std::string, int> rarityPoints;
    int of(const entity::CharacterState& ch, const GameDefinition& game, const std::map<int, item::ItemDefinition>& items) const;
    bool operator==(const BattlePowerDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &BattlePowerDefinition::enabled),
            schema::field("perLevel", &BattlePowerDefinition::perLevel),
            schema::field("perItemLevel", &BattlePowerDefinition::perItemLevel),
            schema::field("perPlus", &BattlePowerDefinition::perPlus),
            schema::field("perGem", &BattlePowerDefinition::perGem),
            schema::field("rarityPoints", &BattlePowerDefinition::rarityPoints)
        );
    }
};

struct SocketCost {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SocketCost"; }
    std::map<int, int> materials;
    bool operator==(const SocketCost&) const = default;
    static constexpr auto schemaFields() noexcept { return std::make_tuple(schema::field("materials", &SocketCost::materials)); }
};

struct QualityStep {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.QualityStep"; }
    std::string rarityId;
    int chanceBasisPoints = 10'000;
    int materialAmount = 1;
    int materialItemId = 0;
    bool operator==(const QualityStep&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("rarityId", &QualityStep::rarityId),
            schema::field("chanceBasisPoints", &QualityStep::chanceBasisPoints),
            schema::field("materialAmount", &QualityStep::materialAmount),
            schema::field("materialItemId", &QualityStep::materialItemId)
        );
    }
};

struct QualityUpgradeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.QualityUpgradeDefinition"; }
    std::vector<QualityStep> steps;
    int pityBonusBasisPointsPerStack = 0;
    int maxPityStacks = 0;
    int pityGainPerFailure = 1;
    int socketChanceBasisPoints = 0;
    bool operator==(const QualityUpgradeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("steps", &QualityUpgradeDefinition::steps),
            schema::field("pityBonusBasisPointsPerStack", &QualityUpgradeDefinition::pityBonusBasisPointsPerStack),
            schema::field("maxPityStacks", &QualityUpgradeDefinition::maxPityStacks),
            schema::field("pityGainPerFailure", &QualityUpgradeDefinition::pityGainPerFailure),
            schema::field("socketChanceBasisPoints", &QualityUpgradeDefinition::socketChanceBasisPoints)
        );
    }
};

struct EnhancementTier {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.EnhancementTier"; }
    int plus = 1;
    int chanceBasisPoints = 10'000;
    int materialItemId = 0;
    int materialAmount = 1;
    bool operator==(const EnhancementTier&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("plus", &EnhancementTier::plus),
            schema::field("chanceBasisPoints", &EnhancementTier::chanceBasisPoints),
            schema::field("materialItemId", &EnhancementTier::materialItemId),
            schema::field("materialAmount", &EnhancementTier::materialAmount)
        );
    }
};

struct EnhancementDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.EnhancementDefinition"; }
    std::vector<EnhancementTier> tiers;
    int pityBonusBasisPointsPerStack = 0;
    int maxPityStacks = 0;
    int pityGainPerFailure = 1;
    int failDurabilityLoss = 0;
    int dropPlusOnFailFrom = 0;
    bool operator==(const EnhancementDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tiers", &EnhancementDefinition::tiers),
            schema::field("pityBonusBasisPointsPerStack", &EnhancementDefinition::pityBonusBasisPointsPerStack),
            schema::field("maxPityStacks", &EnhancementDefinition::maxPityStacks),
            schema::field("pityGainPerFailure", &EnhancementDefinition::pityGainPerFailure),
            schema::field("failDurabilityLoss", &EnhancementDefinition::failDurabilityLoss),
            schema::field("dropPlusOnFailFrom", &EnhancementDefinition::dropPlusOnFailFrom)
        );
    }
};

struct CompositionDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CompositionDefinition"; }
    bool enabled = true;
    int maxPlus = item::ItemStack::kMaxPlus;
    std::vector<int> pointsForNextPlus = {10, 20, 40, 80, 160, 320, 600, 1000, 1600, 2400, 3600, 5000};
    std::vector<int> fodderPointsByPlus = {2, 10, 30, 70, 150, 310, 630, 1230, 2230, 3830, 6230, 9830};
    std::map<int, int> stonePointsByItemId;
    bool operator==(const CompositionDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &CompositionDefinition::enabled),
            schema::field("maxPlus", &CompositionDefinition::maxPlus),
            schema::field("pointsForNextPlus", &CompositionDefinition::pointsForNextPlus),
            schema::field("fodderPointsByPlus", &CompositionDefinition::fodderPointsByPlus),
            schema::field("stonePointsByItemId", &CompositionDefinition::stonePointsByItemId)
        );
    }
};

struct GearUpgradeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GearUpgradeDefinition"; }
    bool enabled = true;
    int maxSockets = 2;
    std::optional<EnhancementDefinition> enhancement = std::nullopt;
    std::optional<CompositionDefinition> composition = std::nullopt;
    std::optional<QualityUpgradeDefinition> quality = std::nullopt;
    std::vector<SocketCost> socketCosts;
    bool operator==(const GearUpgradeDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &GearUpgradeDefinition::enabled),
            schema::field("maxSockets", &GearUpgradeDefinition::maxSockets),
            schema::field("enhancement", &GearUpgradeDefinition::enhancement),
            schema::field("composition", &GearUpgradeDefinition::composition),
            schema::field("quality", &GearUpgradeDefinition::quality),
            schema::field("socketCosts", &GearUpgradeDefinition::socketCosts)
        );
    }
};

struct PromotionTier {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.PromotionTier"; }
    std::string name;
    int minLevel = 1;
    int bonusStatPoints = 0;
    std::vector<int> grantSpellIds;
    std::map<int, std::string> classNames;
    std::map<int, std::vector<int>> classGrantSpellIds;
    bool operator==(const PromotionTier&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &PromotionTier::name),
            schema::field("minLevel", &PromotionTier::minLevel),
            schema::field("bonusStatPoints", &PromotionTier::bonusStatPoints),
            schema::field("grantSpellIds", &PromotionTier::grantSpellIds),
            schema::field("classNames", &PromotionTier::classNames),
            schema::field("classGrantSpellIds", &PromotionTier::classGrantSpellIds)
        );
    }
};

struct PromotionDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.PromotionDefinition"; }
    bool enabled = true;
    std::string variable = "promotion";
    std::string startName = "Novice";
    std::vector<PromotionTier> tiers;
    int tierOf(const entity::CharacterState& ch) const;
    std::string nameOf(int tier, int classId = 0) const;
    bool operator==(const PromotionDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &PromotionDefinition::enabled),
            schema::field("variable", &PromotionDefinition::variable),
            schema::field("startName", &PromotionDefinition::startName),
            schema::field("tiers", &PromotionDefinition::tiers)
        );
    }
};

struct RebirthDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.RebirthDefinition"; }
    bool enabled = true;
    int minLevel = 120;
    int resetLevel = 15;
    int maxRebirths = 2;
    std::string countVariable = "rebirths";
    int bonusStatPointsPerRebirth = 0;
    bool allowClassChange = true;
    std::map<int, std::vector<int>> grantSpellIds;
    int count(const entity::CharacterState& ch) const;
    bool operator==(const RebirthDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &RebirthDefinition::enabled),
            schema::field("minLevel", &RebirthDefinition::minLevel),
            schema::field("resetLevel", &RebirthDefinition::resetLevel),
            schema::field("maxRebirths", &RebirthDefinition::maxRebirths),
            schema::field("countVariable", &RebirthDefinition::countVariable),
            schema::field("bonusStatPointsPerRebirth", &RebirthDefinition::bonusStatPointsPerRebirth),
            schema::field("allowClassChange", &RebirthDefinition::allowClassChange),
            schema::field("grantSpellIds", &RebirthDefinition::grantSpellIds)
        );
    }
};

struct ParagonDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ParagonDefinition"; }
    bool enabled = true;
    std::string variable = "paragon";
    int64_t xpBase = 100'000;
    int64_t xpStep = 10'000;
    int statPointsPerLevel = 1;
    int maxLevels = 500;
    int level(const entity::CharacterState& ch) const;
    int64_t costToNext(int current) const noexcept { return xpBase + xpStep * static_cast<int64_t>(std::max(0, current)); }
    bool operator==(const ParagonDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &ParagonDefinition::enabled),
            schema::field("variable", &ParagonDefinition::variable),
            schema::field("xpBase", &ParagonDefinition::xpBase),
            schema::field("xpStep", &ParagonDefinition::xpStep),
            schema::field("statPointsPerLevel", &ParagonDefinition::statPointsPerLevel),
            schema::field("maxLevels", &ParagonDefinition::maxLevels)
        );
    }
};

} // namespace morgana::domain::game
