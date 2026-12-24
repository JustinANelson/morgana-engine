#include "ui/TouchControlsLayout.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::ui {

TouchLayout computeTouchLayout(const TouchLayoutInput& in) {
    TouchLayout out;
    const float sw = std::max(1.0f, in.screenW);
    const float sh = std::max(1.0f, in.screenH);
    const float safeTop = std::max(0.0f, in.safeTop);
    const float safeRight = std::max(0.0f, in.safeRight);
    const float safeBottom = std::max(0.0f, in.safeBottom);

    const float leftInset = std::max(14.0f, in.safeLeft);
    const float cmdTop = std::max(108.0f, safeTop + 108.0f);
    const float cmdR = 24.0f;
    out.cmdToggle = TouchCircle{leftInset + cmdR, cmdTop + cmdR, cmdR, in.cmdCount > 0};

    const float joyTop = std::max(164.0f, safeTop + 164.0f);
    out.joyArea = TouchRect{0.0f, joyTop, sw * 0.42f, std::max(0.0f, sh - joyTop)};
    out.camJoyArea = TouchRect{sw * 0.58f, joyTop, sw * 0.42f, std::max(0.0f, sh - joyTop)};

    const float menuW = 58.0f;
    const float menuH = 28.0f;
    const float topInset = std::max(10.0f, safeTop);
    const float rightInset = std::max(10.0f, safeRight);
    out.menuBtn = TouchRect{
        sw - rightInset - menuW,
        in.portraitLayout ? (topInset + 110.0f) : topInset,
        menuW,
        menuH
    };

    if (!in.showMenuButton) out.menuBtn = TouchRect{sw - rightInset, topInset, 0.0f, 0.0f};
    if (!in.showMoveStick) out.joyArea = TouchRect{};

    const float anchorR = sw - std::max(10.0f, safeRight);
    const float anchorB = sh - std::max(14.0f, safeBottom);
    auto circleFromRB = [&](float right, float bottom, float diameter, bool visible) -> TouchCircle {
        const float r = diameter * 0.5f;
        return TouchCircle{anchorR - right - r, anchorB - bottom - r, r, visible};
    };

    out.atk = circleFromRB(10.0f, 10.0f, 80.0f, in.combatMap);
    out.skills[0] = circleFromRB(110.0f, 12.0f, 48.0f, in.combatMap && in.skillVisible[0]);
    out.skills[1] = circleFromRB(102.0f, 74.0f, 48.0f, in.combatMap && in.skillVisible[1]);
    out.skills[2] = circleFromRB(60.0f, 118.0f, 48.0f, in.combatMap && in.skillVisible[2]);
    out.skills[3] = circleFromRB(8.0f, 122.0f, 48.0f, in.combatMap && in.skillVisible[3]);
    out.skills[4] = circleFromRB(172.0f, 18.0f, 46.0f, in.combatMap && in.skillVisible[4]);

    const bool showCtx = (in.contextAction != "idle");
    if (in.combatMap) {
        out.context = circleFromRB(176.0f, 82.0f, 52.0f, showCtx);
    } else {
        out.context = circleFromRB(18.0f, 18.0f, 72.0f, showCtx);
    }
    out.potion = circleFromRB(100.0f, 146.0f, 52.0f, in.combatMap && in.hasPotion);
    out.potion2 = circleFromRB(160.0f, 146.0f, 52.0f, in.combatMap && in.hasPotion2);

    if (in.cmdCount > 0 && in.cmdWheelOpen) {
        static constexpr float kDx[6] = { 58.0f, 112.0f, 166.0f, 58.0f, 112.0f, 166.0f };
        static constexpr float kDy[6] = {  0.0f,   0.0f,   0.0f, 54.0f,  54.0f,  54.0f };
        const float sliceR = 22.0f;
        for (int i = 0; i < std::min(in.cmdCount, TouchLayout::kMaxCommands); ++i) {
            const float sx = std::clamp(out.cmdToggle.cx + kDx[i], sliceR + 8.0f, sw - sliceR - 8.0f);
            const float sy = std::clamp(out.cmdToggle.cy + kDy[i], sliceR + 8.0f, sh - sliceR - 8.0f);
            out.cmdSlices[static_cast<std::size_t>(i)] = TouchCircle{sx, sy, sliceR, true};
        }
    }

    return out;
}

TouchMenuDrawerLayout computeTouchMenuDrawer(
    const TouchLayout& layout,
    float screenH,
    const std::vector<TouchMenuRow>& rows
) {
    TouchMenuDrawerLayout out;
    out.twoColumns = (screenH <= 560.0f);
    const float panelW = out.twoColumns ? 304.0f : 196.0f;
    const float rowH = out.twoColumns ? 34.0f : 38.0f;
    const float headerH = 20.0f;
    const float padX = 6.0f;
    const float padY = 8.0f;
    const float gap = 4.0f;
    const float innerW = panelW - 2.0f * padX;
    const float colW = out.twoColumns ? (innerW - gap) * 0.5f : innerW;

    out.rowRects.resize(rows.size());
    float curY = padY;
    int col = 0;

    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].isHeader) {
            if (out.twoColumns && col != 0) {
                curY += rowH + gap;
                col = 0;
            }
            out.rowRects[i] = TouchRect{padX, curY, innerW, headerH};
            curY += headerH + gap;
        } else if (out.twoColumns) {
            const float rx = padX + static_cast<float>(col) * (colW + gap);
            out.rowRects[i] = TouchRect{rx, curY, colW, rowH};
            if (col == 1) {
                curY += rowH + gap;
                col = 0;
            } else {
                col = 1;
            }
        } else {
            out.rowRects[i] = TouchRect{padX, curY, colW, rowH};
            curY += rowH + gap;
        }
    }
    if (out.twoColumns && col != 0) {
        curY += rowH + gap;
    }

    const float totalH = (rows.empty() ? padY * 2.0f : (curY - gap + padY));
    const float maxH = std::max(120.0f, screenH - 20.0f);
    const float panelH = std::min(totalH, maxH);
    const float panelX = std::max(8.0f, layout.menuBtn.x + layout.menuBtn.w - panelW);
    const float maxPanelY = std::max(8.0f, screenH - panelH - 8.0f);
    const float panelY = std::clamp(layout.menuBtn.y + layout.menuBtn.h + 4.0f, 8.0f, maxPanelY);

    out.panel = TouchRect{panelX, panelY, panelW, panelH};
    for (auto& rr : out.rowRects) {
        rr.x += panelX;
        rr.y += panelY;
    }
    return out;
}

TouchButtonId TouchControlState::hitTestButton(const TouchLayout& layout, float x, float y) const {
    if (layout.menuBtn.contains(x, y)) return TouchButtonId::MenuBtn;
    if (layout.atk.contains(x, y)) return TouchButtonId::Atk;
    if (layout.skills[0].contains(x, y)) return TouchButtonId::Skill1;
    if (layout.skills[1].contains(x, y)) return TouchButtonId::Skill2;
    if (layout.skills[2].contains(x, y)) return TouchButtonId::Skill3;
    if (layout.skills[3].contains(x, y)) return TouchButtonId::Skill4;
    if (layout.skills[4].contains(x, y)) return TouchButtonId::Skill5;
    if (layout.context.contains(x, y)) return TouchButtonId::Context;
    if (layout.potion.contains(x, y)) return TouchButtonId::Potion;
    if (layout.potion2.contains(x, y)) return TouchButtonId::Potion2;
    for (int i = 0; i < TouchLayout::kMaxCommands; ++i) {
        if (layout.cmdSlices[static_cast<std::size_t>(i)].contains(x, y)) {
            return static_cast<TouchButtonId>(static_cast<int>(TouchButtonId::CmdSlice) + i);
        }
    }
    if (layout.cmdToggle.contains(x, y)) return TouchButtonId::CmdToggle;
    return TouchButtonId::None;
}

bool TouchControlState::inJoyArea(const TouchLayout& layout, float x, float y) const {
    return layout.joyArea.contains(x, y);
}

bool TouchControlState::inCamJoyArea(const TouchLayout& layout, float x, float y) const {
    return layout.camJoyArea.contains(x, y);
}

void TouchControlState::startJoystick(std::int64_t fingerId, float x, float y) {
    joyActive = true;
    joyFingerId = fingerId;
    joyOriginX = x;
    joyOriginY = y;
    updateJoystick(x, y);
}

void TouchControlState::updateJoystick(float x, float y) {
    if (!joyActive) return;
    float dx = x - joyOriginX;
    float dy = y - joyOriginY;
    const float dist = std::hypot(dx, dy);
    if (dist > TouchLayout::kJoyMaxRadius && dist > 0.0f) {
        dx = (dx / dist) * TouchLayout::kJoyMaxRadius;
        dy = (dy / dist) * TouchLayout::kJoyMaxRadius;
    }
    knobOffsetX = dx;
    knobOffsetY = dy;
    float nx = dx / TouchLayout::kJoyMaxRadius;
    float ny = dy / TouchLayout::kJoyMaxRadius;
    if (std::hypot(nx, ny) < TouchLayout::kJoyDeadzone) {
        nx = 0.0f;
        ny = 0.0f;
    }
    moveX = std::clamp(nx, -1.0f, 1.0f);
    moveY = std::clamp(ny, -1.0f, 1.0f);
}

void TouchControlState::resetJoystick() {
    joyActive = false;
    joyFingerId = -1;
    joyOriginX = 0.0f;
    joyOriginY = 0.0f;
    knobOffsetX = 0.0f;
    knobOffsetY = 0.0f;
    moveX = 0.0f;
    moveY = 0.0f;
}

void TouchControlState::beginCamJoystick(std::int64_t fingerId, float x, float y) {
    camJoyPending = true;
    camJoyActive = false;
    camJoyFingerId = fingerId;
    camJoyOriginX = camLastX = x;
    camJoyOriginY = camLastY = y;
    camDeltaX = 0.0f;
    camDeltaY = 0.0f;
}

void TouchControlState::updateCamJoystick(float x, float y) {
    if (!camJoyPending && !camJoyActive) return;
    if (camJoyPending) {
        if (std::hypot(x - camJoyOriginX, y - camJoyOriginY) < TouchLayout::kCamJoyEngageDist) {
            camDeltaX = 0.0f;
            camDeltaY = 0.0f;
            return;
        }
        camJoyPending = false;
        camJoyActive = true;
        camDeltaX = x - camJoyOriginX;
        camDeltaY = y - camJoyOriginY;
        camLastX = x;
        camLastY = y;
        return;
    }
    camDeltaX = x - camLastX;
    camDeltaY = y - camLastY;
    camLastX = x;
    camLastY = y;
}

void TouchControlState::resetCamJoystick() {
    camJoyPending = false;
    camJoyActive = false;
    camJoyFingerId = -1;
    camJoyOriginX = 0.0f;
    camJoyOriginY = 0.0f;
    camLastX = 0.0f;
    camLastY = 0.0f;
    camDeltaX = 0.0f;
    camDeltaY = 0.0f;
}

void TouchControlState::startAtkHold(std::int64_t fingerId, std::uint64_t nowMs) {
    atkHeld = true;
    atkFingerId = fingerId;
    nextAtkRepeatMs = nowMs + TouchLayout::kAtkRepeatMs;
}

bool TouchControlState::shouldRepeatAttack(std::uint64_t nowMs) {
    if (!atkHeld || nowMs < nextAtkRepeatMs) return false;
    nextAtkRepeatMs = nowMs + TouchLayout::kAtkRepeatMs;
    return true;
}

void TouchControlState::stopAtkHold() {
    atkHeld = false;
    atkFingerId = -1;
    nextAtkRepeatMs = 0;
}

void TouchControlState::resetAll() {
    resetJoystick();
    resetCamJoystick();
    stopAtkHold();
    menuOpen = false;
    cmdWheelOpen = false;
}

} // namespace morgana::ui
