#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/item/PaperdollComposition.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::game {

enum class SpriteAnchor {
    BOTTOM_CENTER,
};

inline constexpr int kDefaultTileArtSize = 32;
inline constexpr int kTileArtMin = 8;
inline constexpr int kTileArtMax = 128;

struct SpriteProfile {
    static constexpr int kClassicCellSize = 32;
    static constexpr int kClassicWalkFrames = 3;
    static constexpr int kDirections = 4;
    static constexpr int kDirections8 = 8;
    static constexpr int kMinCell = 8;
    static constexpr int kMaxCell = 256;
    static constexpr int kMaxFramesPerState = 16;
    static constexpr int kMaxSheetEdge = 4096;
    static constexpr float kMinScale = 0.25f;
    static constexpr float kMaxScale = 8.0f;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.SpriteProfile"; }

    int cellWidth = kClassicCellSize;
    int cellHeight = kClassicCellSize;
    std::map<SpriteState, int> stateFrames = defaultStateFrames();
    SpriteAnchor anchor = SpriteAnchor::BOTTOM_CENTER;
    bool paperdollingV2 = false;
    std::map<int, float> scales;
    std::map<int, int> uiHeights;
    std::set<int> bakedGear;
    int directions = kDirections;

    bool hasBakedGear(int spriteId) const noexcept { return bakedGear.contains(spriteId); }
    float scaleOf(int spriteId) const noexcept;
    float uiHeightOf(int spriteId) const noexcept;
    int totalFrames() const noexcept;
    int sheetWidth() const noexcept { return cellWidth * totalFrames(); }
    int sheetHeight() const noexcept { return cellHeight * directions; }
    int rowFor(spatial::Direction direction) const noexcept;
    // Returns inclusive [start, endInclusive] range matching Kotlin IntRange.
    std::pair<int, int> columnRange(SpriteState state) const noexcept;

    static std::map<SpriteState, int> defaultStateFrames();
    static SpriteProfile classic();
    static SpriteProfile modernTall();

    bool operator==(const SpriteProfile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("cellWidth", &SpriteProfile::cellWidth),
            schema::field("cellHeight", &SpriteProfile::cellHeight),
            schema::field("stateFrames", &SpriteProfile::stateFrames),
            schema::field("anchor", &SpriteProfile::anchor),
            schema::field("paperdollingV2", &SpriteProfile::paperdollingV2),
            schema::field("scales", &SpriteProfile::scales),
            schema::field("uiHeights", &SpriteProfile::uiHeights),
            schema::field("bakedGear", &SpriteProfile::bakedGear),
            schema::field("directions", &SpriteProfile::directions)
        );
    }
};

struct LightingProfile {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.LightingProfile"; }

    bool dynamicShadows = false;
    float shadowSoftness = 0.35f;
    float bloomIntensity = 0.0f;
    bool waterReflections = false;
    bool gpuPreferred = false;

    bool operator==(const LightingProfile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("dynamicShadows", &LightingProfile::dynamicShadows),
            schema::field("shadowSoftness", &LightingProfile::shadowSoftness),
            schema::field("bloomIntensity", &LightingProfile::bloomIntensity),
            schema::field("waterReflections", &LightingProfile::waterReflections),
            schema::field("gpuPreferred", &LightingProfile::gpuPreferred)
        );
    }
};

struct AppearanceColorOption {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.AppearanceColorOption"; }

    std::string id;
    std::string name;
    std::string hex;

    bool operator==(const AppearanceColorOption&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &AppearanceColorOption::id),
            schema::field("name", &AppearanceColorOption::name),
            schema::field("hex", &AppearanceColorOption::hex)
        );
    }
};

struct AppearanceLayerOption {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.AppearanceLayerOption"; }

    std::string id;
    std::string name;
    int spriteId = 0;

    bool operator==(const AppearanceLayerOption&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &AppearanceLayerOption::id),
            schema::field("name", &AppearanceLayerOption::name),
            schema::field("spriteId", &AppearanceLayerOption::spriteId)
        );
    }
};

struct CharacterAppearanceChoice {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CharacterAppearanceChoice"; }

    std::string skinColorId;
    std::string hairStyleId;
    std::string hairColorId;
    std::string shirtStyleId;
    std::string shirtColorId;
    std::string pantsStyleId;
    std::string pantsColorId;
    std::string eyeColorId;

    bool operator==(const CharacterAppearanceChoice&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("skinColorId", &CharacterAppearanceChoice::skinColorId),
            schema::field("hairStyleId", &CharacterAppearanceChoice::hairStyleId),
            schema::field("hairColorId", &CharacterAppearanceChoice::hairColorId),
            schema::field("shirtStyleId", &CharacterAppearanceChoice::shirtStyleId),
            schema::field("shirtColorId", &CharacterAppearanceChoice::shirtColorId),
            schema::field("pantsStyleId", &CharacterAppearanceChoice::pantsStyleId),
            schema::field("pantsColorId", &CharacterAppearanceChoice::pantsColorId),
            schema::field("eyeColorId", &CharacterAppearanceChoice::eyeColorId)
        );
    }
};

struct CharacterAppearanceCatalog {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CharacterAppearanceCatalog"; }

    int bodySpriteId = 0;
    std::vector<AppearanceColorOption> skinTones;
    int eyeSpriteId = 0;
    std::vector<AppearanceColorOption> eyeColors;
    std::vector<AppearanceLayerOption> hairStyles;
    std::vector<AppearanceColorOption> hairColors;
    std::vector<AppearanceLayerOption> shirtStyles;
    std::vector<AppearanceColorOption> shirtColors;
    std::vector<AppearanceLayerOption> pantsStyles;
    std::vector<AppearanceColorOption> pantsColors;

    CharacterAppearanceChoice defaultChoice() const;
    CharacterAppearanceChoice normalize(const std::optional<CharacterAppearanceChoice>& choice) const;
    std::vector<item::PaperdollLayer> resolveBaseLayers(const std::optional<CharacterAppearanceChoice>& choice) const;
    CharacterAppearanceChoice choiceFromLayers(const std::vector<item::PaperdollLayer>& layers) const;

    bool operator==(const CharacterAppearanceCatalog&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("bodySpriteId", &CharacterAppearanceCatalog::bodySpriteId),
            schema::field("skinTones", &CharacterAppearanceCatalog::skinTones),
            schema::field("eyeSpriteId", &CharacterAppearanceCatalog::eyeSpriteId),
            schema::field("eyeColors", &CharacterAppearanceCatalog::eyeColors),
            schema::field("hairStyles", &CharacterAppearanceCatalog::hairStyles),
            schema::field("hairColors", &CharacterAppearanceCatalog::hairColors),
            schema::field("shirtStyles", &CharacterAppearanceCatalog::shirtStyles),
            schema::field("shirtColors", &CharacterAppearanceCatalog::shirtColors),
            schema::field("pantsStyles", &CharacterAppearanceCatalog::pantsStyles),
            schema::field("pantsColors", &CharacterAppearanceCatalog::pantsColors)
        );
    }
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::SpriteAnchor> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.SpriteAnchor"; }
    struct Entry {
        const char* name;
        morgana::domain::game::SpriteAnchor value;
    };
    static constexpr std::array<Entry, 1> entries() noexcept {
        return {{{"bottom_center", morgana::domain::game::SpriteAnchor::BOTTOM_CENTER}}};
    }
};

} // namespace morgana::domain::schema
