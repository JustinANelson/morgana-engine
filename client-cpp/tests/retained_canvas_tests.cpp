#include "core_tests_decls.hpp"
#include "ui/RetainedCanvas.hpp"

void testRetainedCanvas() {
    using namespace morgana::ui;
    using namespace morgana::protocol;

    // 1. CanvasViewport aspect-preserving letterboxing & round-trip mapping
    const CanvasViewport vp = CanvasViewport::fit(CanvasRect{0.0f, 0.0f, 800.0f, 600.0f}, 1000, 500);
    assert(std::abs(vp.scale - 0.8f) < 0.001f);
    assert(std::abs(vp.originX - 0.0f) < 0.001f);
    assert(std::abs(vp.originY - 100.0f) < 0.001f);
    float sx = 0.0f, sy = 0.0f, cx = 0.0f, cy = 0.0f;
    vp.toScreen(500.0f, 250.0f, sx, sy);
    assert(std::abs(sx - 400.0f) < 0.001f && std::abs(sy - 300.0f) < 0.001f);
    vp.toCanvas(sx, sy, cx, cy);
    assert(std::abs(cx - 500.0f) < 0.001f && std::abs(cy - 250.0f) < 0.001f);

    // 2. Easing functions
    assert(std::abs(RetainedCanvasState::applyEasing("linear", 0.5f) - 0.5f) < 0.001f);
    assert(RetainedCanvasState::applyEasing("ease_out", 0.5f) > 0.5f);
    assert(std::abs(RetainedCanvasState::applyEasing("ease_in_out", 0.5f) - 0.5f) < 0.001f);

    // 3. Tween interpolation, mid-tween retargeting, and reducedMotion instant snap
    RetainedCanvasState state;
    PluginWindowCanvasNode card;
    card.id = "c1";
    card.kind = "card";
    card.x = 100.0f;
    card.y = 100.0f;
    card.w = 100.0f;
    card.h = 150.0f;
    card.zIndex = 2;
    card.tweenMs = 200;
    card.easing = "linear";
    card.hoverScale = 1.2f;
    card.action = "inspect:c1";
    card.draggable = true;
    card.dragGroup = "spell";

    PluginWindowCanvasNode zone;
    zone.id = "z1";
    zone.kind = "drop_zone";
    zone.x = 500.0f;
    zone.y = 100.0f;
    zone.w = 200.0f;
    zone.h = 200.0f;
    zone.zIndex = 1;
    zone.dropTarget = true;
    zone.acceptGroup = "spell";
    zone.dropAction = "cast:z1";

    state.sync("script:deck", {zone, card}, 0, false);
    // Move c1 from x=100 to x=300 over 200ms
    card.x = 300.0f;
    state.sync("script:deck", {zone, card}, 1000, false);
    auto mid = state.resolve(vp, 1100, 0.0f, 0.0f, false);
    assert(mid.size() == 2);
    assert(mid[0].spec.id == "z1"); // zIndex 1
    assert(mid[1].spec.id == "c1"); // zIndex 2
    assert(std::abs(mid[1].x - 200.0f) < 0.5f);

    // reducedMotion snaps immediately
    card.x = 100.0f;
    state.sync("script:deck", {zone, card}, 1200, true);
    auto snapped = state.resolve(vp, 1200, 0.0f, 0.0f, false);
    assert(std::abs(snapped[1].x - 100.0f) < 0.01f);

    // Hover scaling expands centered screenRect
    float hx = 0.0f, hy = 0.0f;
    vp.toScreen(150.0f, 175.0f, hx, hy);
    auto hovered = state.resolve(vp, 1200, hx, hy, true);
    assert(hovered[1].isHovered && std::abs(hovered[1].activeScale - 1.2f) < 0.001f);

    // 4. Clean click fires node action with node_id
    assert(state.onPointerDown("script:deck", vp, 1300, hx, hy));
    auto clickPkt = state.onPointerUp("script:deck", vp, 1350, hx, hy);
    assert(clickPkt.has_value());
    assert(clickPkt->windowId == "script:deck");
    assert(clickPkt->buttonId == "inspect:c1");
    assert(clickPkt->values.at("node_id") == "c1");

    // 5. Drag-and-drop onto compatible drop_zone emits dropAction with drag_id/drop_id/drag_group
    float zx = 0.0f, zy = 0.0f;
    vp.toScreen(600.0f, 200.0f, zx, zy);
    assert(state.onPointerDown("script:deck", vp, 1400, hx, hy));
    state.onPointerMove(vp, zx, zy);
    assert(state.isDragging());
    auto dragView = state.resolve(vp, 1410, zx, zy, true);
    assert(dragView[0].isDropCompatible && dragView[0].isDropHighlight);
    assert(dragView[1].isDragging);
    auto dropPkt = state.onPointerUp("script:deck", vp, 1420, zx, zy);
    assert(dropPkt.has_value());
    assert(dropPkt->buttonId == "cast:z1");
    assert(dropPkt->values.at("drag_id") == "c1");
    assert(dropPkt->values.at("drop_id") == "z1");
    assert(dropPkt->values.at("drag_group") == "spell");

    // 6. Mismatched acceptGroup cancels cleanly
    zone.acceptGroup = "potion";
    state.sync("script:deck", {zone, card}, 1500, true);
    assert(state.onPointerDown("script:deck", vp, 1510, hx, hy));
    state.onPointerMove(vp, zx, zy);
    auto badDrop = state.onPointerUp("script:deck", vp, 1520, zx, zy);
    assert(!badDrop.has_value());

    // 7. Wire JSON decode for s_plugin_window canvas fields
    const auto decoded = decodeServerJson(R"({
        "pkt": "s_plugin_window",
        "window": {
            "id": "script:stage",
            "title": "Stage",
            "backdrop": "transparent",
            "canvasWidth": 1280,
            "canvasHeight": 720,
            "canvasNodes": [
                {"id": "bg", "kind": "picture", "picture": "pictures/bg.png", "w": 1280, "h": 720, "alpha": 0.85},
                {"id": "hero", "kind": "card", "x": 100, "y": 200, "draggable": true, "dragGroup": "unit", "tweenMs": 180}
            ]
        }
    })");
    assert(std::holds_alternative<PluginWindowPacket>(decoded));
    const auto& win = std::get<PluginWindowPacket>(decoded).window;
    assert(win.backdrop == "transparent");
    assert(win.canvasWidth == 1280 && win.canvasHeight == 720);
    assert(win.canvasNodes.size() == 2);
    assert(win.canvasNodes[0].picture == "pictures/bg.png");
    assert(win.canvasNodes[1].draggable && win.canvasNodes[1].dragGroup == "unit" && win.canvasNodes[1].tweenMs == 180);
}
