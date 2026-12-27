#pragma once

#include "world/MapData.hpp"

#include <array>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace morgana::editor {

class TilesetRules;

enum class MapEditorTool {
    BRUSH = 0,
    ERASER,
    FLOOD_FILL,
    EYEDROPPER,
    RECTANGLE,
    BLOCK_ATTR,
    LIGHT,
    EVENT,
    WARP,
    NPC_SPAWN,
    TALL_GRASS,
    SHALLOW_WATER,
    ATTRIBUTE
};

struct ClipboardStamp {
    int width = 0;
    int height = 0;
    std::vector<std::optional<world::TileRef>> tiles;
};

/**
 * Pure headless map editing session: holds the working MapDefinition draft,
 * tool/layer/brush state, stroke-based undo/redo history, and editing operations.
 */
class MapEditSession {
public:
    static constexpr int MAX_HISTORY = 50;
    static constexpr int MAX_STAMP = 8;

    MapEditorTool tool = MapEditorTool::BRUSH;
    world::MapLayer layer = world::MapLayer::GROUND;

    int tilesetId = 1;
    int brushX = 0;
    int brushY = 0;
    int brushWidth = 1;
    int brushHeight = 1;
    int brushAnimFrames = 1;
    int brushAnimSpeedMs = 250;
    const TilesetRules* tilesetRules = nullptr;

    bool showGrid = true;
    bool showBlocks = false;
    bool showWarps = true;
    bool showSpawns = true;

    float lightRadius = 4.0f;
    float lightIntensity = 0.85f;
    std::string lightColorHex = "#FFCC77";
    bool lightFlicker = true;

    int warpTargetMapId = 1;
    int warpTargetX = 0;
    int warpTargetY = 0;
    int npcSpawnId = 1;

    std::string tallGrassColorHex = "#3E8E41";
    std::string tallGrassTipColorHex = "#74C365";
    float tallGrassSway = 1.0f;
    std::string tallGrassSoundId;

    std::string shallowWaterColorHex = "#3A8EC2";
    std::string shallowWaterFoamColorHex = "#BCE8FF";
    float shallowWaterRipple = 1.0f;
    std::string shallowWaterSoundId;

    // Generic TileAttribute brush state (MapEditorTool::ATTRIBUTE)
    std::string attrKind = "npc_avoid";
    std::string attrDirection = "DOWN";
    int attrTargetId = 0;
    int attrAmount = -10;
    std::string attrVitalType = "hp";
    std::string attrSoundId;
    bool stackAttribute = true;

    std::array<bool, 5> layerVisible = {true, true, true, true, true};
    bool soloActiveLayer = false;
    bool isLayerVisible(world::MapLayer l) const {
        return soloActiveLayer ? (l == layer) : layerVisible[static_cast<std::size_t>(l)];
    }

    std::optional<ClipboardStamp> clipboard;

    bool savePending = false;
    std::string lastSaveError;

    void load(const world::MapDefinition& map);
    void markSaved();
    bool revert();

    bool hasDraft() const { return draft_.has_value(); }
    bool isDirty() const;
    const world::MapDefinition& draft() const { return *draft_; }
    world::MapDefinition& draftMut() { return *draft_; }

    void selectTile(int tsId, int x, int y);
    void selectStamp(int tsId, int x, int y, int w, int h);

    void beginStroke();
    void endStroke();
    void pushUndoSnapshot();

    bool canUndo() const { return !undoStack_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }
    int undoDepth() const { return static_cast<int>(undoStack_.size()); }
    bool undo();
    bool redo();

    bool apply(int x, int y, bool secondary = false);
    void beginRect(int x, int y, bool erase = false);
    bool finishRect(int x, int y);
    void cancelRect();
    bool hasRectAnchor() const { return rectAnchorX_ >= 0 && rectAnchorY_ >= 0; }
    int rectAnchorX() const { return rectAnchorX_; }
    int rectAnchorY() const { return rectAnchorY_; }
    bool fillRect(int x0, int y0, int x1, int y1, bool erase = false);

    bool copyRect(int x0, int y0, int x1, int y1);
    bool pasteAt(int x, int y);
    bool clearActiveLayer();
    bool fillBorderBlocked();
    bool resize(int newW, int newH);

private:
    bool paintAt(int x, int y);
    bool eraseAt(int x, int y);
    bool floodFillAt(int x, int y);
    void pickAt(int x, int y);
    bool toggleBlockAt(int x, int y, bool setBlocked);
    bool editLightAt(int x, int y, bool remove);
    bool editWarpAt(int x, int y, bool remove);
    bool editNpcSpawnAt(int x, int y, bool remove);
    bool editTallGrassAt(int x, int y, bool remove);
    bool editShallowWaterAt(int x, int y, bool remove);
    bool editAttributeAt(int x, int y, bool remove);
    void recordHistory(const world::MapDefinition& before);

    std::optional<world::MapDefinition> draft_;
    std::optional<world::MapDefinition> saved_;
    std::optional<world::MapDefinition> strokeStart_;
    std::deque<world::MapDefinition> undoStack_;
    std::deque<world::MapDefinition> redoStack_;
    int rectAnchorX_ = -1;
    int rectAnchorY_ = -1;
    bool rectErase_ = false;
};

} // namespace morgana::editor
