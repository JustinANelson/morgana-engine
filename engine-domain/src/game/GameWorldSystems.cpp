#include "morgana/domain/game/GameWorldSystems.hpp"

#include <algorithm>

namespace morgana::domain::game {

const HousingTierDefinition* HousingDefinition::tier(int level) const noexcept {
    for (const auto& t : tiers) {
        if (t.tier == level) return &t;
    }
    return nullptr;
}

ClaimLevel ClaimKindDefinition::level(int lv) const noexcept {
    if (levels.empty()) return ClaimLevel{};
    const int idx = std::clamp(lv - 1, 0, static_cast<int>(levels.size()) - 1);
    return levels[static_cast<size_t>(idx)];
}

const ClaimKindDefinition* TerritoryDefinition::claimKind(std::string_view id) const noexcept {
    for (const auto& c : claimKinds) {
        if (c.kind == id) return &c;
    }
    return nullptr;
}

std::set<std::string> WorldFlagsDefinition::flagIds() const {
    std::set<std::string> out;
    for (const auto& f : flags) out.insert(f.id);
    return out;
}

const WorldFlagDefinition* WorldFlagsDefinition::flag(std::string_view id) const noexcept {
    for (const auto& f : flags) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

bool WorldFlagsDefinition::isValidFlagId(std::string_view id) noexcept {
    if (id.empty() || id.size() > 64) return false;
    for (char ch : id) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                        ch == '_' || ch == '.' || ch == ':' || ch == '-';
        if (!ok) return false;
    }
    return true;
}

} // namespace morgana::domain::game
