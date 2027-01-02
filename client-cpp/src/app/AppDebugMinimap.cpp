#include "app/AppContext.hpp"



void AppContext::cancelAutoWalk() {
    autoWalkActive = false;
    autoWalkInteract = false;
    autoWalkMapId = -1;
}

void AppContext::faceToward(float targetTileX, float targetTileY) {
    const float dist = std::hypot(targetTileX - localTileX, targetTileY - localTileY);
    if (dist < 0.05f) return;
    // By angle, not by distance: each of the eight directions covers 45 degrees however far the target is.
    const float vx = (targetTileX - localTileX) / dist;
    const float vy = (targetTileY - localTileY) / dist;
    constexpr float kEighth = 0.38268f; // sin 22.5 degrees
    const int ix = (vx < -kEighth) ? -1 : (vx > kEighth ? 1 : 0);
    const int iy = (vy < -kEighth) ? -1 : (vy > kEighth ? 1 : 0);
    if (ix < 0 && iy < 0) localDir = protocol::Direction::UP_LEFT;
    else if (ix > 0 && iy < 0) localDir = protocol::Direction::UP_RIGHT;
    else if (ix < 0 && iy > 0) localDir = protocol::Direction::DOWN_LEFT;
    else if (ix > 0 && iy > 0) localDir = protocol::Direction::DOWN_RIGHT;
    else if (ix < 0) localDir = protocol::Direction::LEFT;
    else if (ix > 0) localDir = protocol::Direction::RIGHT;
    else if (iy < 0) localDir = protocol::Direction::UP;
    else localDir = protocol::Direction::DOWN;
}

void AppContext::beginCameraTiltDrag() {
    if (cameraTilt == 0 || game.cameraLock) return;
    if (!cameraTiltDragging) {
        cameraTiltDragging = true;
        cameraTiltDragTarget = (cameraTiltCurrent > 0.01f) ? cameraTiltCurrent : (cameraTilt == 2 ? 1.0f : 0.6f);
    }
}

void AppContext::endCameraTiltDrag() {
    cameraTiltDragging = false;
}

std::string AppContext::captionForSoundId(const std::string& snd) {
    if (snd == "crit") return tr("[Critical Hit!]");
    if (snd == "hit" || snd == "combat_hit" || snd == "sword_hit") return tr("[Hit]");
    if (snd == "level_up") return tr("[Level Up!]");
    if (snd == "quest_complete") return tr("[Quest Complete!]");
    if (snd == "quest_accept") return tr("[Quest Accepted]");
    if (snd == "chest_open") return tr("[Chest Opened]");
    if (snd == "door_open" || snd == "door") return tr("[Door Opened]");
    if (snd == "door_close") return tr("[Door Closed]");
    if (snd == "pickup") return tr("[Item Pickup]");
    if (snd == "coin" || snd == "gold_coins" || snd == "retro_coin") return tr("[Coins]");
    if (snd == "heal" || snd == "spell_heal") return tr("[Healing Pulse]");
    if (snd == "fireball" || snd == "spell_fire") return tr("[Fire Spell]");
    if (snd == "ice_cast" || snd == "spell_ice") return tr("[Frost Spell]");
    if (snd == "spell_lightning") return tr("[Lightning Spell]");
    if (snd == "spell_dark") return tr("[Shadow Spell]");
    if (snd == "water_cast" || snd == "spell_water") return tr("[Water Spell]");
    if (snd == "rock_cast" || snd == "spell_earth") return tr("[Earth Spell]");
    if (snd == "sword_blocked" || snd == "bow_blocked" || snd == "shield_block") return tr("[Attack Blocked]");
    if (snd == "parry_ring" || snd == "sword_clash") return tr("[Parry!]");
    if (snd == "boss_roar") return tr("[Boss Roar!]");
    if (snd == "laser_shot" || snd == "retro_laser") return tr("[Laser Shot]");
    if (snd == "explosion_heavy" || snd == "retro_explosion") return tr("[Explosion!]");
    if (snd == "jump_stinger") return tr("[Stinger!]");
    if (snd == "heartbeat_thump") return tr("[Heartbeat]");
    if (snd == "fish_bite") return tr("[Fish Bite!]");
    if (snd == "fish_catch") return tr("[Fish Caught!]");
    if (snd == "anvil_clang") return tr("[Anvil Clang]");
    if (snd == "death") return tr("[Defeated]");
    return "";
}

void AppContext::recordPacket(const char* dir, const std::string& rawJson) {
    std::string pktType = "unknown";
    try {
        const auto j = protocol::parseServerPayload(rawJson);
        if (j.is_object() && j.contains("pkt") && j["pkt"].is_string()) {
            pktType = j["pkt"].get<std::string>();
        }
    } catch (...) {
    }
    recentPackets.push_back(std::string(dir) + " " + pktType + " (" + std::to_string(rawJson.size()) + "B)");
    while (recentPackets.size() > 12) recentPackets.pop_front();
}

void AppContext::writeStateDump() const {
    if (dumpStatePath.empty()) return;
    int sw = 0, sh = 0;
    if (window) SDL_GetWindowSize(window, &sw, &sh);
    nlohmann::json j = {
        {"screen", screenName(screen)},
        {"windowWidth", sw},
        {"windowHeight", sh},
        {"online", online},
        {"connected", ws.isConnected()},
        {"offlineHost", offlineSessionActive},
        {"offlineTick", offlineHost ? offlineHost->currentTick() : 0LL},
        {"host", connectHost},
        {"port", connectPort},
        {"gameId", game.id},
        {"gameName", game.name},
        {"mapId", map.id},
        {"mapName", map.name},
        {"localTileX", localTileX},
        {"localTileY", localTileY},
        {"playerCount", worldState.players.size()},
        {"npcCount", worldState.npcs.size()},
        {"worldObjectCount", worldState.worldObjects.size()},
        {"groundItemCount", worldState.groundItems.size()},
        {"fps", fpsSmoothed},
        {"frameMs", lastFrameMs},
        {"frameCount", frameCount},
        {"statusBanner", statusBanner},
        {"uiTelemetry", nlohmann::json::parse(uiTelemetry.toJson(), nullptr, false)}
    };
    std::ofstream out(dumpStatePath);
    if (out.is_open()) out << j.dump(2) << "\n";
    if (!dumpUiTelemetryPath.empty()) {
        std::ofstream tout(dumpUiTelemetryPath);
        if (tout.is_open()) tout << uiTelemetry.toJson() << "\n";
    }
}

void AppContext::writeScreenshot() const {
    if (screenshotPath.empty() || !renderer) return;
    SDL_Surface* raw = SDL_RenderReadPixels(renderer, nullptr);
    if (!raw) {
        std::cerr << "[screenshot] SDL_RenderReadPixels failed: " << SDL_GetError() << "\n";
        return;
    }
    bool ok = false;
    const bool isPng = screenshotPath.size() >= 4 &&
        (screenshotPath.substr(screenshotPath.size() - 4) == ".png" ||
         screenshotPath.substr(screenshotPath.size() - 4) == ".PNG");
    if (isPng) {
        SDL_Surface* rgba = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
        if (rgba) {
            ok = writeUncompressedRgbaPng(
                screenshotPath, rgba->w, rgba->h,
                static_cast<const std::uint8_t*>(rgba->pixels), rgba->pitch
            );
            SDL_DestroySurface(rgba);
        }
    } else {
        ok = SDL_SaveBMP(raw, screenshotPath.c_str());
    }
    SDL_DestroySurface(raw);
    if (!ok) {
        std::cerr << "[screenshot] failed to write " << screenshotPath << "\n";
    }
}

void AppContext::drawDebugBoundsOverlay(int sw, int sh) const {
    if (!debugBounds || screen != ClientScreen::IN_WORLD || map.width <= 0 || map.height <= 0 || !window) return;
    const float density = SDL_GetWindowDisplayScale(window);
    const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float vw = static_cast<float>(sw) / scale;
    const float vh = static_cast<float>(sh) / scale;
    const float mapW = map.width * ts;
    const float mapH = map.height * ts;
    const float padX = vw * 0.30f;
    const float padY = vh * 0.30f;
    const float minCx = -padX, maxCx = mapW - vw + padX;
    const float minCy = -padY, maxCy = mapH - vh + padY;
    const float cx = (minCx >= maxCx) ? (mapW - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
    const float cy = (minCy >= maxCy) ? (mapH - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);

    const int x0 = std::max(0, static_cast<int>(std::floor(cx / ts)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy / ts)));
    const int x1 = std::min(map.width - 1, static_cast<int>(std::ceil((cx + vw) / ts)));
    const int y1 = std::min(map.height - 1, static_cast<int>(std::ceil((cy + vh) / ts)));

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int ty = y0; ty <= y1; ++ty) {
        for (int tx = x0; tx <= x1; ++tx) {
            const auto* t = map.cellAt(tx, ty);
            if (!t) continue;
            if (t->blocked) {
                SDL_SetRenderDrawColor(renderer, 240, 65, 65, 130);
                SDL_FRect r{(tx * ts - cx) * scale, (ty * ts - cy) * scale, ts * scale, ts * scale};
                SDL_RenderRect(renderer, &r);
            } else if (t->isWarp || !t->attributes.empty()) {
                SDL_SetRenderDrawColor(renderer, 56, 210, 245, 140);
                SDL_FRect r{(tx * ts - cx) * scale, (ty * ts - cy) * scale, ts * scale, ts * scale};
                SDL_RenderRect(renderer, &r);
            }
        }
    }
    SDL_SetRenderDrawColor(renderer, 250, 215, 60, 190);
    for (const auto& [_, npc] : worldState.npcs) {
        SDL_FRect r{(npc.targetX * ts - cx) * scale, (npc.targetY * ts - cy) * scale, ts * scale, ts * scale};
        SDL_RenderRect(renderer, &r);
    }
    SDL_SetRenderDrawColor(renderer, 80, 255, 140, 210);
    SDL_FRect pr{(localTileX * ts - cx) * scale, (localTileY * ts - cy) * scale, ts * scale, ts * scale};
    SDL_RenderRect(renderer, &pr);
}

void AppContext::drawDebugOverlayPanel(int sw, int sh) const {
    if (!debugOverlay) return;
    std::vector<std::string> lines;
    {
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(1) << tr("FPS: ") << fpsSmoothed << " (" << lastFrameMs << tr(" ms)  Win: ") << sw << "x" << sh;
        lines.push_back(ss.str());
    }
    lines.push_back(trf("Screen: {screen}  Online: {ws}", {{"screen", screenName(screen)}, {"ws", (ws.isConnected() ? "yes" : "no")}}));
    {
        std::ostringstream ss;
        ss << tr("Map ") << map.id << " (" << map.name << tr(")  Pos: (") << std::fixed << std::setprecision(1) << localTileX << ", " << localTileY << ")";
        lines.push_back(ss.str());
    }
    if (hasMousePos && screen == ClientScreen::IN_WORLD) {
        float wx = 0.0f, wy = 0.0f;
        if (screenToWorldPx(lastMouseX, lastMouseY, sw, sh, wx, wy)) {
            const float ts = static_cast<float>(std::max(1, map.tileSize));
            const int tx = static_cast<int>(std::floor(wx / ts));
            const int ty = static_cast<int>(std::floor(wy / ts));
            std::string attr = "OOB";
            if (const auto* cell = map.cellAt(tx, ty)) {
                attr = cell->blocked ? "BLOCKED"
                     : cell->isWarp ? "WARP"
                     : !cell->attributes.empty() ? cell->attributes.front().value("_type", "ATTR")
                     : "OPEN";
            }
            lines.push_back(trf("Cursor Tile: ({tx}, {ty}) [{attr}]", {{"tx", std::to_string(tx)}, {"ty", std::to_string(ty)}, {"attr", attr}}));
        }
    }
    lines.push_back(
        trf("Entities: P={players} N={npcs} O={worldObjects} G={groundItems}", {{"players", std::to_string(worldState.players.size())}, {"npcs", std::to_string(worldState.npcs.size())}, {"worldObjects", std::to_string(worldState.worldObjects.size())}, {"groundItems", std::to_string(worldState.groundItems.size())}})
    );
    lines.push_back(tr("Recent Packets:"));
    const std::size_t startIdx = recentPackets.size() > 6 ? recentPackets.size() - 6 : 0;
    for (std::size_t i = startIdx; i < recentPackets.size(); ++i) {
        lines.push_back("  " + recentPackets[i]);
    }
    lines.push_back(trf("[F3] Debug  [F4] Bounds ({debugBounds})", {{"debugBounds", std::string(debugBounds ? "ON" : "OFF")}}));

    float maxW = 240.0f;
    for (const auto& l : lines) maxW = std::max(maxW, measureUiText(l) + 20.0f);
    const float boxH = 12.0f + static_cast<float>(lines.size()) * 15.0f;
    SDL_FRect bg{10.0f, 10.0f, maxW, boxH};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 10, 14, 24, 215);
    SDL_RenderFillRect(renderer, &bg);
    SDL_SetRenderDrawColor(renderer, 70, 160, 235, 220);
    SDL_RenderRect(renderer, &bg);
    float y = 16.0f;
    for (const auto& l : lines) {
        SDL_SetRenderDrawColor(renderer, 225, 238, 255, 255);
        drawScaledDebugText(renderer, 18.0f, y, 1.0f, l);
        y += 15.0f;
    }
}

void AppContext::clearPreview() {
    if (previewTex) {
        SDL_DestroyTexture(previewTex);
        previewTex = nullptr;
    }
    previewKey.clear();
}

void AppContext::clearMinimap() {
    for (auto& [_, tex] : minimapTextures) {
        if (tex) SDL_DestroyTexture(tex);
    }
    minimapTextures.clear();
    discoveredWarps.clear();
    for (auto& [_, tex] : partyPortraitTextures) {
        if (tex) SDL_DestroyTexture(tex);
    }
    partyPortraitTextures.clear();
}

void AppContext::invalidateMinimapFor(int mapId) {
    if (auto it = minimapTextures.find(mapId); it != minimapTextures.end()) {
        if (it->second) SDL_DestroyTexture(it->second);
        minimapTextures.erase(it);
    }
}

bool AppContext::portraitTouchLayout(int sw, int sh) const {
    return touchControlsVisible && sh > sw && sw < 600;
}

SDL_FRect AppContext::minimapBoxRect(int sw, int sh) const {
    const float safePadX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
    const float safePadY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
    // A phone held sideways keeps the minimap small so the touch action cluster fits beneath it; held upright
    // the minimap sits beside the unit frame and the web shell's button row goes under both (portraitTouchLayout).
    const bool portrait = portraitTouchLayout(sw, sh);
    const float mmSize = portrait ? 96.0f : (touchControlsVisible && sh < 440) ? 72.0f : (sh < 520) ? 88.0f : 120.0f;
    const float padR = std::max(kHudMargin, lastSafeRight + 4.0f) + safePadX;
    const float padT = std::max(kHudMargin, lastSafeTop + 4.0f) + safePadY;
    const float topY = portrait ? padT : touchControlsVisible ? (padT + 28.0f) : (36.0f + safePadY);
    return SDL_FRect{static_cast<float>(sw) - (mmSize + 8.0f) - padR, topY, mmSize + 8.0f, mmSize + 8.0f};
}

std::vector<ui::HudKeepClear> AppContext::hudKeepClear(int sw, int sh) const {
    std::vector<ui::HudKeepClear> out;
    if (!touchControlsVisible) return out;
    if (minimapShown()) {
        const SDL_FRect mm = minimapBoxRect(sw, sh);
        out.push_back({mm.x, mm.y, mm.w, mm.h});
    }
    if (!fightingAllowed() && !game.hud.hides("touch_buttons")) {
        // Kept free while the button is hidden too, so nothing jumps when somebody comes near.
        constexpr float kCorner = 104.0f;
        const float right = static_cast<float>(sw) - std::max(0.0f, lastSafeRight - 10.0f), bottom = static_cast<float>(sh) - std::max(0.0f, lastSafeBottom - 14.0f);
        out.push_back({right - kCorner, bottom - kCorner, kCorner, kCorner});
    }
    return out;
}

SDL_Texture* AppContext::ensureMinimapFor(const world::MapDefinition& m) {
    if (m.width <= 0 || m.height <= 0 || !assets) return nullptr;
    if (auto it = minimapTextures.find(m.id); it != minimapTextures.end() && it->second != nullptr) {
        return it->second;
    }
    const bool terminalMm = render::ui::skinMode() == render::ui::SkinMode::Terminal;
    const bool tacticalMm = render::ui::skinMode() == render::ui::SkinMode::Tactical;
    render::RgbaBuffer buf(m.width, m.height);
    auto isWalkableAt = [&](int x, int y) {
        const auto* c = m.cellAt(x, y);
        return c && !c->blocked && c->layers[static_cast<int>(world::MapLayer::GROUND)].has_value();
    };
    auto isBlockedStructureAt = [&](int x, int y) {
        const auto* c = m.cellAt(x, y);
        if (!c || !c->blocked) return false;
        const auto& gt = c->layers[static_cast<int>(world::MapLayer::GROUND)];
        if (gt.has_value() && gt->animationFrames > 1) return false;
        return true;
    };
    for (int y = 0; y < m.height; ++y) {
        for (int x = 0; x < m.width; ++x) {
            const auto* cell = m.cellAt(x, y);
            std::uint32_t col = tacticalMm ? 0x0C0E13FFu : (terminalMm ? 0x050C17FFu : 0x101624FFu);
            if (cell) {
                const auto& gTile = cell->layers[static_cast<int>(world::MapLayer::GROUND)];
                const bool isWater = gTile.has_value() && gTile->animationFrames > 1;
                if (isWater) {
                    col = tacticalMm ? 0x3A506BFFu : (terminalMm ? 0x1D658AFFu : 0x265A7AFFu);
                } else if (cell->blocked) {
                    if (terminalMm || tacticalMm) {
                        const int adjStruct =
                            (isBlockedStructureAt(x - 1, y) ? 1 : 0) +
                            (isBlockedStructureAt(x + 1, y) ? 1 : 0) +
                            (isBlockedStructureAt(x, y - 1) ? 1 : 0) +
                            (isBlockedStructureAt(x, y + 1) ? 1 : 0);
                        const bool border = adjStruct >= 2 && (
                            isWalkableAt(x - 1, y) || isWalkableAt(x + 1, y) ||
                            isWalkableAt(x, y - 1) || isWalkableAt(x, y + 1));
                        if (tacticalMm) {
                            col = border ? 0xE87A3EE0u : 0x11141BFFu;
                        } else {
                            col = border ? 0x38BDF8C8u : 0x08111EFFu;
                        }
                    } else {
                        col = 0x3A4254FFu;
                    }
                } else if (gTile.has_value()) {
                    col = tacticalMm ? 0x252B36FFu : (terminalMm ? 0x1F4668FFu : 0x3E6B48FFu);
                }
            }
            buf.pixels[static_cast<std::size_t>(y * m.width + x)] = col;
        }
    }
    SDL_Texture* tex = assets->createNearestTexture(buf);
    if (tex) minimapTextures[m.id] = tex;
    return tex;
}

void AppContext::syncWindowTitle() {
    if (screen == ClientScreen::LOGIN || (screen == ClientScreen::AUTH_FAILED && !online)) {
        const std::string title = tr("Morgana Realms");
        if (title != lastWindowTitle) {
            SDL_SetWindowTitle(window, title.c_str());
            lastWindowTitle = title;
        }
        return;
    }
    std::string tag;
    if (screen == ClientScreen::LOGIN) {
        tag = tr("[Connect]");
    } else if (!online || offlineSessionActive) {
        tag = tr("[Offline]");
    } else if (screen == ClientScreen::AUTH_FAILED) {
        tag = tr("[Auth Failed]");
    } else if (!ws.isActive()) {
        tag = tr("[Disconnected]");
    } else if (screen == ClientScreen::CONNECTING) {
        tag = tr("[Connecting]");
    } else if (screen == ClientScreen::CHARACTER_SELECT) {
        tag = tr("[Character Select]");
    } else {
        const auto* lp = worldState.localPlayer();
        const std::string cname = lp && !lp->name.empty() ? lp->name : username;
        const std::string mname = map.name.empty() ? (trf("Map {map}", {{"map", std::to_string(map.id)}})) : map.name;
        tag = trf("[Online - {cname} @ {mname}]", {{"cname", cname}, {"mname", mname}});
    }
    const std::string title = (game.name.empty() ? std::string(tr("Morgana Realms")) : game.name) + " " + tag;
    if (title != lastWindowTitle) {
        SDL_SetWindowTitle(window, title.c_str());
        lastWindowTitle = title;
    }
}

