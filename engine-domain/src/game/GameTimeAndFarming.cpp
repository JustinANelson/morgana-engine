#include "morgana/domain/game/GameTimeAndFarming.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <climits>
#include <sstream>

namespace morgana::domain::game {

namespace {

std::optional<int64_t> parseInt64(const std::map<std::string, std::string>& m, const char* key) {
    auto it = m.find(key);
    if (it == m.end()) return std::nullopt;
    std::string_view sv = it->second;
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    if (sv.empty()) return std::nullopt;
    int64_t val = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) return std::nullopt;
    return val;
}

int64_t ceilDivPos(int64_t a, int64_t b) noexcept {
    return (a + b - 1) / b;
}

int64_t scaleRate(int64_t base, int speedBonusPercent) noexcept {
    if (base <= 0) return 0;
    const int64_t scaled = (base * (100LL + static_cast<int64_t>(std::max(0, speedBonusPercent)))) / 100LL;
    return std::max<int64_t>(1, scaled);
}

int64_t wateredRate(const CropDefinition& crop, int speedBonusPercent) noexcept {
    return scaleRate(static_cast<int64_t>(crop.waterGrowthPercent), speedBonusPercent);
}

int64_t dryRate(const CropDefinition& crop, int speedBonusPercent) noexcept {
    return scaleRate(crop.needsWater ? 0LL : 100LL, speedBonusPercent);
}

std::optional<int64_t> tickReaching(const CropDefinition& crop, int64_t target, int64_t points, int64_t now, int64_t wateredUntil, int speedBonusPercent) noexcept {
    if (points >= target) return now;
    const int64_t wetTicks = std::max<int64_t>(0, wateredUntil - now);
    const int64_t wet = wateredRate(crop, speedBonusPercent);
    const int64_t wetGain = wetTicks * wet;
    if (points + wetGain >= target) return now + ceilDivPos(target - points, wet);
    const int64_t dry = dryRate(crop, speedBonusPercent);
    if (dry == 0) return std::nullopt;
    return now + wetTicks + ceilDivPos(target - points - wetGain, dry);
}

void eraseCropKeys(std::map<std::string, std::string>& m) {
    m.erase(CropGrowth::kKeyCrop);
    m.erase(CropGrowth::kKeyPlanted);
    m.erase(CropGrowth::kKeyBanked);
    m.erase(CropGrowth::kKeyBankedAt);
    m.erase(CropGrowth::kKeyLastCare);
    m.erase(CropGrowth::kKeyStages);
    m.erase(CropGrowth::kKeyWitherAt);
}

std::map<std::string, std::string> scheduleCrop(const CropDefinition& crop,
                                                std::map<std::string, std::string> data,
                                                int64_t points,
                                                int64_t now,
                                                const WorldClock* clock,
                                                bool ignoreSeasons,
                                                int speedBonusPercent) {
    const int64_t wateredUntil = parseInt64(data, CropGrowth::kKeyWateredUntil).value_or(now);
    std::ostringstream oss;
    std::optional<int64_t> ripeAt;
    for (size_t stage = 0; stage < crop.stages.size(); ++stage) {
        const auto tick = tickReaching(crop, crop.pointsToReach(static_cast<int>(stage)), points, now, wateredUntil, speedBonusPercent);
        if (!tick.has_value()) break;
        if (stage > 0) oss << ',';
        oss << *tick;
        if (static_cast<int>(stage) == crop.ripeStage()) ripeAt = tick;
    }
    const int64_t lastCare = std::max(parseInt64(data, CropGrowth::kKeyLastCare).value_or(now), wateredUntil);
    std::optional<int64_t> careWither;
    if (crop.witherAfterTicks > 0) {
        const int64_t cw = lastCare + crop.witherAfterTicks;
        if (!ripeAt.has_value() || cw < *ripeAt) careWither = cw;
    }
    std::optional<int64_t> sWither = ignoreSeasons ? std::nullopt : CropGrowth::seasonWither(crop, now, clock);
    std::optional<int64_t> witherAt;
    if (careWither && sWither) witherAt = std::min(*careWither, *sWither);
    else if (careWither) witherAt = careWither;
    else if (sWither) witherAt = sWither;

    data[CropGrowth::kKeyBanked] = std::to_string(points);
    data[CropGrowth::kKeyBankedAt] = std::to_string(now);
    data[CropGrowth::kKeyStages] = oss.str();
    if (witherAt.has_value()) data[CropGrowth::kKeyWitherAt] = std::to_string(*witherAt);
    else data.erase(CropGrowth::kKeyWitherAt);
    return data;
}

int64_t weatherMix(int64_t a, int64_t b, int64_t c) noexcept {
    uint64_t z = static_cast<uint64_t>(a) * static_cast<uint64_t>(-7046029254386353131LL) +
                 static_cast<uint64_t>(b) * static_cast<uint64_t>(-4658895280553007687LL) +
                 static_cast<uint64_t>(c) * 6364136223846793005ULL +
                 1442695040888963407ULL;
    z = (z ^ (z >> 30)) * static_cast<uint64_t>(-4658895280553007687LL);
    z = (z ^ (z >> 27)) * static_cast<uint64_t>(-7723592293110705685LL);
    z = z ^ (z >> 31);
    return static_cast<int64_t>(z & 0x7FFFFFFFFFFFFFFFULL);
}

} // namespace

DayPhase ClockDefinition::phaseAt(int permille) const noexcept {
    if (permille < dawnStartPermille) return DayPhase::NIGHT;
    if (permille < dayStartPermille) return DayPhase::DAWN;
    if (permille < duskStartPermille) return DayPhase::DAY;
    if (permille < nightStartPermille) return DayPhase::DUSK;
    return DayPhase::NIGHT;
}

int ClockDefinition::lightAt(int permille) const noexcept {
    if (permille < dawnStartPermille) return nightLight;
    if (permille < dayStartPermille) {
        return nightLight + (1000 - nightLight) * (permille - dawnStartPermille) / (dayStartPermille - dawnStartPermille);
    }
    if (permille < duskStartPermille) return 1000;
    if (permille < nightStartPermille) {
        return 1000 - (1000 - nightLight) * (permille - duskStartPermille) / (nightStartPermille - duskStartPermille);
    }
    return nightLight;
}

std::string ClockTime::clockText() const {
    const int minutes = timeOfDayPermille * 24 * 60 / 1000;
    const int hh = minutes / 60;
    const int mm = minutes % 60;
    std::string out;
    out.reserve(5);
    out.push_back(static_cast<char>('0' + hh / 10));
    out.push_back(static_cast<char>('0' + hh % 10));
    out.push_back(':');
    out.push_back(static_cast<char>('0' + mm / 10));
    out.push_back(static_cast<char>('0' + mm % 10));
    return out;
}

ClockTime WorldClock::at(int64_t tick) const {
    const int64_t dayLength = static_cast<int64_t>(def_.dayLengthTicks);
    const int64_t start = static_cast<int64_t>(def_.startTimePermille) * dayLength / 1000LL;
    const int64_t shifted = std::max<int64_t>(0, tick) + start;
    const int64_t day = shifted / dayLength;
    const int permille = static_cast<int>((shifted % dayLength) * 1000LL / dayLength);
    const int64_t perSeason = static_cast<int64_t>(def_.daysPerSeason);
    const int64_t numSeasons = static_cast<int64_t>(def_.seasons.size());
    const int64_t seasonNumber = day / perSeason;
    const int seasonIndex = static_cast<int>(seasonNumber % numSeasons);
    return ClockTime{
        day,
        static_cast<int>(day % perSeason) + 1,
        seasonIndex,
        def_.seasons[static_cast<size_t>(seasonIndex)],
        seasonNumber / numSeasons,
        permille,
        def_.phaseAt(permille),
        def_.lightAt(permille)
    };
}

int64_t WorldClock::seasonStartTick(int64_t tick) const noexcept {
    const int64_t start = static_cast<int64_t>(def_.startTimePermille) * static_cast<int64_t>(def_.dayLengthTicks) / 1000LL;
    const int64_t shifted = std::max<int64_t>(0, tick) + start;
    const int64_t sl = seasonLengthTicks();
    return (shifted / sl) * sl - start;
}

DayPhase WorldClock::phaseAt(int permille) noexcept {
    static const ClockDefinition kDefault{};
    return kDefault.phaseAt(permille);
}

int WorldClock::lightAt(int permille) noexcept {
    static const ClockDefinition kDefault{};
    return kDefault.lightAt(permille);
}

WeatherNow WorldWeather::inZone(const WeatherZone& zone, int64_t tick) {
    int64_t total = 0;
    for (const auto& s : zone.states) {
        if (s.weight > 0) total += static_cast<int64_t>(s.weight);
    }
    if (total <= 0) return WeatherNow{};
    const int64_t period = std::max<int64_t>(0, tick) / std::max<int64_t>(1, zone.periodTicks);
    int64_t roll = weatherMix(zone.seed, zone.id, period) % total;
    for (const auto& s : zone.states) {
        if (s.weight <= 0) continue;
        if (roll < s.weight) {
            return WeatherNow{s.type, s.type == map::WeatherType::NONE ? 0.0f : std::clamp(s.intensity, 0.0f, 1.0f)};
        }
        roll -= s.weight;
    }
    return WeatherNow{};
}

WeatherNow WorldWeather::effective(const map::MapDefinition& m, const WeatherDefinition* definition, int64_t tick) {
    if (!definition) {
        if (m.weather == map::WeatherType::NONE) return WeatherNow{};
        return WeatherNow{m.weather, std::clamp(m.weatherIntensity, 0.0f, 1.0f)};
    }
    if (m.isIndoors) return WeatherNow{};
    for (const auto& z : definition->zones) {
        if (z.id == m.zoneId) return inZone(z, tick);
    }
    return WeatherNow{};
}

int64_t CropDefinition::pointsToReach(int index) const noexcept {
    const size_t limit = static_cast<size_t>(std::clamp(index, 0, static_cast<int>(stages.size())));
    int64_t sum = 0;
    for (size_t i = 0; i < limit; ++i) sum += stages[i].durationTicks;
    return sum * 100LL;
}

bool CropDefinition::isValidId(std::string_view id) noexcept {
    if (id.empty() || id.size() > 32) return false;
    for (char ch : id) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
        if (!ok) return false;
    }
    return true;
}

const CropDefinition* FarmingDefinition::crop(std::string_view id) const noexcept {
    for (const auto& c : crops) if (c.id == id) return &c;
    return nullptr;
}

const CropDefinition* FarmingDefinition::cropForSeed(int itemId) const noexcept {
    for (const auto& c : crops) if (c.seedItemId == itemId) return &c;
    return nullptr;
}

const FertilizerDefinition* FarmingDefinition::fertilizer(std::string_view id) const noexcept {
    for (const auto& f : fertilizers) if (f.id == id) return &f;
    return nullptr;
}

const FertilizerDefinition* FarmingDefinition::fertilizerForItem(int itemId) const noexcept {
    for (const auto& f : fertilizers) if (f.itemId == itemId) return &f;
    return nullptr;
}

int64_t FarmingDefinition::wateredTicks(const ClockDefinition* clock) const noexcept {
    if (wateredForTicks > 0) return wateredForTicks;
    if (clock) return static_cast<int64_t>(clock->dayLengthTicks);
    return kDefaultWateredTicks;
}

std::map<std::string, std::string> CropGrowth::plant(const CropDefinition& crop,
                                                     const std::map<std::string, std::string>& soil,
                                                     int64_t now,
                                                     const WorldClock* clock,
                                                     bool ignoreSeasons,
                                                     int speedBonusPercent) {
    auto base = soil;
    eraseCropKeys(base);
    base[kKeyCrop] = crop.id;
    base[kKeyPlanted] = std::to_string(now);
    base[kKeyLastCare] = std::to_string(now);
    return scheduleCrop(crop, std::move(base), 0, now, clock, ignoreSeasons, speedBonusPercent);
}

std::map<std::string, std::string> CropGrowth::water(const CropDefinition* crop,
                                                     const std::map<std::string, std::string>& data,
                                                     int64_t now,
                                                     int64_t ticks,
                                                     const WorldClock* clock,
                                                     bool ignoreSeasons,
                                                     int speedBonusPercent) {
    auto watered = data;
    watered[kKeyWateredUntil] = std::to_string(now + ticks);
    if (!crop) return watered;
    const int64_t earned = pointsAt(*crop, data, now, speedBonusPercent);
    watered[kKeyLastCare] = std::to_string(now);
    return scheduleCrop(*crop, std::move(watered), earned, now, clock, ignoreSeasons, speedBonusPercent);
}

std::map<std::string, std::string> CropGrowth::fertilize(const CropDefinition* crop,
                                                         const std::map<std::string, std::string>& data,
                                                         const std::string& fertilizerId,
                                                         int newSpeedBonusPercent,
                                                         int64_t now,
                                                         const WorldClock* clock,
                                                         bool ignoreSeasons,
                                                         int oldSpeedBonusPercent) {
    auto next = data;
    next[kKeyFertilizer] = fertilizerId;
    if (!crop) return next;
    const int64_t earned = pointsAt(*crop, data, now, oldSpeedBonusPercent);
    return scheduleCrop(*crop, std::move(next), earned, now, clock, ignoreSeasons, newSpeedBonusPercent);
}

std::map<std::string, std::string> CropGrowth::harvested(const CropDefinition& crop,
                                                         const std::map<std::string, std::string>& data,
                                                         int64_t now,
                                                         const WorldClock* clock,
                                                         bool ignoreSeasons,
                                                         int speedBonusPercent) {
    if (crop.regrowToStage < 0) return cleared(data);
    auto next = data;
    next[kKeyLastCare] = std::to_string(now);
    return scheduleCrop(crop, std::move(next), crop.pointsToReach(crop.regrowToStage), now, clock, ignoreSeasons, speedBonusPercent);
}

std::map<std::string, std::string> CropGrowth::cleared(const std::map<std::string, std::string>& data) {
    auto out = data;
    eraseCropKeys(out);
    out.erase(kKeyFertilizer);
    return out;
}

std::vector<int64_t> CropGrowth::stageStarts(const std::map<std::string, std::string>& data) {
    auto it = data.find(kKeyStages);
    if (it == data.end()) return {};
    std::vector<int64_t> out;
    std::string_view sv = it->second;
    size_t pos = 0;
    while (true) {
        const size_t comma = sv.find(',', pos);
        std::string_view part = (comma == std::string_view::npos) ? sv.substr(pos) : sv.substr(pos, comma - pos);
        while (!part.empty() && std::isspace(static_cast<unsigned char>(part.front()))) part.remove_prefix(1);
        while (!part.empty() && std::isspace(static_cast<unsigned char>(part.back()))) part.remove_suffix(1);
        int64_t v = 0;
        if (!part.empty()) {
            const auto [ptr, ec] = std::from_chars(part.data(), part.data() + part.size(), v);
            if (ec == std::errc{} && ptr == part.data() + part.size()) out.push_back(v);
        }
        if (comma == std::string_view::npos) break;
        pos = comma + 1;
    }
    return out;
}

CropGrowth::State CropGrowth::state(const CropDefinition& crop, const std::map<std::string, std::string>& data, int64_t now) {
    const auto starts = stageStarts(data);
    int stage = 0;
    for (size_t i = 0; i < starts.size(); ++i) {
        if (starts[i] <= now) stage = static_cast<int>(i);
    }
    const auto witherAt = parseInt64(data, kKeyWitherAt);
    const int64_t wateredUntil = parseInt64(data, kKeyWateredUntil).value_or(LLONG_MIN);
    std::optional<int64_t> nextTick;
    if (static_cast<size_t>(stage + 1) < starts.size()) nextTick = starts[static_cast<size_t>(stage + 1)];
    return State{stage, stage >= crop.ripeStage(), witherAt.has_value() && now >= *witherAt, wateredUntil > now, nextTick};
}

int64_t CropGrowth::pointsAt(const CropDefinition& crop, const std::map<std::string, std::string>& data, int64_t now, int speedBonusPercent) {
    const int64_t banked = parseInt64(data, kKeyBanked).value_or(0);
    const int64_t from = parseInt64(data, kKeyBankedAt).value_or(now);
    const int64_t span = std::max<int64_t>(0, now - from);
    const int64_t wu = parseInt64(data, kKeyWateredUntil).value_or(from);
    const int64_t wateredSpan = std::clamp<int64_t>(wu - from, 0, span);
    const int64_t earned = banked + wateredSpan * wateredRate(crop, speedBonusPercent) + (span - wateredSpan) * dryRate(crop, speedBonusPercent);
    return std::min(earned, crop.pointsToReach(crop.ripeStage()));
}

std::optional<int64_t> CropGrowth::seasonWither(const CropDefinition& crop, int64_t now, const WorldClock* clock) {
    if (!clock || crop.seasons.empty() || crop.outOfSeason != OutOfSeason::WITHER) return std::nullopt;
    const auto& allSeasons = clock->definition().seasons;
    bool anyOutside = false;
    for (const auto& s : allSeasons) {
        if (std::find(crop.seasons.begin(), crop.seasons.end(), s) == crop.seasons.end()) {
            anyOutside = true;
            break;
        }
    }
    if (!anyOutside) return std::nullopt;
    const std::string curSeason = clock->at(now).seasonName;
    if (std::find(crop.seasons.begin(), crop.seasons.end(), curSeason) == crop.seasons.end()) return now;
    int64_t start = clock->seasonStartTick(now);
    for (size_t i = 0; i < allSeasons.size(); ++i) {
        start += clock->seasonLengthTicks();
        const std::string nextSeason = clock->at(start).seasonName;
        if (std::find(crop.seasons.begin(), crop.seasons.end(), nextSeason) == crop.seasons.end()) return start;
    }
    return std::nullopt;
}

bool CropGrowth::inSeason(const CropDefinition& crop, int64_t now, const WorldClock* clock) {
    if (!clock || crop.seasons.empty()) return true;
    const std::string s = clock->at(now).seasonName;
    return std::find(crop.seasons.begin(), crop.seasons.end(), s) != crop.seasons.end();
}

} // namespace morgana::domain::game
