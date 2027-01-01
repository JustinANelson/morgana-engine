#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::game {

namespace {

constexpr int64_t kMaxItemValue = 100'000;
constexpr int64_t kMaxBonus = 1'000'000;
constexpr int64_t kMaxCombinations = 20'000;

bool isLower(char c) noexcept { return c >= 'a' && c <= 'z'; }
bool isUpper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }
bool isHex(char c) noexcept {
    return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

const std::vector<std::string>& validCombatModulesSorted() {
    static const std::vector<std::string> v = {
        "action", "action_combat", "classic", "lua", "lua_combat",
        "morgana_classic", "none", "noop", "realtime"
    };
    return v;
}

const std::vector<std::string>& validScriptCapabilitiesSorted() {
    static const std::vector<std::string> v = {
        "damage", "events", "heal", "inventory", "message", "progression",
        "projectile", "state", "status", "teleport", "tiles", "visual", "vital"
    };
    return v;
}

std::string joinStrings(const std::vector<std::string>& items) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) out += ", ";
        out += items[i];
    }
    return out;
}

template <typename T>
std::string fmtNum(T v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

void checkId(const std::string& pointer,
             const std::string& id,
             const GameDefinition& definition,
             const detail::IssueFn& error,
             bool firstUse) {
    if (!detail::matchesIdPattern(id)) {
        error(pointer, "'" + id + "' must be lowercase letters, digits and '_' and start with a letter");
        return;
    }
    if (GameDefinition::reservedNames().contains(id)) {
        error(pointer, "'" + id + "' is a reserved name");
    }
    int owners = 0;
    for (const auto& a : definition.attributes) {
        if (a.id == id) ++owners;
    }
    for (const auto& v : definition.vitals) {
        if (v.id == id) ++owners;
    }
    if (owners > 1 && firstUse) {
        error(pointer, "'" + id + "' is used more than once (attribute and vital ids share one namespace)");
    } else if (owners > 1 && !firstUse) {
        error(pointer, "'" + id + "' is a duplicate");
    }
}

void checkText(const std::string& pointer, const std::string& text, size_t maxLen, const detail::IssueFn& error) {
    if (detail::isBlank(text) || text.size() > maxLen) {
        error(pointer, "must be 1 to " + std::to_string(maxLen) + " characters");
    }
}

void checkAttributes(const GameDefinition& definition, const detail::IssueFn& error) {
    if (static_cast<int>(definition.attributes.size()) > GameDefinitionValidator::kMaxAttributes) {
        error("/attributes", "has " + std::to_string(definition.attributes.size()) +
              " entries; the limit is " + std::to_string(GameDefinitionValidator::kMaxAttributes));
    }
    for (size_t i = 0; i < definition.attributes.size(); ++i) {
        const auto& a = definition.attributes[i];
        const std::string at = "/attributes/" + std::to_string(i);
        bool first = true;
        for (size_t j = 0; j < i; ++j) {
            if (definition.attributes[j].id == a.id) { first = false; break; }
        }
        checkId(at + "/id", a.id, definition, error, first);
        checkText(at + "/name", a.name, 40, error);
        if (a.shortName.size() > 8) error(at + "/short", "must be at most 8 characters");
        if (a.floor < 0) error(at + "/floor", "must be 0 or more");
        const int cap = a.effectiveCap();
        if (cap > GameDefinition::kAttributeHardCap) {
            error(at + "/cap", "must be at most " + std::to_string(GameDefinition::kAttributeHardCap));
        }
        if (cap < a.floor) {
            error(at + "/cap", "must not be below the floor (" + std::to_string(a.floor) + ")");
        }
        if (a.base < 0 || a.base > cap) {
            error(at + "/base", "must be between 0 and the cap (" + std::to_string(cap) + ")");
        }
    }
}

void checkVitals(const GameDefinition& definition, const detail::IssueFn& error) {
    if (definition.vitals.empty()) {
        error("/vitals", "must declare at least one vital (one of them is the life vital)");
    }
    if (static_cast<int>(definition.vitals.size()) > GameDefinitionValidator::kMaxVitals) {
        error("/vitals", "has " + std::to_string(definition.vitals.size()) +
              " entries; the limit is " + std::to_string(GameDefinitionValidator::kMaxVitals));
    }
    int lifeCount = 0;
    for (size_t i = 0; i < definition.vitals.size(); ++i) {
        const auto& v = definition.vitals[i];
        const std::string at = "/vitals/" + std::to_string(i);
        bool first = true;
        for (size_t j = 0; j < i; ++j) {
            if (definition.vitals[j].id == v.id) { first = false; break; }
        }
        checkId(at + "/id", v.id, definition, error, first);
        checkText(at + "/name", v.name, 40, error);
        if (v.shortName.size() > 8) error(at + "/short", "must be at most 8 characters");
        if (!detail::matchesColorPattern(v.color)) error(at + "/color", "must look like #rrggbb");
        if (v.regen.has_value()) {
            if (v.regen->everyTicks < 1 || v.regen->everyTicks > 100'000) {
                error(at + "/regen/everyTicks", "must be between 1 and 100000");
            }
        }
        if (v.role == VitalRole::Life) ++lifeCount;
    }
    if (lifeCount != 1) {
        error("/vitals", "exactly one vital must have role \"life\" (found " + std::to_string(lifeCount) + ")");
    }
}

int checkProgression(const GameDefinition& definition, const detail::IssueFn& error) {
    const auto& p = definition.progression;
    if (p.maxLevel < 1 || p.maxLevel > GameDefinitionValidator::kMaxLevelLimit) {
        error("/progression/maxLevel", "must be between 1 and " + std::to_string(GameDefinitionValidator::kMaxLevelLimit));
        return 1;
    }
    const bool hasTable = p.xpTable.has_value();
    const bool hasExpr = p.xpExpr.has_value();
    if (hasTable && hasExpr) {
        error("/progression", "give either xpTable or xpExpr, not both");
    } else if (!hasTable && !hasExpr) {
        error("/progression", "give either xpTable or xpExpr");
    } else if (hasTable) {
        const auto& table = *p.xpTable;
        if (static_cast<int>(table.size()) != p.maxLevel - 1) {
            error("/progression/xpTable", "needs maxLevel - 1 = " + std::to_string(p.maxLevel - 1) +
                  " entries, found " + std::to_string(table.size()));
        }
        for (size_t i = 0; i < table.size(); ++i) {
            if (table[i] < 1) error("/progression/xpTable/" + std::to_string(i), "must be at least 1");
            if (i > 0 && table[i] < table[i - 1]) {
                error("/progression/xpTable/" + std::to_string(i), "must not be lower than the previous entry");
            }
        }
    }
    return p.maxLevel;
}

using Range = std::pair<int64_t, int64_t>;

std::vector<int64_t> samplePoints(Range r, bool detailed) {
    if (r.first == r.second) return {r.first};
    if (!detailed) return {r.first, r.second};
    const int64_t mid = r.first + (r.second - r.first) / 2;
    std::vector<int64_t> raw = {r.first, r.first + 1, mid, r.second - 1, r.second};
    std::vector<int64_t> out;
    for (int64_t v : raw) {
        if (v < r.first || v > r.second) continue;
        if (std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
    }
    return out;
}

bool tryEvalPoint(const std::string& pointer,
                  const Formula& formula,
                  const std::vector<std::string>& names,
                  const std::vector<int64_t>& combo,
                  const detail::IssueFn& error) {
    std::map<std::string, int64_t> values;
    for (size_t i = 0; i < names.size(); ++i) values[names[i]] = combo[i];
    try {
        (void)formula.evaluate([&](std::string_view n) -> std::optional<int64_t> {
            auto it = values.find(std::string(n));
            return it == values.end() ? std::nullopt : std::optional<int64_t>(it->second);
        });
        return true;
    } catch (const FormulaEvaluationException& e) {
        std::string bindings;
        bool first = true;
        for (const auto& [k, v] : values) {
            if (!first) bindings += ", ";
            first = false;
            bindings += k + "=" + std::to_string(v);
        }
        error(pointer, "fails when " + bindings + ": " + e.what());
        return false;
    }
}

bool iterateProduct(const std::string& pointer,
                    const Formula& formula,
                    const std::vector<std::string>& names,
                    const std::vector<std::vector<int64_t>>& lists,
                    const detail::IssueFn& error) {
    std::vector<size_t> pos(lists.size(), 0);
    std::vector<int64_t> combo(lists.size(), 0);
    while (true) {
        for (size_t i = 0; i < lists.size(); ++i) combo[i] = lists[i][pos[i]];
        if (!tryEvalPoint(pointer, formula, names, combo, error)) return false;
        int64_t i = static_cast<int64_t>(lists.size()) - 1;
        while (i >= 0) {
            ++pos[static_cast<size_t>(i)];
            if (pos[static_cast<size_t>(i)] < lists[static_cast<size_t>(i)].size()) break;
            pos[static_cast<size_t>(i)] = 0;
            --i;
        }
        if (i < 0) break;
    }
    return true;
}

bool fitsInCombinations(const std::vector<std::vector<int64_t>>& lists) noexcept {
    int64_t acc = 1;
    for (const auto& l : lists) {
        const int64_t sz = static_cast<int64_t>(l.size());
        if (sz == 0) return true;
        if (acc > kMaxCombinations / sz) return false;
        acc *= sz;
    }
    return true;
}

void trialEvaluate(const std::string& pointer,
                   const Formula& formula,
                   const std::map<std::string, Range>& ranges,
                   const detail::IssueFn& error) {
    const auto& names = formula.variables();
    if (names.empty()) {
        try {
            (void)formula.evaluate([](std::string_view) -> std::optional<int64_t> { return std::nullopt; });
        } catch (const FormulaEvaluationException& e) {
            error(pointer, std::string("fails: ") + e.what());
        }
        return;
    }
    std::vector<Range> rs;
    rs.reserve(names.size());
    for (const auto& n : names) rs.push_back(ranges.at(n));

    std::vector<std::vector<int64_t>> detailed;
    detailed.reserve(rs.size());
    for (const auto& r : rs) detailed.push_back(samplePoints(r, true));
    if (fitsInCombinations(detailed)) {
        (void)iterateProduct(pointer, formula, names, detailed, error);
        return;
    }

    std::vector<std::vector<int64_t>> extremes;
    extremes.reserve(rs.size());
    for (const auto& r : rs) extremes.push_back(samplePoints(r, false));
    if (fitsInCombinations(extremes)) {
        (void)iterateProduct(pointer, formula, names, extremes, error);
        return;
    }

    std::vector<int64_t> lows(rs.size()), highs(rs.size());
    for (size_t i = 0; i < rs.size(); ++i) {
        lows[i] = rs[i].first;
        highs[i] = rs[i].second;
    }
    if (!tryEvalPoint(pointer, formula, names, lows, error)) return;
    if (!tryEvalPoint(pointer, formula, names, highs, error)) return;
    for (size_t i = 0; i < rs.size(); ++i) {
        auto c1 = lows;
        c1[i] = highs[i];
        if (!tryEvalPoint(pointer, formula, names, c1, error)) return;
        auto c2 = highs;
        c2[i] = lows[i];
        if (!tryEvalPoint(pointer, formula, names, c2, error)) return;
    }
}

std::optional<Formula> checkFormula(const std::string& pointer,
                                    const std::string& source,
                                    const std::map<std::string, Range>& ranges,
                                    const detail::IssueFn& error) {
    std::optional<Formula> parsed;
    try {
        parsed = Formula::parse(source);
    } catch (const FormulaException& e) {
        if (e.position() >= 0) {
            error(pointer, std::string(e.what()) + " (at character " + std::to_string(e.position()) + ")");
        } else {
            error(pointer, e.what());
        }
        return std::nullopt;
    }

    std::vector<std::string> availKeys;
    availKeys.reserve(ranges.size());
    for (const auto& [k, v] : ranges) {
        (void)v;
        availKeys.push_back(k);
    }
    const std::string availStr = joinStrings(availKeys);

    bool usable = true;
    for (const auto& name : parsed->variables()) {
        if (!ranges.contains(name)) {
            error(pointer, "uses '" + name + "', which is not available here (available: " + availStr + ")");
            usable = false;
        }
    }
    for (const auto& step : parsed->stepNames()) {
        if (ranges.contains(step) || GameDefinition::reservedNames().contains(step)) {
            error(pointer, "the step name '" + step + "' is already a variable or a reserved name");
            usable = false;
        }
    }
    if (usable) trialEvaluate(pointer, *parsed, ranges, error);
    return parsed;
}

void checkFormulas(const GameDefinition& definition, int maxLevel, const detail::IssueFn& error) {
    auto rangeOf = [](const FullAttributeDefinition& a) -> Range {
        const int low = std::clamp(a.floor, 0, GameDefinition::kAttributeHardCap);
        const int high = std::clamp(a.effectiveCap(), low, GameDefinition::kAttributeHardCap);
        return {static_cast<int64_t>(low), static_cast<int64_t>(high)};
    };
    auto attrRanges = [&](const std::string& prefix) {
        std::map<std::string, Range> m;
        for (const auto& a : definition.attributes) {
            if (detail::matchesIdPattern(a.id)) m[prefix + a.id] = rangeOf(a);
        }
        return m;
    };

    auto self = attrRanges("");
    self["level"] = {1, maxLevel};
    auto attacker = attrRanges("a.");
    auto defender = attrRanges("d.");
    const Range boolR = {0, 1};
    const Range itemR = {0, kMaxItemValue};

    for (size_t i = 0; i < definition.vitals.size(); ++i) {
        const auto& v = definition.vitals[i];
        const std::string at = "/vitals/" + std::to_string(i);
        auto selfBonus = self;
        selfBonus["bonus"] = {0, kMaxBonus};
        (void)checkFormula(at + "/max", v.maxExpr, selfBonus, error);
        if (v.regen.has_value()) {
            (void)checkFormula(at + "/regen/amount", v.regen->amount, self, error);
        }
    }

    if (definition.progression.xpExpr.has_value()) {
        const std::map<std::string, Range> lvRange = {{"level", {1, maxLevel}}};
        const auto parsed = checkFormula("/progression/xpExpr", *definition.progression.xpExpr, lvRange, error);
        if (parsed.has_value()) {
            for (int level = 1; level < maxLevel; ++level) {
                int64_t xp = 0;
                try {
                    xp = parsed->evaluate([level](std::string_view n) -> std::optional<int64_t> {
                        return n == "level" ? std::optional<int64_t>(level) : std::nullopt;
                    });
                } catch (const FormulaEvaluationException&) {
                    break;
                }
                if (xp < 1) {
                    error("/progression/xpExpr", "gives " + std::to_string(xp) + " at level " +
                          std::to_string(level) + "; it must be at least 1");
                    break;
                }
            }
        }
    }

    const auto& c = definition.combat;
    std::map<std::string, Range> melee = attacker;
    for (const auto& [k, v] : defender) melee[k] = v;
    melee["weapon"] = itemR;
    melee["armor"] = itemR;
    melee["crit"] = boolR;
    (void)checkFormula("/combat/melee", c.melee, melee, error);

    auto ranged = melee;
    ranged["ammo"] = itemR;
    (void)checkFormula("/combat/ranged", c.ranged, ranged, error);

    std::map<std::string, Range> spell = attacker;
    for (const auto& [k, v] : defender) spell[k] = v;
    spell["basePower"] = itemR;
    spell["scales"] = boolR;
    spell["heals"] = boolR;
    (void)checkFormula("/combat/spell", c.spell, spell, error);

    (void)checkFormula("/combat/critChanceBp", c.critChanceBp, attacker, error);

    std::map<std::string, Range> dodge = attacker;
    for (const auto& [k, v] : defender) dodge[k] = v;
    (void)checkFormula("/combat/dodgeChanceBp", c.dodgeChanceBp, dodge, error);

    std::map<std::string, Range> dmgTaken = defender;
    dmgTaken["damage"] = itemR;
    dmgTaken["armor"] = itemR;
    (void)checkFormula("/combat/damageTaken", c.damageTaken, dmgTaken, error);
}

} // namespace

// --- GameDefinitionException ---

std::string GameDefinitionException::formatMessage(const std::vector<GameIssue>& issues) {
    std::string out = "Invalid game definition:";
    for (const auto& issue : issues) {
        out += "\n  " + issue.toString();
    }
    return out;
}

GameDefinitionException::GameDefinitionException(std::vector<GameIssue> issues)
    : std::runtime_error(formatMessage(issues)), issues_(std::move(issues)) {}

// --- detail predicates ---

namespace detail {

bool isBlank(std::string_view sv) noexcept {
    for (char c : sv) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool matchesGameId(std::string_view sv) noexcept {
    if (sv.empty() || !isLower(sv[0])) return false;
    for (size_t i = 1; i < sv.size(); ++i) {
        const char c = sv[i];
        if (!isLower(c) && !isDigit(c) && c != '_' && c != '-') return false;
    }
    return true;
}

bool matchesIdPattern(std::string_view sv) noexcept {
    if (sv.empty() || !isLower(sv[0])) return false;
    for (size_t i = 1; i < sv.size(); ++i) {
        const char c = sv[i];
        if (!isLower(c) && !isDigit(c) && c != '_') return false;
    }
    return true;
}

bool matchesColorPattern(std::string_view sv) noexcept {
    if (sv.size() != 7 || sv[0] != '#') return false;
    for (size_t i = 1; i < 7; ++i) {
        if (!isHex(sv[i])) return false;
    }
    return true;
}

bool matchesTileTagPattern(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 32) return false;
    for (char c : sv) {
        if (!isLower(c) && !isDigit(c) && c != '_') return false;
    }
    return true;
}

bool matchesSlotIdPattern(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 24 || !isUpper(sv[0])) return false;
    for (size_t i = 1; i < sv.size(); ++i) {
        const char c = sv[i];
        if (!isUpper(c) && !isDigit(c) && c != '_') return false;
    }
    return true;
}

bool matchesWorldFlagIdPattern(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 64) return false;
    for (char c : sv) {
        if (!isLower(c) && !isDigit(c) && c != '_' && c != '.' && c != ':' && c != '-') return false;
    }
    return true;
}

bool matchesTipIdPattern(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 40) return false;
    for (char c : sv) {
        if (!isLower(c) && !isUpper(c) && !isDigit(c) && c != '_') return false;
    }
    return true;
}

} // namespace detail

// --- GameDefinitionValidator::validate ---

std::vector<GameIssue> GameDefinitionValidator::validate(const GameDefinition& definition) {
    std::vector<GameIssue> issues;
    detail::IssueFn error = [&](const std::string& pointer, const std::string& message) {
        issues.push_back(GameIssue{pointer, message});
    };

    if (definition.schemaVersion != GameDefinition::kSchemaVersion) {
        error("/schemaVersion", "is " + std::to_string(definition.schemaVersion) +
              "; this build reads " + std::to_string(GameDefinition::kSchemaVersion));
    }
    if (!EngineApiVersion::isCompatible(definition.engineApi)) {
        error("/engineApi", "requires engine API '" + definition.engineApi +
              "', but this engine supports API 1.." + std::to_string(EngineApiVersion::kCurrent));
    }
    if (!detail::matchesGameId(definition.id)) {
        error("/id", "must be lowercase letters, digits, '_' or '-' and start with a letter");
    }
    if (detail::isBlank(definition.name) || definition.name.size() > 60) {
        error("/name", "must be 1 to 60 characters");
    }
    if (definition.description.size() > 400) {
        error("/description", "must be at most 400 characters");
    }
    if (definition.tags.size() > 16) {
        error("/tags", "must list at most 16 tags");
    }
    if (definition.ui.has_value()) {
        validateUiProfile(*definition.ui, definition.hud ? &(*definition.hud) : nullptr, error);
    }
    if (definition.inventorySlots < 8 || definition.inventorySlots > item::Inventory::kMaxSlotsLimit) {
        error("/inventorySlots", "must be 8 to " + std::to_string(item::Inventory::kMaxSlotsLimit) +
              " (got " + std::to_string(definition.inventorySlots) + ")");
    }
    for (size_t i = 0; i < definition.tags.size(); ++i) {
        if (detail::isBlank(definition.tags[i]) || definition.tags[i].size() > 24) {
            error("/tags/" + std::to_string(i), "must be 1 to 24 characters");
        }
    }

    const auto& mods = validCombatModulesSorted();
    if (std::find(mods.begin(), mods.end(), detail::toLowerAscii(definition.combat.module)) == mods.end()) {
        error("/combat/module", "unknown combat module '" + definition.combat.module +
              "'; valid: " + joinStrings(mods));
    }
    {
        const auto& c = definition.combat;
        if (c.defaultAttackSpeedTicks < 1 || c.defaultAttackSpeedTicks > 1200) {
            error("/combat/defaultAttackSpeedTicks", "must be 1 to 1200 (got " + std::to_string(c.defaultAttackSpeedTicks) + ")");
        }
        if (c.defaultNpcRespawnTicks < 0 || c.defaultNpcRespawnTicks > 1'000'000) {
            error("/combat/defaultNpcRespawnTicks", "must be 0 to 1000000 (got " + std::to_string(c.defaultNpcRespawnTicks) + ")");
        }
        if (c.lootOwnerProtectionTicks < 0 || c.lootOwnerProtectionTicks > 1'000'000) {
            error("/combat/lootOwnerProtectionTicks", "must be 0 to 1000000 (got " + std::to_string(c.lootOwnerProtectionTicks) + ")");
        }
        if (c.groundItemDespawnTicks < 1 || c.groundItemDespawnTicks > 1'000'000) {
            error("/combat/groundItemDespawnTicks", "must be 1 to 1000000 (got " + std::to_string(c.groundItemDespawnTicks) + ")");
        }
        if (c.pvpDamagePercent < 1 || c.pvpDamagePercent > 1000) {
            error("/combat/pvpDamagePercent", "must be 1 to 1000 (got " + std::to_string(c.pvpDamagePercent) + ")");
        }
        if (c.partyXpBonusPercent < 0 || c.partyXpBonusPercent > 1000) {
            error("/combat/partyXpBonusPercent", "must be 0 to 1000 (got " + std::to_string(c.partyXpBonusPercent) + ")");
        }
        if (c.npcs.pathfindMaxNodes < 16 || c.npcs.pathfindMaxNodes > 4096) {
            error("/combat/npcs/pathfindMaxNodes", "must be 16 to 4096 (got " + std::to_string(c.npcs.pathfindMaxNodes) + ")");
        }
        if (c.npcs.pathfindRepathTicks < 1 || c.npcs.pathfindRepathTicks > 100) {
            error("/combat/npcs/pathfindRepathTicks", "must be 1 to 100 (got " + std::to_string(c.npcs.pathfindRepathTicks) + ")");
        }
    }

    if (definition.exploration.has_value()) {
        const int r = definition.exploration->visionRadiusTiles;
        if (r < ExplorationDefinition::kMinVisionRadius || r > ExplorationDefinition::kMaxVisionRadius) {
            error("/exploration/visionRadiusTiles", "must be " +
                  std::to_string(ExplorationDefinition::kMinVisionRadius) + " to " +
                  std::to_string(ExplorationDefinition::kMaxVisionRadius) + " (got " + std::to_string(r) + ")");
        }
    }
    if (definition.turns.has_value()) {
        const auto& t = *definition.turns;
        if (t.turnDurationTicks < 10 || t.turnDurationTicks > 72'000) {
            error("/turns/turnDurationTicks", "must be 10 to 72000 (got " + std::to_string(t.turnDurationTicks) + ")");
        }
        if (t.phases.empty() || t.phases.size() > 16) {
            error("/turns/phases", "must contain 1 to 16 phase names (got " + std::to_string(t.phases.size()) + ")");
        } else {
            std::set<std::string> uniq;
            bool bad = false;
            for (const auto& ph : t.phases) {
                if (detail::isBlank(ph) || ph.size() > 32) bad = true;
                uniq.insert(ph);
            }
            if (bad || uniq.size() != t.phases.size()) {
                error("/turns/phases", "phase names must be unique non-blank strings up to 32 characters");
            }
        }
    }
    if (definition.swarm.has_value()) {
        const auto& s = *definition.swarm;
        if (s.maxEntitiesPerMap < 1 || s.maxEntitiesPerMap > 4096) {
            error("/swarm/maxEntitiesPerMap", "must be 1 to 4096 (got " + std::to_string(s.maxEntitiesPerMap) + ")");
        }
        if (s.contactDamageCooldownTicks < 1 || s.contactDamageCooldownTicks > 200) {
            error("/swarm/contactDamageCooldownTicks", "must be 1 to 200 (got " + std::to_string(s.contactDamageCooldownTicks) + ")");
        }
        if (!std::isfinite(s.separationRadiusTiles) || s.separationRadiusTiles < 0.1f || s.separationRadiusTiles > 4.0f) {
            error("/swarm/separationRadiusTiles", "must be 0.1 to 4.0 (got " + fmtNum(s.separationRadiusTiles) + ")");
        }
        if (!std::isfinite(s.defaultSpeedTilesPerSec) || s.defaultSpeedTilesPerSec < 0.1f || s.defaultSpeedTilesPerSec > 30.0f) {
            error("/swarm/defaultSpeedTilesPerSec", "must be 0.1 to 30.0 (got " + fmtNum(s.defaultSpeedTilesPerSec) + ")");
        }
    }
    if (definition.simulation.has_value()) {
        const int hz = definition.simulation->tickRateHz;
        if (hz != 20 && hz != 30 && hz != 60) {
            error("/simulation/tickRateHz", "must be one of 20, 30, 60 (got " + std::to_string(hz) + ")");
        }
    }
    if (definition.physics.has_value()) {
        const auto& p = *definition.physics;
        auto floatRange = [&](const char* field, float v, float lo, float hi) {
            if (!std::isfinite(v) || v < lo || v > hi) {
                error(std::string("/physics/") + field, "must be " + fmtNum(lo) + " to " + fmtNum(hi) + " (got " + fmtNum(v) + ")");
            }
        };
        floatRange("gravityPxPerSec2", p.gravityPxPerSec2, 100.0f, 4000.0f);
        floatRange("maxFallSpeedPxPerSec", p.maxFallSpeedPxPerSec, 60.0f, 2400.0f);
        floatRange("jumpVelocityPxPerSec", p.jumpVelocityPxPerSec, 60.0f, 2400.0f);
        floatRange("maxRunSpeedPxPerSec", p.maxRunSpeedPxPerSec, 32.0f, 1600.0f);
        floatRange("groundAccelPxPerSec2", p.groundAccelPxPerSec2, 100.0f, 8000.0f);
        floatRange("airAccelPxPerSec2", p.airAccelPxPerSec2, 50.0f, 8000.0f);
        floatRange("groundFrictionPxPerSec2", p.groundFrictionPxPerSec2, 100.0f, 8000.0f);
        floatRange("ladderSpeedPxPerSec", p.ladderSpeedPxPerSec, 32.0f, 800.0f);
        if (p.coyoteTicks < 0 || p.coyoteTicks > 30) error("/physics/coyoteTicks", "must be 0 to 30 (got " + std::to_string(p.coyoteTicks) + ")");
        if (p.jumpBufferTicks < 0 || p.jumpBufferTicks > 30) error("/physics/jumpBufferTicks", "must be 0 to 30 (got " + std::to_string(p.jumpBufferTicks) + ")");
        if (p.maxAirJumps < 0 || p.maxAirJumps > 5) error("/physics/maxAirJumps", "must be 0 to 5 (got " + std::to_string(p.maxAirJumps) + ")");
        if (p.bouncePercent < 0 || p.bouncePercent > 100) error("/physics/bouncePercent", "must be 0 to 100 (got " + std::to_string(p.bouncePercent) + ")");
    }
    if (definition.lighting.has_value()) {
        const auto& l = *definition.lighting;
        if (!std::isfinite(l.shadowSoftness) || l.shadowSoftness < 0.0f || l.shadowSoftness > 1.0f) {
            error("/lighting/shadowSoftness", "must be 0.0 to 1.0 (got " + fmtNum(l.shadowSoftness) + ")");
        }
        if (!std::isfinite(l.bloomIntensity) || l.bloomIntensity < 0.0f || l.bloomIntensity > 1.0f) {
            error("/lighting/bloomIntensity", "must be 0.0 to 1.0 (got " + fmtNum(l.bloomIntensity) + ")");
        }
    }
    if (definition.capabilities.has_value()) {
        const auto& allCaps = validScriptCapabilitiesSorted();
        for (const auto& cap : *definition.capabilities) {
            if (std::find(allCaps.begin(), allCaps.end(), cap) == allCaps.end()) {
                error("/capabilities", "unknown script capability '" + cap +
                      "'; valid capabilities are: " + joinStrings(allCaps));
            }
        }
    }

    detail::checkSystemSections(definition, error);
    detail::checkContentSections(definition, error);
    if (definition.tileArtSize < kTileArtMin || definition.tileArtSize > kTileArtMax) {
        error("/tileArtSize", "must be between " + std::to_string(kTileArtMin) +
              " and " + std::to_string(kTileArtMax) + " pixels (got " + std::to_string(definition.tileArtSize) + ")");
    }

    checkAttributes(definition, error);
    checkVitals(definition, error);
    const int maxLevel = checkProgression(definition, error);
    checkFormulas(definition, maxLevel, error);
    detail::checkTrailingRules(definition, error);
    return issues;
}

} // namespace morgana::domain::game
