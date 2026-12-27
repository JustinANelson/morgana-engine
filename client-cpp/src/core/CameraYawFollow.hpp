#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace morgana::core {

struct Vec2f {
    float x = 0.0f;
    float y = 0.0f;
};

/** Rotates a screen-relative stick/input vector into world space matching the tilted camera's yaw. */
inline Vec2f rotateStickByCameraYaw(float sx, float sy, float cameraYawRad) {
    if (std::abs(cameraYawRad) <= 0.0001f) {
        return {sx, sy};
    }
    const float c = std::cos(cameraYawRad);
    const float s = std::sin(cameraYawRad);
    return {sx * c - sy * s, sx * s + sy * c};
}

/** Wraps an angle in radians into [-pi, pi]. */
inline float wrapAngleRad(float a) {
    return std::atan2(std::sin(a), std::cos(a));
}

struct AutoYawInput {
    std::string mode;
    float cameraYawRad = 0.0f;
    float followSpeedRadPerSec = 1.8f;
    float dt = 0.0f;
    bool hasAimStick = false;
    float aimStickX = 0.0f;
    float aimStickY = 0.0f;
    bool hasAimWorld = false;
    float aimWorldDx = 0.0f;
    float aimWorldDy = 0.0f;
    bool hasMoveInput = false;
    float moveInputX = 0.0f;
    float moveInputY = 0.0f;
};

/** The multiple of [stepRad] from [openRad] nearest to [yawRad]; [yawRad] itself when there is no step. */
inline float snappedYaw(float yawRad, float openRad, float stepRad) {
    return stepRad > 0.0001f ? openRad + std::round((yawRad - openRad) / stepRad) * stepRad : yawRad;
}

/**
 * Computes the incremental camera yaw delta (radians) for automatic camera yaw following in tilted/steep views.
 * Modes: `none`, `move`, `aim`, or `hybrid` (aim while firing/aiming, otherwise follow movement).
 */
inline float computeAutoYawDelta(const AutoYawInput& in) {
    if (in.mode == "none" || in.dt <= 0.0f || in.followSpeedRadPerSec <= 0.0f) {
        return 0.0f;
    }
    const bool useAim = (in.mode == "aim" || in.mode == "hybrid");
    const bool useMove = (in.mode == "move" || in.mode == "hybrid");

    if (useAim) {
        if (in.hasAimStick && std::hypot(in.aimStickX, in.aimStickY) > 0.01f) {
            const float rel = std::atan2(in.aimStickX, -in.aimStickY);
            if (std::abs(rel) < 0.28f || std::abs(rel) > 2.65f) {
                return 0.0f;
            }
            const float dir = (rel >= 0.0f) ? 1.0f : -1.0f;
            const float mag = std::clamp((std::abs(rel) - 0.28f) / 1.2f, 0.0f, 1.0f);
            return dir * mag * in.followSpeedRadPerSec * in.dt;
        }
        if (in.hasAimWorld && std::hypot(in.aimWorldDx, in.aimWorldDy) > 0.25f) {
            const float desired = std::atan2(in.aimWorldDx, -in.aimWorldDy);
            const float diff = wrapAngleRad(desired - in.cameraYawRad);
            if (std::abs(diff) < 0.18f) {
                return 0.0f;
            }
            const float maxStep = in.followSpeedRadPerSec * in.dt;
            return std::clamp(diff * std::clamp(in.dt * 2.5f, 0.0f, 1.0f), -maxStep, maxStep);
        }
    }

    if (useMove && in.hasMoveInput && std::hypot(in.moveInputX, in.moveInputY) > 0.1f) {
        const float rel = std::atan2(in.moveInputX, -in.moveInputY);
        if (std::abs(rel) < 0.22f || std::abs(rel) > 2.55f) {
            return 0.0f;
        }
        return std::sin(rel) * (in.followSpeedRadPerSec * 0.75f) * in.dt;
    }

    return 0.0f;
}

} // namespace morgana::core
