#include "state/CameraFxState.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace morgana::state {

void CameraFxState::parseHexRgb(const std::string& hex, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    if (hex.size() == 7 && hex[0] == '#') {
        char* end = nullptr;
        const unsigned long val = std::strtoul(hex.c_str() + 1, &end, 16);
        if (end && *end == '\0') {
            r = static_cast<std::uint8_t>((val >> 16) & 0xFFu);
            g = static_cast<std::uint8_t>((val >> 8) & 0xFFu);
            b = static_cast<std::uint8_t>(val & 0xFFu);
            return;
        }
    }
    r = 255; g = 255; b = 255;
}

void CameraFxState::clearFx() {
    fadeAlpha = 0.0f;
    fadeTarget = 0.0f;
    tintAlpha = 0.0f;
    tintRemainingSec = 0.0f;
    tintHold = false;
    letterboxFrac = 0.0f;
    letterboxTarget = 0.0f;
}

void CameraFxState::resetForMap(const std::string& defaultCameraMode, float startX, float startY) {
    mode = (defaultCameraMode == "free_pan") ? CameraMode::FREE : CameraMode::FOLLOW;
    targetX = startX;
    targetY = startY;
    targetEntityId.clear();
    overrideZoom = 0.0f;
    panX = startX;
    panY = startY;
    panInitialized = (mode == CameraMode::FREE);
    rail.clear();
    railIndex = 0;
    railElapsedSec = 0.0f;
}

void CameraFxState::applyScreenEffect(
    const protocol::ScreenEffectPacket& pkt,
    float& pendingShake,
    float& pendingFlashAlpha,
    std::uint8_t& pendingFlashR,
    std::uint8_t& pendingFlashG,
    std::uint8_t& pendingFlashB
) {
    std::uint8_t r = 255, g = 255, b = 255;
    parseHexRgb(pkt.colorHex, r, g, b);
    const float durSec = (pkt.durationTicks > 0) ? (static_cast<float>(pkt.durationTicks) * 0.05f) : 0.0f;
    const float alpha = std::clamp(pkt.alpha, 0.0f, 1.0f);
    const float intensity = std::clamp(pkt.intensity, 0.0f, 1.0f);

    if (pkt.kind == "flash") {
        if (alpha > pendingFlashAlpha) {
            pendingFlashAlpha = std::min(alpha, 0.35f);
            pendingFlashR = r;
            pendingFlashG = g;
            pendingFlashB = b;
        }
    } else if (pkt.kind == "shake") {
        pendingShake = std::max(pendingShake, 2.0f + intensity * 12.0f);
    } else if (pkt.kind == "fade_out") {
        fadeR = r; fadeG = g; fadeB = b;
        fadeTarget = alpha;
        fadeSpeed = (durSec > 0.01f) ? (std::max(0.05f, std::abs(fadeTarget - fadeAlpha)) / durSec) : 100.0f;
    } else if (pkt.kind == "fade_in") {
        fadeR = r; fadeG = g; fadeB = b;
        fadeTarget = 0.0f;
        fadeSpeed = (durSec > 0.01f) ? (std::max(0.05f, fadeAlpha) / durSec) : 100.0f;
    } else if (pkt.kind == "tint") {
        tintR = r; tintG = g; tintB = b;
        tintAlpha = alpha;
        tintHold = pkt.hold || durSec <= 0.0f;
        tintRemainingSec = durSec;
    } else if (pkt.kind == "letterbox") {
        letterboxTarget = pkt.hold ? (intensity * 0.18f) : ((intensity > 0.001f) ? (intensity * 0.18f) : 0.0f);
        letterboxSpeed = (durSec > 0.01f) ? (std::max(0.05f, std::abs(letterboxTarget - letterboxFrac)) / durSec) : 100.0f;
    } else if (pkt.kind == "clear") {
        clearFx();
    }
}

void CameraFxState::applyCameraCommand(const protocol::CameraCommandPacket& pkt, float currentX, float currentY) {
    if (pkt.mode == "reset" || pkt.mode == "follow") {
        mode = CameraMode::FOLLOW;
        targetEntityId.clear();
        rail.clear();
        railIndex = 0;
        railElapsedSec = 0.0f;
        if (pkt.mode == "reset") overrideZoom = 0.0f;
        else if (pkt.zoom > 0.0f) overrideZoom = std::clamp(pkt.zoom, 0.25f, 6.0f);
    } else if (pkt.mode == "point") {
        mode = CameraMode::POINT;
        targetX = pkt.tileX;
        targetY = pkt.tileY;
        targetEntityId.clear();
        rail.clear();
        if (pkt.zoom > 0.0f) overrideZoom = std::clamp(pkt.zoom, 0.25f, 6.0f);
    } else if (pkt.mode == "npc") {
        if (!pkt.targetEntityId.empty()) {
            mode = CameraMode::ENTITY;
            targetEntityId = pkt.targetEntityId;
            rail.clear();
            if (pkt.zoom > 0.0f) overrideZoom = std::clamp(pkt.zoom, 0.25f, 6.0f);
        } else {
            mode = CameraMode::FOLLOW;
            targetEntityId.clear();
        }
    } else if (pkt.mode == "rail") {
        if (!pkt.rail.empty()) {
            mode = CameraMode::RAIL;
            rail = pkt.rail;
            railIndex = 0;
            railElapsedSec = 0.0f;
            railStartX = currentX;
            railStartY = currentY;
            railStartZoom = overrideZoom;
            targetX = currentX;
            targetY = currentY;
        }
    } else if (pkt.mode == "free") {
        mode = CameraMode::FREE;
        panX = (pkt.tileX != 0.0f || pkt.tileY != 0.0f) ? pkt.tileX : currentX;
        panY = (pkt.tileX != 0.0f || pkt.tileY != 0.0f) ? pkt.tileY : currentY;
        panInitialized = true;
        rail.clear();
        if (pkt.zoom > 0.0f) overrideZoom = std::clamp(pkt.zoom, 0.25f, 6.0f);
    } else if (pkt.mode == "zoom") {
        overrideZoom = (pkt.zoom > 0.0f) ? std::clamp(pkt.zoom, 0.25f, 6.0f) : 0.0f;
    }
}

void CameraFxState::panBy(float dxTiles, float dyTiles, float mapW, float mapH) {
    panX += dxTiles;
    panY += dyTiles;
    if (mapW > 0.0f) panX = std::clamp(panX, 0.0f, mapW);
    if (mapH > 0.0f) panY = std::clamp(panY, 0.0f, mapH);
}

void CameraFxState::step(float dt, float mapW, float mapH) {
    if (dt <= 0.0f) return;
    if (fadeAlpha < fadeTarget) fadeAlpha = std::min(fadeTarget, fadeAlpha + fadeSpeed * dt);
    else if (fadeAlpha > fadeTarget) fadeAlpha = std::max(fadeTarget, fadeAlpha - fadeSpeed * dt);

    if (letterboxFrac < letterboxTarget) letterboxFrac = std::min(letterboxTarget, letterboxFrac + letterboxSpeed * dt);
    else if (letterboxFrac > letterboxTarget) letterboxFrac = std::max(letterboxTarget, letterboxFrac - letterboxSpeed * dt);

    if (!tintHold && tintAlpha > 0.0f) {
        tintRemainingSec -= dt;
        if (tintRemainingSec <= 0.0f) {
            tintAlpha = 0.0f;
            tintRemainingSec = 0.0f;
        }
    }

    if (mode == CameraMode::RAIL && !rail.empty()) {
        const auto& wp = rail[railIndex];
        const float segDur = std::max(0.05f, static_cast<float>(wp.durationTicks) * 0.05f);
        railElapsedSec += dt;
        const float t = std::clamp(railElapsedSec / segDur, 0.0f, 1.0f);
        targetX = railStartX + (wp.tileX - railStartX) * t;
        targetY = railStartY + (wp.tileY - railStartY) * t;
        if (wp.zoom > 0.0f && railStartZoom > 0.0f) {
            overrideZoom = railStartZoom + (wp.zoom - railStartZoom) * t;
        } else if (wp.zoom > 0.0f && t >= 1.0f) {
            overrideZoom = std::clamp(wp.zoom, 0.25f, 6.0f);
        }
        if (railElapsedSec >= segDur) {
            targetX = wp.tileX;
            targetY = wp.tileY;
            if (wp.zoom > 0.0f) overrideZoom = std::clamp(wp.zoom, 0.25f, 6.0f);
            railStartX = targetX;
            railStartY = targetY;
            railStartZoom = overrideZoom;
            railElapsedSec = 0.0f;
            if (railIndex + 1 < rail.size()) {
                ++railIndex;
            } else {
                mode = CameraMode::POINT;
                rail.clear();
            }
        }
    }

    if (mode == CameraMode::FREE && mapW > 0.0f && mapH > 0.0f) {
        panX = std::clamp(panX, 0.0f, mapW);
        panY = std::clamp(panY, 0.0f, mapH);
    }
}

} // namespace morgana::state
