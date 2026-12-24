#pragma once

#include "protocol/ServerPackets.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace morgana::state {

enum class CameraMode : unsigned char {
    FOLLOW = 0,
    POINT = 1,
    ENTITY = 2,
    RAIL = 3,
    FREE = 4
};

/**
 * Pure headless camera mode (free-pan, scripted target/rail, zoom override)
 * and screen-effect state (fade, tint, letterbox). Flash and shake reuse
 * WorldState's existing pendingFlash / pendingShake channels so reducedMotion
 * stays consistent everywhere.
 */
struct CameraFxState {
    CameraMode mode = CameraMode::FOLLOW;
    float targetX = 0.0f;
    float targetY = 0.0f;
    std::string targetEntityId;
    float overrideZoom = 0.0f; // 0 = player zoom; >0 = multiplier override
    float panX = 0.0f;
    float panY = 0.0f;
    bool panInitialized = false;

    std::vector<protocol::CameraWaypoint> rail;
    std::size_t railIndex = 0;
    float railElapsedSec = 0.0f;
    float railStartX = 0.0f;
    float railStartY = 0.0f;
    float railStartZoom = 0.0f;

    float fadeAlpha = 0.0f;
    float fadeTarget = 0.0f;
    float fadeSpeed = 1.0f;
    std::uint8_t fadeR = 0;
    std::uint8_t fadeG = 0;
    std::uint8_t fadeB = 0;

    float tintAlpha = 0.0f;
    float tintRemainingSec = 0.0f;
    bool tintHold = false;
    std::uint8_t tintR = 255;
    std::uint8_t tintG = 255;
    std::uint8_t tintB = 255;

    float letterboxFrac = 0.0f;
    float letterboxTarget = 0.0f;
    float letterboxSpeed = 1.5f;

    static void parseHexRgb(const std::string& hex, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b);

    void clearFx();
    void resetForMap(const std::string& defaultCameraMode, float startX, float startY);
    void applyScreenEffect(
        const protocol::ScreenEffectPacket& pkt,
        float& pendingShake,
        float& pendingFlashAlpha,
        std::uint8_t& pendingFlashR,
        std::uint8_t& pendingFlashG,
        std::uint8_t& pendingFlashB
    );
    void applyCameraCommand(const protocol::CameraCommandPacket& pkt, float currentX, float currentY);
    void panBy(float dxTiles, float dyTiles, float mapW, float mapH);
    void step(float dt, float mapW = 0.0f, float mapH = 0.0f);
    bool hasOverlay() const { return tintAlpha > 0.004f || fadeAlpha > 0.004f || letterboxFrac > 0.004f; }
};

} // namespace morgana::state
