#include "app/TickFrame.hpp"

/** Narrower than this, an open window reaches under the minimap (a phone held upright), so the minimap steps aside. */
static constexpr int kNarrowScreen = 640;

void AppContext::tickRenderMinimap(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& nbDraws = tf.nbDraws; (void)nbDraws;
    auto& renderResources = tf.renderResources; (void)renderResources;
    auto& safeZoneMapIds = tf.safeZoneMapIds; (void)safeZoneMapIds;
    auto& isTermSkin = tf.isTermSkin; (void)isTermSkin;
    auto& hudLeft = tf.hudLeft; (void)hudLeft;
    auto& hudTop = tf.hudTop; (void)hudTop;

            // Top-right Seamless Player-Centered Minimap
            if (minimapShown() && !inventoryOpen && !(modalOpen && sw < kNarrowScreen) && map.width > 0 && map.height > 0) {
                if (SDL_Texture* activeMm = ensureMinimapFor(map)) {
                    const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                    const bool isTacticalMm = (render::ui::skinMode() == render::ui::SkinMode::Tactical);
                    float mmSize = mmBox.w - 8.0f;
                    const SDL_FRect mmDst{mmBox.x + 4.0f, mmBox.y + 4.0f, mmSize, mmSize};
                    if (isTacticalMm) {
                        renderTacticalRadar(tf, mmBox, activeMm);
                    } else {
                    drawPanel(renderer, mmBox, 8, 18, 34, isTermSkin ? 205 : 200);
                    const SDL_Rect mmClip{
                        static_cast<int>(std::floor(mmDst.x)),
                        static_cast<int>(std::floor(mmDst.y)),
                        static_cast<int>(std::ceil(mmDst.w)),
                        static_cast<int>(std::ceil(mmDst.h))
                    };
                    SDL_SetRenderClipRect(renderer, &mmClip);
                    // Up to 26 tiles each way around you. A map that stands alone (no seamless neighbours) is fitted
                    // instead: a small one fills the box, and a large one stops scrolling at its edges, so the box never
                    // shows empty space beyond the map.
                    float radarRadius = 26.0f;
                    float viewCx = localTileX + 0.5f, viewCy = localTileY + 0.5f;
                    if (nbDraws.empty()) {
                        const float w = static_cast<float>(map.width), h = static_cast<float>(map.height);
                        radarRadius = std::clamp(std::max(w, h) * 0.5f, 6.0f, 26.0f);
                        auto fitAxis = [&](float c, float size) {
                            return size <= radarRadius * 2.0f ? size * 0.5f : std::clamp(c, radarRadius, size - radarRadius);
                        };
                        viewCx = fitAxis(viewCx, w);
                        viewCy = fitAxis(viewCy, h);
                    }
                    const float pxPerTile = mmSize / (radarRadius * 2.0f);
                    const float boxCx = mmDst.x + mmSize * 0.5f;
                    const float boxCy = mmDst.y + mmSize * 0.5f;
                    auto toMm = [&](float tx, float ty) -> std::pair<float, float> {
                        return {boxCx + (tx - viewCx) * pxPerTile, boxCy + (ty - viewCy) * pxPerTile};
                    };
                    const auto [meCx, meCy] = toMm(localTileX + 0.5f, localTileY + 0.5f);

                    // Draw cached neighbor maps first, then current map
                    for (const auto& nb : nbDraws) {
                        if (!nb.map || nb.map->width <= 0 || nb.map->height <= 0) continue;
                        if (SDL_Texture* nbTex = ensureMinimapFor(*nb.map)) {
                            auto [nx, ny] = toMm(static_cast<float>(nb.dx), static_cast<float>(nb.dy));
                            SDL_FRect nbRect{nx, ny, static_cast<float>(nb.map->width) * pxPerTile, static_cast<float>(nb.map->height) * pxPerTile};
                            SDL_RenderTexture(renderer, nbTex, nullptr, &nbRect);
                        }
                    }
                    auto [mx0, my0] = toMm(0.0f, 0.0f);
                    SDL_FRect curRect{mx0, my0, static_cast<float>(map.width) * pxPerTile, static_cast<float>(map.height) * pxPerTile};
                    SDL_RenderTexture(renderer, activeMm, nullptr, &curRect);
                    if (render::ui::skinMode() == render::ui::SkinMode::Terminal) {
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 56, 189, 248, 34);
                        for (float gx = mmDst.x + 28.0f; gx < mmDst.x + mmDst.w - 4.0f; gx += 28.0f) {
                            SDL_RenderLine(renderer, gx, mmDst.y, gx, mmDst.y + mmDst.h);
                        }
                        for (float gy = mmDst.y + 28.0f; gy < mmDst.y + mmDst.h - 4.0f; gy += 28.0f) {
                            SDL_RenderLine(renderer, mmDst.x, gy, mmDst.x + mmDst.w, gy);
                        }
                    }

                    // A game may keep what is far away off the minimap (`ui.minimapSightTiles`) until a variable names the map.
                    const bool hideDistant = onCombatMap() && game.ui.minimapSightTiles > 0;
                    auto rvit = worldState.variables.find(game.ui.minimapRevealVariable);
                    const bool mapRevealed = (rvit != worldState.variables.end() && rvit->second == map.id);
                    const float kDetectRadius = static_cast<float>(game.ui.minimapSightTiles);

                    // Discovered stairs / warps on combat maps stay marked on the minimap once seen or revealed
                    if (hideDistant) {
                        auto& seen = discoveredWarps[map.id];
                        for (int wy = 0; wy < map.height; ++wy) {
                            for (int wx = 0; wx < map.width; ++wx) {
                                const auto* cell = map.cellAt(wx, wy);
                                if (!cell || !cell->isWarp) continue;
                                if (mapRevealed || std::hypot(static_cast<float>(wx) - localTileX, static_cast<float>(wy) - localTileY) <= kDetectRadius) {
                                    seen.insert(wy * map.width + wx);
                                }
                            }
                        }
                        for (int idx : seen) {
                            const int wx = idx % map.width;
                            const int wy = idx / map.width;
                            const auto* wcell = map.cellAt(wx, wy);
                            const bool isExit = (wcell != nullptr) && world::isReturnExitWarp(*wcell, map.id, &safeZoneMapIds);
                            auto [sx, sy] = toMm(static_cast<float>(wx) + 0.5f, static_cast<float>(wy) + 0.5f);
                            if (isExit) {
                                SDL_SetRenderDrawColor(renderer, 56, 189, 248, 255);
                                SDL_FRect outer{sx - 3.0f, sy - 3.0f, 6.0f, 6.0f};
                                SDL_RenderFillRect(renderer, &outer);
                                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                                SDL_FRect inner{sx - 1.5f, sy - 1.5f, 3.0f, 3.0f};
                                SDL_RenderFillRect(renderer, &inner);
                            } else {
                                SDL_SetRenderDrawColor(renderer, 251, 191, 36, 255);
                                SDL_FRect outer{sx - 3.5f, sy - 3.5f, 7.0f, 7.0f};
                                SDL_RenderFillRect(renderer, &outer);
                                SDL_SetRenderDrawColor(renderer, 254, 249, 195, 255);
                                SDL_FRect inner{sx - 1.5f, sy - 1.5f, 3.0f, 3.0f};
                                SDL_RenderFillRect(renderer, &inner);
                            }
                        }
                    }

                    // Resource nodes (on-map + seamless neighbors)
                    for (const auto& [_, res] : renderResources) {
                        if (res.depleted) continue;
                        if (hideDistant && !mapRevealed &&
                            std::hypot(static_cast<float>(res.tileX) - localTileX, static_cast<float>(res.tileY) - localTileY) > kDetectRadius) {
                            continue;
                        }
                        auto [rx, ry] = toMm(static_cast<float>(res.tileX) + 0.5f, static_cast<float>(res.tileY) + 0.5f);
                        SDL_SetRenderDrawColor(renderer, 90, 210, 125, 220);
                        SDL_FRect rDot{rx - 1.0f, ry - 1.0f, 2.0f, 2.0f};
                        SDL_RenderFillRect(renderer, &rDot);
                    }

                    // NPCs on current map + seamless neighbors
                    auto drawNpcDot = [&](float vx, float vy, const state::NpcEntity& ne) {
                        auto qit = worldState.npcQuestMarkers.find(ne.npcId);
                        const bool hasQuestDot = (qit != worldState.npcQuestMarkers.end() &&
                            (qit->second == "AVAILABLE" || qit->second == "TURN_IN"));
                        auto [nx, ny] = toMm(vx + 0.5f, vy + 0.5f);
                        bool isPortalPoi = false;
                        bool isBankPoi = false;
                        bool isShopPoi = false;
                        if (!hasQuestDot && !isHostileNpc(ne)) {
                            if (auto nit = npcCatalog.find(ne.npcId); nit != npcCatalog.end()) {
                                const std::string& beh = nit->second.behavior;
                                if (beh == "BANKER") isBankPoi = true;
                                else if (beh == "SHOPKEEPER" || beh == "SHOP" || beh == "VENDOR") isShopPoi = true;
                                std::string lname = nit->second.name;
                                for (char& ch : lname) {
                                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                                }
                                if (lname.find("gate") != std::string::npos ||
                                    lname.find("portal") != std::string::npos || lname.find("shrine") != std::string::npos) {
                                    isPortalPoi = true;
                                }
                            }
                        }
                        if (hasQuestDot) {
                            SDL_SetRenderDrawColor(renderer, 14, 18, 26, 235);
                            SDL_FRect qBg{nx - 4.0f, ny - 4.0f, 8.0f, 8.0f};
                            SDL_RenderFillRect(renderer, &qBg);
                            SDL_SetRenderDrawColor(renderer, 255, 224, 72, 255);
                            SDL_FRect dot{nx - 2.75f, ny - 2.75f, 5.5f, 5.5f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else if (isPortalPoi) {
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, 255);
                            SDL_FRect dot{nx - 2.5f, ny - 2.5f, 5.0f, 5.0f};
                            SDL_RenderFillRect(renderer, &dot);
                            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                            SDL_FRect core{nx - 1.0f, ny - 1.0f, 2.0f, 2.0f};
                            SDL_RenderFillRect(renderer, &core);
                        } else if (isBankPoi) {
                            SDL_SetRenderDrawColor(renderer, 251, 191, 36, 255);
                            SDL_FRect dot{nx - 2.25f, ny - 2.25f, 4.5f, 4.5f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else if (isShopPoi) {
                            SDL_SetRenderDrawColor(renderer, 52, 211, 153, 255);
                            SDL_FRect dot{nx - 2.0f, ny - 2.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else if (isHostileNpc(ne)) {
                            SDL_SetRenderDrawColor(renderer, colorblindPalette ? 245 : 235, colorblindPalette ? 132 : 78, colorblindPalette ? 32 : 78, 255);
                            SDL_FRect dot{nx - 1.5f, ny - 1.5f, 3.0f, 3.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else {
                            SDL_SetRenderDrawColor(renderer, colorblindPalette ? 96 : 250, colorblindPalette ? 200 : 205, colorblindPalette ? 255 : 85, 255);
                            SDL_FRect dot{nx - 1.5f, ny - 1.5f, 3.0f, 3.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        }
                    };
                    for (const auto& [_, ne] : worldState.npcs) {
                        if (!ne.alive) continue;
                        const bool isCompanion = ne.instanceId.rfind("companion-", 0) == 0;
                        if (hideDistant && !mapRevealed && !isCompanion &&
                            std::hypot(ne.visX - localTileX, ne.visY - localTileY) > kDetectRadius) {
                            continue;
                        }
                        drawNpcDot(ne.visX, ne.visY, ne);
                    }
                    for (const auto& sm : worldState.seamMaps) {
                        auto oit = worldState.neighborOffsets.find(sm.mapId);
                        if (oit == worldState.neighborOffsets.end()) continue;
                        const float odx = static_cast<float>(oit->second.dx);
                        const float ody = static_cast<float>(oit->second.dy);
                        for (const auto& sn : sm.npcs) {
                            if (!sn.alive) continue;
                            const auto mit = worldState.seamMotion.find("n:" + sn.instanceId);
                            const float vx = (mit != worldState.seamMotion.end() ? mit->second.visX : (sn.subPixel ? sn.pixelX / 32.0f : static_cast<float>(sn.tileX))) + odx;
                            const float vy = (mit != worldState.seamMotion.end() ? mit->second.visY : (sn.subPixel ? sn.pixelY / 32.0f : static_cast<float>(sn.tileY))) + ody;
                            state::NpcEntity tmp;
                            tmp.npcId = sn.npcId;
                            tmp.name = sn.name;
                            tmp.alive = sn.alive;
                            tmp.maxHp = std::max(1, sn.maxHp);
                            drawNpcDot(vx, vy, tmp);
                        }
                        for (const auto& sp : sm.players) {
                            const auto mit = worldState.seamMotion.find("p:" + sp.characterId);
                            const float px = (mit != worldState.seamMotion.end() ? mit->second.visX : (sp.position.subPixel ? sp.position.pixelX / 32.0f : static_cast<float>(sp.position.tileX))) + odx;
                            const float py = (mit != worldState.seamMotion.end() ? mit->second.visY : (sp.position.subPixel ? sp.position.pixelY / 32.0f : static_cast<float>(sp.position.tileY))) + ody;
                            auto [dx, dy] = toMm(px + 0.5f, py + 0.5f);
                            SDL_SetRenderDrawColor(renderer, 110, 240, 140, 255);
                            SDL_FRect dot{dx - 2.0f, dy - 2.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        }
                    }

                    const Uint8 qPulse = static_cast<Uint8>(185.0f + 70.0f * std::sin(static_cast<float>(nowMs) * 0.008f));
                    for (const auto& qg : worldState.questGuides) {
                        float qx = static_cast<float>(qg.tileX);
                        float qy = static_cast<float>(qg.tileY);
                        if (qg.mapId != 0 && qg.mapId != map.id) {
                            auto oit = worldState.neighborOffsets.find(qg.mapId);
                            if (oit == worldState.neighborOffsets.end()) continue;
                            qx += static_cast<float>(oit->second.dx);
                            qy += static_cast<float>(oit->second.dy);
                        }
                        auto [gx, gy] = toMm(qx + 0.5f, qy + 0.5f);
                        SDL_SetRenderDrawColor(renderer, 255, 224, 92, qPulse);
                        SDL_FRect qDot{gx - 2.5f, gy - 2.5f, 5.0f, 5.0f};
                        SDL_RenderFillRect(renderer, &qDot);
                    }
                    for (const auto& [pid, pe] : worldState.players) {
                        if (pid == worldState.localCharacterId) continue;
                        auto [px, py] = toMm(pe.visX + 0.5f, pe.visY + 0.5f);
                        SDL_SetRenderDrawColor(renderer, 110, 240, 140, 255);
                        SDL_FRect dot{px - 2.0f, py - 2.0f, 4.0f, 4.0f};
                        SDL_RenderFillRect(renderer, &dot);
                    }

                    // Camera FOV cone + North indicator on the minimap
                    if (cameraTilt != 0) {
                        auto [meCx, meCy] = toMm(localTileX + 0.5f, localTileY + 0.5f);
                        const float fovHalf = 0.52f;
                        const float coneR = 24.0f;
                        const SDL_FColor cApex{0.22f, 0.91f, 1.0f, 0.34f};
                        const SDL_FColor cEdge{0.22f, 0.91f, 1.0f, 0.02f};
                        SDL_Vertex cv[5]{};
                        cv[0] = {{meCx, meCy}, cApex, {0.0f, 0.0f}};
                        for (int s = 0; s < 4; ++s) {
                            const float ang = cameraYawRad - fovHalf + (2.0f * fovHalf) * (static_cast<float>(s) / 3.0f);
                            cv[s + 1] = {{meCx + std::sin(ang) * coneR, meCy - std::cos(ang) * coneR}, cEdge, {0.0f, 0.0f}};
                        }
                        const int cIdx[9] = {0, 1, 2, 0, 2, 3, 0, 3, 4};
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_RenderGeometry(renderer, nullptr, cv, 5, cIdx, 9);
                        SDL_SetRenderDrawColor(renderer, 180, 238, 255, 195);
                        drawScaledDebugText(renderer, mmDst.x + mmSize * 0.5f - 3.0f, mmDst.y + 3.0f, 0.85f, "N");
                    }

                    // Directional facing triangle arrow for the local player on the minimap
                    {
                        float dirX = 0.0f, dirY = 1.0f;
                        switch (protocol::primaryCardinal(localDir)) {
                            case protocol::Direction::LEFT: dirX = -1.0f; dirY = 0.0f; break;
                            case protocol::Direction::RIGHT: dirX = 1.0f; dirY = 0.0f; break;
                            case protocol::Direction::UP: dirX = 0.0f; dirY = -1.0f; break;
                            case protocol::Direction::DOWN: dirX = 0.0f; dirY = 1.0f; break;
                            default: break;
                        }
                        const float perpX = -dirY, perpY = dirX;
                        const float tip = 6.0f, back = 4.0f, wing = 4.5f;
                        const SDL_FColor arrowCol{0.31f, 0.92f, 1.0f, 1.0f};
                        const SDL_FColor outCol{0.05f, 0.08f, 0.14f, 0.95f};
                        SDL_Vertex av[6] = {
                            {{meCx + dirX * (tip + 1.5f), meCy + dirY * (tip + 1.5f)}, outCol, {0, 0}},
                            {{meCx - dirX * (back + 1.0f) + perpX * (wing + 1.5f), meCy - dirY * (back + 1.0f) + perpY * (wing + 1.5f)}, outCol, {0, 0}},
                            {{meCx - dirX * (back + 1.0f) - perpX * (wing + 1.5f), meCy - dirY * (back + 1.0f) - perpY * (wing + 1.5f)}, outCol, {0, 0}},
                            {{meCx + dirX * tip, meCy + dirY * tip}, arrowCol, {0, 0}},
                            {{meCx - dirX * back + perpX * wing, meCy - dirY * back + perpY * wing}, arrowCol, {0, 0}},
                            {{meCx - dirX * back - perpX * wing, meCy - dirY * back - perpY * wing}, arrowCol, {0, 0}}
                        };
                        const int aIdx[6] = {0, 1, 2, 3, 4, 5};
                        SDL_RenderGeometry(renderer, nullptr, av, 6, aIdx, 6);
                    }
                    SDL_SetRenderClipRect(renderer, nullptr);
                    }

                    // Compact zone + coordinate badge tucked beneath minimap
                    const std::string zoneName = map.name.empty() ? (trf("Map {map}", {{"map", std::to_string(map.id)}})) : map.name;
                    const std::string coordText = zoneName + " (" +
                        std::to_string(static_cast<int>(std::floor(localTileX + 0.5f))) + "," +
                        std::to_string(static_cast<int>(std::floor(localTileY + 0.5f))) + ")";
                    // Badge width follows its text (8 px a glyph), so long zone names are not cut. With touch
                    // controls the badges sit left of the minimap: the column under it belongs to the action cluster.
                    // Measured with the real font: a long name drops the coordinates first, then is shortened to fit.
                    const float maxBadgeTextW = touchControlsVisible ? 230.0f : 280.0f;
                    std::string clippedCoord = coordText;
                    if (measureUiText(clippedCoord) > maxBadgeTextW) clippedCoord = zoneName;
                    if (measureUiText(clippedCoord) > maxBadgeTextW) {
                        while (clippedCoord.size() > 4 && measureUiText(clippedCoord + "...") > maxBadgeTextW) i18n::utf8::popBack(clippedCoord);
                        clippedCoord += "...";
                    }
                    float badgeW = std::max(mmBox.w, measureUiText(clippedCoord) + 14.0f);
                    const bool portraitHud = portraitTouchLayout(sw, sh);
                    float badgeX = mmBox.x + mmBox.w - badgeW;
                    float badgeY = mmBox.y + mmBox.h + 4.0f;
                    if (isTacticalMm) {
                        badgeW = mmBox.w;
                        badgeX = mmBox.x;
                        badgeY = mmBox.y + mmBox.h + 22.0f;
                    } else if (touchControlsVisible) {
                        // Phones: the place name sits in a band inside the minimap (top-left in Terminal skin, bottom otherwise).
                        constexpr float kBandScale = 0.78f;
                        std::string inName = zoneName;
                        const float bandW = mmBox.w - 8.0f;
                        const auto bandTextW = [&](const std::string& t) { return measureUiText(t) * kBandScale; };
                        if (bandTextW(inName) > bandW - 6.0f) {
                            while (inName.size() > 3 && bandTextW(inName + "..") > bandW - 6.0f) i18n::utf8::popBack(inName);
                            inName += "..";
                        }
                        const float bandY = isTermSkin ? (mmBox.y + 4.0f) : (mmBox.y + mmBox.h - 18.0f);
                        const SDL_FRect band{mmBox.x + 4.0f, bandY, bandW, 14.0f};
                        SDL_SetRenderDrawColor(renderer, 8, 18, 34, isTermSkin ? 195 : 200);
                        SDL_RenderFillRect(renderer, &band);
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        drawScaledDebugText(renderer, isTermSkin ? (band.x + 4.0f) : (band.x + (band.w - bandTextW(inName)) * 0.5f), band.y + 2.0f, kBandScale, inName);
                        badgeW = mmBox.w;
                        badgeX = mmBox.x;
                        badgeY = portraitHud ? (mmBox.y + mmBox.h + 48.0f) : (mmBox.y + mmBox.h - 20.0f);
                    } else {
                        render::ui::drawFantasyPanel(renderer, SDL_FRect{badgeX, badgeY, badgeW, 20.0f}, 10, 14, 22, 205, false);
                        SDL_SetRenderDrawColor(renderer, 220, 230, 248, 255);
                        drawScaledDebugText(renderer, badgeX + 6.0f, badgeY + 6.0f, 1.0f, clippedCoord);
                    }

                    if (!online || !ws.isActive()) {
                        const float offY = badgeY + 24.0f;
                        const float offW = 120.0f;
                        const float offX = badgeX + badgeW - offW;
                        render::ui::drawFantasyPanel(renderer, SDL_FRect{offX, offY, offW, 18.0f}, 48, 16, 20, 225, false);
                        SDL_SetRenderDrawColor(renderer, 255, 145, 145, 255);
                        drawScaledDebugText(renderer, offX + 12.0f, offY + 5.0f, 1.0f, online ? tr("Reconnecting...") : tr("Offline Mode"));
                    questCardInfoBtnRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
                    } else if (!game.hud.hides("quest_tracker") && !modalOpen && !inventoryOpen && !characterOpen && !questsOpen && sh >= 300 && !worldState.quests.empty()) {
                        // Compact Pinned Quest Card directly under the minimap (with Info button for full Quest Log)
                        questCardInfoBtnRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
                        std::vector<const protocol::PlayerQuestState*> activeQs;
                        for (const auto& [_, qs] : worldState.quests) {
                            if (qs.status != "COMPLETED") activeQs.push_back(&qs);
                        }
                        if (!activeQs.empty()) {
                            std::sort(activeQs.begin(), activeQs.end(), [](const auto* a, const auto* b) {
                                return a->questId < b->questId;
                            });
                            const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                            const bool mmShown = minimapShown() && !inventoryOpen && map.width > 0 && map.height > 0;
                            float qtW = std::max(badgeW, 196.0f);
                            float qtX = mmBox.x + mmBox.w - qtW;
                            float qtY = mmShown ? (mmBox.y + mmBox.h + 6.0f) : (badgeY + 26.0f);
                            int showCount = std::min(2, static_cast<int>(activeQs.size()));
                            if (touchControlsVisible) {
                                if (portraitHud) {
                                    qtW = std::min(184.0f, mmBox.w + 72.0f);
                                    qtX = mmBox.x + mmBox.w - qtW;
                                    qtY = mmShown ? (mmBox.y + mmBox.h + 46.0f) : (hudTop + 46.0f);
                                } else {
                                    qtW = 152.0f;
                                    qtX = std::max(hudLeft, mmBox.x + mmBox.w - qtW);
                                    qtY = mmShown ? (mmBox.y + mmBox.h + 6.0f) : (hudTop + 36.0f);
                                }
                                showCount = 1;
                            }
                            // Objectives wrap onto a second line rather than being cut off; the title is shortened instead.
                            const float lineMaxW = qtW - 24.0f;
                            auto wrapObjective = [&](const std::string& text) {
                                std::vector<std::string> lines;
                                std::string rest = text;
                                while (!rest.empty() && lines.size() < 2) {
                                    if (measureUiText(rest) <= lineMaxW) { lines.push_back(rest); break; }
                                    std::size_t cut = rest.size();
                                    while (cut > 1 && measureUiText(rest.substr(0, cut)) > lineMaxW) --cut;
                                    const std::size_t space = rest.rfind(' ', cut);
                                    if (space != std::string::npos && space > 2) cut = space;
                                    if (lines.size() == 1) {
                                        std::string last = rest;
                                        while (last.size() > 3 && measureUiText(last + "..") > lineMaxW) i18n::utf8::popBack(last);
                                        lines.push_back(last.size() < rest.size() ? last + ".." : last);
                                        break;
                                    }
                                    lines.push_back(rest.substr(0, cut));
                                    rest = rest.substr(cut);
                                    while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
                                    rest = "  " + rest;
                                }
                                return lines;
                            };
                            struct ObjLine { std::string text; bool done; };
                            std::vector<std::vector<ObjLine>> objLines(static_cast<std::size_t>(showCount));
                            int totalRows = 0;
                            for (int qi = 0; qi < showCount; ++qi) {
                                ++totalRows;
                                const auto* qs = activeQs[static_cast<std::size_t>(qi)];
                                const auto qit = questCatalog.find(qs->questId);
                                if (qit == questCatalog.end()) continue;
                                const int objCount = std::min(2, static_cast<int>(qit->second.objectives.size()));
                                for (int oi = 0; oi < objCount; ++oi) {
                                    const int cur = (static_cast<std::size_t>(oi) < qs->objectiveCounts.size()) ? qs->objectiveCounts[static_cast<std::size_t>(oi)] : 0;
                                    const int req = qit->second.objectives[static_cast<std::size_t>(oi)].requiredCount;
                                    const std::string line = "- " + qit->second.objectives[static_cast<std::size_t>(oi)].description +
                                        " (" + std::to_string(cur) + "/" + std::to_string(req) + ")";
                                    for (auto& l : wrapObjective(line)) {
                                        objLines[static_cast<std::size_t>(qi)].push_back(ObjLine{std::move(l), cur >= req});
                                        ++totalRows;
                                    }
                                }
                            }
                            if (isTacticalMm && !activeQs.empty()) {
                                const auto* qs = activeQs[0];
                                const auto qit = questCatalog.find(qs->questId);
                                const std::string label = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                                std::string objLine;
                                bool allDone = false;
                                if (qit != questCatalog.end() && !qit->second.objectives.empty()) {
                                    allDone = true;
                                    std::size_t pickOi = 0;
                                    for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                        const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                        if (c < qit->second.objectives[oi].requiredCount) {
                                            if (allDone) pickOi = oi;
                                            allDone = false;
                                        }
                                    }
                                    const int cur = (pickOi < qs->objectiveCounts.size()) ? qs->objectiveCounts[pickOi] : 0;
                                    const int req = qit->second.objectives[pickOi].requiredCount;
                                    objLine = qit->second.objectives[pickOi].description + " " + std::to_string(cur) + "/" + std::to_string(req);
                                }
                                const float tW = touchControlsVisible ? 156.0f : std::max(180.0f, qtW);
                                float tY = mmShown ? (mmBox.y + mmBox.h + 22.0f) : qtY;
                                const auto& menu = tf.touchLayout.menuBtn; // under the radar on an upright phone
                                if (touchControlsVisible && mmShown && menu.y + menu.h > mmBox.y + mmBox.h) tY = std::max(tY, menu.y + menu.h + 23.0f);
                                const SDL_FRect qcR{mmBox.x + mmBox.w - tW, tY, tW, objLine.empty() ? 22.0f : 33.0f};
                                renderTacticalQuestTicker(tf, qcR, label, objLine, allDone);
                            } else if (touchControlsVisible && render::ui::skinMode() == render::ui::SkinMode::Terminal && !activeQs.empty()) {
                                const auto* qs = activeQs[0];
                                const auto qit = questCatalog.find(qs->questId);
                                std::string label = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                                std::string objLine;
                                if (qit != questCatalog.end() && !qit->second.objectives.empty()) {
                                    std::size_t pickOi = 0;
                                    for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                        const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                        if (c < qit->second.objectives[oi].requiredCount) { pickOi = oi; break; }
                                    }
                                    const int cur = (pickOi < qs->objectiveCounts.size()) ? qs->objectiveCounts[pickOi] : 0;
                                    const int req = qit->second.objectives[pickOi].requiredCount;
                                    objLine = "- " + qit->second.objectives[pickOi].description + " (" + std::to_string(cur) + "/" + std::to_string(req) + ")";
                                }
                                while (label.size() > 4 && measureUiText("> " + label) > qtW - 36.0f) {
                                    i18n::utf8::popBack(label);
                                }
                                std::vector<std::string> wrappedObj;
                                if (!objLine.empty()) wrappedObj = wrapObjective(objLine);
                                const float boxH = wrappedObj.empty() ? 24.0f : (24.0f + static_cast<float>(wrappedObj.size()) * 13.0f);
                                const SDL_FRect qcR{qtX, qtY, qtW, boxH};
                                questCardRect = qcR;
                                drawPanel(renderer, qcR, 8, 18, 34, 205);
                                SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                                drawScaledDebugText(renderer, qtX + 8.0f, qtY + 6.0f, 1.0f, "> " + label);
                                questCardInfoBtnRect = SDL_FRect{qtX + qtW - 23.0f, qtY + 4.0f, 17.0f, 16.0f};
                                render::ui::drawFantasyPanel(renderer, questCardInfoBtnRect, 14, 48, 72, 235, false);
                                SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                                drawScaledDebugText(renderer, questCardInfoBtnRect.x + 5.0f, questCardInfoBtnRect.y + 3.0f, 1.0f, "i");
                                for (std::size_t wi = 0; wi < wrappedObj.size(); ++wi) {
                                    SDL_SetRenderDrawColor(renderer, 203, 213, 225, 255);
                                    drawScaledDebugText(renderer, qtX + 8.0f, qtY + 22.0f + static_cast<float>(wi) * 13.0f, 0.85f, wrappedObj[wi]);
                                }
                            } else {
                            const float qtH = 26.0f + static_cast<float>(totalRows) * 15.0f;
                            const SDL_FRect qcR{qtX, qtY, qtW, qtH};
                            questCardRect = qcR;
                            drawWindowPanel(renderer, qcR, 205);
                            SDL_SetRenderDrawColor(renderer, 250, 218, 120, 255);
                            drawScaledDebugText(renderer, qtX + 10.0f, qtY + 7.0f, 1.0f, touchControlsVisible ? tr("Quest") : tr("Active Quests"));
                            questCardInfoBtnRect = SDL_FRect{qtX + qtW - 25.0f, qtY + 4.0f, 20.0f, 16.0f};
                            drawPanel(renderer, questCardInfoBtnRect, 24, 52, 86, 235);
                            SDL_SetRenderDrawColor(renderer, 165, 243, 252, 255);
                            SDL_RenderRect(renderer, &questCardInfoBtnRect);
                            drawScaledDebugText(renderer, questCardInfoBtnRect.x + 6.5f, questCardInfoBtnRect.y + 3.0f, 1.0f, "i");
                            float rowY = qtY + 24.0f;
                            for (int qi = 0; qi < showCount; ++qi) {
                                const auto* qs = activeQs[static_cast<std::size_t>(qi)];
                                const auto qit = questCatalog.find(qs->questId);
                                std::string qTitle = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                                bool allDone = false;
                                if (qit != questCatalog.end() && !qit->second.objectives.empty()) {
                                    allDone = true;
                                    for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                        const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                        if (c < qit->second.objectives[oi].requiredCount) { allDone = false; break; }
                                    }
                                }
                                if (measureUiText(qTitle) > qtW - 20.0f) {
                                    while (qTitle.size() > 3 && measureUiText(qTitle + "..") > qtW - 20.0f) i18n::utf8::popBack(qTitle);
                                    qTitle += "..";
                                }
                                SDL_SetRenderDrawColor(renderer, allDone ? 120 : 238, allDone ? 245 : 244, allDone ? 165 : 255, 255);
                                drawScaledDebugText(renderer, qtX + 10.0f, rowY, 1.0f, qTitle);
                                rowY += 15.0f;
                                for (const auto& ol : objLines[static_cast<std::size_t>(qi)]) {
                                    SDL_SetRenderDrawColor(renderer, ol.done ? 120 : 175, ol.done ? 240 : 198, ol.done ? 155 : 230, 255);
                                    drawScaledDebugText(renderer, qtX + 14.0f, rowY, 1.0f, ol.text);
                                    rowY += 15.0f;
                                }
                            }
                            }
                        }
                    }
                }
            }

}
