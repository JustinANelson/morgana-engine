#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "protocol/Packets.hpp"

namespace morgana::app {

/** What the twin-stick HUD and facing keep between frames, and the input of scripted screenshots. A base of AppContext. */
struct TwinStickHudState {
    protocol::Direction lastStepDir = protocol::Direction::DOWN; // the last walking step, whatever the aim
    protocol::Direction sentFacing = protocol::Direction::DOWN;  // what the server last heard
    std::uint64_t nextFacingSendMs = 0;

    float centreHudBottom = 0.0f; // below the boss bar and zone banner (0: neither is shown)
    float questCardBottom = 0.0f; // last frame's
    // The attribute and the skill or ability whose explanation the Status and Skills windows show.
    std::string selectedAttrId;
    int selectedSkillRow = 0;

    float bossHpTrail = 0.0f;
    std::string bossTrailId;

    std::vector<std::pair<int, SDL_Keycode>> scriptedKeys; // --keys: (frame, key)
    float scriptedMouseX = -1.0f, scriptedMouseY = -1.0f;  // --mouse: hold the pointer here
};

} // namespace morgana::app
