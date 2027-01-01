#include "morgana/domain/combat/ActionCombatRules.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>

namespace morgana::domain::combat {

namespace {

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

std::string trimAscii(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
    return std::string(sv.substr(start, end - start));
}

const content::ComboEdge* findEdgeExact(const content::WeaponSetDefinition& set,
                                        int fromSkillId,
                                        std::string_view token,
                                        std::optional<bool> hit) {
    const content::ComboEdge* plain = nullptr;
    for (const auto& e : set.edges) {
        if (e.fromSkillId == fromSkillId && e.input == token) {
            if (e.requiresHit) {
                if (!hit.has_value() || *hit) return &e;
            } else {
                plain = &e;
            }
        }
    }
    return plain;
}

bool isDirectionToken(std::string_view part) noexcept {
    for (const char* d : content::InputTokens::kDirections) {
        if (part == d) return true;
    }
    return false;
}

} // namespace

const content::WeaponSetDefinition* ActionCombatRules::chooseSet(
    const std::map<int, content::WeaponSetDefinition>& sets,
    int classId,
    int level,
    std::string_view equippedWeaponType) {
    std::vector<const content::WeaponSetDefinition*> eligible;
    for (const auto& [id, s] : sets) {
        (void)id;
        if (s.slot == content::WeaponSetSlot::MAIN && s.levelReq <= level &&
            (s.classIds.empty() || s.classIds.contains(classId))) {
            eligible.push_back(&s);
        }
    }
    if (eligible.empty()) return nullptr;
    const std::string wt = trimAscii(equippedWeaponType);
    if (!wt.empty()) {
        for (const auto* s : eligible) {
            for (const auto& w : s->weaponTypes) {
                if (equalsIgnoreCase(w, wt)) return s;
            }
        }
    }
    for (const auto* s : eligible) {
        if (s->weaponTypes.empty()) return s;
    }
    return eligible.front();
}

std::vector<std::string> ActionCombatRules::tokenFallbacks(std::string_view token) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
        const size_t plus = token.find('+', start);
        if (plus == std::string_view::npos) {
            parts.emplace_back(token.substr(start));
            break;
        }
        parts.emplace_back(token.substr(start, plus - start));
        start = plus + 1;
    }
    const std::string key = parts.back();
    std::string noDir;
    for (const auto& p : parts) {
        if (isDirectionToken(p)) continue;
        if (!noDir.empty()) noDir += '+';
        noDir += p;
    }
    std::vector<std::string> out;
    auto pushUnique = [&](std::string s) {
        if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(std::move(s));
    };
    pushUnique(std::string(token));
    pushUnique(std::move(noDir));
    pushUnique(key);
    return out;
}

const content::ComboEdge* ActionCombatRules::findEdge(const content::WeaponSetDefinition& set,
                                                      int fromSkillId,
                                                      std::string_view token,
                                                      std::optional<bool> hit) {
    for (const auto& cand : tokenFallbacks(token)) {
        if (const auto* e = findEdgeExact(set, fromSkillId, cand, hit)) return e;
    }
    return nullptr;
}

const content::ComboEntry* ActionCombatRules::findEntry(const content::WeaponSetDefinition& set,
                                                        std::string_view token) {
    for (const auto& cand : tokenFallbacks(token)) {
        for (const auto& e : set.entries) {
            if (e.input == cand) return &e;
        }
    }
    return nullptr;
}

std::vector<item::ItemDefinition> ActionCombatRules::itemsGrantingSkill(
    const std::map<int, item::ItemDefinition>& items,
    const entity::CharacterState& player,
    int skillId) {
    if (skillId <= 0) return {};
    std::vector<item::ItemDefinition> out;
    std::set<int> seenIds;
    // player.equipment.equipped is std::map<EquipmentSlot, ItemStack>, already sorted by slot id.
    for (const auto& [slot, stack] : player.equipment.equipped) {
        (void)slot;
        if (stack.durability <= 0) continue;
        auto it = items.find(stack.itemId);
        if (it == items.end()) continue;
        const auto& def = it->second;
        if (std::find(def.grantedActionSkillIds.begin(), def.grantedActionSkillIds.end(), skillId) ==
            def.grantedActionSkillIds.end()) {
            continue;
        }
        if (seenIds.insert(def.id).second) out.push_back(def);
    }
    return out;
}

std::pair<double, double> ActionCombatRules::facingVector(spatial::Direction direction) noexcept {
    const double dx = static_cast<double>(spatial::directionDx(direction));
    const double dy = static_cast<double>(spatial::directionDy(direction));
    const double len = std::sqrt(dx * dx + dy * dy);
    return {dx / len, dy / len};
}

std::optional<std::pair<double, double>> ActionCombatRules::aimVector(
    double fromX, double fromY, double toX, double toY) noexcept {
    const double dx = toX - fromX;
    const double dy = toY - fromY;
    const double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6) return std::nullopt;
    return std::make_pair(dx / len, dy / len);
}

spatial::Direction ActionCombatRules::nearestDirection(double fx, double fy) noexcept {
    spatial::Direction best = spatial::Direction::DOWN;
    double bestScore = -1e300;
    bool first = true;
    for (const auto d : spatial::kAllDirections) {
        const double dx = static_cast<double>(spatial::directionDx(d));
        const double dy = static_cast<double>(spatial::directionDy(d));
        const double len = std::sqrt(dx * dx + dy * dy);
        const double score = (dx * fx + dy * fy) / len;
        if (first || score > bestScore) {
            best = d;
            bestScore = score;
            first = false;
        }
    }
    return best;
}

bool ActionCombatRules::inShape(const content::SkillHitbox& hb,
                                double cx, double cy,
                                double fx, double fy,
                                double tx, double ty,
                                int targetRadius) noexcept {
    const double rx = -fy;
    const double ry = fx;
    const double ox = cx + fx * hb.forwardPixels + rx * hb.sidePixels;
    const double oy = cy + fy * hb.forwardPixels + ry * hb.sidePixels;
    const double dx = tx - ox;
    const double dy = ty - oy;
    if (hb.shape == content::HitboxShape::RECT) {
        const double l = dx * fx + dy * fy;
        const double s = dx * rx + dy * ry;
        return l >= -targetRadius && l <= hb.lengthPixels + targetRadius &&
               std::abs(s) <= hb.widthPixels / 2.0 + targetRadius;
    }
    const double reach = static_cast<double>(hb.radiusPixels + targetRadius);
    const double d2 = dx * dx + dy * dy;
    if (d2 > reach * reach) return false;
    if (hb.shape == content::HitboxShape::CIRCLE || hb.arcDegrees >= 360 || d2 == 0.0) return true;
    const double dist = std::sqrt(d2);
    const double half = (hb.arcDegrees / 2.0) * (std::numbers::pi / 180.0) +
                        std::atan2(static_cast<double>(targetRadius), dist);
    if (half >= std::numbers::pi) return true;
    return dx * fx + dy * fy >= dist * std::cos(half);
}

int ActionCombatRules::reachTiles(const content::SkillHitbox& hb,
                                  int tileSize,
                                  int targetRadius) noexcept {
    const int base = std::max({hb.radiusPixels, hb.lengthPixels, hb.widthPixels});
    const int reach = base + std::abs(hb.forwardPixels) + std::abs(hb.sidePixels) + targetRadius;
    return reach / tileSize + 1;
}

bool ActionCombatRules::hasArmor(const content::ActionSkillDefinition& skill,
                                 int tick,
                                 content::SkillArmorType type) noexcept {
    for (const auto& a : skill.armor) {
        if (a.type == type && tick >= a.fromTick && tick <= a.toTick) return true;
    }
    return false;
}

bool ActionCombatRules::inGuardArc(int arcDegrees,
                                   double cx, double cy,
                                   double fx, double fy,
                                   double sx, double sy) noexcept {
    const double dx = sx - cx;
    const double dy = sy - cy;
    const double dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 1e-6 || arcDegrees >= 360) return true;
    return dx * fx + dy * fy >= dist * std::cos((arcDegrees / 2.0) * (std::numbers::pi / 180.0));
}

} // namespace morgana::domain::combat
