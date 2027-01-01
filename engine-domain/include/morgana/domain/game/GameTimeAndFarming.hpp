#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/MapExtras.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

enum class DayPhase { NIGHT, DAWN, DAY, DUSK };

struct ClockDefinition {
    static constexpr int kDefaultDawnStart = 230;
    static constexpr int kDefaultDayStart = 300;
    static constexpr int kDefaultDuskStart = 700;
    static constexpr int kDefaultNightStart = 770;
    static constexpr int kDefaultNightLight = 150;
    static constexpr int kDefaultDayLengthTicks = 1200;
    static constexpr int kDefaultDaysPerSeason = 7;
    static constexpr int kMinDayLengthTicks = 200;
    static constexpr int kMaxDayLengthTicks = 1'000'000;
    static constexpr int kMaxDaysPerSeason = 365;
    static constexpr int kMaxSeasons = 12;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ClockDefinition"; }

    int dayLengthTicks = kDefaultDayLengthTicks;
    int daysPerSeason = kDefaultDaysPerSeason;
    std::vector<std::string> seasons = {"Spring", "Summer", "Autumn", "Winter"};
    int startTimePermille = 350;
    bool dayNight = false;
    int dawnStartPermille = kDefaultDawnStart;
    int dayStartPermille = kDefaultDayStart;
    int duskStartPermille = kDefaultDuskStart;
    int nightStartPermille = kDefaultNightStart;
    int nightLight = kDefaultNightLight;

    DayPhase phaseAt(int permille) const noexcept;
    int lightAt(int permille) const noexcept;

    bool operator==(const ClockDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("dayLengthTicks", &ClockDefinition::dayLengthTicks),
            schema::field("daysPerSeason", &ClockDefinition::daysPerSeason),
            schema::field("seasons", &ClockDefinition::seasons),
            schema::field("startTimePermille", &ClockDefinition::startTimePermille),
            schema::field("dayNight", &ClockDefinition::dayNight),
            schema::field("dawnStartPermille", &ClockDefinition::dawnStartPermille),
            schema::field("dayStartPermille", &ClockDefinition::dayStartPermille),
            schema::field("duskStartPermille", &ClockDefinition::duskStartPermille),
            schema::field("nightStartPermille", &ClockDefinition::nightStartPermille),
            schema::field("nightLight", &ClockDefinition::nightLight)
        );
    }
};

struct ClockTime {
    int64_t day = 0;
    int dayOfSeason = 1;
    int seasonIndex = 0;
    std::string seasonName;
    int64_t year = 0;
    int timeOfDayPermille = 0;
    DayPhase phase = DayPhase::NIGHT;
    int light = 0;

    std::string clockText() const;
    bool operator==(const ClockTime&) const = default;
};

class WorldClock {
public:
    static constexpr int kNightLight = ClockDefinition::kDefaultNightLight;
    explicit WorldClock(ClockDefinition def) : def_(std::move(def)) {}

    const ClockDefinition& definition() const noexcept { return def_; }
    ClockTime at(int64_t tick) const;
    int64_t seasonLengthTicks() const noexcept { return static_cast<int64_t>(def_.dayLengthTicks) * static_cast<int64_t>(def_.daysPerSeason); }
    int64_t seasonStartTick(int64_t tick) const noexcept;

    static DayPhase phaseAt(int permille) noexcept;
    static int lightAt(int permille) noexcept;

private:
    ClockDefinition def_;
};

struct WeatherState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WeatherState"; }
    map::WeatherType type = map::WeatherType::NONE;
    float intensity = 0.5f;
    int weight = 1;
    bool operator==(const WeatherState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("type", &WeatherState::type),
            schema::field("intensity", &WeatherState::intensity),
            schema::field("weight", &WeatherState::weight)
        );
    }
};

struct WeatherZone {
    static constexpr int kDefaultPeriodTicks = 3600;
    static constexpr int kMinPeriodTicks = 200;
    static constexpr int kMaxPeriodTicks = 1'000'000;
    static constexpr int kMaxStates = 16;
    static constexpr int kMaxWeight = 1000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WeatherZone"; }

    int id = 0;
    std::string name;
    int periodTicks = kDefaultPeriodTicks;
    int seed = 0;
    std::vector<WeatherState> states = {WeatherState{map::WeatherType::NONE, 0.5f, 1}};
    bool operator==(const WeatherZone&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &WeatherZone::id),
            schema::field("name", &WeatherZone::name),
            schema::field("periodTicks", &WeatherZone::periodTicks),
            schema::field("seed", &WeatherZone::seed),
            schema::field("states", &WeatherZone::states)
        );
    }
};

struct WeatherDefinition {
    static constexpr int kMaxZones = 64;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.WeatherDefinition"; }
    std::vector<WeatherZone> zones;
    bool operator==(const WeatherDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("zones", &WeatherDefinition::zones));
    }
};

struct WeatherNow {
    map::WeatherType type = map::WeatherType::NONE;
    float intensity = 0.0f;
    bool operator==(const WeatherNow&) const = default;
};

struct WorldWeather {
    static WeatherNow inZone(const WeatherZone& zone, int64_t tick);
    static WeatherNow effective(const map::MapDefinition& map, const WeatherDefinition* definition, int64_t tick);
};

struct TileSprite {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.TileSprite"; }
    int tilesetId = 0;
    int tileX = 0;
    int tileY = 0;
    bool operator==(const TileSprite&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("tilesetId", &TileSprite::tilesetId),
            schema::field("tileX", &TileSprite::tileX),
            schema::field("tileY", &TileSprite::tileY)
        );
    }
};

enum class OutOfSeason { WITHER, IGNORE };

struct CropStage {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CropStage"; }
    std::string name;
    int64_t durationTicks = 0;
    int tilesetId = 0;
    int tileX = 0;
    int tileY = 0;
    bool operator==(const CropStage&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &CropStage::name),
            schema::field("durationTicks", &CropStage::durationTicks),
            schema::field("tilesetId", &CropStage::tilesetId),
            schema::field("tileX", &CropStage::tileX),
            schema::field("tileY", &CropStage::tileY)
        );
    }
};

struct CropDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CropDefinition"; }
    std::string id;
    std::string name;
    int seedItemId = 0;
    int produceItemId = 0;
    int silverProduceItemId = 0;
    int goldProduceItemId = 0;
    int silverChancePercent = 0;
    int goldChancePercent = 0;
    int minYield = 1;
    int maxYield = 1;
    std::vector<CropStage> stages;
    std::vector<std::string> seasons;
    OutOfSeason outOfSeason = OutOfSeason::WITHER;
    int waterGrowthPercent = 100;
    bool needsWater = false;
    int64_t witherAfterTicks = 0;
    int regrowToStage = -1;
    int64_t xpReward = 0;
    std::optional<TileSprite> witheredSprite = std::nullopt;

    std::string displayName() const { return name.empty() ? id : name; }
    int64_t pointsToReach(int index) const noexcept;
    int ripeStage() const noexcept { return static_cast<int>(stages.size()) - 1; }
    static bool isValidId(std::string_view id) noexcept;

    bool operator==(const CropDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &CropDefinition::id),
            schema::field("name", &CropDefinition::name),
            schema::field("seedItemId", &CropDefinition::seedItemId),
            schema::field("produceItemId", &CropDefinition::produceItemId),
            schema::field("silverProduceItemId", &CropDefinition::silverProduceItemId),
            schema::field("goldProduceItemId", &CropDefinition::goldProduceItemId),
            schema::field("silverChancePercent", &CropDefinition::silverChancePercent),
            schema::field("goldChancePercent", &CropDefinition::goldChancePercent),
            schema::field("minYield", &CropDefinition::minYield),
            schema::field("maxYield", &CropDefinition::maxYield),
            schema::field("stages", &CropDefinition::stages),
            schema::field("seasons", &CropDefinition::seasons),
            schema::field("outOfSeason", &CropDefinition::outOfSeason),
            schema::field("waterGrowthPercent", &CropDefinition::waterGrowthPercent),
            schema::field("needsWater", &CropDefinition::needsWater),
            schema::field("witherAfterTicks", &CropDefinition::witherAfterTicks),
            schema::field("regrowToStage", &CropDefinition::regrowToStage),
            schema::field("xpReward", &CropDefinition::xpReward),
            schema::field("witheredSprite", &CropDefinition::witheredSprite)
        );
    }
};

struct FertilizerDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.FertilizerDefinition"; }
    std::string id;
    std::string name;
    int itemId = 0;
    int speedBonusPercent = 0;
    int qualityBonusPercent = 0;
    int yieldBonus = 0;
    std::string displayName() const { return name.empty() ? id : name; }
    bool operator==(const FertilizerDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &FertilizerDefinition::id),
            schema::field("name", &FertilizerDefinition::name),
            schema::field("itemId", &FertilizerDefinition::itemId),
            schema::field("speedBonusPercent", &FertilizerDefinition::speedBonusPercent),
            schema::field("qualityBonusPercent", &FertilizerDefinition::qualityBonusPercent),
            schema::field("yieldBonus", &FertilizerDefinition::yieldBonus)
        );
    }
};

struct FarmingDefinition {
    static constexpr int64_t kDefaultWateredTicks = 24'000;
    static constexpr int kMaxCrops = 256;
    static constexpr int kMaxStages = 16;
    static constexpr int64_t kMaxTicks = 100'000'000;
    static constexpr int kMaxYield = 999;
    static constexpr int kMaxWaterPercent = 1000;
    static constexpr int kMaxToolItems = 32;
    static constexpr int kMaxTags = 16;
    static constexpr int kMaxFertilizers = 32;
    static constexpr int kMaxCanCapacity = 1000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.FarmingDefinition"; }

    std::string soilKind;
    std::vector<int> tillToolItemIds;
    std::vector<int> waterToolItemIds;
    std::vector<int> tillableMapIds;
    std::vector<std::string> tillableTileTags;
    std::vector<int> greenhouseMapIds;
    std::vector<std::string> greenhouseTileTags;
    int64_t wateredForTicks = 0;
    bool anyoneMayWater = true;
    std::string lifeskillId;
    bool rainWatersSoil = false;
    int rainWaterCheckIntervalTicks = 200;
    int wateringCanCapacity = 0;
    std::vector<std::string> waterRefillTileTags;
    std::vector<FertilizerDefinition> fertilizers;
    std::vector<CropDefinition> crops;

    const CropDefinition* crop(std::string_view id) const noexcept;
    const CropDefinition* cropForSeed(int itemId) const noexcept;
    const FertilizerDefinition* fertilizer(std::string_view id) const noexcept;
    const FertilizerDefinition* fertilizerForItem(int itemId) const noexcept;
    int64_t wateredTicks(const ClockDefinition* clock) const noexcept;

    bool operator==(const FarmingDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("soilKind", &FarmingDefinition::soilKind),
            schema::field("tillToolItemIds", &FarmingDefinition::tillToolItemIds),
            schema::field("waterToolItemIds", &FarmingDefinition::waterToolItemIds),
            schema::field("tillableMapIds", &FarmingDefinition::tillableMapIds),
            schema::field("tillableTileTags", &FarmingDefinition::tillableTileTags),
            schema::field("greenhouseMapIds", &FarmingDefinition::greenhouseMapIds),
            schema::field("greenhouseTileTags", &FarmingDefinition::greenhouseTileTags),
            schema::field("wateredForTicks", &FarmingDefinition::wateredForTicks),
            schema::field("anyoneMayWater", &FarmingDefinition::anyoneMayWater),
            schema::field("lifeskillId", &FarmingDefinition::lifeskillId),
            schema::field("rainWatersSoil", &FarmingDefinition::rainWatersSoil),
            schema::field("rainWaterCheckIntervalTicks", &FarmingDefinition::rainWaterCheckIntervalTicks),
            schema::field("wateringCanCapacity", &FarmingDefinition::wateringCanCapacity),
            schema::field("waterRefillTileTags", &FarmingDefinition::waterRefillTileTags),
            schema::field("fertilizers", &FarmingDefinition::fertilizers),
            schema::field("crops", &FarmingDefinition::crops)
        );
    }
};

struct CropGrowth {
    static constexpr const char* kKeyCrop = "crop";
    static constexpr const char* kKeyPlanted = "planted";
    static constexpr const char* kKeyBanked = "banked";
    static constexpr const char* kKeyBankedAt = "bankedAt";
    static constexpr const char* kKeyWateredUntil = "wateredUntil";
    static constexpr const char* kKeyLastCare = "lastCare";
    static constexpr const char* kKeyStages = "stages";
    static constexpr const char* kKeyWitherAt = "witherAt";
    static constexpr const char* kKeyFertilizer = "fertilizer";

    struct State {
        int stage = 0;
        bool ripe = false;
        bool withered = false;
        bool wateredNow = false;
        std::optional<int64_t> nextStageTick = std::nullopt;
    };

    static std::map<std::string, std::string> plant(const CropDefinition& crop,
                                                    const std::map<std::string, std::string>& soil,
                                                    int64_t now,
                                                    const WorldClock* clock,
                                                    bool ignoreSeasons = false,
                                                    int speedBonusPercent = 0);

    static std::map<std::string, std::string> water(const CropDefinition* crop,
                                                    const std::map<std::string, std::string>& data,
                                                    int64_t now,
                                                    int64_t ticks,
                                                    const WorldClock* clock,
                                                    bool ignoreSeasons = false,
                                                    int speedBonusPercent = 0);

    static std::map<std::string, std::string> fertilize(const CropDefinition* crop,
                                                        const std::map<std::string, std::string>& data,
                                                        const std::string& fertilizerId,
                                                        int newSpeedBonusPercent,
                                                        int64_t now,
                                                        const WorldClock* clock,
                                                        bool ignoreSeasons = false,
                                                        int oldSpeedBonusPercent = 0);

    static std::map<std::string, std::string> harvested(const CropDefinition& crop,
                                                        const std::map<std::string, std::string>& data,
                                                        int64_t now,
                                                        const WorldClock* clock,
                                                        bool ignoreSeasons = false,
                                                        int speedBonusPercent = 0);

    static std::map<std::string, std::string> cleared(const std::map<std::string, std::string>& data);
    static State state(const CropDefinition& crop, const std::map<std::string, std::string>& data, int64_t now);
    static std::vector<int64_t> stageStarts(const std::map<std::string, std::string>& data);
    static int64_t pointsAt(const CropDefinition& crop, const std::map<std::string, std::string>& data, int64_t now, int speedBonusPercent = 0);
    static std::optional<int64_t> seasonWither(const CropDefinition& crop, int64_t now, const WorldClock* clock);
    static bool inSeason(const CropDefinition& crop, int64_t now, const WorldClock* clock);
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::OutOfSeason> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.OutOfSeason"; }
    struct Entry { const char* name; morgana::domain::game::OutOfSeason value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using O = morgana::domain::game::OutOfSeason;
        return {{{"wither", O::WITHER}, {"ignore", O::IGNORE}}};
    }
};

} // namespace morgana::domain::schema
