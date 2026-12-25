#pragma once

#include "protocol/Packets.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace morgana::ui {

struct CanvasRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};

/** Aspect-preserving letterboxed viewport mapping virtual canvas coordinates to screen pixels. */
struct CanvasViewport {
    float scale = 1.0f;
    float originX = 0.0f;
    float originY = 0.0f;
    float canvasW = 1000.0f;
    float canvasH = 600.0f;

    static CanvasViewport fit(const CanvasRect& area, int canvasWidth, int canvasHeight);
    void toScreen(float cx, float cy, float& outX, float& outY) const;
    void toCanvas(float sx, float sy, float& outX, float& outY) const;
};

struct ResolvedCanvasNode {
    protocol::PluginWindowCanvasNode spec;
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    float alpha = 1.0f;
    float rotationDeg = 0.0f;
    float activeScale = 1.0f;
    CanvasRect screenRect{};
    bool isDragging = false;
    bool isHovered = false;
    bool isDropHighlight = false;
    bool isDropCompatible = false;
};

/**
 * Pure headless retained 2D canvas state (zero SDL dependency):
 * - Smooth eased tweens (`linear`, `ease_out`, `ease_in_out`) on position, size, alpha, rotation
 * - Mid-tween retargeting and `reducedMotion` instant snap
 * - Hover scaling and z-ordered hit testing
 * - Drag-and-drop with `dragGroup` / `acceptGroup` matching and snap-back cancel
 */
class RetainedCanvasState {
public:
    static float applyEasing(const std::string& easing, float t);

    void sync(
        const std::string& windowId,
        const std::vector<protocol::PluginWindowCanvasNode>& nodes,
        std::uint64_t nowMs,
        bool reducedMotion
    );

    std::vector<ResolvedCanvasNode> resolve(
        const CanvasViewport& vp,
        std::uint64_t nowMs,
        float pointerX,
        float pointerY,
        bool hasPointer
    ) const;

    bool onPointerDown(const std::string& windowId, const CanvasViewport& vp, std::uint64_t nowMs, float sx, float sy);
    void onPointerMove(const CanvasViewport& vp, float sx, float sy);
    std::optional<protocol::PluginActionPacket> onPointerUp(
        const std::string& windowId,
        const CanvasViewport& vp,
        std::uint64_t nowMs,
        float sx,
        float sy
    );

    bool isDragging() const { return dragActive_ && !dragNodeId_.empty(); }
    bool hasPointerCapture() const { return !pressedNodeId_.empty(); }
    const std::string& windowId() const { return windowId_; }
    void clear();

private:
    struct NodePose {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.0f;
        float h = 0.0f;
        float alpha = 1.0f;
        float rotationDeg = 0.0f;
    };

    struct NodeTrack {
        protocol::PluginWindowCanvasNode target;
        NodePose from{};
        std::uint64_t startMs = 0;
        std::uint64_t durationMs = 0;
        std::size_t order = 0;
    };

    NodePose evaluatePose(const NodeTrack& track, std::uint64_t nowMs) const;
    static NodePose poseOf(const protocol::PluginWindowCanvasNode& n);

    std::string windowId_;
    std::unordered_map<std::string, NodeTrack> tracks_;
    std::string pressedNodeId_;
    std::string dragNodeId_;
    std::string dragGroup_;
    bool dragActive_ = false;
    float downScreenX_ = 0.0f;
    float downScreenY_ = 0.0f;
    float pointerScreenX_ = 0.0f;
    float pointerScreenY_ = 0.0f;
    float dragOffsetCanvasX_ = 0.0f;
    float dragOffsetCanvasY_ = 0.0f;
};

} // namespace morgana::ui
