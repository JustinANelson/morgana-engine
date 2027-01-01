#include "morgana/domain/item/ItemAndInventory.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::domain::item {

namespace {

int floorDivInt(int a, int b) noexcept {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}

int64_t floorDiv64(int64_t a, int64_t b) noexcept {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}

std::string trimAscii(std::string_view sv) {
    size_t s = 0;
    while (s < sv.size() && std::isspace(static_cast<unsigned char>(sv[s])) != 0) ++s;
    size_t e = sv.size();
    while (e > s && std::isspace(static_cast<unsigned char>(sv[e - 1])) != 0) --e;
    return std::string(sv.substr(s, e - s));
}

std::string_view rarityOf(const ItemStack& stack) noexcept {
    return stack.rolls.has_value() ? std::string_view(stack.rolls->rarity) : std::string_view{};
}

std::vector<const GemEffect*> gemsOf(const ItemStack& stack, const std::map<int, ItemDefinition>& items) {
    std::vector<const GemEffect*> out;
    for (int id : stack.sockets) {
        if (id <= 0) continue;
        auto it = items.find(id);
        if (it != items.end() && it->second.gem.has_value()) {
            out.push_back(&(*it->second.gem));
        }
    }
    return out;
}

std::vector<RolledAffix> rolledOf(const ItemStack& stack, AffixStat stat, const std::map<int, ItemDefinition>& items) {
    std::vector<RolledAffix> out;
    if (stack.rolls.has_value()) {
        for (const auto& r : stack.rolls->affixes) {
            if (r.stat == stat) out.push_back(r);
        }
    }
    auto it = items.find(stack.itemId);
    if (it != items.end()) {
        for (const auto& r : it->second.fixedAffixes) {
            if (r.stat == stat) out.push_back(r);
        }
    }
    return out;
}

bool isOffHandWeapon(const EquipmentSlot& slot, const ItemStack& stack, const std::map<int, ItemDefinition>& items) {
    if (slot.id != "SHIELD") return false;
    auto it = items.find(stack.itemId);
    return it != items.end() && it->second.type == ItemType::WEAPON;
}

bool isArmorType(ItemType t) noexcept {
    return t == ItemType::ARMOR || t == ItemType::SHIELD || t == ItemType::HELMET || t == ItemType::BOOTS;
}

int extraAttackDamageOf(const ItemStack& stack, const std::map<int, ItemDefinition>& items, const GearRules& rules) {
    auto it = items.find(stack.itemId);
    if (it == items.end()) return 0;
    const auto& def = it->second;
    const int plusBonus = (def.type == ItemType::WEAPON || def.attackDamage > 0)
        ? rules.plusDamage(def.attackDamage, stack.plus)
        : 0;
    int affixDmg = 0;
    for (const auto& r : rolledOf(stack, AffixStat::ATTACK_DAMAGE, items)) affixDmg += r.value;
    int gemDmg = 0;
    for (const auto* g : gemsOf(stack, items)) gemDmg += g->attackDamage;
    return rules.qualityBonusForRarity(def.attackDamage, rarityOf(stack)) + plusBonus + affixDmg + gemDmg;
}

int64_t scaledLong(int64_t value, int share) noexcept {
    return share >= 100 ? value : floorDiv64(value * share + 50LL, 100LL);
}

} // namespace

std::optional<ItemStack> EquipmentLoadout::getEquipped(const EquipmentSlot& slot) const {
    auto it = equipped.find(slot);
    return it == equipped.end() ? std::nullopt : std::optional<ItemStack>(it->second);
}

int EquipmentLoadout::mountSpeedPercent(const std::map<int, ItemDefinition>& items) const {
    int best = 0;
    for (const auto& stack : active()) {
        auto it = items.find(stack.itemId);
        if (it != items.end()) best = std::max(best, it->second.mountSpeedPercent);
    }
    return best > 100 ? best : 100;
}

std::vector<ItemStack> EquipmentLoadout::active() const {
    std::vector<ItemStack> out;
    for (const auto& [slot, stack] : equipped) {
        if (stack.durability > 0) out.push_back(stack);
    }
    return out;
}

int EquipmentLoadout::shareOf(const ItemStack& stack, const GearRules& rules) const noexcept {
    return stack.durability > 0 ? 100 : std::clamp(rules.brokenPercent, 0, 100);
}

int EquipmentLoadout::scaled(int value, const ItemStack& stack, const GearRules& rules) const noexcept {
    const int share = shareOf(stack, rules);
    return share >= 100 ? value : floorDivInt(value * share + 50, 100);
}

std::optional<ItemStack> EquipmentLoadout::getActive(const EquipmentSlot& slot, const GearRules& rules) const {
    auto it = equipped.find(slot);
    if (it == equipped.end() || shareOf(it->second, rules) <= 0) return std::nullopt;
    return it->second;
}

int EquipmentLoadout::weaponBaseDamage(const ItemStack* stack,
                                       const std::map<int, ItemDefinition>& items,
                                       const GearRules& rules) const {
    if (!stack) return rules.unarmedDamage;
    auto it = items.find(stack->itemId);
    if (it == items.end()) return rules.unarmedDamage;
    return scaled(it->second.attackDamage, *stack, rules);
}

std::map<std::string, int> EquipmentLoadout::totalAttributeBonuses(const std::map<int, ItemDefinition>& items,
                                                                   const GearRules& rules) const {
    std::map<std::string, int> out;
    for (const auto& [slot, stack] : equipped) {
        if (shareOf(stack, rules) <= 0) continue;
        auto it = items.find(stack.itemId);
        if (it == items.end()) continue;
        const auto& def = it->second;
        std::map<std::string, int> piece;
        for (const auto& [attr, bonus] : def.attributeBonuses) {
            piece[attr] += bonus + rules.qualityBonusForRarity(bonus, rarityOf(stack)) + rules.plusStat(bonus, stack.plus);
        }
        for (const auto& r : rolledOf(stack, AffixStat::ATTRIBUTE, items)) piece[r.statId] += r.value;
        for (const auto* gem : gemsOf(stack, items)) {
            for (const auto& [attr, bonus] : gem->attributeBonuses) piece[attr] += bonus;
        }
        for (const auto& [attr, bonus] : piece) out[attr] += scaled(bonus, stack, rules);
    }
    return out;
}

int EquipmentLoadout::totalGemXpPercent(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    int sum = 0;
    for (const auto& [slot, stack] : equipped) {
        if (shareOf(stack, rules) <= 0) continue;
        int piece = 0;
        for (const auto* g : gemsOf(stack, items)) piece += g->xpPercent;
        sum += scaled(piece, stack, rules);
    }
    return sum;
}

int EquipmentLoadout::socketedGemCount() const noexcept {
    int count = 0;
    for (const auto& [slot, stack] : equipped) {
        if (stack.durability <= 0) continue;
        for (int id : stack.sockets) {
            if (id > 0) ++count;
        }
    }
    return count;
}

int EquipmentLoadout::totalArmorDefense(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    int sum = 0;
    for (const auto& [slot, stack] : equipped) {
        if (shareOf(stack, rules) <= 0) continue;
        auto it = items.find(stack.itemId);
        if (it == items.end()) continue;
        const auto& def = it->second;
        const int plusBonus = (def.armorDefense > 0 || isArmorType(def.type))
            ? rules.plusDefense(def.armorDefense, stack.plus)
            : 0;
        int affixDef = 0;
        for (const auto& r : rolledOf(stack, AffixStat::ARMOR_DEFENSE, items)) affixDef += r.value;
        int gemDef = 0;
        for (const auto* g : gemsOf(stack, items)) gemDef += g->armorDefense;
        sum += scaled(def.armorDefense + rules.qualityBonusForRarity(def.armorDefense, rarityOf(stack)) + plusBonus + affixDef + gemDef,
                      stack, rules);
    }
    return sum;
}

int64_t EquipmentLoadout::totalVitalMaxBonuses(std::string_view vitalId,
                                               const std::map<int, ItemDefinition>& items,
                                               const GearRules& rules) const {
    int64_t sum = 0;
    const std::string vitalKey(vitalId);
    for (const auto& [slot, stack] : equipped) {
        if (shareOf(stack, rules) <= 0) continue;
        auto it = items.find(stack.itemId);
        if (it == items.end()) continue;
        const auto& def = it->second;
        const int64_t plusBonus = (vitalId == "hp" && (def.type == ItemType::RING || def.type == ItemType::AMULET))
            ? rules.plusHp(stack.plus)
            : 0;
        auto vbIt = def.vitalMaxBonuses.find(vitalKey);
        const int base = vbIt == def.vitalMaxBonuses.end() ? 0 : vbIt->second;
        int64_t affixSum = 0;
        for (const auto& r : rolledOf(stack, AffixStat::VITAL_MAX, items)) {
            if (r.statId == vitalId) affixSum += static_cast<int64_t>(r.value);
        }
        const int64_t total = static_cast<int64_t>(base) +
                              rules.qualityBonusForRarity(base, rarityOf(stack)) +
                              rules.plusStat(base, stack.plus) +
                              plusBonus + affixSum;
        sum += scaledLong(total, shareOf(stack, rules));
    }
    return sum;
}

int EquipmentLoadout::rolledAttackDamage(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    int sum = 0;
    for (const auto& [slot, stack] : equipped) {
        if (shareOf(stack, rules) <= 0 || isOffHandWeapon(slot, stack, items)) continue;
        sum += scaled(extraAttackDamageOf(stack, items, rules), stack, rules);
    }
    return sum;
}

std::optional<ItemStack> EquipmentLoadout::getActiveOffHandWeapon(const std::map<int, ItemDefinition>& items,
                                                                  const GearRules& rules) const {
    auto s = getActive({"SHIELD"}, rules);
    if (!s.has_value() || !isOffHandWeapon({"SHIELD"}, *s, items)) return std::nullopt;
    return s;
}

int EquipmentLoadout::weaponDamageOf(const ItemStack& stack,
                                     const std::map<int, ItemDefinition>& items,
                                     const GearRules& rules) const {
    auto it = items.find(stack.itemId);
    const int base = it == items.end() ? 0 : it->second.attackDamage;
    return scaled(base + extraAttackDamageOf(stack, items, rules), stack, rules);
}

int EquipmentLoadout::rolledStatTotal(AffixStat stat,
                                      const std::map<int, ItemDefinition>& items,
                                      const GearRules& rules) const {
    int sum = 0;
    for (const auto& [slot, stack] : equipped) {
        if (shareOf(stack, rules) <= 0) continue;
        int piece = 0;
        for (const auto& r : rolledOf(stack, stat, items)) piece += r.value;
        sum += scaled(piece, stack, rules);
    }
    return sum;
}

int EquipmentLoadout::totalCritBonusBp(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    return rolledStatTotal(AffixStat::CRIT_CHANCE_BP, items, rules);
}

int EquipmentLoadout::totalDodgeBonusBp(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    return rolledStatTotal(AffixStat::DODGE_CHANCE_BP, items, rules);
}

int EquipmentLoadout::totalLifeLeechPercent(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    return std::max(0, rolledStatTotal(AffixStat::LIFE_LEECH_PERCENT, items, rules));
}

int EquipmentLoadout::totalMagicFindPercent(const std::map<int, ItemDefinition>& items, const GearRules& rules) const {
    return std::max(0, rolledStatTotal(AffixStat::MAGIC_FIND_PERCENT, items, rules));
}

std::vector<int> EquipmentLoadout::paperdollLayers(const std::map<int, ItemDefinition>& items) const {
    std::vector<EquipmentSlot> order = {
        {"BOOTS"}, {"ARMOR"}, {"HELMET"}, {"AMULET"}, {"WEAPON"}, {"TOOL"}, {"SHIELD"}
    };
    for (const auto& [slot, stack] : equipped) {
        if (!isClassicEquipmentSlot(slot)) order.push_back(slot);
    }
    std::vector<int> out;
    for (const auto& slot : order) {
        auto it = equipped.find(slot);
        if (it == equipped.end()) continue;
        auto defIt = items.find(it->second.itemId);
        if (defIt != items.end() && defIt->second.paperdollSpriteId > 0) {
            out.push_back(defIt->second.paperdollSpriteId);
        }
    }
    return out;
}

std::vector<PaperdollLayer> EquipmentLoadout::resolvedPaperdollLayers(const std::map<int, ItemDefinition>& items,
                                                                      int classId,
                                                                      const std::optional<std::string>& topRarityId) const {
    std::vector<EquipmentSlot> order = {
        {"BOOTS"}, {"ARMOR"}, {"HELMET"}, {"RING"}, {"AMULET"}, {"WEAPON"}, {"TOOL"}, {"SHIELD"}, {"AMMO"}
    };
    for (const auto& [slot, stack] : equipped) {
        if (!isClassicEquipmentSlot(slot)) order.push_back(slot);
    }
    std::vector<PaperdollLayer> raw;
    for (const auto& eqSlot : order) {
        auto it = equipped.find(eqSlot);
        if (it == equipped.end()) continue;
        auto defIt = items.find(it->second.itemId);
        if (defIt == items.end()) continue;
        const auto& def = defIt->second;
        const int spriteId = (eqSlot.id == "SHIELD" && def.paperdollOffHandSpriteId > 0)
            ? def.paperdollOffHandSpriteId
            : def.paperdollSpriteId;
        if (spriteId <= 0) continue;

        std::optional<std::string> tint;
        auto ctIt = def.paperdollClassTints.find(classId);
        if (ctIt != def.paperdollClassTints.end()) {
            const std::string trimmed = trimAscii(ctIt->second);
            if (!trimmed.empty()) tint = trimmed;
        } else if (def.paperdollTintHex.has_value()) {
            const std::string trimmed = trimAscii(*def.paperdollTintHex);
            if (!trimmed.empty()) tint = trimmed;
        }

        const bool glow = topRarityId.has_value() && it->second.rolls.has_value() &&
                          it->second.rolls->rarity == *topRarityId;
        raw.push_back({
            def.paperdollSlot.value_or(defaultPaperdollSlotFor(eqSlot)),
            spriteId,
            std::move(tint),
            def.paperdollHidesSlots,
            glow
        });
    }
    return PaperdollComposer::composeLayers(raw, spatial::Direction::DOWN);
}

std::vector<PaperdollLayer> resolveCharacterLayers(const std::vector<PaperdollLayer>& baseLayers,
                                                   const EquipmentLoadout& equipment,
                                                   const std::map<int, ItemDefinition>& items,
                                                   spatial::Direction direction,
                                                   int classId,
                                                   const std::optional<std::string>& topRarityId) {
    const auto eqLayers = equipment.resolvedPaperdollLayers(items, classId, topRarityId);
    std::vector<PaperdollLayer> combined;
    for (const auto& b : baseLayers) {
        const bool alwaysKeep = (b.slot == PaperdollSlot::BODY || b.slot == PaperdollSlot::EYES || b.slot == PaperdollSlot::HAIR);
        bool replaced = false;
        if (!alwaysKeep) {
            for (const auto& e : eqLayers) {
                if (e.slot == b.slot) { replaced = true; break; }
            }
        }
        if (!replaced) combined.push_back(b);
    }
    combined.insert(combined.end(), eqLayers.begin(), eqLayers.end());
    return PaperdollComposer::composeLayers(combined, direction);
}

} // namespace morgana::domain::item
