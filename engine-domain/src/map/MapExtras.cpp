#include "morgana/domain/map/MapExtras.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

namespace morgana::domain::map {

namespace {

bool isHexColor6(std::string_view s) noexcept {
    if (s.size() != 7 || s[0] != '#') return false;
    for (size_t i = 1; i < 7; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

template <size_t N>
bool containsStr(const std::array<const char*, N>& arr, std::string_view s) noexcept {
    for (const char* item : arr) {
        if (s == item) return true;
    }
    return false;
}

std::string trimCopy(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
    return std::string(sv.substr(start, end - start));
}

} // namespace

std::vector<std::pair<std::string, std::string>> MapIsland::problems(const MapIsland& i) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!isHexColor6(i.soilHex)) out.emplace_back("soilHex", "Expected #RRGGBB, got '" + i.soilHex + "'");
    if (!isHexColor6(i.rockHex)) out.emplace_back("rockHex", "Expected #RRGGBB, got '" + i.rockHex + "'");
    if (i.depthTiles < kMinDepthTiles || i.depthTiles > kMaxDepthTiles) {
        out.emplace_back("depthTiles", "depthTiles must be 1 to 12");
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> MapGrade::problems(const MapGrade& g) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!isHexColor6(g.keyHex)) out.emplace_back("keyHex", "Expected #RRGGBB, got '" + g.keyHex + "'");
    if (!isHexColor6(g.shadowHex)) out.emplace_back("shadowHex", "Expected #RRGGBB, got '" + g.shadowHex + "'");
    if (!(g.strength >= 0.0f && g.strength <= 1.0f)) out.emplace_back("strength", "strength must be 0 to 1");
    if (!containsStr(kSides, g.lightFrom)) out.emplace_back("lightFrom", "invalid lightFrom side: " + g.lightFrom);
    if (!(g.vignette >= 0.0f && g.vignette <= 1.0f)) out.emplace_back("vignette", "vignette must be 0 to 1");
    if (!(g.shadows >= 0.0f && g.shadows <= 1.0f)) out.emplace_back("shadows", "shadows must be 0 to 1");
    if (!(g.shadowLength >= kMinShadowLength && g.shadowLength <= kMaxShadowLength)) {
        out.emplace_back("shadowLength", "shadowLength must be 0.1 to 3");
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> MapMotes::problems(const MapMotes& m) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!containsStr(kStyles, m.style)) out.emplace_back("style", "invalid motes style: " + m.style);
    if (!isHexColor6(m.colorHex)) out.emplace_back("colorHex", "Expected #RRGGBB, got '" + m.colorHex + "'");
    if (!(m.density >= 0.0f && m.density <= 1.0f)) out.emplace_back("density", "density must be 0 to 1");
    return out;
}

std::vector<std::pair<std::string, std::string>> MapParallaxLayer::problems(const MapParallaxLayer& layer) {
    std::vector<std::pair<std::string, std::string>> out;
    const std::string a = trimCopy(layer.asset);
    if (a.empty()) {
        out.emplace_back("asset", "asset must not be blank");
    } else if (a[0] == '/' || a[0] == '\\' || a.find(':') != std::string::npos || a.find("..") != std::string::npos) {
        out.emplace_back("asset", "asset must be a safe relative path under pictures/ (got '" + layer.asset + "')");
    }
    if (!std::isfinite(layer.scrollX) || layer.scrollX < -4.0f || layer.scrollX > 4.0f) {
        out.emplace_back("scrollX", "scrollX must be between -4 and 4");
    }
    if (!std::isfinite(layer.scrollY) || layer.scrollY < -4.0f || layer.scrollY > 4.0f) {
        out.emplace_back("scrollY", "scrollY must be between -4 and 4");
    }
    if (!std::isfinite(layer.driftX) || layer.driftX < -512.0f || layer.driftX > 512.0f) {
        out.emplace_back("driftX", "driftX must be between -512 and 512");
    }
    if (!std::isfinite(layer.driftY) || layer.driftY < -512.0f || layer.driftY > 512.0f) {
        out.emplace_back("driftY", "driftY must be between -512 and 512");
    }
    if (!std::isfinite(layer.alpha) || layer.alpha < 0.0f || layer.alpha > 1.0f) {
        out.emplace_back("alpha", "alpha must be between 0 and 1");
    }
    return out;
}

int InstanceScaling::tierFor(int requested, int averageLevel) const noexcept {
    if (tiers.empty()) return 0;
    int pick = std::clamp(requested, 0, static_cast<int>(tiers.size()) - 1);
    while (pick > 0 && tiers[static_cast<size_t>(pick)].minLevel > averageLevel) {
        --pick;
    }
    return pick;
}

entity::NpcScale InstanceScaling::scaleFor(int members, int averageLevel, int npcLevel, int tier, int depth) const noexcept {
    const DifficultyTier* t = (tier >= 0 && static_cast<size_t>(tier) < tiers.size())
        ? &tiers[static_cast<size_t>(tier)]
        : nullptr;
    const int extra = std::clamp(members, 1, std::max(1, maxMembers)) - 1;
    const int shift = levelFollowsMembers ? std::clamp(averageLevel - npcLevel, -maxLevelShift, maxLevelShift) : 0;
    const int levelPercent = shift * percentPerLevel + (std::clamp(depth, 1, kMaxDepth) - 1) * percentPerDepth;
    auto tiered = [](int percent, int tierPercent) noexcept -> int {
        const int64_t val = static_cast<int64_t>(percent) * static_cast<int64_t>(tierPercent) / 100LL;
        return std::max(kMinPercent, static_cast<int>(val));
    };
    return entity::NpcScale{
        tiered(std::max(kMinPercent, 100 + extra * hpPercentPerMember + levelPercent), t ? t->hpPercent : 100),
        tiered(std::max(kMinPercent, 100 + extra * attackPercentPerMember + levelPercent), t ? t->attackPercent : 100),
        tiered(std::max(kMinPercent, 100 + extra * xpPercentPerMember), t ? t->xpPercent : 100),
        shift,
        t ? t->dropRatePercent : 100
    };
}

std::vector<std::pair<std::string, std::string>> FloorShrine::problems(const FloorShrine& s) {
    std::vector<std::pair<std::string, std::string>> out;
    if (s.featureNpcId <= 0) {
        out.emplace_back("featureNpcId", "featureNpcId must be the NPC id of one of the floor's features");
    }
    if (!isHexColor6(s.lightHex)) out.emplace_back("lightHex", "Expected #RRGGBB, got '" + s.lightHex + "'");
    if (!(s.lightRadiusPixels >= kMinLightRadius && s.lightRadiusPixels <= kMaxLightRadius)) {
        out.emplace_back("lightRadiusPixels", "lightRadiusPixels must be 16 to 512");
    }
    if (!(s.lightIntensity >= kMinLightIntensity && s.lightIntensity <= kMaxLightIntensity)) {
        out.emplace_back("lightIntensity", "lightIntensity must be 0 to 1.5");
    }
    if (static_cast<int>(s.above.size()) > kMaxAbove) {
        out.emplace_back("above", "at most 3 tiles above the base");
    }
    return out;
}

FloorGenerator FloorGenerator::withTheme(const FloorTheme& theme) const {
    FloorGenerator out = *this;
    if (theme.floorTile) out.floorTile = *theme.floorTile;
    if (theme.wallTile) out.wallTile = *theme.wallTile;
    if (theme.wallFaceTile) out.wallFaceTile = *theme.wallFaceTile;
    if (theme.wallSet) out.wallSet = *theme.wallSet;
    if (theme.floorVariants) out.floorVariants = *theme.floorVariants;
    if (theme.stairsTile) out.stairsTile = *theme.stairsTile;
    if (theme.decorations) out.decorations = *theme.decorations;
    if (theme.decorationChanceBp) out.decorationChanceBp = *theme.decorationChanceBp;
    if (theme.monsters) out.monsters = *theme.monsters;
    if (theme.features) out.features = *theme.features;
    if (theme.shrine) out.shrine = *theme.shrine;
    if (theme.loot) out.loot = *theme.loot;
    if (theme.bossNpcId) out.bossNpcId = *theme.bossNpcId;
    return out;
}

const FloorTheme* FloorGenerator::themeFor(int value) const noexcept {
    if (value < 1 || static_cast<size_t>(value - 1) >= themes.size()) return nullptr;
    return &themes[static_cast<size_t>(value - 1)];
}

} // namespace morgana::domain::map
