#pragma once

namespace morgana::core {

enum class GlyphFamily {
    XBOX,
    PLAYSTATION,
    NINTENDO
};

struct GlyphLabels {
    const char* confirm;
    const char* cancel;
    const char* attack;
    const char* interact;
    const char* skillMod;
    const char* itemMod;
    const char* bag;
    const char* character;
    const char* menu;
    const char* lb;
    const char* rb;
    const char* target;
    const char* north;
    const char* east;
    const char* south;
    const char* west;
};

struct StickResult {
    float x = 0.0f;
    float y = 0.0f;
    float magnitude = 0.0f;
};

GlyphLabels glyphLabelsFor(GlyphFamily family);

StickResult applyRadialDeadzone(float rawX, float rawY, float deadzone = 0.22f);

int moveGridFocus(int currentIdx, int cols, int totalCount, int dCol, int dRow);

} // namespace morgana::core
