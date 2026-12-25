#include "app/TickFrame.hpp"

void AppContext::tickRenderWorld(TickFrame& tf) {
    auto bubbleFor = [&](const std::string& id) -> std::string {
        auto it = worldState.speechBubbles.find(id);
        if (it == worldState.speechBubbles.end()) return {};
        if (tf.nowMs >= it->second.expiresMs) return {};
        return it->second.text;
    };
    auto& lp = tf.lp; (void)lp;
    auto& barW = tf.barW; (void)barW;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& entities = tf.entities; (void)entities;
    auto& nbDraws = tf.nbDraws; (void)nbDraws;
    auto& renderResources = tf.renderResources; (void)renderResources;
    auto& density = tf.density; (void)density;
    auto& zoomScale = tf.zoomScale; (void)zoomScale;
    auto& localZLevel = tf.localZLevel; (void)localZLevel;
    auto& extras = tf.extras; (void)extras;
    auto& shakeOffX = tf.shakeOffX; (void)shakeOffX;
    auto& shakeOffY = tf.shakeOffY; (void)shakeOffY;
    auto& isFitOverview = tf.isFitOverview; (void)isFitOverview;
    auto& safeZoneMapIds = tf.safeZoneMapIds; (void)safeZoneMapIds;
    auto& renderCamX = tf.renderCamX; (void)renderCamX;
    auto& renderCamY = tf.renderCamY; (void)renderCamY;
    auto& heroName = tf.heroName; (void)heroName;
    auto& lvl = tf.lvl; (void)lvl;
    auto& xp = tf.xp; (void)xp;
    auto& curMoney = tf.curMoney; (void)curMoney;
    auto& vitalCount = tf.vitalCount; (void)vitalCount;
    auto& compactFrame = tf.compactFrame; (void)compactFrame;
    auto& frameW = tf.frameW; (void)frameW;
    auto& showFooter = tf.showFooter; (void)showFooter;
    auto& phoneStrip = tf.phoneStrip; (void)phoneStrip;
    auto& statusHidden = tf.statusHidden; (void)statusHidden;
    auto& unitFrameH = tf.unitFrameH; (void)unitFrameH;
    auto& barX = tf.barX; (void)barX;
    auto& vitalViews = tf.vitalViews; (void)vitalViews;

            if (online && !worldState.localCharacterId.empty()) {
                for (const auto& [id, pe] : worldState.players) {
                    const bool isLocal = (id == worldState.localCharacterId);
                    float castProg = -1.0f;
                    if (pe.castingSpellId > 0 && pe.castTotalTicks > 0) {
                        castProg = std::clamp(1.0f - static_cast<float>(pe.castRemainingTicks) / static_cast<float>(pe.castTotalTicks), 0.0f, 1.0f);
                    }
                    entities.push_back(render::RenderEntity{
                        id,
                        pe.name,
                        pe.spriteId,
                        isLocal ? localTileX : pe.visX,
                        isLocal ? localTileY : pe.visY,
                        isLocal ? localDir : pe.direction,
                        isLocal ? localMoving : pe.moving,
                        isLocal ? (nowMs < attackUntilMs) : false,
                        pe.hp,
                        pe.maxHp,
                        pe.paperdollLayers.empty() && isLocal ? localBaseLayers : pe.paperdollLayers,
                        bubbleFor(id),
                        isLocal ? (pe.isGhost || worldState.localIsGhost) : pe.isGhost,
                        castProg,
                        isLocal ? attackStartMs : 0ULL,
                        isLocal ? (nowMs < pickupUntilMs) : false,
                        isLocal ? pickupStartMs : 0ULL,
                        pe.hitFlashSec
                    });
                    bool inParty = false;
                    if (worldState.party.has_value()) {
                        const auto& mem = worldState.party->memberCharacterIds;
                        inParty = std::find(mem.begin(), mem.end(), id) != mem.end();
                    }
                    entities.back().nameKind = isLocal ? render::NameKind::SELF : inParty ? render::NameKind::PARTY : render::NameKind::OTHER_PLAYER;
                    entities.back().hitRecoilX = pe.hitRecoilX;
                    entities.back().hitRecoilY = pe.hitRecoilY;
                    entities.back().zLevel = pe.zLevel;
                    entities.back().altitudePx = pe.visAltitudePx;
                }
                const ui::HudButtonDef* rewriteBtn = nullptr;
                for (const auto& hb : game.hud.buttons) {
                    if (hb.action == "command:/rewrite") {
                        rewriteBtn = &hb;
                        break;
                    }
                }
                std::unordered_set<std::string> nextLiveCorrupted;
                for (const auto& [nid, ne] : worldState.npcs) {
                    const std::string resolvedName = resolveNpcName(ne.name, ne.npcId);
                    // Matched on the name as the game wrote it, not as translated.
                    std::string sourceName = ne.name;
                    if (sourceName.empty()) {
                        if (auto rit = contentCatalog.npcs.find(ne.npcId); rit != contentCatalog.npcs.end()) sourceName = rit->second.name;
                    }
                    const bool isCorr = (rewriteBtn != nullptr) && (sourceName.rfind("Corrupted ", 0) == 0);
                    if (!ne.alive) {
                        if (isCorr && liveCorruptedIds.count(nid) > 0) {
                            const float dx = ne.visX - localTileX;
                            const float dy = ne.visY - localTileY;
                            if (dx * dx + dy * dy <= 30.25f) {
                                glitchBurstStartMs = nowMs;
                            }
                        }
                        continue;
                    }
                    if (isCorr) nextLiveCorrupted.insert(nid);
                    std::string qm;
                    if (auto qit = worldState.npcQuestMarkers.find(ne.npcId); qit != worldState.npcQuestMarkers.end()) {
                        qm = qit->second;
                    }
                    entities.push_back(render::RenderEntity{
                        nid, resolvedName, resolveNpcSprite(ne.spriteId, ne.npcId),
                        ne.visX, ne.visY, ne.direction, ne.moving, (nowMs < ne.attackUntilMs), ne.hp, ne.maxHp, {}, bubbleFor(nid),
                        false, -1.0f, ne.attackStartMs, false, 0ULL, ne.hitFlashSec, std::move(qm), npcNameKind(ne)
                    });
                    entities.back().aura = npcAura(ne.npcId);
                    entities.back().corrupted = isCorr;
                    entities.back().hitRecoilX = ne.hitRecoilX;
                    entities.back().hitRecoilY = ne.hitRecoilY;
                    entities.back().altitudePx = ne.visAltitudePx;
                    if (auto nit = npcCatalog.find(ne.npcId); nit != npcCatalog.end()) {
                        entities.back().footprintWidth = std::clamp(nit->second.footprintWidth, 1, 8);
                        entities.back().footprintHeight = std::clamp(nit->second.footprintHeight, 1, 8);
                    }
                }
                liveCorruptedIds = std::move(nextLiveCorrupted);
                for (const auto& sm : worldState.seamMaps) {
                    auto oit = worldState.neighborOffsets.find(sm.mapId);
                    if (oit == worldState.neighborOffsets.end()) continue;
                    const float odx = static_cast<float>(oit->second.dx);
                    const float ody = static_cast<float>(oit->second.dy);
                    for (const auto& sp : sm.players) {
                        const auto mit = worldState.seamMotion.find("p:" + sp.characterId);
                        const float px = (mit != worldState.seamMotion.end() ? mit->second.visX : (sp.position.subPixel ? sp.position.pixelX / 32.0f : static_cast<float>(sp.position.tileX))) + odx;
                        const float py = (mit != worldState.seamMotion.end() ? mit->second.visY : (sp.position.subPixel ? sp.position.pixelY / 32.0f : static_cast<float>(sp.position.tileY))) + ody;
                        const bool mv = (mit != worldState.seamMotion.end() && mit->second.moving);
                        entities.push_back(render::RenderEntity{
                            sp.characterId, sp.name, sp.spriteId, px, py, sp.position.direction, mv, false, sp.hp, sp.maxHp, sp.paperdollLayers, {}, sp.isGhost
                        });
                        entities.back().zLevel = sp.position.zLevel;
                    }
                    for (const auto& sn : sm.npcs) {
                        if (!sn.alive) continue;
                        const auto mit = worldState.seamMotion.find("n:" + sn.instanceId);
                        const float nx = (mit != worldState.seamMotion.end() ? mit->second.visX : (sn.subPixel ? sn.pixelX / 32.0f : static_cast<float>(sn.tileX))) + odx;
                        const float ny = (mit != worldState.seamMotion.end() ? mit->second.visY : (sn.subPixel ? sn.pixelY / 32.0f : static_cast<float>(sn.tileY))) + ody;
                        const bool mv = (mit != worldState.seamMotion.end() && mit->second.moving);
                        std::string qm;
                        if (auto qit = worldState.npcQuestMarkers.find(sn.npcId); qit != worldState.npcQuestMarkers.end()) {
                            qm = qit->second;
                        }
                        state::NpcEntity kindOf;
                        kindOf.npcId = sn.npcId;
                        kindOf.maxHp = sn.maxHp;
                        kindOf.ownerId = sn.ownerId;
                        entities.push_back(render::RenderEntity{
                            sn.instanceId, resolveNpcName(sn.name, sn.npcId), resolveNpcSprite(sn.spriteId, sn.npcId),
                            nx, ny, sn.direction, mv, false, sn.hp, sn.maxHp, {}, {},
                            false, -1.0f, 0ULL, false, 0ULL, 0.0f, std::move(qm), npcNameKind(kindOf)
                        });
                        entities.back().aura = npcAura(sn.npcId);
                    }
                }
            } else {
                entities.push_back(render::RenderEntity{
                    "local", "OfflineHero", 1, localTileX, localTileY, localDir, localMoving, (nowMs < attackUntilMs), 100, 100, localBaseLayers, {}, false, -1.0f, attackStartMs, (nowMs < pickupUntilMs), pickupStartMs
                });
            }

            if (touchControlsVisible && online) {
                // Phones show fewer names: yourself, your target, your party and companions, quest givers, people within
                // 5 tiles and monsters within 3 (the rest are told apart by their colour; tap one to see its name).
                for (auto& e : entities) {
                    if (e.name.empty() || e.id == worldState.localCharacterId || e.id == selectedTargetId || !e.questMarker.empty()) continue;
                    if (e.nameKind == render::NameKind::PARTY || e.nameKind == render::NameKind::SELF) continue;
                    const float reach = e.nameKind == render::NameKind::HOSTILE ? 3.0f : 5.0f;
                    if (std::hypot(e.tileX - localTileX, e.tileY - localTileY) > reach) e.name.clear();
                }
            }

            for (const auto& [nbId, off] : worldState.neighborOffsets) {
                if (nbId <= 0 || nbId == map.id) continue;
                const auto* neighbor = mapCache.find(nbId);
                if (neighbor && neighbor->width > 0) {
                    nbDraws.push_back(render::NeighborMapDraw{neighbor, off.dx, off.dy});
                }
            }

            renderResources = worldState.resources;
            for (const auto& sm : worldState.seamMaps) {
                auto oit = worldState.neighborOffsets.find(sm.mapId);
                if (oit == worldState.neighborOffsets.end()) continue;
                for (const auto& sr : sm.resources) {
                    protocol::MapResourceState shifted = sr;
                    shifted.tileX += oit->second.dx;
                    shifted.tileY += oit->second.dy;
                    renderResources["s:" + std::to_string(sm.mapId) + ":" + std::to_string(sr.tileX) + "," + std::to_string(sr.tileY)] = std::move(shifted);
                }
            }

            density = SDL_GetWindowDisplayScale(window);
            zoomScale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
            if (worldState.cameraFx.overrideZoom > 0.0f) {
                zoomScale = std::clamp(worldState.cameraFx.overrideZoom * density, 0.25f, 6.0f);
            }
            localZLevel = 0;
            if (online) {
                if (const auto pit = worldState.players.find(worldState.localCharacterId); pit != worldState.players.end()) {
                    localZLevel = pit->second.zLevel;
                }
            }
            extras = render::RenderWorldExtras{
                &worldState.groundItems,
                &worldState.projectiles,
                &worldState.floatingTexts,
                &worldState.particles,
                &worldState.bossTelegraphs,
                &worldState.skillEffects,
                &worldState.healthOrbs,
                &renderResources,
                &worldState.activeAnimations,
                &animationCatalog,
                &worldState.worldObjects,
                &worldState.questGuides,
                selectedTargetId,
                uiFont.get(),
                &nbDraws,
                &itemCatalog,
                true,
                localTileX,
                localTileY,
                localZLevel
            };
            shakeOffX = 0.0f; shakeOffY = 0.0f;
            if (screenShakeEnabled && shakeIntensity > 0.05f) {
                const float tS = static_cast<float>(nowMs) * 0.055f;
                shakeOffX = (std::sin(tS * 1.7f) * shakeIntensity) / 32.0f;
                shakeOffY = (std::cos(tS * 2.3f) * shakeIntensity) / 32.0f;
            }
            isFitOverview = (zoomSetting == core::WorldZoom::FIT);
            extras.tilt = isFitOverview ? 0.0f : (cameraTilt == 0 ? 0.0f : cameraTiltCurrent);
            extras.cameraYawRad = isFitOverview ? 0.0f : (cameraTilt == 0 ? 0.0f : cameraYawRad);
            extras.lowQuality = touchSeen;
            extras.nameRangeTiles = game.nameRangeTiles;
            extras.colorblindPalette = colorblindPalette;
            extras.highContrast = highContrast;
            extras.reducedMotion = reducedMotion;
            extras.objectSprites = &objectSprites;
            extras.worldTick = serverTickEstimate.at(nowMs);
            for (const auto& [mid, md] : mapCache.all()) {
                if (md.moral == "SAFE_ZONE") safeZoneMapIds.insert(mid);
            }
            extras.safeZoneMapIds = &safeZoneMapIds;
            if (game.hasFarming && !onCombatMap() && !editorMode && map.width > 0 && map.height > 0 &&
                (game.tillableMapIds.empty() ||
                 std::find(game.tillableMapIds.begin(), game.tillableMapIds.end(), worldState.activeMapId) != game.tillableMapIds.end())) {
                int fdx = 0, fdy = 0;
                switch (localDir) {
                    case protocol::Direction::UP: fdy = -1; break;
                    case protocol::Direction::DOWN: fdy = 1; break;
                    case protocol::Direction::LEFT: fdx = -1; break;
                    case protocol::Direction::RIGHT: fdx = 1; break;
                    case protocol::Direction::UP_LEFT: fdx = -1; fdy = -1; break;
                    case protocol::Direction::UP_RIGHT: fdx = 1; fdy = -1; break;
                    case protocol::Direction::DOWN_LEFT: fdx = -1; fdy = 1; break;
                    case protocol::Direction::DOWN_RIGHT: fdx = 1; fdy = 1; break;
                }
                const int ftx = static_cast<int>(std::round(localTileX)) + fdx;
                const int fty = static_cast<int>(std::round(localTileY)) + fdy;
                if (ftx >= 0 && fty >= 0 && ftx < map.width && fty < map.height) {
                    int tone = 0; // green = tillable / plantable
                    if (const auto* cell = map.cellAt(ftx, fty); cell && cell->isBlockedAtZ(0)) {
                        tone = 3; // coral = blocked
                    } else {
                        for (const auto& [_, wo] : worldState.worldObjects) {
                            if (wo.tileX != ftx || wo.tileY != fty) continue;
                            const auto look = objectSprites.lookOf(wo, extras.worldTick);
                            if (look.ready) { tone = 2; break; } // gold = ready to harvest / collect
                            if (wo.kind == "soil") {
                                if (wo.data.count("crop") && !look.watered) tone = 1; // blue = needs water
                                else tone = 0;
                            } else {
                                tone = 2; // gold = interactive object
                            }
                            break;
                        }
                    }
                    extras.showTileCursor = true;
                    extras.cursorTileX = ftx;
                    extras.cursorTileY = fty;
                    extras.cursorTone = tone;
                }
            }
            extras.losFogEnabled = game.losFogEnabled && !(game.losSafeZonesFullVision && map.moral == "SAFE_ZONE");
            extras.losVisionRadius = game.losVisionRadius;
            extras.losHideEntities = game.losHideEntities;
            extras.losShroudMemory = game.losShroudMemory;
            extras.tileHighlights = &worldState.tactics.flatHighlights;
            extras.selectedEntityIds = &worldState.tactics.selectedIds;
            extras.swarmEntities = &worldState.swarmEntities;
            extras.lighting = &game.lighting;
            for (const auto& hb : game.hud.buttons) {
                if (hb.action == "command:/rewrite") {
                    std::string lbl = hb.label;
                    for (char& ch : lbl) {
                        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                    }
                    if (!hb.key.empty() && !touchControlsVisible && !extras.lowQuality) {
                        extras.rewriteCallout = "[" + hb.key + "] " + lbl;
                    } else {
                        extras.rewriteCallout = lbl;
                    }
                    break;
                }
            }
            renderCamX = isFitOverview ? (map.width * 0.5f) : (camTileX + shakeOffX);
            renderCamY = isFitOverview ? (map.height * 0.5f) : (camTileY + shakeOffY);
            if (game.ui.sceneMode == "ui_only") {
                SDL_SetRenderDrawColor(renderer, 10, 14, 24, 255);
                SDL_RenderClear(renderer);
            } else {
                mapRenderer->render(renderer, map, game.sprites, renderCamX, renderCamY, entities, sw, sh, zoomScale, nowMs, sceneDaylight(nowMs), extras);
                renderTwinStickReticle(tf);
            }
            if (mapTransitionStartMs != 0) {
                const int style = render::mapTransitionFrom(game.mapTransition);
                const float elapsed = static_cast<float>(nowMs - mapTransitionStartMs);
                if (elapsed >= render::mapTransitionDurationMs(style)) {
                    mapTransitionStartMs = 0;
                } else {
                    std::uint8_t tr = 60, tg = 170, tb = 230;
                    if (!map.motesStyle.empty() && !map.motesColorHex.empty()) {
                        const auto ms = render::moteStyleFrom(map.motesStyle, map.motesColorHex, 0.5f);
                        tr = ms.r; tg = ms.g; tb = ms.b;
                    } else if (map.grade && !map.gradeKeyHex.empty()) {
                        const auto ms = render::moteStyleFrom("data", map.gradeKeyHex, 0.5f);
                        tr = ms.r; tg = ms.g; tb = ms.b;
                    }
                    render::drawMapTransition(renderer, style, elapsed, static_cast<float>(sw), static_cast<float>(sh), tr, tg, tb);
                }
            }

            // Live Map Editor Viewport Overlays (grid, blocked tiles, brush footprint)
            if (editorMode && map.width > 0 && map.height > 0) {
                const float scale = zoomScale;
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                const float vw = static_cast<float>(sw) / scale;
                const float vh = static_cast<float>(sh) / scale;
                const float padX = vw * 0.30f, padY = vh * 0.30f;
                const float minCx = -padX, maxCx = map.width * ts - vw + padX;
                const float minCy = -padY, maxCy = map.height * ts - vh + padY;
                const float camX = (minCx >= maxCx) ? (map.width * ts - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
                const float camY = (minCy >= maxCy) ? (map.height * ts - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
                const int vx0 = std::max(0, static_cast<int>(std::floor(camX / ts)));
                const int vx1 = std::min(map.width - 1, static_cast<int>(std::ceil((camX + vw) / ts)));
                const int vy0 = std::max(0, static_cast<int>(std::floor(camY / ts)));
                const int vy1 = std::min(map.height - 1, static_cast<int>(std::ceil((camY + vh) / ts)));
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                if (mapEditor.showGrid) {
                    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 36);
                    for (int gx = vx0; gx <= vx1 + 1; ++gx) {
                        const float sx = std::round((static_cast<float>(gx) * ts - camX) * scale);
                        SDL_RenderLine(renderer, sx, 0.0f, sx, static_cast<float>(sh));
                    }
                    for (int gy = vy0; gy <= vy1 + 1; ++gy) {
                        const float sy = std::round((static_cast<float>(gy) * ts - camY) * scale);
                        SDL_RenderLine(renderer, 0.0f, sy, static_cast<float>(sw), sy);
                    }
                }
                if (mapEditor.showBlocks || mapEditor.tool == editor::MapEditorTool::BLOCK_ATTR) {
                    SDL_SetRenderDrawColor(renderer, 235, 58, 58, 115);
                    for (int by = vy0; by <= vy1; ++by) {
                        for (int bx = vx0; bx <= vx1; ++bx) {
                            if (map.isBlocked(bx, by)) {
                                SDL_FRect br{
                                    std::round((static_cast<float>(bx) * ts - camX) * scale),
                                    std::round((static_cast<float>(by) * ts - camY) * scale),
                                    ts * scale, ts * scale
                                };
                                SDL_RenderFillRect(renderer, &br);
                            }
                        }
                    }
                }
                if (editorHoverTileX >= 0 && editorHoverTileY >= 0 &&
                    editorHoverTileX < map.width && editorHoverTileY < map.height) {
                    const int fw = (mapEditor.tool == editor::MapEditorTool::BRUSH) ? mapEditor.brushWidth : 1;
                    const int fh = (mapEditor.tool == editor::MapEditorTool::BRUSH) ? mapEditor.brushHeight : 1;
                    SDL_FRect hr{
                        std::round((static_cast<float>(editorHoverTileX) * ts - camX) * scale),
                        std::round((static_cast<float>(editorHoverTileY) * ts - camY) * scale),
                        static_cast<float>(fw) * ts * scale,
                        static_cast<float>(fh) * ts * scale
                    };
                    SDL_SetRenderDrawColor(renderer, 255, 218, 92, 235);
                    SDL_RenderRect(renderer, &hr);
                }
                // Event markers on current map
                for (const auto& [eid, ev] : contentCatalog.events) {
                    if (ev.value("mapId", 0) != map.id) continue;
                    const int ex = ev.value("tileX", -1);
                    const int ey = ev.value("tileY", -1);
                    if (ex < vx0 || ex > vx1 || ey < vy0 || ey > vy1) continue;
                    const bool isSel = eventEditor.hasDraft() && !eventEditor.isCommonEvent() && eventEditor.draftId() == eid;
                    SDL_FRect er{
                        std::round((static_cast<float>(ex) * ts - camX) * scale) + 2.0f,
                        std::round((static_cast<float>(ey) * ts - camY) * scale) + 2.0f,
                        ts * scale - 4.0f,
                        ts * scale - 4.0f
                    };
                    SDL_SetRenderDrawColor(renderer, isSel ? 255 : 230, isSel ? 225 : 175, isSel ? 80 : 50, isSel ? 120 : 72);
                    SDL_RenderFillRect(renderer, &er);
                    SDL_SetRenderDrawColor(renderer, 255, 225, 110, 235);
                    SDL_RenderRect(renderer, &er);
                    drawScaledDebugText(renderer, er.x + 3.0f, er.y + 2.0f, 1.0f, "E" + std::to_string(eid));
                }
                // Warp markers on current map
                if (mapEditor.showWarps || mapEditor.tool == editor::MapEditorTool::WARP) {
                    for (int wy = vy0; wy <= vy1; ++wy) {
                        for (int wx = vx0; wx <= vx1; ++wx) {
                            const auto* cell = map.cellAt(wx, wy);
                            if (!cell || !cell->isWarp) continue;
                            int targetMapId = 0;
                            for (const auto& a : cell->attributes) {
                                if (a.is_object() && a.value("_type", "") == "warp") {
                                    targetMapId = a.value("targetMapId", 0);
                                    break;
                                }
                            }
                            SDL_FRect wr{
                                std::round((static_cast<float>(wx) * ts - camX) * scale) + 2.0f,
                                std::round((static_cast<float>(wy) * ts - camY) * scale) + 2.0f,
                                ts * scale - 4.0f,
                                ts * scale - 4.0f
                            };
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, 72);
                            SDL_RenderFillRect(renderer, &wr);
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, 225);
                            SDL_RenderRect(renderer, &wr);
                            drawScaledDebugText(renderer, wr.x + 3.0f, wr.y + 2.0f, 1.0f, "W" + std::to_string(targetMapId));
                        }
                    }
                }
                // NPC spawn markers on current map
                if ((mapEditor.showSpawns || mapEditor.tool == editor::MapEditorTool::NPC_SPAWN) &&
                    map.extraFields.is_object() && map.extraFields.contains("npcSpawns") && map.extraFields["npcSpawns"].is_array()) {
                    for (const auto& sp : map.extraFields["npcSpawns"]) {
                        if (!sp.is_object()) continue;
                        const int sx = sp.value("x", -1);
                        const int sy = sp.value("y", -1);
                        const int nid = sp.value("npcId", 0);
                        if (sx < vx0 || sx > vx1 || sy < vy0 || sy > vy1) continue;
                        SDL_FRect nr{
                            std::round((static_cast<float>(sx) * ts - camX) * scale) + 3.0f,
                            std::round((static_cast<float>(sy) * ts - camY) * scale) + 3.0f,
                            ts * scale - 6.0f,
                            ts * scale - 6.0f
                        };
                        SDL_SetRenderDrawColor(renderer, 74, 222, 128, 72);
                        SDL_RenderFillRect(renderer, &nr);
                        SDL_SetRenderDrawColor(renderer, 74, 222, 128, 225);
                        SDL_RenderRect(renderer, &nr);
                        drawScaledDebugText(renderer, nr.x + 3.0f, nr.y + 2.0f, 1.0f, "N" + std::to_string(nid));
                    }
                }
            }

            {
                const auto desiredSkin = game.uiSkin == "tactical"
                    ? render::ui::SkinMode::Tactical
                    : (game.uiSkin == "terminal"
                        ? render::ui::SkinMode::Terminal
                        : (game.uiSkin == "cozy" ? render::ui::SkinMode::Cozy : render::ui::SkinMode::Classic));
                if (render::ui::skinMode() != desiredSkin) {
                    render::ui::setSkinMode(desiredSkin);
                    clearMinimap();
                }
            }

            // Top-left RPG Unit Frame (Player Portrait, Name, Level, Vitals, XP, Currency, Stat Pts)
            lp = worldState.localPlayer();
            if (lp && !lp->paperdollLayers.empty() && !worldState.localCharacterId.empty()) {
                cachedCharLayers[worldState.localCharacterId] = lp->paperdollLayers;
#ifdef __EMSCRIPTEN__
                nlohmann::json arr = nlohmann::json::array();
                for (const auto& l : lp->paperdollLayers) {
                    if (l.slot == protocol::PaperdollSlot::TOOL) continue;
                    nlohmann::json jl = {{"slot", static_cast<int>(l.slot)}, {"spriteId", l.spriteId}};
                    if (l.tintHex.has_value()) jl["tintHex"] = *l.tintHex;
                    arr.push_back(std::move(jl));
                }
                const std::string dump = arr.dump();
                if (cachedCharLayerJson[worldState.localCharacterId] != dump) {
                    cachedCharLayerJson[worldState.localCharacterId] = dump;
                    EM_ASM({
                        try {
                            localStorage.setItem('morgana_char_layers_' + UTF8ToString($0), UTF8ToString($1));
                        } catch (e) {}
                    }, worldState.localCharacterId.c_str(), dump.c_str());
                }
#endif
            }
            heroName = (lp && !lp->name.empty()) ? lp->name : (online ? username : "OfflineHero");
            lvl = online ? worldState.localLevel : 1;
            xp = online ? worldState.localXp : 0;
            curMoney = (online && currencyItemId > 0) ? worldState.countItem(currencyItemId) : 0;
            vitalCount = game.vitals.empty() ? 2 : std::min(4, static_cast<int>(game.vitals.size()));
            // Unit frame: portrait with level badge | name + currency, HP, MP, then the other vitals as a pair of
            // half bars | a full-width EXP bar under it all | a footer for stat points and desktop key hints.
            compactFrame = touchControlsVisible;
            frameW = compactFrame ? 236.0f : 268.0f;
            showFooter = (worldState.unspentStatPoints > 0) || !compactFrame;
            // Phones get a thin status strip (name, level, HP and SP bars) instead of the portrait frame; experience and
            // stat points live in the Character window there (kPhoneStripW x kPhoneStripH, tapping it opens that window).
            phoneStrip = touchControlsVisible;
            // `hud.hide: ["status"]`: the game draws its own (no unit frame, no phone strip, and nothing makes room for one).
            statusHidden = game.hud.hides("status") || game.ui.sceneMode == "ui_only";
            unitFrameH = statusHidden ? 0.0f : (game.ui.twinStickAim ? 58.0f : (phoneStrip ? kPhoneStripH : (showFooter ? 104.0f : 87.0f)));

            barX = 16.0f + 52.0f + 10.0f; // right of the 52 px portrait at x 16
            barW = 10.0f + frameW - 8.0f - barX;
            questCardRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            targetFrameRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            phoneStripHitRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            ghostReturnBtnRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            partyCardHits.clear();
            if (statusHidden || game.ui.twinStickAim) {
                // Nothing: the game's own HUD shows what it wants.
            } else if (!phoneStrip) {
            const SDL_FRect unitRect{10.0f, 10.0f, frameW, unitFrameH};
            phoneStripHitRect = unitRect;
            drawPanel(renderer, unitRect, 12, 16, 26, 205);

            // Player Portrait Icon (click opens Character window)
            const SDL_FRect portraitR{16.0f, 16.0f, 52.0f, 52.0f};
            drawPanel(renderer, portraitR, 20, 28, 44, 240);
            const auto& portraitLayers = (lp && !lp->paperdollLayers.empty()) ? lp->paperdollLayers : localBaseLayers;
            if (!portraitLayers.empty()) {
                std::ostringstream keySs;
                keySs << "body:" << (lp ? lp->spriteId : 0) << '|';
                for (const auto& l : portraitLayers) {
                    keySs << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
                }
                if (!previewTex || previewKey != keySs.str()) {
                    clearPreview();
                    previewKey = keySs.str();
                    const auto composed = render::PaperdollComposer::resolveCharacterLayers(
                        portraitLayers, {}, protocol::Direction::DOWN
                    );
                    const auto frame = render::PaperdollComposer::composeCell(
                        composed, protocol::Direction::DOWN, game.sprites.cellWidth, game.sprites.cellHeight, 0, 0,
                        [this, lp](int id) { return assets->getPaperdollSheet(id, lp ? lp->spriteId : 0); },
                        lp ? assets->getSpriteSheet(lp->spriteId) : nullptr
                    );
                    previewTex = assets->createNearestTexture(frame);
                }
                if (previewTex) {
                    const SDL_FRect src{8.0f, 0.0f, 48.0f, 48.0f};
                    const SDL_FRect dst{portraitR.x + 2.0f, portraitR.y + 2.0f, portraitR.w - 4.0f, portraitR.h - 4.0f};
                    SDL_RenderTexture(renderer, previewTex, &src, &dst);
                }
            } else if (lp && lp->spriteId > 0 && assets) {
                const std::string key = "sprite:" + std::to_string(lp->spriteId);
                if (!previewTex || previewKey != key) {
                    clearPreview();
                    previewKey = key;
                    if (const auto* sheet = assets->getSpriteSheet(lp->spriteId)) {
                        const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
                        const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
                        render::RgbaBuffer cell(cw, ch);
                        for (int y = 0; y < ch; ++y) {
                            for (int x = 0; x < cw; ++x) {
                                cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                                    sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                            }
                        }
                        previewTex = assets->createNearestTexture(cell);
                    }
                }
                if (previewTex) {
                    const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
                    const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
                    const SDL_FRect src{cw * 0.16f, ch * 0.04f, cw * 0.68f, ch * 0.56f};
                    const SDL_FRect dst{portraitR.x + 2.0f, portraitR.y + 2.0f, portraitR.w - 4.0f, portraitR.h - 4.0f};
                    SDL_RenderTexture(renderer, previewTex, &src, &dst);
                }
            }
            render::ui::drawPortraitFrame(renderer, portraitR);

            // Level badge on the portrait's lower-right corner
            {
                const std::string lvTxt = std::to_string(lvl);
                const float lvW = std::max(22.0f, measureUiText(lvTxt) + 10.0f);
                const SDL_FRect lvR{portraitR.x + portraitR.w - lvW + 5.0f, portraitR.y + portraitR.h - 11.0f, lvW, 16.0f};
                render::ui::drawFantasyPanel(renderer, lvR, 72, 46, 14, 248, false);
                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                drawScaledDebugText(renderer, lvR.x + (lvR.w - measureUiText(lvTxt)) * 0.5f, lvR.y + 4.0f, 1.0f, lvTxt);
            }

            {
                const std::string moneyTxt = (online && currencyItemId > 0) ? std::to_string(curMoney) + "g" : "";
                std::string nameTxt = heroName + (worldState.localIsGhost ? tr(" [GHOST]") : "");
                const std::size_t maxNameChars = static_cast<std::size_t>(std::max(4.0f, (barW - (moneyTxt.empty() ? 0.0f : measureUiText(moneyTxt) + 8.0f)) / 8.0f));
                if (nameTxt.size() > maxNameChars) nameTxt = nameTxt.substr(0, maxNameChars - 2) + "..";
                SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : 248, worldState.localIsGhost ? 200 : 236, worldState.localIsGhost ? 255 : 200, 255);
                drawScaledDebugText(renderer, barX, 17.0f, 1.0f, nameTxt);
                if (!moneyTxt.empty()) {
                    SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                    drawScaledDebugText(renderer, barX + barW - measureUiText(moneyTxt), 17.0f, 1.0f, moneyTxt);
                }
            }
            } // !phoneStrip

            if (game.vitals.empty()) {
                const Uint8 hpR = colorblindPalette ? 235 : 208;
                const Uint8 hpG = colorblindPalette ? 138 : 48;
                const Uint8 hpB = colorblindPalette ? 32 : 56;
                vitalViews.push_back({online ? worldState.localHp : 100, online ? std::max(1, worldState.localMaxHp) : 100, hpR, hpG, hpB, localHpTrail, "HP", tr("Health")});
                vitalViews.push_back({online ? worldState.localMp : 20, online ? std::max(1, worldState.localMaxMp) : 20, 44, 112, 218, 0.0f, "MP", tr("Mana")});
            } else {
                for (int i = 0; i < vitalCount; ++i) {
                    const auto& vd = game.vitals[static_cast<std::size_t>(i)];
                    int cur = 100, maxV = 100;
                    if (online) {
                        if (auto vit = worldState.vitals.find(vd.id); vit != worldState.vitals.end()) {
                            cur = vit->second.cur;
                            maxV = std::max(1, vit->second.max);
                        } else if (vd.id == "hp") {
                            cur = worldState.localHp; maxV = std::max(1, worldState.localMaxHp);
                        } else if (vd.id == "mp") {
                            cur = worldState.localMp; maxV = std::max(1, worldState.localMaxMp);
                        } else if (vd.id == "stamina") {
                            cur = worldState.localStamina; maxV = std::max(1, worldState.localMaxStamina);
                        }
                    }
                    Uint8 vr = 208, vg = 48, vb = 56;
                    parseHexColor(vd.colorHex, vr, vg, vb);
                    if (colorblindPalette && vd.id == "hp") {
                        vr = 235; vg = 138; vb = 32;
                    }
                    vitalViews.push_back({cur, maxV, vr, vg, vb, (vd.id == "hp") ? localHpTrail : 0.0f, vd.shortName, vd.name});
                }
            }

}
