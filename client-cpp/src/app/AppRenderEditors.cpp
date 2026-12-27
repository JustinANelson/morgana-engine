#include "app/TickFrame.hpp"
#include "app/AppTacticsUi.hpp"

void AppContext::tickRenderEditors(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& pw = tf.pw; (void)pw;
    auto& ph = tf.ph; (void)ph;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& dpiScaleX = tf.dpiScaleX; (void)dpiScaleX;
    auto& dpiScaleY = tf.dpiScaleY; (void)dpiScaleY;

        if (screen != ClientScreen::IN_WORLD) {
            const std::string verTag = std::string("v") + MORGANA_CLIENT_VERSION + "-" + MORGANA_BUILD_SHA;
            const float vw = (gUiFont && gUiFont->isLoaded()) ? gUiFont->measureWidth(verTag, 1.0f) : measureUiText(verTag);
            SDL_SetRenderDrawColor(renderer, 145, 165, 198, 210);
            drawScaledDebugText(renderer, static_cast<float>(sw) - vw - 14.0f, sh < 480 ? 1.0f : static_cast<float>(sh) - 20.0f, 1.0f, verTag);
        }

        if (audioEngine) audioEngine->update();
        drawAssetProgress();
        if (editorMode && screen == ClientScreen::IN_WORLD) {
            if (auto tsIt = contentCatalog.rawByFolder.find("tilesets"); tsIt != contentCatalog.rawByFolder.end()) {
                static std::size_t sLoadedTsHash = 0;
                const std::size_t h = tsIt->second.size() * 131u + static_cast<std::size_t>(map.id);
                if (h != sLoadedTsHash || !editorTilesetRules.hasAutotiles()) {
                    editorTilesetRules.load(tsIt->second);
                    sLoadedTsHash = h;
                }
            }
            mapEditor.tilesetRules = &editorTilesetRules;
            const auto ea = editorUi.renderPanels(
                renderer, mapEditor, eventEditor, showEventEditor,
                contentEditor, showContentEditor, contentCatalog, game, *assets, online && ws.isConnected()
            );
            SDL_SetRenderScale(renderer, dpiScaleX, dpiScaleY);
            if (ea.draftModified && mapEditor.hasDraft()) {
                map = mapEditor.draft();
                clearMinimap();
            }
            if (ea.pasteAtHover && mapEditor.hasDraft()) {
                const auto* lpP = worldState.localPlayer();
                const int px = editorHoverTileX >= 0 ? editorHoverTileX : (lpP ? static_cast<int>(std::lround(lpP->targetX)) : 0);
                const int py = editorHoverTileY >= 0 ? editorHoverTileY : (lpP ? static_cast<int>(std::lround(lpP->targetY)) : 0);
                if (mapEditor.pasteAt(px, py)) {
                    map = mapEditor.draft();
                    clearMinimap();
                }
            }
            if (ea.switchMapId > 0) {
                if (online && ws.isConnected()) {
                    sendChatMessage("/warp " + std::to_string(ea.switchMapId) + " 5 5");
                } else if (const auto* cached = mapCache.find(ea.switchMapId)) {
                    map = *cached;
                    mapEditor.load(map);
                    clearMinimap();
                }
            }
            if (ea.createNewMap) {
                int nextId = std::max(1, map.id);
                if (auto it = contentCatalog.rawByFolder.find("maps"); it != contentCatalog.rawByFolder.end()) {
                    for (const auto& [mid, _] : it->second) nextId = std::max(nextId, mid);
                }
                ++nextId;
                world::MapDefinition newMap;
                newMap.id = nextId;
                newMap.name = "Map " + std::to_string(nextId);
                newMap.width = 20;
                newMap.height = 20;
                newMap.tileSize = 32;
                newMap.moral = "SAFE_ZONE";
                newMap.weather = "NONE";
                newMap.ambientLightHex = "#FFFFFF";
                newMap.cells.resize(static_cast<std::size_t>(newMap.width * newMap.height));
                for (auto& cell : newMap.cells) {
                    cell.layers[0] = world::TileRef{1, 0, 0};
                }
                mapEditor.load(newMap);
                map = mapEditor.draft();
                clearMinimap();
            }
            if (ea.saveServer) saveEditedMapToServer();
            if (ea.saveLocal) saveEditedMapLocal();
            if (ea.saveAllAndClose) {
                if (mapEditor.isDirty()) saveEditedMapToServer();
                if (eventEditor.isDirty()) saveEditedEventToServer();
                if (contentEditor.isDirty()) saveEditedContentToServer();
                editorMode = false;
                editorStrokeActive = false;
                mapEditor.cancelRect();
            }
            if (ea.discardAndClose) {
                if (mapEditor.revert()) {
                    map = mapEditor.draft();
                    clearMinimap();
                }
                eventEditor.revert();
                contentEditor.revert();
                editorMode = false;
                editorStrokeActive = false;
                mapEditor.cancelRect();
            }
            if (ea.revert && mapEditor.revert()) {
                map = mapEditor.draft();
                clearMinimap();
            }
            if (ea.closeEditor) {
                editorMode = false;
                editorStrokeActive = false;
                mapEditor.cancelRect();
            }
            if (ea.eventActions.selectEventId > 0) {
                auto it = contentCatalog.events.find(ea.eventActions.selectEventId);
                if (it != contentCatalog.events.end()) eventEditor.loadEvent(it->second);
            }
            if (ea.eventActions.selectCommonEventId > 0) {
                auto it = contentCatalog.commonEvents.find(ea.eventActions.selectCommonEventId);
                if (it != contentCatalog.commonEvents.end()) eventEditor.loadCommonEvent(it->second);
            }
            if (ea.eventActions.createEventAtMap) {
                int maxId = 0;
                for (const auto& [id, _] : contentCatalog.events) maxId = std::max(maxId, id);
                const auto* lpEv = worldState.localPlayer();
                const int ex = lpEv ? static_cast<int>(std::lround(lpEv->targetX)) : 0;
                const int ey = lpEv ? static_cast<int>(std::lround(lpEv->targetY)) : 0;
                eventEditor.createNewEvent(maxId + 1, map.id, ex, ey);
            }
            if (ea.eventActions.createCommonEvent) {
                createNewCommonEvent();
            }
            if (ea.eventActions.saveServer) saveEditedEventToServer();
            if (ea.eventActions.saveLocal) saveEditedEventLocal();
            if (ea.eventActions.testRun) testEditedEventOnServer();
            if (ea.eventActions.revert) eventEditor.revert();

            if (ea.contentActions.createNew && ea.contentActions.selectKind.has_value()) {
                createContentRecord(*ea.contentActions.selectKind);
            } else if (ea.contentActions.selectKind.has_value()) {
                selectContentRecord(*ea.contentActions.selectKind, ea.contentActions.selectId);
            }
            if (ea.contentActions.duplicateCurrent) duplicateContentRecord();
            if (ea.contentActions.saveServer) saveEditedContentToServer();
            if (ea.contentActions.saveLocal) saveEditedContentLocal();
            if (ea.contentActions.revert) contentEditor.revert();
            if (ea.artImport.has_value() && online && ws.isConnected()) {
                nlohmann::json pkt{
                    {"pkt", "c_admin_import_art"},
                    {"kind", ea.artImport->kind},
                    {"assetId", ea.artImport->assetId},
                    {"pngBase64", ea.artImport->pngBase64}
                };
                ws.sendText(pkt.dump());
                clientLog.info("Sent c_admin_import_art for " + ea.artImport->kind + " #" + std::to_string(ea.artImport->assetId));
            }
        }
        if (screenFlashAlpha > 0.005f) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            const Uint8 fa = static_cast<Uint8>(std::clamp(screenFlashAlpha, 0.0f, 0.35f) * 255.0f);
            SDL_SetRenderDrawColor(renderer, screenFlashR, screenFlashG, screenFlashB, fa);
            SDL_FRect fRect{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
            SDL_RenderFillRect(renderer, &fRect);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        }
        if (worldState.cameraFx.hasOverlay()) {
            const auto& fx = worldState.cameraFx;
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            const SDL_FRect fullR{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
            if (fx.tintAlpha > 0.004f) {
                SDL_SetRenderDrawColor(renderer, fx.tintR, fx.tintG, fx.tintB, static_cast<Uint8>(std::clamp(fx.tintAlpha, 0.0f, 1.0f) * 255.0f));
                SDL_RenderFillRect(renderer, &fullR);
            }
            if (fx.fadeAlpha > 0.004f) {
                SDL_SetRenderDrawColor(renderer, fx.fadeR, fx.fadeG, fx.fadeB, static_cast<Uint8>(std::clamp(fx.fadeAlpha, 0.0f, 1.0f) * 255.0f));
                SDL_RenderFillRect(renderer, &fullR);
            }
            if (fx.letterboxFrac > 0.004f) {
                const float bh = std::round(static_cast<float>(sh) * std::clamp(fx.letterboxFrac, 0.0f, 0.25f));
                SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                SDL_FRect topB{0.0f, 0.0f, static_cast<float>(sw), bh};
                SDL_FRect botB{0.0f, static_cast<float>(sh) - bh, static_cast<float>(sw), bh};
                SDL_RenderFillRect(renderer, &topB);
                SDL_RenderFillRect(renderer, &botB);
            }
        }
        if (glitchBurstStartMs != 0) {
            const float elapsed = static_cast<float>(nowMs - glitchBurstStartMs);
            if (elapsed >= 440.0f) {
                glitchBurstStartMs = 0;
            } else {
                if (elapsed < 260.0f) {
                    render::drawGlitchBurst(renderer, elapsed / 260.0f, static_cast<float>(sw), static_cast<float>(sh));
                }
                if (!reducedMotion) {
                    const float p = elapsed / 440.0f;
                    const float ease = std::sin(p * 3.14159265f);
                    const float barH = std::round(22.0f * ease);
                    if (barH >= 1.0f) {
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 4, 6, 12, static_cast<Uint8>(215.0f * ease));
                        SDL_FRect topBarR{0.0f, 0.0f, static_cast<float>(sw), barH};
                        SDL_FRect botBarR{0.0f, static_cast<float>(sh) - barH, static_cast<float>(sw), barH};
                        SDL_RenderFillRect(renderer, &topBarR);
                        SDL_RenderFillRect(renderer, &botBarR);
                    }
                }
            }
        }
        if (!game.hud.readouts.empty()) {
            const auto hudSt = customHudState();
            for (const auto& r : game.hud.readouts) {
                if (r.warnEffect != "glitch_edges" || r.warnAt < 0) continue;
                if (r.showWhen == "combat" && !fightingAllowed()) continue;
                if (r.showWhen == "town" && fightingAllowed()) continue;
                const long long val = ui::sourceValue(r.source, hudSt);
                if (val < r.warnAt) continue;
                const long long maxV = ui::readoutMax(r, hudSt);
                const float denom = static_cast<float>(std::max<long long>(1, (maxV > r.warnAt ? maxV : r.warnAt + 40) - r.warnAt));
                const float intensity = std::clamp(static_cast<float>(val - r.warnAt) / denom, 0.0f, 1.0f);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                if (reducedMotion) {
                    const Uint8 edgeA = static_cast<Uint8>(68.0f + 72.0f * intensity);
                    SDL_SetRenderDrawColor(renderer, colorblindPalette ? 245 : 34, colorblindPalette ? 168 : 211, colorblindPalette ? 32 : 238, edgeA);
                    SDL_FRect topEdge{0.0f, 0.0f, static_cast<float>(sw), 4.0f};
                    SDL_FRect botEdge{0.0f, static_cast<float>(sh) - 4.0f, static_cast<float>(sw), 4.0f};
                    SDL_FRect leftEdge{0.0f, 0.0f, 4.0f, static_cast<float>(sh)};
                    SDL_FRect rightEdge{static_cast<float>(sw) - 4.0f, 0.0f, 4.0f, static_cast<float>(sh)};
                    SDL_RenderFillRect(renderer, &topEdge);
                    SDL_RenderFillRect(renderer, &botEdge);
                    SDL_RenderFillRect(renderer, &leftEdge);
                    SDL_RenderFillRect(renderer, &rightEdge);
                } else {
                    const float pulse = 0.6f + 0.4f * std::sin(static_cast<float>(nowMs) * 0.012f);
                    const Uint8 edgeA = static_cast<Uint8>((28.0f + 56.0f * intensity) * pulse);
                    SDL_SetRenderDrawColor(renderer, 34, 211, 238, edgeA);
                    SDL_FRect topEdge{0.0f, 0.0f, static_cast<float>(sw), 6.0f};
                    SDL_FRect botEdge{0.0f, static_cast<float>(sh) - 6.0f, static_cast<float>(sw), 6.0f};
                    SDL_RenderFillRect(renderer, &topEdge);
                    SDL_RenderFillRect(renderer, &botEdge);
                    SDL_SetRenderDrawColor(renderer, 232, 121, 249, edgeA);
                    SDL_FRect leftEdge{0.0f, 0.0f, 6.0f, static_cast<float>(sh)};
                    SDL_FRect rightEdge{static_cast<float>(sw) - 6.0f, 0.0f, 6.0f, static_cast<float>(sh)};
                    SDL_RenderFillRect(renderer, &leftEdge);
                    SDL_RenderFillRect(renderer, &rightEdge);
                    const std::uint64_t bucket = nowMs / 120ULL;
                    const int barCount = 2 + static_cast<int>(intensity * 2.5f);
                    for (int gi = 0; gi < barCount; ++gi) {
                        const std::uint64_t h = (bucket * 2654435761ULL + static_cast<std::uint64_t>(gi) * 97ULL);
                        const float gy = static_cast<float>(h % static_cast<std::uint64_t>(std::max(32, sh - 8)));
                        const float gh = 2.0f + static_cast<float>((h >> 8) % 4ULL);
                        const float gx = static_cast<float>((h >> 12) % static_cast<std::uint64_t>(std::max(32, sw / 3)));
                        const float gw = static_cast<float>(sw) * (0.28f + 0.45f * static_cast<float>((h >> 16) % 100ULL) / 100.0f);
                        SDL_SetRenderDrawColor(renderer, (gi % 2 == 0) ? 34 : 232, (gi % 2 == 0) ? 211 : 121, (gi % 2 == 0) ? 238 : 249, static_cast<Uint8>(38.0f + 54.0f * intensity));
                        SDL_FRect gBar{gx, gy, gw, gh};
                        SDL_RenderFillRect(renderer, &gBar);
                    }
                }
                break;
            }
        }
        while (!activeCaptions.empty() && nowMs >= activeCaptions.front().createdMs &&
               (nowMs - activeCaptions.front().createdMs) >= 2600ULL) {
            activeCaptions.pop_front();
        }
        if (soundCaptions && !activeCaptions.empty()) {
            float capY = static_cast<float>(sh) - (tvSafeArea ? 132.0f : 114.0f);
            for (int ci = static_cast<int>(activeCaptions.size()) - 1; ci >= 0; --ci) {
                const auto& cap = activeCaptions[static_cast<std::size_t>(ci)];
                const std::uint64_t age = (nowMs >= cap.createdMs) ? (nowMs - cap.createdMs) : 0ULL;
                const float alphaF = (age > 2100ULL) ? std::clamp(1.0f - static_cast<float>(age - 2100ULL) / 500.0f, 0.0f, 1.0f) : 1.0f;
                const float tw = measureUiText(cap.text);
                const float pw = tw + 22.0f;
                const float ph = 22.0f;
                const float px = (static_cast<float>(sw) - pw) * 0.5f;
                render::ui::drawToastPill(renderer, SDL_FRect{px, capY, pw, ph}, 56, 224, 255, alphaF * 0.95f);
                SDL_SetRenderDrawColor(renderer, 245, 250, 255, static_cast<Uint8>(255.0f * alphaF));
                drawScaledDebugText(renderer, px + 11.0f, capY + 5.0f, 1.0f, cap.text);
                capY -= (ph + 5.0f);
            }
        }
        if (crtOverlay && !reducedMotion) {
            render::drawCrtOverlay(renderer, static_cast<float>(sw), static_cast<float>(sh), nowMs);
        }
        drawDebugBoundsOverlay(sw, sh);
        morgana::app::renderTacticsOverlay(*this, renderer, sw, sh);
        drawDebugOverlayPanel(sw, sh);
        frameCount++;
        if (scriptedMouseX >= 0.0f) {
            hasMousePos = true;
            lastMouseX = scriptedMouseX;
            lastMouseY = scriptedMouseY;
        }
        for (const auto& [atFrame, key] : scriptedKeys) {
            if (frameCount != atFrame) continue;
            for (const bool down : {true, false}) {
                SDL_Event press{};
                press.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                press.key.windowID = SDL_GetWindowID(window);
                press.key.key = key;
                press.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
                press.key.down = down;
                SDL_PushEvent(&press);
            }
        }
        if (exitAfterFrames > 0 && frameCount >= exitAfterFrames && !captureWritten) {
            writeScreenshot();
            writeStateDump();
            captureWritten = true;
            running = false;
        }
        SDL_RenderPresent(renderer);
        render::ui::beginSurfaces();
}
