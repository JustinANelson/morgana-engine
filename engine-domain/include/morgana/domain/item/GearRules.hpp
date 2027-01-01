#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace morgana::domain::item {

// Pure gear stat-scaling rules matching GearRules.kt.
struct GearRules {
    static constexpr int kDefaultUnarmedDamage = 2;
    static constexpr int kDefaultPlusWeaponDamage = 3;
    static constexpr int kDefaultPlusArmorDefense = 2;
    static constexpr int kDefaultPlusRingHp = 15;

    int brokenPercent = 0;
    int unarmedDamage = kDefaultUnarmedDamage;
    int plusWeaponDamage = kDefaultPlusWeaponDamage;
    int plusArmorDefense = kDefaultPlusArmorDefense;
    int plusRingHp = kDefaultPlusRingHp;
    int plusPercentPerLevel = 0;
    std::map<std::string, int> rarityStatPercent;
    int plusMinPerLevel = 0;
    bool plusAllStats = false;

    int plusStat(int base, int plus) const noexcept {
        return plusAllStats ? scaledPlus(base, plus) : 0;
    }

    int qualityBonusForRarity(int base, std::string_view rarityId) const noexcept {
        if (rarityId.empty()) return 0;
        auto it = rarityStatPercent.find(std::string(rarityId));
        const int pct = (it == rarityStatPercent.end()) ? 0 : it->second;
        return base * pct / 100;
    }

    int plusDamage(int baseDamage, int plus) const noexcept {
        return plus * plusWeaponDamage + scaledPlus(baseDamage, plus);
    }

    int plusDefense(int baseDefense, int plus) const noexcept {
        return plus * plusArmorDefense + scaledPlus(baseDefense, plus);
    }

    int64_t plusHp(int plus) const noexcept {
        return static_cast<int64_t>(plus) * static_cast<int64_t>(plusRingHp);
    }

    static const GearRules& defaults() noexcept {
        static const GearRules kDefault{};
        return kDefault;
    }

private:
    int percentOf(int base, int plus) const noexcept {
        return plusPercentPerLevel == 0 ? 0 : (base * plus * plusPercentPerLevel / 100);
    }

    int scaledPlus(int base, int plus) const noexcept {
        const int floorAmt = base > 0 ? (plus * plusMinPerLevel) : 0;
        return std::max(percentOf(base, plus), floorAmt);
    }
};

} // namespace morgana::domain::item
