#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/game/Formula.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/game/GameHudAndUi.hpp"
#include "morgana/domain/game/GamePresentation.hpp"
#include "morgana/domain/game/GameProgressionRules.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/game/GameVillagersAndStance.hpp"
#include "morgana/domain/game/GameWorldSystems.hpp"
#include "morgana/domain/item/GearRules.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/item/ItemRolls.hpp"
#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"
#include "morgana/domain/onboarding/Onboarding.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

struct GameDefinition {
    static constexpr int kSchemaVersion = 1;
    static constexpr int kAttributeHardCap = 1'000'000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GameDefinition"; }

    int schemaVersion = kSchemaVersion;
    std::string engineApi = "1";
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> tags;
    std::optional<std::set<std::string>> capabilities = std::nullopt;
    std::vector<FullAttributeDefinition> attributes;
    std::vector<VitalDefinition> vitals;
    ProgressionDefinition progression;
    FullCombatDefinition combat;
    std::optional<ClockDefinition> clock = std::nullopt;
    std::optional<WeatherDefinition> weather = std::nullopt;
    std::optional<UiProfile> ui = std::nullopt;
    std::optional<HudDefinition> hud = std::nullopt;
    std::optional<SpriteProfile> sprites = std::nullopt;
    int tileArtSize = kDefaultTileArtSize;
    int inventorySlots = item::Inventory::kDefaultMaxSlots;
    std::optional<item::LootRules> loot = std::nullopt;
    std::optional<JumpDefinition> jump = std::nullopt;
    std::optional<SprintDefinition> sprint = std::nullopt;
    std::optional<TownGateDefinition> townGate = std::nullopt;
    std::optional<WeaponProficiencyConfig> weaponProficiency = std::nullopt;
    std::optional<SkillMasteryConfig> skillMastery = std::nullopt;
    std::optional<TrainingConfig> training = std::nullopt;
    std::optional<NobilityDefinition> nobility = std::nullopt;
    std::optional<BattlePowerDefinition> battlePower = std::nullopt;
    std::optional<DurabilityDefinition> durability = std::nullopt;
    std::optional<RebirthDefinition> rebirth = std::nullopt;
    std::optional<ParagonDefinition> paragon = std::nullopt;
    std::optional<RestedDefinition> rested = std::nullopt;
    std::optional<GearUpgradeDefinition> gearUpgrade = std::nullopt;
    std::optional<XpGaugeDefinition> xpGauge = std::nullopt;
    std::optional<PromotionDefinition> promotion = std::nullopt;
    std::optional<std::vector<EquipmentSlotDefinition>> equipmentSlots = std::nullopt;
    std::optional<DualWieldDefinition> dualWield = std::nullopt;
    std::optional<GhostDefinition> ghost = std::nullopt;
    std::optional<onboarding::OnboardingConfig> onboarding = std::nullopt;
    std::optional<GuildBankDefinition> guildBank = std::nullopt;
    std::optional<GuildDonationsDefinition> guildDonations = std::nullopt;
    std::optional<GuildWarDefinition> guildWar = std::nullopt;
    std::optional<BestiaryDefinition> bestiary = std::nullopt;
    std::optional<ExplorationDefinition> exploration = std::nullopt;
    std::optional<ArenaDefinition> arena = std::nullopt;
    std::optional<StallDefinition> stall = std::nullopt;
    std::optional<RunRulesDefinition> runs = std::nullopt;
    std::vector<BoonDefinition> boons;
    std::optional<SkillTreeDefinition> skillTree = std::nullopt;
    std::vector<ScheduleDefinition> schedules;
    std::optional<GameplayTuning> tuning = std::nullopt;
    std::map<int, ClassPassive> classPassives;
    std::optional<WorldObjectsDefinition> worldObjects = std::nullopt;
    std::optional<TerritoryDefinition> territory = std::nullopt;
    std::optional<FarmingDefinition> farming = std::nullopt;
    std::optional<HousingDefinition> housing = std::nullopt;
    std::optional<NpcSchedulesDefinition> npcSchedules = std::nullopt;
    std::optional<RelationshipsDefinition> relationships = std::nullopt;
    std::optional<WorldFlagsDefinition> worldFlags = std::nullopt;
    std::optional<CombatStanceDefinition> combatStance = std::nullopt;
    std::optional<PopulationScalingDefinition> populationScaling = std::nullopt;
    std::optional<map::WorldLayoutDefinition> worldLayout = std::nullopt;
    std::optional<LifeskillMasteryConfig> lifeskillMastery = std::nullopt;
    int maxInventorySlots = 48;
    int maxCompanions = 2;
    int maxBankSlots = 96;
    std::optional<CharacterAppearanceCatalog> appearance = std::nullopt;
    std::optional<EquipmentPassivesConfig> equipmentPassives = std::nullopt;
    std::optional<TurnRulesDefinition> turns = std::nullopt;
    std::optional<SwarmRulesDefinition> swarm = std::nullopt;
    std::optional<SimulationDefinition> simulation = std::nullopt;
    std::optional<PhysicsDefinition> physics = std::nullopt;
    std::optional<LightingProfile> lighting = std::nullopt;

    int tickRateHz() const noexcept {
        return simulation.has_value() ? simulation->tickRateHz : SimulationDefinition::kDefaultTickRateHz;
    }
    int tickDeltaMs() const noexcept { return 1000 / tickRateHz(); }
    int64_t tickPeriodNanos() const noexcept { return 1'000'000'000LL / tickRateHz(); }
    const ClassPassive& passiveOf(int classId) const noexcept;
    std::vector<EquipmentSlotDefinition> slots() const;
    GameplayTuning gameplayTuning() const;
    int brokenGearStatPercent() const noexcept;
    item::GearRules gearRules() const;
    bool hasSlot(const item::EquipmentSlot& slot) const;

    static const std::set<std::string>& reservedNames();

    bool operator==(const GameDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("schemaVersion", &GameDefinition::schemaVersion),
            schema::field("engineApi", &GameDefinition::engineApi),
            schema::field("id", &GameDefinition::id),
            schema::field("name", &GameDefinition::name),
            schema::field("description", &GameDefinition::description),
            schema::field("tags", &GameDefinition::tags),
            schema::field("capabilities", &GameDefinition::capabilities),
            schema::field("attributes", &GameDefinition::attributes),
            schema::field("vitals", &GameDefinition::vitals),
            schema::field("progression", &GameDefinition::progression),
            schema::field("combat", &GameDefinition::combat),
            schema::field("clock", &GameDefinition::clock),
            schema::field("weather", &GameDefinition::weather),
            schema::field("ui", &GameDefinition::ui),
            schema::field("hud", &GameDefinition::hud),
            schema::field("sprites", &GameDefinition::sprites),
            schema::field("tileArtSize", &GameDefinition::tileArtSize),
            schema::field("inventorySlots", &GameDefinition::inventorySlots),
            schema::field("loot", &GameDefinition::loot),
            schema::field("jump", &GameDefinition::jump),
            schema::field("sprint", &GameDefinition::sprint),
            schema::field("townGate", &GameDefinition::townGate),
            schema::field("weaponProficiency", &GameDefinition::weaponProficiency),
            schema::field("skillMastery", &GameDefinition::skillMastery),
            schema::field("training", &GameDefinition::training),
            schema::field("nobility", &GameDefinition::nobility),
            schema::field("battlePower", &GameDefinition::battlePower),
            schema::field("durability", &GameDefinition::durability),
            schema::field("rebirth", &GameDefinition::rebirth),
            schema::field("paragon", &GameDefinition::paragon),
            schema::field("rested", &GameDefinition::rested),
            schema::field("gearUpgrade", &GameDefinition::gearUpgrade),
            schema::field("xpGauge", &GameDefinition::xpGauge),
            schema::field("promotion", &GameDefinition::promotion),
            schema::field("equipmentSlots", &GameDefinition::equipmentSlots),
            schema::field("dualWield", &GameDefinition::dualWield),
            schema::field("ghost", &GameDefinition::ghost),
            schema::field("onboarding", &GameDefinition::onboarding),
            schema::field("guildBank", &GameDefinition::guildBank),
            schema::field("guildDonations", &GameDefinition::guildDonations),
            schema::field("guildWar", &GameDefinition::guildWar),
            schema::field("bestiary", &GameDefinition::bestiary),
            schema::field("exploration", &GameDefinition::exploration),
            schema::field("arena", &GameDefinition::arena),
            schema::field("stall", &GameDefinition::stall),
            schema::field("runs", &GameDefinition::runs),
            schema::field("boons", &GameDefinition::boons),
            schema::field("skillTree", &GameDefinition::skillTree),
            schema::field("schedules", &GameDefinition::schedules),
            schema::field("tuning", &GameDefinition::tuning),
            schema::field("classPassives", &GameDefinition::classPassives),
            schema::field("worldObjects", &GameDefinition::worldObjects),
            schema::field("territory", &GameDefinition::territory),
            schema::field("farming", &GameDefinition::farming),
            schema::field("housing", &GameDefinition::housing),
            schema::field("npcSchedules", &GameDefinition::npcSchedules),
            schema::field("relationships", &GameDefinition::relationships),
            schema::field("worldFlags", &GameDefinition::worldFlags),
            schema::field("combatStance", &GameDefinition::combatStance),
            schema::field("populationScaling", &GameDefinition::populationScaling),
            schema::field("worldLayout", &GameDefinition::worldLayout),
            schema::field("lifeskillMastery", &GameDefinition::lifeskillMastery),
            schema::field("maxInventorySlots", &GameDefinition::maxInventorySlots),
            schema::field("maxCompanions", &GameDefinition::maxCompanions),
            schema::field("maxBankSlots", &GameDefinition::maxBankSlots),
            schema::field("appearance", &GameDefinition::appearance),
            schema::field("equipmentPassives", &GameDefinition::equipmentPassives),
            schema::field("turns", &GameDefinition::turns),
            schema::field("swarm", &GameDefinition::swarm),
            schema::field("simulation", &GameDefinition::simulation),
            schema::field("physics", &GameDefinition::physics),
            schema::field("lighting", &GameDefinition::lighting)
        );
    }
};

struct BlankGame {
    static constexpr const char* kId = "blank";
    static constexpr const char* kName = "Blank Game";
    static GameDefinition definition();
};

class CompiledGame {
public:
    static CompiledGame compile(const GameDefinition& definition);
    static CompiledGame compileUnchecked(const GameDefinition& definition);

    const GameDefinition& definition() const noexcept { return definition_; }
    CompiledGameCore toCore() const;
    const std::string& lifeVitalId() const noexcept { return lifeVitalId_; }
    const std::vector<std::string>& attributeIds() const noexcept { return attributeIds_; }
    const std::vector<std::string>& vitalIds() const noexcept { return vitalIds_; }

    const FullAttributeDefinition& attribute(std::string_view id) const;
    int clampAttribute(std::string_view id, int64_t value) const;

    int64_t vitalMax(std::string_view vitalId, int level, const std::map<std::string, int>& attributes, int64_t bonus = 0) const;
    std::optional<int> regenEveryTicks(std::string_view vitalId) const;
    std::optional<int64_t> regenAmount(std::string_view vitalId, int level, const std::map<std::string, int>& attributes) const;

    std::optional<int64_t> xpToNext(int level) const;
    std::optional<int64_t> xpToNext(const entity::CharacterState& character) const;

    int64_t meleeDamage(const std::map<std::string, int>& attacker,
                        const std::map<std::string, int>& defender,
                        int64_t weapon,
                        int64_t armor,
                        bool crit) const;
    int64_t rangedDamage(const std::map<std::string, int>& attacker,
                         const std::map<std::string, int>& defender,
                         int64_t weapon,
                         int64_t ammo,
                         int64_t armor,
                         bool crit) const;
    int64_t spellOutput(const std::map<std::string, int>& caster,
                        const std::map<std::string, int>& target,
                        int64_t basePower,
                        bool scales,
                        bool heals) const;
    int64_t critChanceBp(const std::map<std::string, int>& attacker) const;
    int64_t dodgeChanceBp(const std::map<std::string, int>& attacker,
                          const std::map<std::string, int>& defender) const;
    bool hasDamageTaken() const noexcept { return damageTaken_.has_value(); }
    int64_t damageTaken(const std::map<std::string, int>& defender, int64_t damage, int64_t armor) const;

private:
    CompiledGame(GameDefinition def,
                 std::string lifeVitalId,
                 std::vector<std::string> attrIds,
                 std::vector<std::string> vitalIds,
                 std::map<std::string, FullAttributeDefinition> attrsById,
                 std::map<std::string, Formula> maxFormulas,
                 std::map<std::string, Formula> regenFormulas,
                 std::optional<Formula> xpFormula,
                 Formula melee,
                 Formula ranged,
                 Formula spell,
                 Formula critChance,
                 Formula dodgeChance,
                 std::optional<Formula> damageTaken);

    GameDefinition definition_;
    std::string lifeVitalId_;
    std::vector<std::string> attributeIds_;
    std::vector<std::string> vitalIds_;
    std::map<std::string, FullAttributeDefinition> attributesById_;
    std::map<std::string, Formula> maxFormulas_;
    std::map<std::string, Formula> regenFormulas_;
    std::optional<Formula> xpFormula_;
    Formula melee_;
    Formula ranged_;
    Formula spell_;
    Formula critChance_;
    Formula dodgeChance_;
    std::optional<Formula> damageTaken_;
};

} // namespace morgana::domain::game
