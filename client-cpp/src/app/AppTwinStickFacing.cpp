#include "app/AppContext.hpp"

// Where a twin-stick character faces: at the aim while there is one, else where it walks.

// The pointer aims whenever the mouse is in use, so the character turns to it without having to fire. (Sticks turn it
// where they are read.)
void AppContext::faceMouseAim(float mouseWx, float mouseWy) {
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    faceToward(mouseWx / ts - 0.5f, mouseWy / ts - 0.5f);
}

// A walking step in this direction: it turns the character only when no aim holds the facing.
void AppContext::faceStep(protocol::Direction step, std::uint64_t nowMs) {
    lastStepDir = step;
    if (!game.ui.twinStickAim || !twinStick.holdsFacing(nowMs)) localDir = step;
}

// Steps carry the facing with them; a character that turns on the spot has to say so, or others see it look away.
void AppContext::sendIdleFacing(std::uint64_t nowMs) {
    if (!game.ui.twinStickAim) return;
    if (localMoving) {
        sentFacing = localDir;
        return;
    }
    if (localDir == sentFacing || nowMs < nextFacingSendMs) return;
    sentFacing = localDir;
    nextFacingSendMs = nowMs + 120ULL;
    ws.sendText(protocol::encodeClientJson(protocol::FaceDirectionPacket{localDir}));
}

// Interact uses the tile in front: the one the character walked up to, not the one the pointer happens to be at.
void AppContext::faceStepForInteract() {
    if (!game.ui.twinStickAim || localDir == lastStepDir) return;
    localDir = sentFacing = lastStepDir;
    ws.sendText(protocol::encodeClientJson(protocol::FaceDirectionPacket{localDir}));
}
