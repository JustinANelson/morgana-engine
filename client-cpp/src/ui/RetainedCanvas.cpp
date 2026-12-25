#include "ui/RetainedCanvas.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace morgana::ui {

namespace {

constexpr float kDragStartThresholdPx = 4.0f;

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

bool groupsCompatible(const std::string& acceptGroup, const std::string& dragGroup) {
    return acceptGroup.empty() || acceptGroup == dragGroup;
}

} // namespace

CanvasViewport CanvasViewport::fit(const CanvasRect& area, int canvasWidth, int canvasHeight) {
    CanvasViewport vp;
    vp.canvasW = static_cast<float>(std::max(1, canvasWidth));
    vp.canvasH = static_cast<float>(std::max(1, canvasHeight));
    const float sx = std::max(0.01f, area.w) / vp.canvasW;
    const float sy = std::max(0.01f, area.h) / vp.canvasH;
    vp.scale = std::min(sx, sy);
    vp.originX = area.x + (area.w - vp.canvasW * vp.scale) * 0.5f;
    vp.originY = area.y + (area.h - vp.canvasH * vp.scale) * 0.5f;
    return vp;
}

void CanvasViewport::toScreen(float cx, float cy, float& outX, float& outY) const {
    outX = originX + cx * scale;
    outY = originY + cy * scale;
}

void CanvasViewport::toCanvas(float sx, float sy, float& outX, float& outY) const {
    const float inv = (scale > 0.0001f) ? (1.0f / scale) : 1.0f;
    outX = (sx - originX) * inv;
    outY = (sy - originY) * inv;
}

float RetainedCanvasState::applyEasing(const std::string& easing, float t) {
    const float u = std::clamp(t, 0.0f, 1.0f);
    if (easing == "linear") return u;
    if (easing == "ease_in_out") {
        return (u < 0.5f) ? (2.0f * u * u) : (1.0f - std::pow(-2.0f * u + 2.0f, 2.0f) * 0.5f);
    }
    // Default: ease_out cubic
    const float inv = 1.0f - u;
    return 1.0f - inv * inv * inv;
}

RetainedCanvasState::NodePose RetainedCanvasState::poseOf(const protocol::PluginWindowCanvasNode& n) {
    return NodePose{n.x, n.y, n.w, n.h, n.alpha, n.rotationDeg};
}

RetainedCanvasState::NodePose RetainedCanvasState::evaluatePose(const NodeTrack& track, std::uint64_t nowMs) const {
    const NodePose dst = poseOf(track.target);
    if (track.durationMs == 0 || nowMs >= track.startMs + track.durationMs) {
        return dst;
    }
    const float rawT = (nowMs <= track.startMs)
        ? 0.0f
        : static_cast<float>(nowMs - track.startMs) / static_cast<float>(track.durationMs);
    const float k = applyEasing(track.target.easing, rawT);
    return NodePose{
        lerp(track.from.x, dst.x, k),
        lerp(track.from.y, dst.y, k),
        lerp(track.from.w, dst.w, k),
        lerp(track.from.h, dst.h, k),
        lerp(track.from.alpha, dst.alpha, k),
        lerp(track.from.rotationDeg, dst.rotationDeg, k)
    };
}

void RetainedCanvasState::sync(
    const std::string& windowId,
    const std::vector<protocol::PluginWindowCanvasNode>& nodes,
    std::uint64_t nowMs,
    bool reducedMotion
) {
    if (windowId != windowId_) {
        clear();
        windowId_ = windowId;
    }

    std::unordered_set<std::string> alive;
    alive.reserve(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& n = nodes[i];
        if (n.id.empty()) continue;
        alive.insert(n.id);
        auto it = tracks_.find(n.id);
        if (it == tracks_.end()) {
            NodeTrack track;
            track.target = n;
            track.from = poseOf(n);
            track.startMs = nowMs;
            track.durationMs = 0;
            track.order = i;
            tracks_.emplace(n.id, std::move(track));
        } else {
            const NodePose cur = evaluatePose(it->second, nowMs);
            it->second.from = cur;
            it->second.target = n;
            it->second.startMs = nowMs;
            it->second.durationMs = (reducedMotion || n.tweenMs <= 0) ? 0ULL : static_cast<std::uint64_t>(n.tweenMs);
            it->second.order = i;
        }
    }

    for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (alive.find(it->first) == alive.end()) it = tracks_.erase(it);
        else ++it;
    }
    if (!dragNodeId_.empty() && alive.find(dragNodeId_) == alive.end()) {
        dragNodeId_.clear();
        dragGroup_.clear();
        pressedNodeId_.clear();
        dragActive_ = false;
    }
}

std::vector<ResolvedCanvasNode> RetainedCanvasState::resolve(
    const CanvasViewport& vp,
    std::uint64_t nowMs,
    float pointerX,
    float pointerY,
    bool hasPointer
) const {
    std::vector<std::pair<std::size_t, ResolvedCanvasNode>> ordered;
    ordered.reserve(tracks_.size());

    const bool draggingNow = dragActive_ && !dragNodeId_.empty();
    for (const auto& [id, track] : tracks_) {
        NodePose p = evaluatePose(track, nowMs);
        ResolvedCanvasNode out;
        out.spec = track.target;
        out.isDragging = draggingNow && (id == dragNodeId_);
        if (out.isDragging) {
            float curCx = 0.0f, curCy = 0.0f;
            vp.toCanvas(pointerX, pointerY, curCx, curCy);
            p.x = curCx - dragOffsetCanvasX_;
            p.y = curCy - dragOffsetCanvasY_;
        }
        out.x = p.x;
        out.y = p.y;
        out.w = p.w;
        out.h = p.h;
        out.alpha = std::clamp(p.alpha, 0.0f, 1.0f);
        out.rotationDeg = p.rotationDeg;

        float sx = 0.0f, sy = 0.0f;
        vp.toScreen(p.x, p.y, sx, sy);
        const float sw = p.w * vp.scale;
        const float sh = p.h * vp.scale;
        out.screenRect = CanvasRect{sx, sy, sw, sh};

        if (draggingNow && id != dragNodeId_ && track.target.enabled && track.target.dropTarget &&
            groupsCompatible(track.target.acceptGroup, dragGroup_)) {
            out.isDropCompatible = true;
            if (hasPointer && out.screenRect.contains(pointerX, pointerY)) {
                out.isDropHighlight = true;
            }
        }
        if (hasPointer && track.target.enabled && out.screenRect.contains(pointerX, pointerY)) {
            out.isHovered = true;
        }
        ordered.emplace_back(track.order, std::move(out));
    }

    std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        if (a.second.isDragging != b.second.isDragging) return !a.second.isDragging;
        if (a.second.spec.zIndex != b.second.spec.zIndex) return a.second.spec.zIndex < b.second.spec.zIndex;
        return a.first < b.first;
    });

    // Only the top-most hovered interactive node gets hoverScale.
    bool assignedHover = false;
    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
        auto& rn = it->second;
        if (!assignedHover && rn.isHovered && (rn.spec.draggable || !rn.spec.action.empty())) {
            assignedHover = true;
            if (!rn.isDragging && std::abs(rn.spec.hoverScale - 1.0f) > 0.001f) {
                rn.activeScale = rn.spec.hoverScale;
                const float nw = rn.screenRect.w * rn.activeScale;
                const float nh = rn.screenRect.h * rn.activeScale;
                rn.screenRect.x -= (nw - rn.screenRect.w) * 0.5f;
                rn.screenRect.y -= (nh - rn.screenRect.h) * 0.5f;
                rn.screenRect.w = nw;
                rn.screenRect.h = nh;
            }
        } else {
            rn.isHovered = false;
        }
    }

    std::vector<ResolvedCanvasNode> result;
    result.reserve(ordered.size());
    for (auto& pair : ordered) result.push_back(std::move(pair.second));
    return result;
}

bool RetainedCanvasState::onPointerDown(
    const std::string& windowId,
    const CanvasViewport& vp,
    std::uint64_t nowMs,
    float sx,
    float sy
) {
    if (windowId != windowId_) return false;
    pointerScreenX_ = sx;
    pointerScreenY_ = sy;
    downScreenX_ = sx;
    downScreenY_ = sy;
    pressedNodeId_.clear();
    dragNodeId_.clear();
    dragGroup_.clear();
    dragActive_ = false;

    const auto resolved = resolve(vp, nowMs, sx, sy, true);
    for (auto it = resolved.rbegin(); it != resolved.rend(); ++it) {
        const auto& rn = *it;
        if (!rn.spec.enabled) continue;
        if (!rn.screenRect.contains(sx, sy)) continue;
        if (!rn.spec.draggable && rn.spec.action.empty()) continue;

        pressedNodeId_ = rn.spec.id;
        if (rn.spec.draggable) {
            dragNodeId_ = rn.spec.id;
            dragGroup_ = rn.spec.dragGroup;
            float cx = 0.0f, cy = 0.0f;
            vp.toCanvas(sx, sy, cx, cy);
            dragOffsetCanvasX_ = cx - rn.x;
            dragOffsetCanvasY_ = cy - rn.y;
        }
        return true;
    }
    return false;
}

void RetainedCanvasState::onPointerMove(const CanvasViewport&, float sx, float sy) {
    pointerScreenX_ = sx;
    pointerScreenY_ = sy;
    if (!dragNodeId_.empty() && !dragActive_) {
        const float dx = sx - downScreenX_;
        const float dy = sy - downScreenY_;
        if (std::hypot(dx, dy) >= kDragStartThresholdPx) {
            dragActive_ = true;
        }
    }
}

std::optional<protocol::PluginActionPacket> RetainedCanvasState::onPointerUp(
    const std::string& windowId,
    const CanvasViewport& vp,
    std::uint64_t nowMs,
    float sx,
    float sy
) {
    if (windowId != windowId_ || pressedNodeId_.empty()) {
        pressedNodeId_.clear();
        dragNodeId_.clear();
        dragGroup_.clear();
        dragActive_ = false;
        return std::nullopt;
    }

    pointerScreenX_ = sx;
    pointerScreenY_ = sy;
    const std::string pressed = pressedNodeId_;
    const std::string draggedId = dragNodeId_;
    const std::string draggedGroup = dragGroup_;
    const bool wasDragging = dragActive_ && !draggedId.empty();

    std::optional<protocol::PluginActionPacket> packet;
    if (wasDragging) {
        const auto resolved = resolve(vp, nowMs, sx, sy, true);
        for (auto it = resolved.rbegin(); it != resolved.rend(); ++it) {
            const auto& rn = *it;
            if (rn.spec.id == draggedId || !rn.spec.enabled || !rn.spec.dropTarget) continue;
            if (!rn.screenRect.contains(sx, sy)) continue;
            if (!groupsCompatible(rn.spec.acceptGroup, draggedGroup)) continue;
            if (!rn.spec.dropAction.empty()) {
                protocol::PluginActionPacket pkt;
                pkt.windowId = windowId_;
                pkt.buttonId = rn.spec.dropAction;
                pkt.values = {
                    {"drag_id", draggedId},
                    {"drop_id", rn.spec.id},
                    {"drag_group", draggedGroup}
                };
                packet = std::move(pkt);
            }
            break;
        }
    } else {
        auto it = tracks_.find(pressed);
        if (it != tracks_.end() && it->second.target.enabled && !it->second.target.action.empty()) {
            const NodePose p = evaluatePose(it->second, nowMs);
            float rx = 0.0f, ry = 0.0f;
            vp.toScreen(p.x, p.y, rx, ry);
            const CanvasRect r{rx, ry, p.w * vp.scale, p.h * vp.scale};
            if (r.contains(sx, sy)) {
                protocol::PluginActionPacket pkt;
                pkt.windowId = windowId_;
                pkt.buttonId = it->second.target.action;
                pkt.values = {{"node_id", it->second.target.id}};
                packet = std::move(pkt);
            }
        }
    }

    pressedNodeId_.clear();
    dragNodeId_.clear();
    dragGroup_.clear();
    dragActive_ = false;
    return packet;
}

void RetainedCanvasState::clear() {
    windowId_.clear();
    tracks_.clear();
    pressedNodeId_.clear();
    dragNodeId_.clear();
    dragGroup_.clear();
    dragActive_ = false;
}

} // namespace morgana::ui
