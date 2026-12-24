#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace morgana::ui {

struct TouchRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return w > 0.0f && h > 0.0f && px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

struct TouchCircle {
    float cx = 0.0f;
    float cy = 0.0f;
    float r = 0.0f;
    bool visible = false;

    bool contains(float px, float py) const {
        if (!visible || r <= 0.0f) return false;
        const float dx = px - cx;
        const float dy = py - cy;
        return (dx * dx + dy * dy) <= (r * r);
    }
};

enum class TouchButtonId {
    None,
    MenuBtn,
    Atk,
    Skill1,
    Skill2,
    Skill3,
    Skill4,
    Skill5,
    Context,
    Potion,
    Potion2,
    CmdToggle,
    /** The first of the command wheel's slices; the rest follow it in order. */
    CmdSlice
};

struct TouchLayoutInput {
    float screenW = 1280.0f;
    float screenH = 720.0f;
    float safeTop = 0.0f;
    float safeRight = 0.0f;
    float safeBottom = 0.0f;
    float safeLeft = 0.0f;
    bool combatMap = true;
    bool portraitLayout = false;
    std::string contextAction = "idle"; // "idle", "use", "talk", "shop", "loot", "tgt"
    std::array<bool, 5> skillVisible{};
    bool hasPotion = false;
    bool hasPotion2 = false;
    bool cmdWheelOpen = false;
    /** How many commands the game's wheel has now; 0 shows no wheel. */
    int cmdCount = 0;
    /** `hud.hide`: menu_button, movement_stick. */
    bool showMenuButton = true;
    bool showMoveStick = true;
};

struct TouchLayout {
    static constexpr float kJoyBaseRadius = 64.0f;
    static constexpr float kJoyKnobRadius = 26.0f;
    static constexpr float kJoyMaxRadius = 40.0f;
    static constexpr float kJoyDeadzone = 0.18f;
    static constexpr float kCamJoyEngageDist = 10.0f;
    static constexpr std::uint64_t kAtkRepeatMs = 360ULL;

    TouchRect joyArea{};
    TouchRect camJoyArea{};
    TouchRect menuBtn{};
    TouchCircle atk{};
    std::array<TouchCircle, 5> skills{};
    TouchCircle context{};
    TouchCircle potion{};
    TouchCircle potion2{};
    TouchCircle cmdToggle{};
    static constexpr int kMaxCommands = 6;
    std::array<TouchCircle, 6> cmdSlices{};
};

TouchLayout computeTouchLayout(const TouchLayoutInput& in);

struct TouchMenuRow {
    std::string id;
    std::string label;
    bool enabled = true;
    bool isHeader = false;
    bool isDanger = false;
    int hudButtonIndex = -1;
};

struct TouchMenuDrawerLayout {
    TouchRect panel{};
    std::vector<TouchRect> rowRects;
    bool twoColumns = false;
};

TouchMenuDrawerLayout computeTouchMenuDrawer(
    const TouchLayout& layout,
    float screenH,
    const std::vector<TouchMenuRow>& rows
);

struct TouchControlState {
    bool joyActive = false;
    std::int64_t joyFingerId = -1;
    float joyOriginX = 0.0f;
    float joyOriginY = 0.0f;
    float knobOffsetX = 0.0f;
    float knobOffsetY = 0.0f;
    float moveX = 0.0f;
    float moveY = 0.0f;

    bool camJoyPending = false;
    bool camJoyActive = false;
    std::int64_t camJoyFingerId = -1;
    float camJoyOriginX = 0.0f;
    float camJoyOriginY = 0.0f;
    float camLastX = 0.0f;
    float camLastY = 0.0f;
    float camDeltaX = 0.0f;
    float camDeltaY = 0.0f;

    bool atkHeld = false;
    std::int64_t atkFingerId = -1;
    std::uint64_t nextAtkRepeatMs = 0;

    bool menuOpen = false;
    bool cmdWheelOpen = false;

    TouchButtonId hitTestButton(const TouchLayout& layout, float x, float y) const;
    bool inJoyArea(const TouchLayout& layout, float x, float y) const;
    bool inCamJoyArea(const TouchLayout& layout, float x, float y) const;

    void startJoystick(std::int64_t fingerId, float x, float y);
    void updateJoystick(float x, float y);
    void resetJoystick();

    void beginCamJoystick(std::int64_t fingerId, float x, float y);
    void updateCamJoystick(float x, float y);
    void resetCamJoystick();

    void startAtkHold(std::int64_t fingerId, std::uint64_t nowMs);
    bool shouldRepeatAttack(std::uint64_t nowMs);
    void stopAtkHold();

    void resetAll();
};

} // namespace morgana::ui
