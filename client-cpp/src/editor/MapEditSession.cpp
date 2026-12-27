#include "editor/MapEditSession.hpp"
#include "editor/TilesetRules.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <utility>
#include <vector>

namespace morgana::editor {

void MapEditSession::load(const world::MapDefinition& map) {
    draft_ = map;
    saved_ = map;
    savePending = false;
    lastSaveError.clear();
    strokeStart_.reset();
    undoStack_.clear();
    redoStack_.clear();
    rectAnchorX_ = -1;
    rectAnchorY_ = -1;
}

void MapEditSession::markSaved() {
    if (draft_.has_value()) {
        saved_ = draft_;
    }
    savePending = false;
    lastSaveError.clear();
}

bool MapEditSession::revert() {
    if (!saved_.has_value()) return false;
    draft_ = saved_;
    savePending = false;
    lastSaveError.clear();
    strokeStart_.reset();
    undoStack_.clear();
    redoStack_.clear();
    cancelRect();
    return true;
}

bool MapEditSession::isDirty() const {
    if (!draft_.has_value()) return false;
    if (!saved_.has_value()) return true;
    return !(*draft_ == *saved_);
}

void MapEditSession::selectTile(int tsId, int x, int y) {
    selectStamp(tsId, x, y, 1, 1);
}

void MapEditSession::selectStamp(int tsId, int x, int y, int w, int h) {
    tilesetId = std::max(1, tsId);
    brushX = std::max(0, x);
    brushY = std::max(0, y);
    brushWidth = std::clamp(w, 1, MAX_STAMP);
    brushHeight = std::clamp(h, 1, MAX_STAMP);
}

void MapEditSession::beginStroke() {
    if (!draft_.has_value() || strokeStart_.has_value()) return;
    strokeStart_ = draft_;
}

void MapEditSession::endStroke() {
    if (!strokeStart_.has_value() || !draft_.has_value()) {
        strokeStart_.reset();
        return;
    }
    if (!(*strokeStart_ == *draft_)) {
        recordHistory(*strokeStart_);
    }
    strokeStart_.reset();
}

void MapEditSession::pushUndoSnapshot() {
    if (draft_.has_value()) {
        recordHistory(*draft_);
    }
}

void MapEditSession::recordHistory(const world::MapDefinition& before) {
    undoStack_.push_back(before);
    while (static_cast<int>(undoStack_.size()) > MAX_HISTORY) {
        undoStack_.pop_front();
    }
    redoStack_.clear();
}

bool MapEditSession::undo() {
    if (!draft_.has_value() || undoStack_.empty()) return false;
    redoStack_.push_back(*draft_);
    draft_ = undoStack_.back();
    undoStack_.pop_back();
    return true;
}

bool MapEditSession::redo() {
    if (!draft_.has_value() || redoStack_.empty()) return false;
    undoStack_.push_back(*draft_);
    draft_ = redoStack_.back();
    redoStack_.pop_back();
    return true;
}

bool MapEditSession::apply(int x, int y, bool secondary) {
    if (!draft_.has_value()) return false;
    if (x < 0 || y < 0 || x >= draft_->width || y >= draft_->height) return false;

    const bool standalone = !strokeStart_.has_value();
    const world::MapDefinition before = standalone ? *draft_ : world::MapDefinition{};

    bool changed = false;
    if (secondary) {
        if (tool == MapEditorTool::BLOCK_ATTR) {
            changed = toggleBlockAt(x, y, false);
        } else if (tool == MapEditorTool::LIGHT) {
            changed = editLightAt(x, y, true);
        } else if (tool == MapEditorTool::WARP) {
            changed = editWarpAt(x, y, true);
        } else if (tool == MapEditorTool::NPC_SPAWN) {
            changed = editNpcSpawnAt(x, y, true);
        } else if (tool == MapEditorTool::TALL_GRASS) {
            changed = editTallGrassAt(x, y, true);
        } else if (tool == MapEditorTool::SHALLOW_WATER) {
            changed = editShallowWaterAt(x, y, true);
        } else if (tool == MapEditorTool::ATTRIBUTE) {
            changed = editAttributeAt(x, y, true);
        } else if (tool != MapEditorTool::EYEDROPPER) {
            changed = eraseAt(x, y);
        }
    } else {
        switch (tool) {
            case MapEditorTool::BRUSH:
            case MapEditorTool::RECTANGLE:
                changed = paintAt(x, y);
                break;
            case MapEditorTool::ERASER:
                changed = eraseAt(x, y);
                break;
            case MapEditorTool::FLOOD_FILL:
                changed = floodFillAt(x, y);
                break;
            case MapEditorTool::EYEDROPPER:
                pickAt(x, y);
                return false;
            case MapEditorTool::BLOCK_ATTR:
                changed = toggleBlockAt(x, y, true);
                break;
            case MapEditorTool::LIGHT:
                changed = editLightAt(x, y, false);
                break;
            case MapEditorTool::EVENT:
                return false;
            case MapEditorTool::WARP:
                changed = editWarpAt(x, y, false);
                break;
            case MapEditorTool::NPC_SPAWN:
                changed = editNpcSpawnAt(x, y, false);
                break;
            case MapEditorTool::TALL_GRASS:
                changed = editTallGrassAt(x, y, false);
                break;
            case MapEditorTool::SHALLOW_WATER:
                changed = editShallowWaterAt(x, y, false);
                break;
            case MapEditorTool::ATTRIBUTE:
                changed = editAttributeAt(x, y, false);
                break;
        }
    }

    if (changed && standalone) {
        recordHistory(before);
    }
    return changed;
}

void MapEditSession::beginRect(int x, int y, bool erase) {
    if (!draft_.has_value() || x < 0 || y < 0 || x >= draft_->width || y >= draft_->height) return;
    rectAnchorX_ = x;
    rectAnchorY_ = y;
    rectErase_ = erase;
}

bool MapEditSession::finishRect(int x, int y) {
    if (!hasRectAnchor()) return false;
    const int ax = rectAnchorX_;
    const int ay = rectAnchorY_;
    cancelRect();
    return fillRect(ax, ay, x, y, rectErase_);
}

void MapEditSession::cancelRect() {
    rectAnchorX_ = -1;
    rectAnchorY_ = -1;
}

bool MapEditSession::fillRect(int x0, int y0, int x1, int y1, bool erase) {
    if (!draft_.has_value()) return false;
    const int minX = std::max(0, std::min(x0, x1));
    const int maxX = std::min(draft_->width - 1, std::max(x0, x1));
    const int minY = std::max(0, std::min(y0, y1));
    const int maxY = std::min(draft_->height - 1, std::max(y0, y1));
    if (minX > maxX || minY > maxY) return false;

    const world::MapDefinition before = *draft_;
    const int lIdx = static_cast<int>(layer);
    bool changed = false;
    for (int ty = minY; ty <= maxY; ++ty) {
        for (int tx = minX; tx <= maxX; ++tx) {
            auto* cell = draft_->cellAtMut(tx, ty);
            if (!cell) continue;
            if (erase) {
                if (cell->layers[static_cast<std::size_t>(lIdx)].has_value()) {
                    cell->layers[static_cast<std::size_t>(lIdx)].reset();
                    if (tilesetRules) tilesetRules->applyOnErase(*draft_, layer, tx, ty);
                    changed = true;
                }
            } else {
                const int ox = (tx - minX) % std::max(1, brushWidth);
                const int oy = (ty - minY) % std::max(1, brushHeight);
                world::TileRef ref;
                ref.tilesetId = tilesetId;
                ref.srcTileX = brushX + ox;
                ref.srcTileY = brushY + oy;
                ref.animationFrames = std::clamp(brushAnimFrames, 1, 16);
                ref.animationSpeedMs = std::clamp(brushAnimSpeedMs, 50, 2000);
                ref.animationFrameStep = (ref.animationFrames > 1 ? std::max(1, brushWidth) : 1);
                if (cell->layers[static_cast<std::size_t>(lIdx)] != ref) {
                    cell->layers[static_cast<std::size_t>(lIdx)] = ref;
                    if (tilesetRules) tilesetRules->applyOnPaint(*draft_, layer, tx, ty, brushAnimFrames > 1);
                    changed = true;
                }
            }
        }
    }
    if (changed) {
        recordHistory(before);
    }
    return changed;
}

bool MapEditSession::paintAt(int x, int y) {
    const int lIdx = static_cast<int>(layer);
    bool changed = false;
    for (int dy = 0; dy < brushHeight; ++dy) {
        for (int dx = 0; dx < brushWidth; ++dx) {
            auto* cell = draft_->cellAtMut(x + dx, y + dy);
            if (!cell) continue;
            world::TileRef ref;
            ref.tilesetId = tilesetId;
            ref.srcTileX = brushX + dx;
            ref.srcTileY = brushY + dy;
            ref.animationFrames = std::clamp(brushAnimFrames, 1, 16);
            ref.animationSpeedMs = std::clamp(brushAnimSpeedMs, 50, 2000);
            ref.animationFrameStep = (ref.animationFrames > 1 ? std::max(1, brushWidth) : 1);
            if (cell->layers[static_cast<std::size_t>(lIdx)] != ref) {
                cell->layers[static_cast<std::size_t>(lIdx)] = ref;
                if (tilesetRules) tilesetRules->applyOnPaint(*draft_, layer, x + dx, y + dy, brushAnimFrames > 1);
                changed = true;
            }
        }
    }
    return changed;
}

bool MapEditSession::eraseAt(int x, int y) {
    const int lIdx = static_cast<int>(layer);
    auto* cell = draft_->cellAtMut(x, y);
    if (!cell || !cell->layers[static_cast<std::size_t>(lIdx)].has_value()) return false;
    cell->layers[static_cast<std::size_t>(lIdx)].reset();
    if (tilesetRules) tilesetRules->applyOnErase(*draft_, layer, x, y);
    return true;
}

bool MapEditSession::floodFillAt(int x, int y) {
    const int lIdx = static_cast<int>(layer);
    const auto* startCell = draft_->cellAt(x, y);
    if (!startCell) return false;
    const std::optional<world::TileRef> target = startCell->layers[static_cast<std::size_t>(lIdx)];

    world::TileRef replacement;
    replacement.tilesetId = tilesetId;
    replacement.srcTileX = brushX;
    replacement.srcTileY = brushY;
    replacement.animationFrames = std::clamp(brushAnimFrames, 1, 16);
    replacement.animationSpeedMs = std::clamp(brushAnimSpeedMs, 50, 2000);
    replacement.animationFrameStep = (replacement.animationFrames > 1 ? std::max(1, brushWidth) : 1);
    if (target.has_value() && *target == replacement) return false;

    const int w = draft_->width;
    const int h = draft_->height;
    std::vector<bool> visited(static_cast<std::size_t>(w * h), false);
    std::queue<std::pair<int, int>> q;
    q.push({x, y});
    visited[static_cast<std::size_t>(y * w + x)] = true;

    bool changed = false;
    while (!q.empty()) {
        const auto [cx, cy] = q.front();
        q.pop();
        auto* cell = draft_->cellAtMut(cx, cy);
        if (!cell) continue;
        cell->layers[static_cast<std::size_t>(lIdx)] = replacement;
        if (tilesetRules) tilesetRules->applyOnPaint(*draft_, layer, cx, cy, brushAnimFrames > 1);
        changed = true;

        constexpr int kDx[4] = {-1, 1, 0, 0};
        constexpr int kDy[4] = {0, 0, -1, 1};
        for (int i = 0; i < 4; ++i) {
            const int nx = cx + kDx[i];
            const int ny = cy + kDy[i];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const std::size_t nIdx = static_cast<std::size_t>(ny * w + nx);
            if (visited[nIdx]) continue;
            const auto* nc = draft_->cellAt(nx, ny);
            if (nc && nc->layers[static_cast<std::size_t>(lIdx)] == target) {
                visited[nIdx] = true;
                q.push({nx, ny});
            }
        }
    }
    return changed;
}

void MapEditSession::pickAt(int x, int y) {
    const auto* cell = draft_->cellAt(x, y);
    if (!cell) return;
    const int lIdx = static_cast<int>(layer);
    if (cell->layers[static_cast<std::size_t>(lIdx)].has_value()) {
        const auto& ref = *cell->layers[static_cast<std::size_t>(lIdx)];
        selectTile(ref.tilesetId, ref.srcTileX, ref.srcTileY);
        brushAnimFrames = std::clamp(ref.animationFrames, 1, 16);
        brushAnimSpeedMs = std::clamp(ref.animationSpeedMs, 50, 2000);
        return;
    }
    for (int li = 4; li >= 0; --li) {
        if (cell->layers[static_cast<std::size_t>(li)].has_value()) {
            const auto& ref = *cell->layers[static_cast<std::size_t>(li)];
            selectTile(ref.tilesetId, ref.srcTileX, ref.srcTileY);
            brushAnimFrames = std::clamp(ref.animationFrames, 1, 16);
            brushAnimSpeedMs = std::clamp(ref.animationSpeedMs, 50, 2000);
            return;
        }
    }
}

bool MapEditSession::toggleBlockAt(int x, int y, bool setBlocked) {
    auto* cell = draft_->cellAtMut(x, y);
    if (!cell) return false;
    return world::setCellBlockedAttribute(*cell, setBlocked);
}

bool MapEditSession::editLightAt(int x, int y, bool remove) {
    const float fx = static_cast<float>(x);
    const float fy = static_cast<float>(y);
    if (remove) {
        const std::size_t beforeSz = draft_->lights.size();
        draft_->lights.erase(
            std::remove_if(draft_->lights.begin(), draft_->lights.end(), [&](const world::MapLight& ml) {
                return std::hypot(ml.tileX - fx, ml.tileY - fy) < 1.1f;
            }),
            draft_->lights.end()
        );
        bool cellRemoved = false;
        if (auto* cell = draft_->cellAtMut(x, y)) {
            cellRemoved = world::removeCellLightAttribute(*cell);
        }
        return (draft_->lights.size() != beforeSz) || cellRemoved;
    }
    const float radiusTiles = std::clamp(lightRadius, 0.5f, 16.0f);
    const float intensity = std::clamp(lightIntensity, 0.0f, 1.5f);
    if (auto* cell = draft_->cellAtMut(x, y)) {
        world::setCellLightAttribute(
            *cell,
            radiusTiles * static_cast<float>(std::max(1, draft_->tileSize)),
            lightColorHex,
            intensity,
            lightFlicker
        );
    }
    for (auto& ml : draft_->lights) {
        if (std::hypot(ml.tileX - fx, ml.tileY - fy) < 0.8f) {
            ml.radiusTiles = radiusTiles;
            ml.intensity = intensity;
            ml.colorHex = lightColorHex;
            ml.flicker = lightFlicker;
            return true;
        }
    }
    draft_->lights.push_back(world::MapLight{
        fx,
        fy,
        radiusTiles,
        lightColorHex,
        intensity,
        lightFlicker
    });
    return true;
}

bool MapEditSession::editWarpAt(int x, int y, bool remove) {
    auto* cell = draft_->cellAtMut(x, y);
    if (!cell) return false;
    auto& attrs = cell->attributes;
    const std::size_t beforeSz = attrs.size();
    attrs.erase(
        std::remove_if(attrs.begin(), attrs.end(), [](const nlohmann::json& a) {
            return a.is_object() && a.value("_type", "") == "warp";
        }),
        attrs.end()
    );
    if (remove) {
        cell->isWarp = false;
        return attrs.size() != beforeSz;
    }
    attrs.push_back(nlohmann::json{
        {"_type", "warp"},
        {"targetMapId", warpTargetMapId},
        {"targetX", warpTargetX},
        {"targetY", warpTargetY}
    });
    cell->isWarp = true;
    return true;
}

bool MapEditSession::editTallGrassAt(int x, int y, bool remove) {
    auto* cell = draft_->cellAtMut(x, y);
    if (!cell) return false;
    if (remove) {
        return world::removeCellTallGrassAttribute(*cell);
    }
    const std::string col = tallGrassColorHex.empty() ? "#3E8E41" : tallGrassColorHex;
    const std::string tip = tallGrassTipColorHex.empty() ? "#74C365" : tallGrassTipColorHex;
    const float sway = std::clamp(tallGrassSway, 0.0f, 2.0f);
    world::setCellTallGrassAttribute(*cell, col, tip, sway, tallGrassSoundId);
    return true;
}

bool MapEditSession::editAttributeAt(int x, int y, bool remove) {
    auto* cell = draft_->cellAtMut(x, y);
    if (!cell) return false;
    auto& attrs = cell->attributes;
    if (remove) {
        const std::size_t beforeSz = attrs.size();
        attrs.erase(std::remove_if(attrs.begin(), attrs.end(), [&](const nlohmann::json& a) {
            return a.is_object() && a.value("_type", "") == attrKind;
        }), attrs.end());
        if (attrKind == "warp") cell->isWarp = false;
        if (attrKind == "blocked") cell->blocked = false;
        return attrs.size() != beforeSz;
    }
    nlohmann::json obj = {{"_type", attrKind}};
    if (attrKind == "one_way_block" || attrKind == "slide") {
        obj["direction"] = attrDirection.empty() ? "DOWN" : attrDirection;
    } else if (attrKind == "item_spawn") {
        obj["itemId"] = std::max(1, attrTargetId);
        obj["amount"] = std::max(1, std::abs(attrAmount));
    } else if (attrKind == "key_door") {
        obj["requiredItemId"] = std::max(1, attrTargetId);
    } else if (attrKind == "resource_node") {
        obj["resourceId"] = std::max(1, attrTargetId);
    } else if (attrKind == "shop") {
        obj["shopId"] = std::max(1, attrTargetId);
    } else if (attrKind == "heal_trap") {
        obj["vitalType"] = attrVitalType.empty() ? "hp" : attrVitalType;
        obj["amount"] = attrAmount;
    } else if (attrKind == "sound_emitter") {
        obj["soundId"] = attrSoundId;
    }
    if (!stackAttribute) {
        attrs.clear();
        cell->blocked = false;
        cell->isWarp = false;
        cell->isTallGrass = false;
        cell->isShallowWater = false;
    } else {
        attrs.erase(std::remove_if(attrs.begin(), attrs.end(), [&](const nlohmann::json& a) {
            return a.is_object() && a.value("_type", "") == attrKind;
        }), attrs.end());
    }
    attrs.push_back(std::move(obj));
    if (attrKind == "blocked") cell->blocked = true;
    if (attrKind == "warp") cell->isWarp = true;
    return true;
}

bool MapEditSession::resize(int newW, int newH) {
    if (!draft_.has_value()) return false;
    const int w = std::clamp(newW, 4, 256);
    const int h = std::clamp(newH, 4, 256);
    if (w == draft_->width && h == draft_->height) return false;
    const world::MapDefinition before = *draft_;
    std::vector<world::MapCell> nextCells(static_cast<std::size_t>(w * h));
    const int copyW = std::min(draft_->width, w);
    const int copyH = std::min(draft_->height, h);
    for (int y = 0; y < copyH; ++y) {
        for (int x = 0; x < copyW; ++x) {
            nextCells[static_cast<std::size_t>(y * w + x)] = draft_->cells[static_cast<std::size_t>(y * draft_->width + x)];
        }
    }
    draft_->width = w;
    draft_->height = h;
    draft_->cells = std::move(nextCells);
    draft_->lights.erase(std::remove_if(draft_->lights.begin(), draft_->lights.end(), [&](const world::MapLight& ml) {
        return ml.tileX < 0.0f || ml.tileY < 0.0f || ml.tileX >= static_cast<float>(w) || ml.tileY >= static_cast<float>(h);
    }), draft_->lights.end());
    if (draft_->extraFields.is_object() && draft_->extraFields.contains("npcSpawns") && draft_->extraFields["npcSpawns"].is_array()) {
        auto& spawns = draft_->extraFields["npcSpawns"];
        spawns.erase(std::remove_if(spawns.begin(), spawns.end(), [&](const nlohmann::json& s) {
            return !s.is_object() || s.value("x", -1) < 0 || s.value("y", -1) < 0 || s.value("x", -1) >= w || s.value("y", -1) >= h;
        }), spawns.end());
    }
    recordHistory(before);
    return true;
}

bool MapEditSession::editShallowWaterAt(int x, int y, bool remove) {
    auto* cell = draft_->cellAtMut(x, y);
    if (!cell) return false;
    if (remove) {
        return world::removeCellShallowWaterAttribute(*cell);
    }
    const std::string col = shallowWaterColorHex.empty() ? "#3A8EC2" : shallowWaterColorHex;
    const std::string foam = shallowWaterFoamColorHex.empty() ? "#BCE8FF" : shallowWaterFoamColorHex;
    const float ripple = std::clamp(shallowWaterRipple, 0.0f, 2.0f);
    world::setCellShallowWaterAttribute(*cell, col, foam, ripple, shallowWaterSoundId);
    return true;
}

bool MapEditSession::editNpcSpawnAt(int x, int y, bool remove) {
    if (!draft_->extraFields.is_object()) {
        draft_->extraFields = nlohmann::json::object();
    }
    auto& spawns = draft_->extraFields["npcSpawns"];
    if (!spawns.is_array()) {
        spawns = nlohmann::json::array();
    }
    bool removedAny = false;
    for (auto it = spawns.begin(); it != spawns.end();) {
        if (it->is_object() && it->value("x", -1) == x && it->value("y", -1) == y) {
            it = spawns.erase(it);
            removedAny = true;
        } else {
            ++it;
        }
    }
    if (remove) return removedAny;
    spawns.push_back(nlohmann::json{
        {"npcId", npcSpawnId},
        {"x", x},
        {"y", y}
    });
    return true;
}

bool MapEditSession::copyRect(int x0, int y0, int x1, int y1) {
    if (!draft_.has_value()) return false;
    const int minX = std::max(0, std::min(x0, x1));
    const int maxX = std::min(draft_->width - 1, std::max(x0, x1));
    const int minY = std::max(0, std::min(y0, y1));
    const int maxY = std::min(draft_->height - 1, std::max(y0, y1));
    if (minX > maxX || minY > maxY) return false;

    ClipboardStamp stamp;
    stamp.width = maxX - minX + 1;
    stamp.height = maxY - minY + 1;
    stamp.tiles.reserve(static_cast<std::size_t>(stamp.width * stamp.height));
    const int lIdx = static_cast<int>(layer);
    for (int ty = minY; ty <= maxY; ++ty) {
        for (int tx = minX; tx <= maxX; ++tx) {
            const auto* cell = draft_->cellAt(tx, ty);
            stamp.tiles.push_back(cell ? cell->layers[static_cast<std::size_t>(lIdx)] : std::nullopt);
        }
    }
    clipboard = std::move(stamp);
    return true;
}

bool MapEditSession::pasteAt(int x, int y) {
    if (!draft_.has_value() || !clipboard.has_value() || clipboard->width <= 0 || clipboard->height <= 0) return false;
    const world::MapDefinition before = *draft_;
    const int lIdx = static_cast<int>(layer);
    bool changed = false;
    for (int dy = 0; dy < clipboard->height; ++dy) {
        for (int dx = 0; dx < clipboard->width; ++dx) {
            auto* cell = draft_->cellAtMut(x + dx, y + dy);
            if (!cell) continue;
            const auto& src = clipboard->tiles[static_cast<std::size_t>(dy * clipboard->width + dx)];
            if (cell->layers[static_cast<std::size_t>(lIdx)] != src) {
                cell->layers[static_cast<std::size_t>(lIdx)] = src;
                changed = true;
            }
        }
    }
    if (changed) recordHistory(before);
    return changed;
}

bool MapEditSession::clearActiveLayer() {
    if (!draft_.has_value()) return false;
    const world::MapDefinition before = *draft_;
    const int lIdx = static_cast<int>(layer);
    bool changed = false;
    for (auto& cell : draft_->cells) {
        if (cell.layers[static_cast<std::size_t>(lIdx)].has_value()) {
            cell.layers[static_cast<std::size_t>(lIdx)].reset();
            changed = true;
        }
    }
    if (changed) recordHistory(before);
    return changed;
}

bool MapEditSession::fillBorderBlocked() {
    if (!draft_.has_value() || draft_->width <= 0 || draft_->height <= 0) return false;
    const world::MapDefinition before = *draft_;
    bool changed = false;
    for (int y = 0; y < draft_->height; ++y) {
        for (int x = 0; x < draft_->width; ++x) {
            if (x == 0 || y == 0 || x == draft_->width - 1 || y == draft_->height - 1) {
                if (auto* cell = draft_->cellAtMut(x, y)) {
                    if (world::setCellBlockedAttribute(*cell, true)) {
                        changed = true;
                    }
                }
            }
        }
    }
    if (changed) recordHistory(before);
    return changed;
}

} // namespace morgana::editor
