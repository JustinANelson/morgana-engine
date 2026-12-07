#pragma once

#include <algorithm>

namespace morgana::render {

/**
 * The tilted camera: a point of the flat (top-down) picture, in pixels, to the screen. The ground plane leans away from
 * the viewer around a pivot (the camera's focus): a point `u` pixels above the pivot is shrunk by `k = 1 / (1 + t u / H)`
 * and its height by `c` as well, so the far side of the map gets smaller and closer together (a homography, so straight
 * lines stay straight).
 */
struct TiltProjection {
    float t = 0.0f;           // how fast things shrink with distance
    float c = 1.0f;           // vertical squash of the ground
    float screenH = 1.0f;
    float flatPivotX = 0.0f, flatPivotY = 0.0f;     // the focus in the flat picture
    float screenPivotX = 0.0f, screenPivotY = 0.0f; // where it appears on screen

    float scaleAt(float flatY) const {
        const float u = flatPivotY - flatY;
        return 1.0f / std::max(0.05f, 1.0f + t * u / screenH);
    }
    void project(float flatX, float flatY, float& outX, float& outY) const {
        const float u = flatPivotY - flatY;
        const float k = scaleAt(flatY);
        outX = screenPivotX + (flatX - flatPivotX) * k;
        outY = screenPivotY - c * u * k;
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
        const float k = scaleAt(groundY);
        outX = lx;
        outW = rx - lx;
        outY = ly - top * k;
        outH = (top - bottom) * k;
    }
    /** The inverse of project: the flat point under a screen point; false above the horizon. */
    bool unproject(float screenX, float screenY, float& outX, float& outY) const {
        const float d = screenY - screenPivotY;
        const float den = c + t * d / screenH;
        if (den <= 0.01f) return false;
        const float u = -d / den;
        const float k = scaleAt(flatPivotY - u);
        outX = flatPivotX + (screenX - screenPivotX) / k;
        outY = flatPivotY - u;
        return true;
    }
};

} // namespace morgana::render
