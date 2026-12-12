#include "render/PaperdollComposer.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace morgana::render {

RgbaBuffer RgbaBuffer::crop(int x, int y, int w, int h) const {
    RgbaBuffer out(w, h);
    for (int py = 0; py < h; ++py) {
        const int sy = y + py;
        if (sy < 0 || sy >= height) continue;
        for (int px = 0; px < w; ++px) {
            const int sx = x + px;
            if (sx < 0 || sx >= width) continue;
            out.pixels[static_cast<std::size_t>(py * w + px)] = pixels[static_cast<std::size_t>(sy * width + sx)];
        }
    }
    return out;
}

int PaperdollComposer::drawOrderRank(protocol::PaperdollSlot slot, protocol::Direction dir) {
    using S = protocol::PaperdollSlot;
    switch (protocol::primaryCardinal(dir)) {
        case protocol::Direction::UP:
            switch (slot) {
                case S::MOUNT: return 0;
                case S::MAIN_HAND: return 1;
                case S::TOOL: return 2;
                case S::OFF_HAND: return 3;
                case S::BODY: return 4;
                case S::EYES: return 5;
                case S::FEET: return 6;
                case S::LEGS: return 7;
                case S::TORSO: return 8;
                case S::HANDS: return 9;
                case S::HAIR: return 10;
                case S::ACCESSORY: return 11;
                case S::HEAD: return 12;
                case S::BACK: return 13;
            }
            break;
        case protocol::Direction::LEFT:
            switch (slot) {
                case S::MOUNT: return 0;
                case S::BACK: return 1;
                case S::MAIN_HAND: return 2;
                case S::TOOL: return 3;
                case S::BODY: return 4;
                case S::EYES: return 5;
                case S::FEET: return 6;
                case S::LEGS: return 7;
                case S::TORSO: return 8;
                case S::HANDS: return 9;
                case S::HAIR: return 10;
                case S::ACCESSORY: return 11;
                case S::HEAD: return 12;
                case S::OFF_HAND: return 13;
            }
            break;
        case protocol::Direction::RIGHT:
            switch (slot) {
                case S::MOUNT: return 0;
                case S::BACK: return 1;
                case S::OFF_HAND: return 2;
                case S::BODY: return 3;
                case S::EYES: return 4;
                case S::FEET: return 5;
                case S::LEGS: return 6;
                case S::TORSO: return 7;
                case S::HANDS: return 8;
                case S::HAIR: return 9;
                case S::ACCESSORY: return 10;
                case S::HEAD: return 11;
                case S::MAIN_HAND: return 12;
                case S::TOOL: return 13;
            }
            break;
        case protocol::Direction::DOWN:
        default:
            switch (slot) {
                case S::MOUNT: return 0;
                case S::BACK: return 1;
                case S::BODY: return 2;
                case S::EYES: return 3;
                case S::FEET: return 4;
                case S::LEGS: return 5;
                case S::TORSO: return 6;
                case S::HANDS: return 7;
                case S::HAIR: return 8;
                case S::ACCESSORY: return 9;
                case S::HEAD: return 10;
                case S::OFF_HAND: return 11;
                case S::MAIN_HAND: return 12;
                case S::TOOL: return 13;
            }
            break;
    }
    return 0;
}

std::vector<protocol::PaperdollLayer> PaperdollComposer::composeLayers(
    const std::vector<protocol::PaperdollLayer>& rawLayers,
    protocol::Direction dir
) {
    if (rawLayers.empty()) return {};
    std::unordered_set<int> hidden;
    for (const auto& layer : rawLayers) {
        for (const auto h : layer.hidesSlots) {
            if (h != layer.slot) hidden.insert(static_cast<int>(h));
        }
    }
    std::vector<protocol::PaperdollLayer> out;
    for (const auto& layer : rawLayers) {
        if (layer.slot == protocol::PaperdollSlot::TOOL) continue;
        if (layer.spriteId > 0 && hidden.find(static_cast<int>(layer.slot)) == hidden.end()) {
            out.push_back(layer);
        }
    }
    std::stable_sort(out.begin(), out.end(), [dir](const auto& a, const auto& b) {
        return drawOrderRank(a.slot, dir) < drawOrderRank(b.slot, dir);
    });
    return out;
}

std::vector<protocol::PaperdollLayer> PaperdollComposer::resolveCharacterLayers(
    const std::vector<protocol::PaperdollLayer>& baseLayers,
    const std::vector<protocol::PaperdollLayer>& equippedLayers,
    protocol::Direction dir
) {
    std::vector<protocol::PaperdollLayer> combined;
    for (const auto& b : baseLayers) {
        const bool keep = b.slot == protocol::PaperdollSlot::BODY ||
            b.slot == protocol::PaperdollSlot::EYES ||
            b.slot == protocol::PaperdollSlot::HAIR ||
            std::none_of(equippedLayers.begin(), equippedLayers.end(), [&](const auto& eq) {
                return eq.slot == b.slot;
            });
        if (keep) combined.push_back(b);
    }
    for (const auto& eq : equippedLayers) combined.push_back(eq);
    return composeLayers(combined, dir);
}

std::uint32_t PaperdollComposer::parseHexRgba8888(const std::optional<std::string>& hex) {
    if (!hex.has_value()) return 0xFFFFFFFFu;
    std::string clean = *hex;
    if (!clean.empty() && clean.front() == '#') clean.erase(clean.begin());
    if (clean.size() != 6) return 0xFFFFFFFFu;
    for (char c : clean) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return 0xFFFFFFFFu;
    }
    const std::uint32_t rgb = static_cast<std::uint32_t>(std::stoul(clean, nullptr, 16));
    return (rgb << 8) | 0xFFu;
}

RgbaBuffer PaperdollComposer::composite(
    int width,
    int height,
    const std::vector<ComposedPixelLayer>& orderedLayers
) {
    RgbaBuffer out(width, height);
    for (const auto& layer : orderedLayers) {
        if (!layer.cell || layer.cell->pixels.empty()) continue;
        const std::uint32_t tint = parseHexRgba8888(layer.tintHex);
        const std::uint32_t tr = (tint >> 24) & 0xFFu;
        const std::uint32_t tg = (tint >> 16) & 0xFFu;
        const std::uint32_t tb = (tint >> 8) & 0xFFu;
        const int drawW = std::min(width, layer.cell->width);
        const int drawH = std::min(height, layer.cell->height);
        for (int y = 0; y < drawH; ++y) {
            for (int x = 0; x < drawW; ++x) {
                const std::uint32_t src = layer.cell->pixels[static_cast<std::size_t>(y * layer.cell->width + x)];
                const std::uint32_t sa = src & 0xFFu;
                if (sa == 0u) continue;
                const std::uint32_t sr = (((src >> 24) & 0xFFu) * tr) / 255u;
                const std::uint32_t sg = (((src >> 16) & 0xFFu) * tg) / 255u;
                const std::uint32_t sb = (((src >> 8) & 0xFFu) * tb) / 255u;

                std::uint32_t& dst = out.pixels[static_cast<std::size_t>(y * width + x)];
                if (sa == 255u) {
                    dst = (sr << 24) | (sg << 16) | (sb << 8) | 255u;
                    continue;
                }
                const std::uint32_t invA = 255u - sa;
                const std::uint32_t dr = (dst >> 24) & 0xFFu;
                const std::uint32_t dg = (dst >> 16) & 0xFFu;
                const std::uint32_t db = (dst >> 8) & 0xFFu;
                const std::uint32_t da = dst & 0xFFu;

                const std::uint32_t or_ = (sr * sa + dr * invA) / 255u;
                const std::uint32_t og = (sg * sa + dg * invA) / 255u;
                const std::uint32_t ob = (sb * sa + db * invA) / 255u;
                const std::uint32_t oa = sa + (da * invA) / 255u;
                dst = (or_ << 24) | (og << 16) | (ob << 8) | oa;
            }
        }
    }
    return out;
}

static RgbaBuffer cropCell(const RgbaBuffer& sheet, int cw, int ch, int column, int row) {
    const int cols = std::max(1, sheet.width / std::max(1, cw));
    const int rows = std::max(1, sheet.height / std::max(1, ch));
    const int c = column < cols ? std::max(0, column) : column % cols;
    const int r = (row >= 0 && row < rows) ? row : 0;
    return sheet.crop(c * cw, r * ch, cw, ch);
}

RgbaBuffer PaperdollComposer::composeCell(
    const std::vector<protocol::PaperdollLayer>& orderedLayers,
    protocol::Direction dir,
    int cellWidth,
    int cellHeight,
    int column,
    int row,
    const SheetLookup& paperdollSheet,
    const RgbaBuffer* bodySheet
) {
    const bool hasBody = std::any_of(orderedLayers.begin(), orderedLayers.end(), [](const auto& l) {
        return l.slot == protocol::PaperdollSlot::BODY;
    });
    const bool drawSheetBody = !hasBody && bodySheet != nullptr;
    const int bodyRank = drawOrderRank(protocol::PaperdollSlot::BODY, dir);

    std::vector<RgbaBuffer> cells;
    cells.reserve(orderedLayers.size() + 1);
    std::vector<ComposedPixelLayer> pixelLayers;
    pixelLayers.reserve(orderedLayers.size() + 1);
    bool bodyPlaced = false;
    auto placeBody = [&] {
        if (!drawSheetBody || bodyPlaced) return;
        bodyPlaced = true;
        cells.push_back(cropCell(*bodySheet, cellWidth, cellHeight, column, row));
        pixelLayers.push_back(ComposedPixelLayer{protocol::PaperdollSlot::BODY, &cells.back(), std::nullopt, false});
    };
    for (const auto& layer : orderedLayers) {
        if (drawOrderRank(layer.slot, dir) > bodyRank) placeBody();
        const RgbaBuffer* sheet = paperdollSheet ? paperdollSheet(layer.spriteId) : nullptr;
        if (!sheet) continue;
        cells.push_back(cropCell(*sheet, cellWidth, cellHeight, column, row));
        pixelLayers.push_back(ComposedPixelLayer{layer.slot, &cells.back(), layer.tintHex, layer.glow});
    }
    placeBody();
    return composite(cellWidth, cellHeight, pixelLayers);
}

} // namespace morgana::render
