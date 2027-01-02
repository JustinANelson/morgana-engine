#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <stdexcept>

namespace morgana::domain::game {

namespace {

std::string trimWs(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
    return std::string(sv.substr(start, end - start));
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

Formula::EnvFn makeCombatEnv(const std::map<std::string, int>& attacker,
                             const std::map<std::string, int>* defender,
                             std::map<std::string, int64_t> extras) {
    return [&attacker, defender, extras = std::move(extras)](std::string_view name) -> std::optional<int64_t> {
        if (name.starts_with("a.")) {
            auto it = attacker.find(std::string(name.substr(2)));
            return it == attacker.end() ? std::nullopt : std::optional<int64_t>(it->second);
        }
        if (name.starts_with("d.")) {
            if (!defender) return std::nullopt;
            auto it = defender->find(std::string(name.substr(2)));
            return it == defender->end() ? std::nullopt : std::optional<int64_t>(it->second);
        }
        auto it = extras.find(std::string(name));
        return it == extras.end() ? std::nullopt : std::optional<int64_t>(it->second);
    };
}

std::string itemTypeName(item::ItemType t) {
    for (const auto& e : schema::EnumTraits<item::ItemType>::entries()) {
        if (e.value == t) return e.name;
    }
    return {};
}

} // namespace

// --- GameDefinition helpers ---

const ClassPassive& GameDefinition::passiveOf(int classId) const noexcept {
    auto it = classPassives.find(classId);
    return it == classPassives.end() ? ClassPassive::none() : it->second;
}

std::vector<EquipmentSlotDefinition> GameDefinition::slots() const {
    return equipmentSlots.has_value() ? *equipmentSlots : EquipmentSlotDefinition::classic();
}

GameplayTuning GameDefinition::gameplayTuning() const {
    return tuning.has_value() ? *tuning : GameplayTuning{};
}

int GameDefinition::brokenGearStatPercent() const noexcept {
    if (!durability.has_value() || !durability->enabled) return 0;
    return std::clamp(durability->brokenStatPercent, 0, 100);
}

item::GearRules GameDefinition::gearRules() const {
    const auto t = gameplayTuning();
    std::map<std::string, int> rarityPct;
    if (loot.has_value()) {
        for (const auto& r : loot->rarities) {
            if (r.statPercent > 0) rarityPct[r.id] = r.statPercent;
        }
    }
    item::GearRules rules;
    rules.brokenPercent = brokenGearStatPercent();
    rules.unarmedDamage = t.unarmedDamage;
    rules.plusWeaponDamage = t.plusWeaponDamage;
    rules.plusArmorDefense = t.plusArmorDefense;
    rules.plusRingHp = t.plusRingHp;
    rules.plusPercentPerLevel = t.plusPercentPerLevel;
    rules.plusMinPerLevel = t.plusMinPerLevel;
    rules.plusAllStats = t.plusAllStats;
    rules.rarityStatPercent = std::move(rarityPct);
    return rules;
}

bool GameDefinition::hasSlot(const item::EquipmentSlot& slot) const {
    for (const auto& s : slots()) {
        if (s.id == slot.id) return true;
    }
    return false;
}

const std::set<std::string>& GameDefinition::reservedNames() {
    static const std::set<std::string> s = {
        "level", "bonus", "a", "d", "weapon", "armor", "ammo", "crit", "basePower", "scales", "heals",
        "min", "max", "clamp", "abs", "mulDiv", "pow", "isqrt"
    };
    return s;
}

// --- BlankGame ---

GameDefinition BlankGame::definition() {
    GameDefinition def;
    def.schemaVersion = GameDefinition::kSchemaVersion;
    def.engineApi = "1";
    def.id = kId;
    def.name = kName;
    def.capabilities = std::set<std::string>{
        "damage", "heal", "inventory", "teleport", "status", "message",
        "visual", "projectile", "progression", "vital", "state", "tiles", "events"
    };
    def.attributes = {
        FullAttributeDefinition{"str", "Strength", "STR", 10, 1, std::nullopt, true, ""},
        FullAttributeDefinition{"agi", "Agility", "AGI", 10, 1, std::nullopt, true, ""},
        FullAttributeDefinition{"int", "Intelligence", "INT", 10, 1, std::nullopt, true, ""},
        FullAttributeDefinition{"vit", "Vitality", "VIT", 10, 1, std::nullopt, true, ""},
    };
    def.vitals = {
        VitalDefinition{"hp", "Health", "HP", "#dc2626", VitalRole::Life,
                        "max(10, 80 + level * 15 + vit * 10 + str * 2 + bonus)",
                        RegenDefinition{40, "max(1, vit / 4)"}},
        VitalDefinition{"mp", "Mana", "MP", "#2563eb", std::nullopt,
                        "max(0, 20 + level * 8 + int * 8 + bonus)",
                        RegenDefinition{40, "max(1, int / 4)"}},
    };
    def.progression = ProgressionDefinition{50, std::nullopt, std::string("100 * level * level")};
    def.combat.melee = "max(1, a.str * 2 + weapon - d.vit)";
    def.combat.ranged = "max(1, a.agi * 2 + weapon + ammo - d.agi)";
    def.combat.spell = "raw = max(1, basePower + (scales ? a.int * 2 : 0)); heals ? raw : max(1, raw - d.int / 2)";
    def.combat.critChanceBp = "clamp(a.agi * 50, 500, 5000)";
    def.combat.dodgeChanceBp = "clamp(d.agi * 50, 0, 4000)";
    return def;
}

// --- CompiledGame ---

CompiledGame::CompiledGame(GameDefinition def,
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
                           std::optional<Formula> damageTaken)
    : definition_(std::move(def)),
      lifeVitalId_(std::move(lifeVitalId)),
      attributeIds_(std::move(attrIds)),
      vitalIds_(std::move(vitalIds)),
      attributesById_(std::move(attrsById)),
      maxFormulas_(std::move(maxFormulas)),
      regenFormulas_(std::move(regenFormulas)),
      xpFormula_(std::move(xpFormula)),
      melee_(std::move(melee)),
      ranged_(std::move(ranged)),
      spell_(std::move(spell)),
      critChance_(std::move(critChance)),
      dodgeChance_(std::move(dodgeChance)),
      damageTaken_(std::move(damageTaken)) {}

CompiledGame CompiledGame::compile(const GameDefinition& definition) {
    const auto issues = GameDefinitionValidator::validate(definition);
    if (!issues.empty()) {
        throw GameDefinitionException(issues);
    }
    return compileUnchecked(definition);
}

CompiledGame CompiledGame::compileUnchecked(const GameDefinition& definition) {
    std::string lifeId;
    int lifeCount = 0;
    std::vector<std::string> vIds;
    std::map<std::string, Formula> maxF;
    std::map<std::string, Formula> regenF;
    for (const auto& v : definition.vitals) {
        vIds.push_back(v.id);
        if (v.role == VitalRole::Life) {
            lifeId = v.id;
            ++lifeCount;
        }
        maxF.emplace(v.id, Formula::parse(v.maxExpr));
        if (v.regen.has_value()) {
            regenF.emplace(v.id, Formula::parse(v.regen->amount));
        }
    }
    if (lifeCount != 1) {
        throw std::invalid_argument("GameDefinition must have exactly one vital with role 'life'");
    }
    std::vector<std::string> aIds;
    std::map<std::string, FullAttributeDefinition> attrsById;
    for (const auto& a : definition.attributes) {
        aIds.push_back(a.id);
        attrsById.emplace(a.id, a);
    }
    std::optional<Formula> xpF;
    if (definition.progression.xpExpr.has_value()) {
        xpF = Formula::parse(*definition.progression.xpExpr);
    }
    std::optional<Formula> dmgTakenF;
    if (trimWs(definition.combat.damageTaken) != "damage") {
        dmgTakenF = Formula::parse(definition.combat.damageTaken);
    }
    return CompiledGame(
        definition,
        std::move(lifeId),
        std::move(aIds),
        std::move(vIds),
        std::move(attrsById),
        std::move(maxF),
        std::move(regenF),
        std::move(xpF),
        Formula::parse(definition.combat.melee),
        Formula::parse(definition.combat.ranged),
        Formula::parse(definition.combat.spell),
        Formula::parse(definition.combat.critChanceBp),
        Formula::parse(definition.combat.dodgeChanceBp),
        std::move(dmgTakenF)
    );
}

const FullAttributeDefinition& CompiledGame::attribute(std::string_view id) const {
    auto it = attributesById_.find(std::string(id));
    if (it == attributesById_.end()) {
        throw std::invalid_argument("unknown attribute '" + std::string(id) + "'");
    }
    return it->second;
}

int CompiledGame::clampAttribute(std::string_view id, int64_t value) const {
    const auto& a = attribute(id);
    return static_cast<int>(std::clamp(value, static_cast<int64_t>(a.floor), static_cast<int64_t>(a.effectiveCap())));
}

int64_t CompiledGame::vitalMax(std::string_view vitalId,
                               int level,
                               const std::map<std::string, int>& attributes,
                               int64_t bonus) const {
    auto it = maxFormulas_.find(std::string(vitalId));
    if (it == maxFormulas_.end()) {
        throw std::invalid_argument("unknown vital '" + std::string(vitalId) + "'");
    }
    return it->second.evaluate([&](std::string_view name) -> std::optional<int64_t> {
        if (name == "level") return static_cast<int64_t>(level);
        if (name == "bonus") return bonus;
        auto ait = attributes.find(std::string(name));
        return ait == attributes.end() ? std::nullopt : std::optional<int64_t>(ait->second);
    });
}

std::optional<int> CompiledGame::regenEveryTicks(std::string_view vitalId) const {
    for (const auto& v : definition_.vitals) {
        if (v.id == vitalId) {
            return v.regen.has_value() ? std::optional<int>(v.regen->everyTicks) : std::nullopt;
        }
    }
    throw std::invalid_argument("unknown vital '" + std::string(vitalId) + "'");
}

std::optional<int64_t> CompiledGame::regenAmount(std::string_view vitalId,
                                                 int level,
                                                 const std::map<std::string, int>& attributes) const {
    auto it = regenFormulas_.find(std::string(vitalId));
    if (it == regenFormulas_.end()) return std::nullopt;
    return it->second.evaluate([&](std::string_view name) -> std::optional<int64_t> {
        if (name == "level") return static_cast<int64_t>(level);
        auto ait = attributes.find(std::string(name));
        return ait == attributes.end() ? std::nullopt : std::optional<int64_t>(ait->second);
    });
}

std::optional<int64_t> CompiledGame::xpToNext(int level) const {
    const auto& p = definition_.progression;
    if (level < 1 || level >= p.maxLevel) return std::nullopt;
    if (p.xpTable.has_value()) {
        return (*p.xpTable)[static_cast<size_t>(level - 1)];
    }
    if (!xpFormula_.has_value()) return std::nullopt;
    return xpFormula_->evaluate([level](std::string_view name) -> std::optional<int64_t> {
        return name == "level" ? std::optional<int64_t>(level) : std::nullopt;
    });
}

std::optional<int64_t> CompiledGame::xpToNext(const entity::CharacterState& character) const {
    if (auto base = xpToNext(character.level); base.has_value()) return base;
    if (!definition_.paragon.has_value() || !definition_.paragon->enabled) return std::nullopt;
    if (character.level < definition_.progression.maxLevel) return std::nullopt;
    const auto& paragon = *definition_.paragon;
    const int tier = paragon.level(character);
    return tier >= paragon.maxLevels ? std::nullopt : std::optional<int64_t>(paragon.costToNext(tier));
}

int64_t CompiledGame::meleeDamage(const std::map<std::string, int>& attacker,
                                  const std::map<std::string, int>& defender,
                                  int64_t weapon,
                                  int64_t armor,
                                  bool crit) const {
    return melee_.evaluate(makeCombatEnv(attacker, &defender, {
        {"weapon", weapon}, {"armor", armor}, {"crit", crit ? 1LL : 0LL}
    }));
}

int64_t CompiledGame::rangedDamage(const std::map<std::string, int>& attacker,
                                   const std::map<std::string, int>& defender,
                                   int64_t weapon,
                                   int64_t ammo,
                                   int64_t armor,
                                   bool crit) const {
    return ranged_.evaluate(makeCombatEnv(attacker, &defender, {
        {"weapon", weapon}, {"ammo", ammo}, {"armor", armor}, {"crit", crit ? 1LL : 0LL}
    }));
}

int64_t CompiledGame::spellOutput(const std::map<std::string, int>& caster,
                                  const std::map<std::string, int>& target,
                                  int64_t basePower,
                                  bool scales,
                                  bool heals) const {
    return spell_.evaluate(makeCombatEnv(caster, &target, {
        {"basePower", basePower}, {"scales", scales ? 1LL : 0LL}, {"heals", heals ? 1LL : 0LL}
    }));
}

int64_t CompiledGame::critChanceBp(const std::map<std::string, int>& attacker) const {
    return critChance_.evaluate(makeCombatEnv(attacker, nullptr, {}));
}

int64_t CompiledGame::dodgeChanceBp(const std::map<std::string, int>& attacker,
                                    const std::map<std::string, int>& defender) const {
    return dodgeChance_.evaluate(makeCombatEnv(attacker, &defender, {}));
}

int64_t CompiledGame::damageTaken(const std::map<std::string, int>& defender,
                                  int64_t damage,
                                  int64_t armor) const {
    if (!damageTaken_.has_value()) return damage;
    static const std::map<std::string, int> empty;
    const int64_t v = damageTaken_->evaluate(makeCombatEnv(empty, &defender, {
        {"damage", damage}, {"armor", armor}
    }));
    return std::max<int64_t>(1, v);
}

// --- Cross-references declared in GameProgressionRules.hpp ---

int BattlePowerDefinition::of(const entity::CharacterState& ch,
                              const GameDefinition& game,
                              const std::map<int, item::ItemDefinition>& items) const {
    if (!enabled) return 0;
    int64_t total = static_cast<int64_t>(ch.level) * static_cast<int64_t>(perLevel);
    for (const auto& [slot, stack] : ch.equipment.equipped) {
        (void)slot;
        auto it = items.find(stack.itemId);
        if (it == items.end()) continue;
        total += static_cast<int64_t>(it->second.levelReq) * static_cast<int64_t>(perItemLevel);
        total += static_cast<int64_t>(stack.plus) * static_cast<int64_t>(perPlus);
        if (stack.rolls.has_value()) {
            auto rit = rarityPoints.find(stack.rolls->rarity);
            if (rit != rarityPoints.end()) total += static_cast<int64_t>(rit->second);
        }
    }
    total += static_cast<int64_t>(ch.equipment.socketedGemCount()) * static_cast<int64_t>(perGem);
    if (game.nobility.has_value()) {
        if (const auto* rank = game.nobility->rankOf(ch)) {
            total += static_cast<int64_t>(rank->battlePower);
        }
    }
    return static_cast<int>(std::clamp<int64_t>(total, 0, INT_MAX));
}

std::map<std::string, int> BuildBonuses::attributeBonuses(const entity::CharacterState& ch,
                                                          const GameDefinition& def) {
    const bool hasBoons = !def.boons.empty();
    const bool hasTree = def.skillTree.has_value() && def.skillTree->enabled && !def.skillTree->nodes.empty();
    if (!hasBoons && !hasTree) return {};
    std::map<std::string, int> out;
    if (hasBoons) {
        for (const auto& b : def.boons) {
            const int stacks = std::min(boonStacks(ch, b.id), b.maxStacks);
            if (stacks <= 0) continue;
            for (const auto& [k, v] : b.attributeBonuses) out[k] += v * stacks;
        }
    }
    if (hasTree) {
        for (const auto& n : def.skillTree->nodes) {
            const int rank = std::min(skillRank(ch, n.id), n.maxRank);
            if (rank <= 0) continue;
            for (const auto& [k, v] : n.attributeBonuses) out[k] += v * rank;
        }
    }
    return out;
}

int BuildBonuses::attackDamageBonus(const entity::CharacterState& ch, const GameDefinition& def) {
    int total = 0;
    for (const auto& b : def.boons) {
        const int stacks = std::min(boonStacks(ch, b.id), b.maxStacks);
        if (stacks > 0) total += b.attackDamageBonus * stacks;
    }
    if (def.skillTree.has_value() && def.skillTree->enabled) {
        for (const auto& n : def.skillTree->nodes) {
            const int rank = std::min(skillRank(ch, n.id), n.maxRank);
            if (rank > 0) total += n.attackDamageBonus * rank;
        }
    }
    return total;
}

int BuildBonuses::armorDefenseBonus(const entity::CharacterState& ch, const GameDefinition& def) {
    int total = 0;
    for (const auto& b : def.boons) {
        const int stacks = std::min(boonStacks(ch, b.id), b.maxStacks);
        if (stacks > 0) total += b.armorDefenseBonus * stacks;
    }
    if (def.skillTree.has_value() && def.skillTree->enabled) {
        for (const auto& n : def.skillTree->nodes) {
            const int rank = std::min(skillRank(ch, n.id), n.maxRank);
            if (rank > 0) total += n.armorDefenseBonus * rank;
        }
    }
    return total;
}

int BuildBonuses::critChanceBpBonus(const entity::CharacterState& ch, const GameDefinition& def) {
    int total = 0;
    for (const auto& b : def.boons) {
        const int stacks = std::min(boonStacks(ch, b.id), b.maxStacks);
        if (stacks > 0) total += b.critChanceBpBonus * stacks;
    }
    if (def.skillTree.has_value() && def.skillTree->enabled) {
        for (const auto& n : def.skillTree->nodes) {
            const int rank = std::min(skillRank(ch, n.id), n.maxRank);
            if (rank > 0) total += n.critChanceBpBonus * rank;
        }
    }
    return total;
}

int BuildBonuses::lifeLeechPercentBonus(const entity::CharacterState& ch, const GameDefinition& def) {
    int total = 0;
    for (const auto& b : def.boons) {
        const int stacks = std::min(boonStacks(ch, b.id), b.maxStacks);
        if (stacks > 0) total += b.lifeLeechPercentBonus * stacks;
    }
    return total;
}

std::vector<EquipmentPassiveCategory> EquipmentPassiveBonuses::activeCategories(
    const entity::CharacterState& player,
    const GameDefinition& definition,
    const std::map<int, item::ItemDefinition>& items) {
    if (!definition.equipmentPassives.has_value()) return {};
    const auto& cfg = *definition.equipmentPassives;
    if (!cfg.enabled || cfg.categories.empty()) return {};

    const auto rules = definition.gearRules();
    const std::array<item::EquipmentSlot, 3> armorSlots = {
        item::EquipmentSlot{"HELMET"},
        item::EquipmentSlot{"ARMOR"},
        item::EquipmentSlot{"BOOTS"},
    };
    std::set<std::string> equippedTypes;
    for (const auto& slot : armorSlots) {
        const auto active = player.equipment.getActive(slot, rules);
        if (!active.has_value()) continue;
        auto it = items.find(active->itemId);
        if (it == items.end()) continue;
        equippedTypes.insert(itemTypeName(it->second.type));
    }
    if (equippedTypes.empty()) return {};

    std::vector<EquipmentPassiveCategory> out;
    for (const auto& cat : cfg.categories) {
        if (player.equipmentProficiencyLevel(cat.id) < cat.unlockProficiencyLevel) continue;
        bool matches = false;
        for (const auto& t : cat.itemTypes) {
            for (const auto& eq : equippedTypes) {
                if (equalsIgnoreCase(eq, t)) {
                    matches = true;
                    break;
                }
            }
            if (matches) break;
        }
        if (matches) out.push_back(cat);
    }
    return out;
}

EquipmentPassiveBonuses EquipmentPassiveBonuses::resolve(
    const entity::CharacterState& player,
    const GameDefinition& definition,
    const std::map<int, item::ItemDefinition>& items) {
    const auto active = activeCategories(player, definition, items);
    EquipmentPassiveBonuses out;
    for (const auto& cat : active) {
        out.maxHpPercent += cat.maxHpPercent;
        out.maxMpPercent += cat.maxMpPercent;
        out.armorDefenseBonus += cat.armorDefenseBonus;
        out.moveSpeedPercent += cat.moveSpeedPercent;
        out.critChanceBpBonus += cat.critChanceBpBonus;
        out.attackDamagePercent += cat.attackDamagePercent;
    }
    return out;
}

CompiledGameCore CompiledGame::toCore() const {
    GameDefinitionCore core;
    core.schemaVersion = definition_.schemaVersion;
    core.engineApi = definition_.engineApi;
    core.id = definition_.id;
    core.name = definition_.name;
    core.description = definition_.description;
    core.tags = definition_.tags;
    if (definition_.capabilities.has_value()) {
        core.capabilities.emplace(definition_.capabilities->begin(), definition_.capabilities->end());
    }
    core.attributes.reserve(definition_.attributes.size());
    for (const auto& a : definition_.attributes) {
        core.attributes.push_back(AttributeDefinition{
            a.id, a.name, a.shortName, a.base, a.floor, a.cap, a.allocatable
        });
    }
    core.vitals = definition_.vitals;
    core.progression = definition_.progression;
    core.combat = CombatDefinition{
        definition_.combat.melee,
        definition_.combat.ranged,
        definition_.combat.spell,
        definition_.combat.critChanceBp,
        definition_.combat.dodgeChanceBp,
        definition_.combat.damageTaken,
        definition_.combat.module
    };
    return CompiledGameCore::compile(std::move(core));
}

} // namespace morgana::domain::game
