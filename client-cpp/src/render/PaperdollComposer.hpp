#pragma once

#include "protocol/Packets.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace morgana::render {

/** Raw top-down RGBA8888 pixel buffer (`y * width + x`, 0xRRGGBBAA). */
struct RgbaBuffer {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;

    RgbaBuffer() = default;
    RgbaBuffer(int w, int h) : width(w), height(h), pixels(static_cast<std::size_t>(w * h), 0u) {}

    RgbaBuffer crop(int x, int y, int w, int h) const;
};

struct ComposedPixelLayer {
    protocol::PaperdollSlot slot = protocol::PaperdollSlot::BODY;
    const RgbaBuffer* cell = nullptr;
    std::optional<std::string> tintHex;
    bool glow = false;
};

/**
 * Pure C++20 port of Morgana Engine's PaperdollComposer:
 * direction-aware slot ordering, hide-rule resolution, equipped-over-base override,
 * and CPU multiply-tinted RGBA8888 compositing.
 */
class PaperdollComposer {
public:
    static int drawOrderRank(protocol::PaperdollSlot slot, protocol::Direction dir);

    static std::vector<protocol::PaperdollLayer> composeLayers(
        const std::vector<protocol::PaperdollLayer>& rawLayers,
        protocol::Direction dir
    );

    static std::vector<protocol::PaperdollLayer> resolveCharacterLayers(
        const std::vector<protocol::PaperdollLayer>& baseLayers,
        const std::vector<protocol::PaperdollLayer>& equippedLayers,
        protocol::Direction dir
    );

    static std::uint32_t parseHexRgba8888(const std::optional<std::string>& hex);

    static RgbaBuffer composite(
        int width,
        int height,
        const std::vector<ComposedPixelLayer>& orderedLayers
    );

    using SheetLookup = std::function<const RgbaBuffer*(int spriteId)>;

    /**
     * One `cellWidth` x `cellHeight` cell of a character: `orderedLayers` (from `composeLayers`) cropped at `column`
     * and `row` of each paperdoll sheet and composited. When no layer is the BODY slot, `bodySheet` (the character's
     * own sprite sheet) is drawn where a BODY layer would be, so a game without an appearance body still shows its
     * class sprite under the gear it wears. Out-of-range columns wrap and out-of-range rows use row 0.
     */
    static RgbaBuffer composeCell(
        const std::vector<protocol::PaperdollLayer>& orderedLayers,
        protocol::Direction dir,
        int cellWidth,
        int cellHeight,
        int column,
        int row,
        const SheetLookup& paperdollSheet,
        const RgbaBuffer* bodySheet
    );
};

} // namespace morgana::render
