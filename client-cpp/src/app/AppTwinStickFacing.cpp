#include "app/AppContext.hpp"
#include "core/CameraYawFollow.hpp"

// Where a twin-stick character faces: at the aim while there is one, else where it walks.

// The pointer aims whenever the mouse is in use, so the character turns to it without having to fire. (Sticks turn it
// where they are read.)
void AppContext::faceMouseAim(float mouseWx, float mouseWy) {
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    faceToward(mouseWx / ts - 0.5f, mouseWy / ts - 0.5f);
}

// Once the player lets go of a turned camera it settles on the game's nearest step (`ui.cameraYawSnapDeg`).
void AppContext::settleCameraYaw(float dt) {
    constexpr float kLetGoSeconds = 0.18f;
    if (yawOverrideRad.has_value()) {
        cameraYawTargetRad = *yawOverrideRad;
        return;
    }
    const bool held = rmbCamDragging || mmbCamDragging || touchCamActive || actionCamEnabled || lockOnCamEnabled;
    if (held || cameraYawTargetRad != cameraYawRestRad || game.ui.cameraYawFollow != "none") {
        cameraYawRestRad = cameraYawTargetRad;
        cameraYawRestS = 0.0f;
        return;
    }
    cameraYawRestS += dt;
    if (cameraYawRestS < kLetGoSeconds) return;
    cameraYawTargetRad = core::snappedYaw(cameraYawTargetRad, game.defaultCameraYawRad, game.cameraYawSnapRad);
    cameraYawRestRad = cameraYawTargetRad;
}

// A walking step in this direction: it turns the character only when no aim holds the facing.
void AppContext::faceStep(protocol::Direction step, std::uint64_t nowMs) {
    lastStepDir = step;
    if (!game.ui.twinStickAim || !twinStick.holdsFacing(nowMs)) localDir = step;
}

// Twin-stick desktop aiming: arrow keys produce an 8-direction aim & auto-fire vector.
void AppContext::applyArrowAim(const bool* keys, std::uint64_t nowMs, bool canFireNow, bool& hasAutoYawAimStick, float& autoYawAimStickX, float& autoYawAimStickY) {
    const auto arrow = core::computeArrowAimVector(
        keys[SDL_SCANCODE_LEFT], keys[SDL_SCANCODE_RIGHT], keys[SDL_SCANCODE_UP], keys[SDL_SCANCODE_DOWN]
    );
    if (!arrow.active) return;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const auto aimDir = core::rotateStickByCameraYaw(arrow.x, arrow.y, cameraTilt != 0 ? cameraYawRad : 0.0f);
    const float aimWx = (localTileX + 0.5f) * ts + aimDir.x * ts * 4.5f;
    const float aimWy = (localTileY + 0.5f) * ts + aimDir.y * ts * 4.5f;
    rightStickAimActive = true;
    rightStickAimWx = aimWx;
    rightStickAimWy = aimWy;
    twinStick.recordAimDirection(aimDir.x, aimDir.y, aimWx, aimWy, nowMs);
    hasAutoYawAimStick = true;
    autoYawAimStickX = arrow.x;
    autoYawAimStickY = arrow.y;
    faceToward(localTileX + aimDir.x, localTileY + aimDir.y);
    twinStick.firing = true;
    if (canFireNow) triggerAttack(nowMs, &aimWx, &aimWy);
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
