#include "morgana/domain/game/GamePresentation.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace morgana::domain::game {

namespace {

constexpr std::array<SpriteState, 9> kSpriteStateOrder = {
    SpriteState::IDLE,
    SpriteState::WALK,
    SpriteState::ATTACK,
    SpriteState::CAST,
    SpriteState::HARVEST,
    SpriteState::JUMP,
    SpriteState::HURT,
    SpriteState::PICKUP,
    SpriteState::RIDE,
};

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

bool isBlank(std::string_view sv) noexcept {
    for (char c : sv) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string pickColorId(const std::vector<AppearanceColorOption>& list, const std::string& id) {
    for (const auto& opt : list) {
        if (opt.id == id) return opt.id;
    }
    return list.empty() ? std::string{} : list.front().id;
}

std::string pickLayerId(const std::vector<AppearanceLayerOption>& list, const std::string& id) {
    for (const auto& opt : list) {
        if (opt.id == id) return opt.id;
    }
    return list.empty() ? std::string{} : list.front().id;
}

const AppearanceColorOption* findColor(const std::vector<AppearanceColorOption>& list, const std::string& id) {
    for (const auto& opt : list) {
        if (opt.id == id) return &opt;
    }
    return nullptr;
}

const AppearanceLayerOption* findLayer(const std::vector<AppearanceLayerOption>& list, const std::string& id) {
    for (const auto& opt : list) {
        if (opt.id == id) return &opt;
    }
    return nullptr;
}

std::string matchColorByHex(const std::vector<AppearanceColorOption>& list,
                            const std::optional<std::string>& hex,
                            const std::string& fallback) {
    if (!hex.has_value() || isBlank(*hex)) return fallback;
    for (const auto& opt : list) {
        if (equalsIgnoreCase(opt.hex, *hex)) return opt.id;
    }
    return fallback;
}

std::string matchLayerBySprite(const std::vector<AppearanceLayerOption>& list,
                               int spriteId,
                               const std::string& fallback) {
    if (spriteId <= 0) return fallback;
    for (const auto& opt : list) {
        if (opt.spriteId == spriteId) return opt.id;
    }
    return fallback;
}

} // namespace

float SpriteProfile::scaleOf(int spriteId) const noexcept {
    auto it = scales.find(spriteId);
    return it == scales.end() ? 1.0f : it->second;
}

float SpriteProfile::uiHeightOf(int spriteId) const noexcept {
    auto it = uiHeights.find(spriteId);
    const int h = it == uiHeights.end() ? cellHeight : it->second;
    return static_cast<float>(h) * scaleOf(spriteId);
}

int SpriteProfile::totalFrames() const noexcept {
    int sum = 0;
    for (SpriteState st : kSpriteStateOrder) {
        auto it = stateFrames.find(st);
        if (it != stateFrames.end() && it->second > 0) sum += it->second;
    }
    return std::max(1, sum);
}

int SpriteProfile::rowFor(spatial::Direction direction) const noexcept {
    if (directions == kDirections8) return static_cast<int>(direction);
    return static_cast<int>(spatial::directionPrimaryCardinal(direction));
}

std::pair<int, int> SpriteProfile::columnRange(SpriteState state) const noexcept {
    int cursor = 0;
    std::optional<std::pair<int, int>> walkRange;
    for (SpriteState entry : kSpriteStateOrder) {
        auto it = stateFrames.find(entry);
        const int count = (it != stateFrames.end() && it->second > 0) ? it->second : 0;
        const std::optional<std::pair<int, int>> range =
            count > 0 ? std::make_optional(std::make_pair(cursor, cursor + count - 1)) : std::nullopt;
        if (entry == SpriteState::WALK) walkRange = range;
        if (entry == state && range.has_value()) return *range;
        cursor += count;
    }
    const std::pair<int, int> fallbackWalk = walkRange.value_or(std::make_pair(0, 0));
    if (state == SpriteState::HURT) {
        auto it = stateFrames.find(SpriteState::IDLE);
        const int idleCount = (it != stateFrames.end() && it->second > 0) ? it->second : 0;
        if (idleCount > 0) return {0, idleCount - 1};
    }
    if (state == SpriteState::IDLE || state == SpriteState::HURT) {
        return {fallbackWalk.first, fallbackWalk.first};
    }
    return fallbackWalk;
}

std::map<SpriteState, int> SpriteProfile::defaultStateFrames() {
    return {{SpriteState::WALK, kClassicWalkFrames}};
}

SpriteProfile SpriteProfile::classic() {
    return SpriteProfile{};
}

SpriteProfile SpriteProfile::modernTall() {
    SpriteProfile p;
    p.cellWidth = 32;
    p.cellHeight = 64;
    p.stateFrames = {
        {SpriteState::IDLE, 1},
        {SpriteState::WALK, 3},
        {SpriteState::ATTACK, 3},
        {SpriteState::CAST, 3},
        {SpriteState::HARVEST, 3},
    };
    p.anchor = SpriteAnchor::BOTTOM_CENTER;
    return p;
}

CharacterAppearanceChoice CharacterAppearanceCatalog::defaultChoice() const {
    return CharacterAppearanceChoice{
        skinTones.empty() ? std::string{} : skinTones.front().id,
        hairStyles.empty() ? std::string{} : hairStyles.front().id,
        hairColors.empty() ? std::string{} : hairColors.front().id,
        shirtStyles.empty() ? std::string{} : shirtStyles.front().id,
        shirtColors.empty() ? std::string{} : shirtColors.front().id,
        pantsStyles.empty() ? std::string{} : pantsStyles.front().id,
        pantsColors.empty() ? std::string{} : pantsColors.front().id,
        eyeColors.empty() ? std::string{} : eyeColors.front().id,
    };
}

CharacterAppearanceChoice CharacterAppearanceCatalog::normalize(
    const std::optional<CharacterAppearanceChoice>& choice) const {
    if (!choice.has_value()) return defaultChoice();
    return CharacterAppearanceChoice{
        pickColorId(skinTones, choice->skinColorId),
        pickLayerId(hairStyles, choice->hairStyleId),
        pickColorId(hairColors, choice->hairColorId),
        pickLayerId(shirtStyles, choice->shirtStyleId),
        pickColorId(shirtColors, choice->shirtColorId),
        pickLayerId(pantsStyles, choice->pantsStyleId),
        pickColorId(pantsColors, choice->pantsColorId),
        pickColorId(eyeColors, choice->eyeColorId),
    };
}

std::vector<item::PaperdollLayer> CharacterAppearanceCatalog::resolveBaseLayers(
    const std::optional<CharacterAppearanceChoice>& choice) const {
    const auto norm = normalize(choice);
    std::vector<item::PaperdollLayer> out;
    if (bodySpriteId > 0) {
        const auto* c = findColor(skinTones, norm.skinColorId);
        out.push_back(item::PaperdollLayer{
            item::PaperdollSlot::BODY, bodySpriteId,
            c ? std::make_optional(c->hex) : std::nullopt, {}, false
        });
    }
    if (eyeSpriteId > 0) {
        const auto* c = findColor(eyeColors, norm.eyeColorId);
        out.push_back(item::PaperdollLayer{
            item::PaperdollSlot::EYES, eyeSpriteId,
            c ? std::make_optional(c->hex) : std::nullopt, {}, false
        });
    }
    if (const auto* pants = findLayer(pantsStyles, norm.pantsStyleId); pants && pants->spriteId > 0) {
        const auto* c = findColor(pantsColors, norm.pantsColorId);
        out.push_back(item::PaperdollLayer{
            item::PaperdollSlot::LEGS, pants->spriteId,
            c ? std::make_optional(c->hex) : std::nullopt, {}, false
        });
    }
    if (const auto* shirt = findLayer(shirtStyles, norm.shirtStyleId); shirt && shirt->spriteId > 0) {
        const auto* c = findColor(shirtColors, norm.shirtColorId);
        out.push_back(item::PaperdollLayer{
            item::PaperdollSlot::TORSO, shirt->spriteId,
            c ? std::make_optional(c->hex) : std::nullopt, {}, false
        });
    }
    if (const auto* hair = findLayer(hairStyles, norm.hairStyleId); hair && hair->spriteId > 0) {
        const auto* c = findColor(hairColors, norm.hairColorId);
        out.push_back(item::PaperdollLayer{
            item::PaperdollSlot::HAIR, hair->spriteId,
            c ? std::make_optional(c->hex) : std::nullopt, {}, false
        });
    }
    return out;
}

CharacterAppearanceChoice CharacterAppearanceCatalog::choiceFromLayers(
    const std::vector<item::PaperdollLayer>& layers) const {
    const auto def = defaultChoice();
    if (layers.empty()) return def;

    const item::PaperdollLayer* body = nullptr;
    const item::PaperdollLayer* eyes = nullptr;
    const item::PaperdollLayer* hair = nullptr;
    const item::PaperdollLayer* shirt = nullptr;
    const item::PaperdollLayer* pants = nullptr;
    for (const auto& l : layers) {
        if (!body && l.slot == item::PaperdollSlot::BODY) body = &l;
        if (!eyes && l.slot == item::PaperdollSlot::EYES) eyes = &l;
        if (!hair && l.slot == item::PaperdollSlot::HAIR) hair = &l;
        if (!shirt && l.slot == item::PaperdollSlot::TORSO) shirt = &l;
        if (!pants && l.slot == item::PaperdollSlot::LEGS) pants = &l;
    }

    return normalize(CharacterAppearanceChoice{
        matchColorByHex(skinTones, body ? body->tintHex : std::nullopt, def.skinColorId),
        matchLayerBySprite(hairStyles, hair ? hair->spriteId : 0, def.hairStyleId),
        matchColorByHex(hairColors, hair ? hair->tintHex : std::nullopt, def.hairColorId),
        matchLayerBySprite(shirtStyles, shirt ? shirt->spriteId : 0, def.shirtStyleId),
        matchColorByHex(shirtColors, shirt ? shirt->tintHex : std::nullopt, def.shirtColorId),
        matchLayerBySprite(pantsStyles, pants ? pants->spriteId : 0, def.pantsStyleId),
        matchColorByHex(pantsColors, pants ? pants->tintHex : std::nullopt, def.pantsColorId),
        matchColorByHex(eyeColors, eyes ? eyes->tintHex : std::nullopt, def.eyeColorId),
    });
}

} // namespace morgana::domain::game
