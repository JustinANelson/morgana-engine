#include "morgana/domain/game/GameCoreRules.hpp"

#include <cctype>
#include <charconv>
#include <climits>

namespace morgana::domain::game {

bool EngineApiVersion::isCompatible(std::string_view versionString) noexcept {
    size_t start = 0;
    while (start < versionString.size() && std::isspace(static_cast<unsigned char>(versionString[start]))) ++start;
    size_t end = versionString.size();
    while (end > start && std::isspace(static_cast<unsigned char>(versionString[end - 1]))) --end;
    std::string_view s = versionString.substr(start, end - start);
    if (!s.empty() && (s.front() == '^' || s.front() == 'v' || s.front() == '~')) s.remove_prefix(1);
    const size_t cut = std::min(s.find('.'), s.find('-'));
    if (cut != std::string_view::npos) s = s.substr(0, cut);
    if (s.empty()) return false;
    int major = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), major);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
    return major >= 1 && major <= kCurrent;
}

int ClassPassive::scale(int value, int percent) noexcept {
    if (percent == 0) return value;
    const int64_t num = static_cast<int64_t>(value) * static_cast<int64_t>(100 + percent) + 50LL;
    int64_t q = num / 100LL;
    const int64_t r = num % 100LL;
    if (r < 0) --q;
    const int64_t minVal = (value >= 0) ? 0LL : static_cast<int64_t>(INT_MIN);
    return static_cast<int>(std::max(minVal, q));
}

const ClassPassive& ClassPassive::none() noexcept {
    static const ClassPassive kNone{};
    return kNone;
}

int MasteryCurve::toNext(int perLevel, double exponent, int level) noexcept {
    const int lv = std::max(1, level);
    int64_t raw = 0;
    if (exponent == 1.0) {
        raw = static_cast<int64_t>(perLevel) * static_cast<int64_t>(lv);
    } else {
        const double val = static_cast<double>(perLevel) * std::pow(static_cast<double>(lv), exponent);
        raw = static_cast<int64_t>(std::llround(val));
    }
    return static_cast<int>(std::clamp(raw, int64_t(1), static_cast<int64_t>(INT_MAX)));
}

int MasteryCurve::bonusPermille(int level, int percentPerLevel, int softCapLevel, int tailPermillePerLevel) noexcept {
    const int above1 = std::max(0, level - 1);
    if (softCapLevel <= 1) return above1 * percentPerLevel * 10;
    const int head = std::min(above1, softCapLevel - 1);
    const int tail = std::max(0, above1 - head);
    return head * percentPerLevel * 10 + tail * tailPermillePerLevel;
}

int DurabilityDefinition::repairCost(int itemPrice, int missing) const noexcept {
    if (missing <= 0) return 0;
    const int64_t raw = (static_cast<int64_t>(itemPrice) * static_cast<int64_t>(missing) * static_cast<int64_t>(repairPricePercent) + 9999LL) / 10000LL;
    return static_cast<int>(std::clamp(raw, int64_t(1), static_cast<int64_t>(INT_MAX)));
}

const std::vector<EquipmentSlotDefinition>& EquipmentSlotDefinition::classic() {
    static const std::vector<EquipmentSlotDefinition> kClassic = {
        {"WEAPON", "Main Hand"}, {"SHIELD", "Off-Hand"}, {"HELMET", "Helmet"},
        {"ARMOR", "Armor"}, {"BOOTS", "Boots"}, {"RING", "Ring"},
        {"AMULET", "Amulet"}, {"TOOL", "Tool"}, {"AMMO", "Ammo"},
    };
    return kClassic;
}

int PopulationScalingDefinition::densityPercent(int players) const noexcept {
    if (floorPercent >= 100) return 100;
    const int n = std::clamp(players, 0, playersForFull);
    return floorPercent + (100 - floorPercent) * n / playersForFull;
}

int GuildDonationsDefinition::pointsFor(const item::ItemDefinition& item) const {
    if (excludedItemIds.contains(item.id) || item.boundOnPickup) return 0;
    auto it = itemPoints.find(item.id);
    if (it != itemPoints.end()) return std::max(0, it->second);
    if (materialPricePercent <= 0 || item.type != item::ItemType::MATERIAL || item.gem.has_value()) return 0;
    const int64_t raw = static_cast<int64_t>(item.price) * static_cast<int64_t>(materialPricePercent) / 100LL;
    return std::max(1, static_cast<int>(raw));
}

int GuildDonationsDefinition::levelFor(int64_t points) const noexcept {
    int last = -1;
    for (size_t i = 0; i < levels.size(); ++i) {
        if (points >= levels[i].points) last = static_cast<int>(i);
    }
    return last + 1;
}

const GuildLevelDefinition* GuildDonationsDefinition::level(int levelNumber) const noexcept {
    if (levelNumber < 1 || static_cast<size_t>(levelNumber - 1) >= levels.size()) return nullptr;
    return &levels[static_cast<size_t>(levelNumber - 1)];
}

bool WeaponProficiencyConfig::isDamageMode() const noexcept {
    if (progressMode.size() != 6) return false;
    static constexpr const char* kDamage = "DAMAGE";
    for (size_t i = 0; i < 6; ++i) {
        if (std::toupper(static_cast<unsigned char>(progressMode[i])) != kDamage[i]) return false;
    }
    return true;
}

} // namespace morgana::domain::game
