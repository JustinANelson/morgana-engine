#include "morgana/domain/item/PaperdollComposition.hpp"

#include <algorithm>
#include <set>

namespace morgana::domain::item {

namespace {

int orderDown(PaperdollSlot s) noexcept {
    switch (s) {
        case PaperdollSlot::MOUNT: return 0;
        case PaperdollSlot::BACK: return 1;
        case PaperdollSlot::BODY: return 2;
        case PaperdollSlot::EYES: return 3;
        case PaperdollSlot::FEET: return 4;
        case PaperdollSlot::LEGS: return 5;
        case PaperdollSlot::TORSO: return 6;
        case PaperdollSlot::HANDS: return 7;
        case PaperdollSlot::HAIR: return 8;
        case PaperdollSlot::ACCESSORY: return 9;
        case PaperdollSlot::HEAD: return 10;
        case PaperdollSlot::OFF_HAND: return 11;
        case PaperdollSlot::MAIN_HAND: return 12;
        case PaperdollSlot::TOOL: return 13;
    }
    return 0;
}

int orderLeft(PaperdollSlot s) noexcept {
    switch (s) {
        case PaperdollSlot::MOUNT: return 0;
        case PaperdollSlot::BACK: return 1;
        case PaperdollSlot::MAIN_HAND: return 2;
        case PaperdollSlot::TOOL: return 3;
        case PaperdollSlot::BODY: return 4;
        case PaperdollSlot::EYES: return 5;
        case PaperdollSlot::FEET: return 6;
        case PaperdollSlot::LEGS: return 7;
        case PaperdollSlot::TORSO: return 8;
        case PaperdollSlot::HANDS: return 9;
        case PaperdollSlot::HAIR: return 10;
        case PaperdollSlot::ACCESSORY: return 11;
        case PaperdollSlot::HEAD: return 12;
        case PaperdollSlot::OFF_HAND: return 13;
    }
    return 0;
}

int orderRight(PaperdollSlot s) noexcept {
    switch (s) {
        case PaperdollSlot::MOUNT: return 0;
        case PaperdollSlot::BACK: return 1;
        case PaperdollSlot::OFF_HAND: return 2;
        case PaperdollSlot::BODY: return 3;
        case PaperdollSlot::EYES: return 4;
        case PaperdollSlot::FEET: return 5;
        case PaperdollSlot::LEGS: return 6;
        case PaperdollSlot::TORSO: return 7;
        case PaperdollSlot::HANDS: return 8;
        case PaperdollSlot::HAIR: return 9;
        case PaperdollSlot::ACCESSORY: return 10;
        case PaperdollSlot::HEAD: return 11;
        case PaperdollSlot::MAIN_HAND: return 12;
        case PaperdollSlot::TOOL: return 13;
    }
    return 0;
}

int orderUp(PaperdollSlot s) noexcept {
    switch (s) {
        case PaperdollSlot::MOUNT: return 0;
        case PaperdollSlot::MAIN_HAND: return 1;
        case PaperdollSlot::TOOL: return 2;
        case PaperdollSlot::OFF_HAND: return 3;
        case PaperdollSlot::BODY: return 4;
        case PaperdollSlot::EYES: return 5;
        case PaperdollSlot::FEET: return 6;
        case PaperdollSlot::LEGS: return 7;
        case PaperdollSlot::TORSO: return 8;
        case PaperdollSlot::HANDS: return 9;
        case PaperdollSlot::HAIR: return 10;
        case PaperdollSlot::ACCESSORY: return 11;
        case PaperdollSlot::HEAD: return 12;
        case PaperdollSlot::BACK: return 13;
    }
    return 0;
}

} // namespace

int PaperdollComposer::drawOrderRank(PaperdollSlot slot, spatial::Direction direction) noexcept {
    switch (spatial::directionPrimaryCardinal(direction)) {
        case spatial::Direction::UP: return orderUp(slot);
        case spatial::Direction::LEFT: return orderLeft(slot);
        case spatial::Direction::RIGHT: return orderRight(slot);
        default: return orderDown(slot);
    }
}

std::vector<PaperdollLayer> PaperdollComposer::composeLayers(const std::vector<PaperdollLayer>& rawLayers,
                                                             spatial::Direction direction) {
    if (rawLayers.empty()) return {};
    std::set<PaperdollSlot> hidden;
    for (const auto& layer : rawLayers) {
        for (PaperdollSlot h : layer.hidesSlots) {
            if (h != layer.slot) hidden.insert(h);
        }
    }
    std::vector<PaperdollLayer> out;
    for (const auto& layer : rawLayers) {
        if (layer.spriteId > 0 && !hidden.contains(layer.slot)) {
            out.push_back(layer);
        }
    }
    std::stable_sort(out.begin(), out.end(), [direction](const PaperdollLayer& a, const PaperdollLayer& b) {
        return drawOrderRank(a.slot, direction) < drawOrderRank(b.slot, direction);
    });
    return out;
}

std::vector<PaperdollLayer> PaperdollComposer::layersForState(const std::vector<PaperdollLayer>& layers,
                                                              std::optional<game::SpriteState> state) {
    if (layers.empty()) return layers;
    bool hasTool = false;
    bool hasMainHand = false;
    for (const auto& l : layers) {
        if (l.slot == PaperdollSlot::TOOL) hasTool = true;
        if (l.slot == PaperdollSlot::MAIN_HAND) hasMainHand = true;
    }
    if (!hasTool || !hasMainHand) return layers;
    const PaperdollSlot hidden = (state.has_value() && *state == game::SpriteState::HARVEST)
        ? PaperdollSlot::MAIN_HAND
        : PaperdollSlot::TOOL;
    std::vector<PaperdollLayer> out;
    out.reserve(layers.size());
    for (const auto& l : layers) {
        if (l.slot != hidden) out.push_back(l);
    }
    return out;
}

} // namespace morgana::domain::item
