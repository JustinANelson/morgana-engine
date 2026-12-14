#pragma once

#include <algorithm>
#include <cmath>

namespace morgana::render {

/**
 * The tilted camera: a point of the flat (top-down) picture, in pixels, to the screen. The ground plane leans away from
 * the viewer around a pivot (the camera's focus): a point `u` pixels ahead of the pivot is shrunk by `k = 1 / (1 + t u / H)`
 * and its height by `c` as well, so the far side of the map gets smaller and closer together (a homography, so straight
 * lines stay straight). Supports an optional camera yaw [yawRad] around the pivot.
 */
struct TiltProjection {
    float t = 0.0f;           // how fast things shrink with distance
    float c = 1.0f;           // vertical squash of the ground
    float screenH = 1.0f;
    float flatPivotX = 0.0f, flatPivotY = 0.0f;     // the focus in the flat picture
    float screenPivotX = 0.0f, screenPivotY = 0.0f; // where it appears on screen
    float yawRad = 0.0f;
    float cosY = 1.0f;
    float sinY = 0.0f;

    void setYaw(float rad) {
        yawRad = rad;
        cosY = std::cos(rad);
        sinY = std::sin(rad);
    }

    /** Depth ahead of the pivot along the camera's forward axis (positive = further away). */
    float depthAt(float flatX, float flatY) const {
        return (flatX - flatPivotX) * sinY - (flatY - flatPivotY) * cosY;
    }

    /** Camera-space Y (increasing toward the viewer; back-to-front sort key). */
    float cameraYAt(float flatX, float flatY) const {
        return -depthAt(flatX, flatY);
    }

    float scaleAt(float flatX, float flatY) const {
        const float u = depthAt(flatX, flatY);
        return 1.0f / std::max(0.05f, 1.0f + t * u / screenH);
    }

    float scaleAt(float flatY) const {
        return scaleAt(flatPivotX, flatY);
    }

    void projectCamera(float rx, float ry, float& outX, float& outY) const {
        const float u = -ry;
        const float k = 1.0f / std::max(0.05f, 1.0f + t * u / screenH);
        outX = screenPivotX + rx * k;
        outY = screenPivotY - c * u * k;
    }

    void project(float flatX, float flatY, float& outX, float& outY) const {
        const float dx = flatX - flatPivotX;
        const float dy = flatY - flatPivotY;
        const float rx = dx * cosY + dy * sinY;
        const float ry = -dx * sinY + dy * cosY;
        projectCamera(rx, ry, outX, outY);
    }

    /**
     * An upright card standing on the ground line at flat [groundY], from flat x [left] to [right], covering the band
     * [bottom] to [top] pixels above the ground (unscaled): its screen rectangle. Upright things are not squashed by
     * [c], only scaled by depth, like the characters.
     */
    void uprightRect(float left, float right, float groundY, float bottom, float top,
                     float& outX, float& outY, float& outW, float& outH) const {
        float lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
        project(left, groundY, lx, ly);
        project(right, groundY, rx, ry);
        const float k = scaleAt(left, groundY);
        outX = lx;
        outW = rx - lx;
        outY = ly - top * k;
        outH = (top - bottom) * k;
    }

    /**
     * Billboarded upright card anchored at (centerFlatX, centerFlatY), spanning [offsetLeft, offsetRight] horizontally
     * in screen-aligned unscaled flat pixels around the anchor, and [bottom, top] vertically above the ground.
     */
    void billboardRect(float centerFlatX, float centerFlatY, float offsetLeft, float offsetRight, float bottom, float top,
                       float& outX, float& outY, float& outW, float& outH) const {
        float cx = 0.0f, cy = 0.0f;
        project(centerFlatX, centerFlatY, cx, cy);
        const float k = scaleAt(centerFlatX, centerFlatY);
        outX = cx + offsetLeft * k;
        outW = (offsetRight - offsetLeft) * k;
        outY = cy - top * k;
        outH = (top - bottom) * k;
    }

    /** Returns true if a vertical face at (flatX, flatY) with outward world normal (worldNx, worldNy) faces the camera. */
    bool faceVisible(float flatX, float flatY, float worldNx, float worldNy) const {
        const float dx = flatX - flatPivotX;
        const float dy = flatY - flatPivotY;
        const float rx = dx * cosY + dy * sinY;
        const float ry = -dx * sinY + dy * cosY;
        const float nrx = worldNx * cosY + worldNy * sinY;
        const float nry = -worldNx * sinY + worldNy * cosY;
        const float eyeRy = screenH / std::max(0.01f, t);
        return nrx * (-rx) + nry * (eyeRy - ry) > 0.0f;
    }

    /** The inverse of project: the flat point under a screen point; false above the horizon. */
    bool unproject(float screenX, float screenY, float& outX, float& outY) const {
        const float d = screenY - screenPivotY;
        const float den = c + t * d / screenH;
        if (den <= 0.01f) return false;
        const float u = -d / den;
        const float ry = -u;
        const float k = 1.0f / std::max(0.05f, 1.0f + t * u / screenH);
        const float rx = (screenX - screenPivotX) / k;
        outX = flatPivotX + rx * cosY - ry * sinY;
        outY = flatPivotY + rx * sinY + ry * cosY;
        return true;
    }
};

} // namespace morgana::render
