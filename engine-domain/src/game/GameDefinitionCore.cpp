#include "morgana/domain/game/GameDefinitionCore.hpp"

#include <algorithm>
#include <stdexcept>

namespace morgana::domain::game {

namespace {

std::string trimAscii(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && (sv[start] == ' ' || sv[start] == '\t' || sv[start] == '\r' || sv[start] == '\n')) {
        ++start;
    }
    size_t end = sv.size();
    while (end > start && (sv[end - 1] == ' ' || sv[end - 1] == '\t' || sv[end - 1] == '\r' || sv[end - 1] == '\n')) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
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

} // namespace

GameDefinitionCore BlankGameCore::definition() {
    GameDefinitionCore def;
    def.schemaVersion = GameDefinitionCore::kSchemaVersion;
    def.engineApi = "1";
    def.id = "blank";
    def.name = "Blank Game";
    def.capabilities = std::vector<std::string>{
        "damage", "heal", "inventory", "teleport", "status", "message",
        "visual", "projectile", "progression", "vital", "state", "tiles", "events"
    };
    def.attributes = {
        {"str", "Strength", "STR", 10, 1, std::nullopt, true},
        {"agi", "Agility", "AGI", 10, 1, std::nullopt, true},
        {"int", "Intelligence", "INT", 10, 1, std::nullopt, true},
        {"vit", "Vitality", "VIT", 10, 1, std::nullopt, true},
    };
    def.vitals = {
        {"hp", "Health", "HP", "#dc2626", VitalRole::Life,
         "max(10, 80 + level * 15 + vit * 10 + str * 2 + bonus)",
         RegenDefinition{40, "max(1, vit / 4)"}},
        {"mp", "Mana", "MP", "#2563eb", std::nullopt,
         "max(0, 20 + level * 8 + int * 8 + bonus)",
         RegenDefinition{40, "max(1, int / 4)"}},
    };
    def.progression = {50, std::nullopt, std::string("100 * level * level")};
    def.combat = {
        "max(1, a.str * 2 + weapon - d.vit)",
        "max(1, a.agi * 2 + weapon + ammo - d.agi)",
        "raw = max(1, basePower + (scales ? a.int * 2 : 0)); heals ? raw : max(1, raw - d.int / 2)",
        "clamp(a.agi * 50, 500, 5000)",
        "clamp(d.agi * 50, 0, 4000)",
        "damage",
        "realtime"
    };
    return def;
}

CompiledGameCore::CompiledGameCore(GameDefinitionCore def,
                                   std::string lifeVitalId,
                                   std::map<std::string, Formula> maxFormulas,
                                   std::map<std::string, Formula> regenFormulas,
                                   std::optional<Formula> xpFormula,
                                   Formula melee,
                                   Formula ranged,
                                   Formula spell,
                                   Formula critChance,
                                   Formula dodgeChance,
                                   std::optional<Formula> damageTaken)
    : def_(std::move(def)),
      lifeVitalId_(std::move(lifeVitalId)),
      maxFormulas_(std::move(maxFormulas)),
      regenFormulas_(std::move(regenFormulas)),
      xpFormula_(std::move(xpFormula)),
      melee_(std::move(melee)),
      ranged_(std::move(ranged)),
      spell_(std::move(spell)),
      critChance_(std::move(critChance)),
      dodgeChance_(std::move(dodgeChance)),
      damageTaken_(std::move(damageTaken)) {
    for (const auto& a : def_.attributes) {
        attributeIds_.push_back(a.id);
        attributesById_.emplace(a.id, a);
    }
    for (const auto& v : def_.vitals) {
        vitalIds_.push_back(v.id);
    }
}

CompiledGameCore CompiledGameCore::compile(GameDefinitionCore def) {
    std::string lifeVitalId;
    int lifeCount = 0;
    std::map<std::string, Formula> maxFormulas;
    std::map<std::string, Formula> regenFormulas;

    for (const auto& v : def.vitals) {
        if (v.role.has_value() && *v.role == VitalRole::Life) {
            lifeVitalId = v.id;
            ++lifeCount;
        }
        maxFormulas.emplace(v.id, Formula::parse(v.maxExpr));
        if (v.regen.has_value()) {
            regenFormulas.emplace(v.id, Formula::parse(v.regen->amount));
        }
    }
    if (lifeCount != 1) {
        throw std::invalid_argument("GameDefinitionCore must declare exactly one vital with role='life'");
    }
    std::optional<Formula> xpFormula;
    if (def.progression.xpExpr.has_value()) {
        xpFormula = Formula::parse(*def.progression.xpExpr);
    }
    if (!def.progression.xpTable.has_value() && !xpFormula.has_value()) {
        throw std::invalid_argument("GameDefinitionCore progression must define xpTable or xpExpr");
    }

    std::optional<Formula> damageTaken;
    if (trimAscii(def.combat.damageTaken) != "damage") {
        damageTaken = Formula::parse(def.combat.damageTaken);
    }

    return CompiledGameCore(
        std::move(def),
        std::move(lifeVitalId),
        std::move(maxFormulas),
        std::move(regenFormulas),
        std::move(xpFormula),
        Formula::parse(def.combat.melee),
        Formula::parse(def.combat.ranged),
        Formula::parse(def.combat.spell),
        Formula::parse(def.combat.critChanceBp),
        Formula::parse(def.combat.dodgeChanceBp),
        std::move(damageTaken)
    );
}

int CompiledGameCore::clampAttribute(std::string_view id, int64_t value) const {
    auto it = attributesById_.find(std::string(id));
    if (it == attributesById_.end()) {
        throw std::invalid_argument("unknown attribute '" + std::string(id) + "'");
    }
    const auto& a = it->second;
    return static_cast<int>(std::clamp<int64_t>(value, a.floor, a.effectiveCap()));
}

int64_t CompiledGameCore::vitalMax(std::string_view vitalId,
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
        auto attrIt = attributes.find(std::string(name));
        return attrIt == attributes.end() ? std::nullopt : std::optional<int64_t>(attrIt->second);
    });
}

std::optional<int> CompiledGameCore::regenEveryTicks(std::string_view vitalId) const {
    for (const auto& v : def_.vitals) {
        if (v.id == vitalId) {
            return v.regen.has_value() ? std::optional<int>(v.regen->everyTicks) : std::nullopt;
        }
    }
    throw std::invalid_argument("unknown vital '" + std::string(vitalId) + "'");
}

std::optional<int64_t> CompiledGameCore::regenAmount(std::string_view vitalId,
                                                     int level,
                                                     const std::map<std::string, int>& attributes) const {
    auto it = regenFormulas_.find(std::string(vitalId));
    if (it == regenFormulas_.end()) return std::nullopt;
    return it->second.evaluate([&](std::string_view name) -> std::optional<int64_t> {
        if (name == "level") return static_cast<int64_t>(level);
        auto attrIt = attributes.find(std::string(name));
        return attrIt == attributes.end() ? std::nullopt : std::optional<int64_t>(attrIt->second);
    });
}

std::optional<int64_t> CompiledGameCore::xpToNext(int level) const {
    const auto& p = def_.progression;
    if (level < 1 || level >= p.maxLevel) return std::nullopt;
    if (p.xpTable.has_value()) {
        const size_t idx = static_cast<size_t>(level - 1);
        if (idx < p.xpTable->size()) return (*p.xpTable)[idx];
        return std::nullopt;
    }
    return xpFormula_->evaluate([&](std::string_view name) -> std::optional<int64_t> {
        return name == "level" ? std::optional<int64_t>(level) : std::nullopt;
    });
}

int64_t CompiledGameCore::meleeDamage(const std::map<std::string, int>& attacker,
                                      const std::map<std::string, int>& defender,
                                      int64_t weapon,
                                      int64_t armor,
                                      bool crit) const {
    return melee_.evaluate(makeCombatEnv(attacker, &defender, {
        {"weapon", weapon}, {"armor", armor}, {"crit", crit ? 1 : 0}
    }));
}

int64_t CompiledGameCore::rangedDamage(const std::map<std::string, int>& attacker,
                                       const std::map<std::string, int>& defender,
                                       int64_t weapon,
                                       int64_t ammo,
                                       int64_t armor,
                                       bool crit) const {
    return ranged_.evaluate(makeCombatEnv(attacker, &defender, {
        {"weapon", weapon}, {"ammo", ammo}, {"armor", armor}, {"crit", crit ? 1 : 0}
    }));
}

int64_t CompiledGameCore::spellOutput(const std::map<std::string, int>& caster,
                                      const std::map<std::string, int>& target,
                                      int64_t basePower,
                                      bool scales,
                                      bool heals) const {
    return spell_.evaluate(makeCombatEnv(caster, &target, {
        {"basePower", basePower}, {"scales", scales ? 1 : 0}, {"heals", heals ? 1 : 0}
    }));
}

int64_t CompiledGameCore::critChanceBp(const std::map<std::string, int>& attacker) const {
    return critChance_.evaluate(makeCombatEnv(attacker, nullptr, {}));
}

int64_t CompiledGameCore::dodgeChanceBp(const std::map<std::string, int>& attacker,
                                        const std::map<std::string, int>& defender) const {
    return dodgeChance_.evaluate(makeCombatEnv(attacker, &defender, {}));
}

int64_t CompiledGameCore::damageTaken(const std::map<std::string, int>& defender,
                                      int64_t damage,
                                      int64_t armor) const {
    if (!damageTaken_.has_value()) return damage;
    const std::map<std::string, int> emptyAttacker;
    const int64_t v = damageTaken_->evaluate(makeCombatEnv(emptyAttacker, &defender, {
        {"damage", damage}, {"armor", armor}
    }));
    return std::max<int64_t>(1, v);
}

} // namespace morgana::domain::game
