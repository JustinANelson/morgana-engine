#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <array>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

enum class SpriteState {
    IDLE,
    WALK,
    ATTACK,
    CAST,
    HARVEST,
    JUMP,
    HURT,
    PICKUP,
    RIDE,
};

} // namespace morgana::domain::game

namespace morgana::domain::item {

enum class PaperdollSlot {
    BODY,
    EYES,
    HAIR,
    FEET,
    LEGS,
    TORSO,
    BACK,
    HEAD,
    MAIN_HAND,
    OFF_HAND,
    ACCESSORY,
    HANDS,
    TOOL,
    MOUNT,
};

struct PaperdollLayer {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.PaperdollLayer"; }

    PaperdollSlot slot = PaperdollSlot::BODY;
    int spriteId = 0;
    std::optional<std::string> tintHex = std::nullopt;
    std::set<PaperdollSlot> hidesSlots;
    bool glow = false;

    bool operator==(const PaperdollLayer&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("slot", &PaperdollLayer::slot),
            schema::field("spriteId", &PaperdollLayer::spriteId),
            schema::field("tintHex", &PaperdollLayer::tintHex),
            schema::field("hidesSlots", &PaperdollLayer::hidesSlots),
            schema::field("glow", &PaperdollLayer::glow)
        );
    }
};

struct PaperdollComposer {
    static int drawOrderRank(PaperdollSlot slot, spatial::Direction direction) noexcept;
    static std::vector<PaperdollLayer> composeLayers(const std::vector<PaperdollLayer>& rawLayers,
                                                     spatial::Direction direction);
    static std::vector<PaperdollLayer> layersForState(const std::vector<PaperdollLayer>& layers,
                                                      std::optional<game::SpriteState> state);
};

} // namespace morgana::domain::item

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::SpriteState> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.SpriteState"; }
    struct Entry {
        const char* name;
        morgana::domain::game::SpriteState value;
    };
    static constexpr std::array<Entry, 9> entries() noexcept {
        using S = morgana::domain::game::SpriteState;
        return {{
            {"idle", S::IDLE}, {"walk", S::WALK}, {"attack", S::ATTACK}, {"cast", S::CAST},
            {"harvest", S::HARVEST}, {"jump", S::JUMP}, {"hurt", S::HURT}, {"pickup", S::PICKUP},
            {"ride", S::RIDE},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::item::PaperdollSlot> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.item.PaperdollSlot"; }
    struct Entry {
        const char* name;
        morgana::domain::item::PaperdollSlot value;
    };
    static constexpr std::array<Entry, 14> entries() noexcept {
        using P = morgana::domain::item::PaperdollSlot;
        return {{
            {"BODY", P::BODY}, {"EYES", P::EYES}, {"HAIR", P::HAIR}, {"FEET", P::FEET},
            {"LEGS", P::LEGS}, {"TORSO", P::TORSO}, {"BACK", P::BACK}, {"HEAD", P::HEAD},
            {"MAIN_HAND", P::MAIN_HAND}, {"OFF_HAND", P::OFF_HAND}, {"ACCESSORY", P::ACCESSORY},
            {"HANDS", P::HANDS}, {"TOOL", P::TOOL}, {"MOUNT", P::MOUNT},
        }};
    }
};

} // namespace morgana::domain::schema
