#include "morgana/domain/item/ItemRolls.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <sstream>

namespace morgana::domain::item {

namespace {

template <typename T, typename WeightFn>
const T& pickWeighted(const std::vector<const T*>& options, sim::RandomSource& rng, WeightFn&& weight) {
    int64_t total64 = 0;
    for (const T* o : options) total64 += static_cast<int64_t>(weight(*o));
    const int total = static_cast<int>(std::min<int64_t>(total64, std::numeric_limits<int>::max()));
    int r = rng.nextInt(total);
    for (const T* o : options) {
        r -= weight(*o);
        if (r < 0) return *o;
    }
    return *options.back();
}

std::string formatPercentBp(int value) {
    // Matches Kotlin `${r.value / 100.0}%`.
    const double d = static_cast<double>(value) / 100.0;
    std::ostringstream oss;
    oss << d;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos && s.find('E') == std::string::npos) {
        s += ".0";
    }
    return s;
}

} // namespace

const RarityDefinition* LootRules::rarity(std::string_view id) const noexcept {
    for (const auto& r : rarities) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

std::optional<std::string> LootRules::topRarityId() const {
    if (rarities.size() < 2) return std::nullopt;
    return rarities.back().id;
}

const AffixDefinition* LootRules::affix(std::string_view id) const noexcept {
    for (const auto& a : affixes) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

bool ItemRoller::canRoll(const ItemDefinition& def) {
    const auto slot = def.equipmentSlotOrNull();
    if (!slot.has_value()) return false;
    return def.rollAffixes && slot->id != "AMMO" && !def.isEffectivelyStackable();
}

std::optional<ItemRolls> ItemRoller::roll(const ItemDefinition& def,
                                          int itemLevel,
                                          const LootRules* rules,
                                          sim::RandomSource& rng) {
    if (!rules || !canRoll(def)) return std::nullopt;
    const int level = std::clamp(itemLevel, 1, LootRules::kMaxItemLevel);
    std::vector<const RarityDefinition*> pool;
    for (const auto& r : rules->rarities) {
        if (r.weight > 0 && level >= r.minItemLevel) pool.push_back(&r);
    }
    if (pool.empty()) return std::nullopt;
    const auto& chosen = pickWeighted(pool, rng, [](const RarityDefinition& r) { return r.weight; });
    return rollAtRarity(def, level, rules, chosen, rng);
}

std::vector<int> ItemRoller::rollDropSockets(const ItemRolls* rolls,
                                             const LootRules* rules,
                                             int maxSockets,
                                             sim::RandomSource& rng) {
    if (!rolls || !rules || maxSockets < 1) return {};
    const auto* rarity = rules->rarity(rolls->rarity);
    const int chance = rarity ? rarity->socketChanceBasisPoints : 0;
    if (chance > 0 && rng.rollBasisPoints(chance)) return {0};
    return {};
}

std::optional<ItemRolls> ItemRoller::rollAtRarity(const ItemDefinition& def,
                                                  int itemLevel,
                                                  const LootRules* rules,
                                                  const RarityDefinition& rarity,
                                                  sim::RandomSource& rng) {
    if (!rules || !canRoll(def)) return std::nullopt;
    const int level = std::clamp(itemLevel, 1, LootRules::kMaxItemLevel);
    const EquipmentSlot slot = *def.equipmentSlotOrNull();

    std::vector<const AffixDefinition*> pool;
    for (const auto& a : rules->affixes) {
        if (a.weight > 0 && level >= a.minItemLevel && level <= a.maxItemLevel &&
            (a.slots.empty() || a.slots.contains(slot))) {
            pool.push_back(&a);
        }
    }

    const int wanted = std::min(rng.nextIntInclusive(rarity.affixesMin, rarity.affixesMax),
                                LootRules::kMaxAffixesPerItem);
    std::vector<RolledAffix> rolled;
    rolled.reserve(static_cast<size_t>(std::max(0, wanted)));

    for (int i = 0; i < wanted; ++i) {
        std::vector<const AffixDefinition*> open;
        for (const AffixDefinition* a : pool) {
            bool conflict = false;
            for (const auto& r : rolled) {
                if (r.id == a->id || (r.stat == a->stat && r.statId == a->statId)) {
                    conflict = true;
                    break;
                }
            }
            if (!conflict) open.push_back(a);
        }
        if (open.empty()) break;
        const auto& affix = pickWeighted(open, rng, [](const AffixDefinition& a) { return a.weight; });
        rolled.push_back({affix.id, affix.stat, affix.statId, rng.nextIntInclusive(affix.min, affix.max)});
    }
    return ItemRolls{rarity.id, level, std::move(rolled)};
}

std::string ItemRollText::displayName(const ItemDefinition& def,
                                      const ItemRolls* rolls,
                                      const LootRules* rules,
                                      int plus) {
    std::string base;
    if (!rolls || !rules) {
        base = def.name;
    } else {
        std::string prefix;
        std::string suffix;
        for (const auto& r : rolls->affixes) {
            const auto* a = rules->affix(r.id);
            if (!a) continue;
            if (a->position == AffixPosition::PREFIX && prefix.empty()) prefix = a->name;
            if (a->position == AffixPosition::SUFFIX && suffix.empty()) suffix = a->name;
        }
        auto appendPart = [&](const std::string& p) {
            if (p.empty()) return;
            if (!base.empty()) base.push_back(' ');
            base += p;
        };
        appendPart(prefix);
        appendPart(def.name);
        appendPart(suffix);
    }
    if (plus > 0) base += " +" + std::to_string(plus);
    return base;
}

std::optional<std::string> ItemRollText::color(const ItemRolls* rolls, const LootRules* rules) {
    if (!rolls || !rules) return std::nullopt;
    const auto* r = rules->rarity(rolls->rarity);
    return r ? std::optional<std::string>(r->color) : std::nullopt;
}

std::vector<std::string> ItemRollText::affixLines(const ItemRolls* rolls, const StatNameFn& statName) {
    if (!rolls) return {};
    std::vector<std::string> out;
    out.reserve(rolls->affixes.size());
    for (const auto& r : rolls->affixes) {
        const std::string sign = r.value >= 0 ? "+" : "";
        switch (r.stat) {
            case AffixStat::ATTRIBUTE:
                out.push_back(sign + std::to_string(r.value) + " " + statName(r.stat, r.statId));
                break;
            case AffixStat::VITAL_MAX:
                out.push_back(sign + std::to_string(r.value) + " max " + statName(r.stat, r.statId));
                break;
            case AffixStat::ATTACK_DAMAGE:
                out.push_back(sign + std::to_string(r.value) + " damage");
                break;
            case AffixStat::ARMOR_DEFENSE:
                out.push_back(sign + std::to_string(r.value) + " armour");
                break;
            case AffixStat::CRIT_CHANCE_BP:
                out.push_back(sign + formatPercentBp(r.value) + "% crit");
                break;
            case AffixStat::DODGE_CHANCE_BP:
                out.push_back(sign + formatPercentBp(r.value) + "% dodge");
                break;
            case AffixStat::LIFE_LEECH_PERCENT:
                out.push_back(sign + std::to_string(r.value) + "% life leech");
                break;
            case AffixStat::MAGIC_FIND_PERCENT:
                out.push_back(sign + std::to_string(r.value) + "% magic find");
                break;
        }
    }
    return out;
}

int ItemRollText::price(int basePrice, const ItemRolls* rolls, const LootRules* rules, int plus) {
    if (basePrice <= 0) return basePrice;
    const auto* r = (rolls && rules) ? rules->rarity(rolls->rarity) : nullptr;
    const int rarityPct = r ? r->priceMultiplierPercent : 100;
    if (!rolls && plus <= 0) return basePrice;
    const int64_t plusPct = 100LL + static_cast<int64_t>(std::max(0, plus)) * 25LL;
    const int64_t scaled = static_cast<int64_t>(basePrice) * rarityPct / 100LL * plusPct / 100LL;
    return static_cast<int>(std::clamp<int64_t>(scaled, 1LL, std::numeric_limits<int>::max()));
}

} // namespace morgana::domain::item
