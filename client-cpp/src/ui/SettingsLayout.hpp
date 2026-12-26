#pragma once

#include <array>

namespace morgana::ui {

struct SettingsRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

/**
 * Where everything in the Settings window goes. Drawing, taps and controller focus all read this, so they always agree. A tall
 * screen gets the two-column window; a short one (a phone held sideways) gets a wider window with as many columns as fit,
 * so that every setting stays on the screen.
 *
 * Items: 0 music volume, 1 effects volume, 2 to 19 the buttons in reading order, 20 language, 21 log out.
 */
struct SettingsLayout {
    static constexpr int kItems = 22;
    static constexpr int kFirstButton = 2;
    static constexpr int kLanguage = 20;
    static constexpr int kLogOut = 21;

    SettingsRect window;
    int columns = 2;
    std::array<SettingsRect, kItems> items{};
    /** The - and + buttons of the two volume rows. */
    std::array<SettingsRect, 2> minus{};
    std::array<SettingsRect, 2> plus{};

    /** The item one step left/right (`dx`) or up/down (`dy`) of `from`; stays when there is none. */
    int neighbour(int from, int dx, int dy) const;
};

SettingsLayout layoutSettings(float screenW, float screenH);

} // namespace morgana::ui
