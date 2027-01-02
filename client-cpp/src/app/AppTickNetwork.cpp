#include "app/TickFrame.hpp"

void AppContext::tickNetwork(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& rawMs = tf.rawMs; (void)rawMs;
    auto& dt = tf.dt; (void)dt;
    auto& nameTyping = tf.nameTyping; (void)nameTyping;
    auto& wantTextInput = tf.wantTextInput; (void)wantTextInput;
        nowMs = SDL_GetTicks();
        rawMs = static_cast<float>(nowMs - lastMs);
        if (rawMs > 0.0f && rawMs < 1000.0f) {
            lastFrameMs = rawMs;
            const float instFps = 1000.0f / rawMs;
            fpsSmoothed = fpsSmoothed * 0.9f + instFps * 0.1f;
        }
        dt = std::min(0.05f, rawMs / 1000.0f);
        lastMs = nowMs;

        tickLocalHost(nowMs);
        if (online) pumpAssets();
        if (online && ws.isActive()) {
            if (ws.isConnected() && nowMs - lastPingSentMs >= 5000) {
                lastPingSentMs = nowMs;
                const auto pingJson = protocol::encodeClientJson(protocol::PingPacket{static_cast<long long>(nowMs)});
                recordPacket("->", pingJson);
                ws.sendText(pingJson);
                watchdog.onPingSent(nowMs);
            }

            if (offlineSessionActive && offlineHost && offlineHost->isLoaded()) {
                const int hz = std::max(1, game.tickRateHz);
                const float stepSec = 1.0f / static_cast<float>(hz);
                const int stepMs = std::max(1, 1000 / hz);
                offlineTickAccumSec = std::min(offlineTickAccumSec + dt, stepSec * 4.0f);
                int steps = 0;
                while (offlineTickAccumSec >= stepSec && steps < 4) {
                    offlineTickAccumSec -= stepSec;
                    offlineHost->step(stepMs);
                    ++steps;
                }
            }

            inbox.clear();
            ws.pollMessages(inbox);
            for (const auto& raw : inbox) {
                recordPacket("<-", raw);
                try {
                    auto pkt = protocol::decodeServerJson(raw);
                    i18n::localizeServerPacket(pkt);
                    if (std::holds_alternative<protocol::AuthResultPacket>(pkt)) {
                        const auto& res = std::get<protocol::AuthResultPacket>(pkt);
                        if (!res.success) {
                            screen = ClientScreen::AUTH_FAILED;
                            statusBanner = res.message.empty() ? tr("Authentication failed.") : res.message;
                            std::cerr << "[auth] rejected: " << statusBanner << "\n";
                        } else {
                            std::cout << "[auth] ok: " << res.message << "\n";
                            if (!res.resumeToken.empty()) resumeToken = res.resumeToken;
                            reconnectAttempts = 0;
                            sessionResumable = true;
                            if (!res.characterId.empty()) {
                                statusBanner = tr("Loading world...");
                            }
                        }
                    } else if (std::holds_alternative<protocol::SessionEndedPacket>(pkt)) {
                        const auto& se = std::get<protocol::SessionEndedPacket>(pkt);
                        sessionResumable = se.resumable;
                        if (!se.resumable) {
                            resumeToken.clear();
                            screen = ClientScreen::AUTH_FAILED;
                            statusBanner = se.reason.empty() ? tr("Session ended.") : se.reason;
                        }
                    } else if (std::holds_alternative<protocol::CharacterListPacket>(pkt)) {
                        const auto& cl = std::get<protocol::CharacterListPacket>(pkt);
                        charList = cl;
                        if (cl.appearance.has_value()) {
                            appearanceCatalog = cl.appearance;
                            choice = appearanceCatalog->normalize(choice);
                            localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
                            clearPreview();
                        }
                        statusBanner = cl.message;
#ifdef __EMSCRIPTEN__
                        for (const auto& s : cl.characters) {
                            if (cachedCharLayers.find(s.id) != cachedCharLayers.end()) continue;
                            char* raw = reinterpret_cast<char*>(EM_ASM_PTR({
                                try {
                                    const k = 'morgana_char_layers_' + UTF8ToString($0);
                                    const v = localStorage.getItem(k);
                                    if (!v) return 0;
                                    const len = lengthBytesUTF8(v) + 1;
                                    const ptr = _malloc(len);
                                    stringToUTF8(v, ptr, len);
                                    return ptr;
                                } catch (e) { return 0; }
                            }, s.id.c_str()));
                            if (raw) {
                                try {
                                    const auto j = nlohmann::json::parse(raw);
                                    if (j.is_array()) {
                                        std::vector<protocol::PaperdollLayer> parsed;
                                        for (const auto& jl : j) {
                                            protocol::PaperdollLayer l;
                                            l.slot = static_cast<protocol::PaperdollSlot>(jl.value("slot", 0));
                                            l.spriteId = jl.value("spriteId", 0);
                                            if (jl.contains("tintHex") && jl["tintHex"].is_string()) {
                                                l.tintHex = jl["tintHex"].get<std::string>();
                                            }
                                            if (l.spriteId > 0) parsed.push_back(std::move(l));
                                        }
                                        if (!parsed.empty()) {
                                            cachedCharLayers[s.id] = std::move(parsed);
                                        }
                                    }
                                } catch (...) {}
                                std::free(raw);
                            }
                        }
#endif

                        const protocol::CharacterSlot* matchedPreferred = nullptr;
                        if (!preferredChar.empty()) {
                            for (const auto& s : cl.characters) {
                                if (s.name == preferredChar) {
                                    matchedPreferred = &s;
                                    break;
                                }
                            }
                        }

                        if (!matchedPreferred && !preferredChar.empty() && cl.characters.empty() && cl.message.empty() && !preferredCharCreateSent) {
                            // --char on an account with no characters (a developer or test login): make it, class 1.
                            preferredCharCreateSent = true;
                            ws.sendText(protocol::encodeClientJson(protocol::CreateCharacterPacket{preferredChar, 1, 0, std::nullopt}));
                            statusBanner = trf("Creating {preferredChar}...", {{"preferredChar", preferredChar}});
                        } else if (matchedPreferred) {
                            ws.sendText(protocol::encodeClientJson(protocol::ChooseCharacterPacket{matchedPreferred->id}));
                            statusBanner = trf("Entering world as {matchedPreferred}...", {{"matchedPreferred", matchedPreferred->name}});
                            screen = ClientScreen::CONNECTING;
                        } else {
                            // A refused create comes back as a fresh list with the reason in its message:
                            // stay on the form (keeping the name and look) so the player can fix it.
                            const bool wasCreating = creatingChar;
                            screen = ClientScreen::CHARACTER_SELECT;
                            selectedCharIdx = std::clamp(selectedCharIdx, 0, std::max(0, static_cast<int>(cl.characters.size()) - 1));
                            const bool canCreate = static_cast<int>(cl.characters.size()) < cl.maxCharacters;
                            if (cl.characters.empty() || (wasCreating && !cl.message.empty() && canCreate)) {
                                startCreating();
                                statusBanner = cl.message;  // startCreating clears it; the player needs the reason
                            } else {
                                stopCreating();
                            }
                            if (!preferredChar.empty() && newCharName.empty()) {
                                setCharName(preferredChar);
                            }
                        }
                    } else if (std::holds_alternative<protocol::PongPacket>(pkt)) {
                        const auto& pong = std::get<protocol::PongPacket>(pkt);
                        if (pong.serverTick > 0) serverTickEstimate.observe(pong.serverTick, nowMs);
                        emitWatchdogAlerts(
                            watchdog.onPongReceived(nowMs, pong.serverTick, pong.healthy, pong.degradedSystems),
                            nowMs
                        );
                    } else if (std::holds_alternative<protocol::ChatBroadcastPacket>(pkt)) {
                        const auto& cb = std::get<protocol::ChatBroadcastPacket>(pkt);
                        std::cout << "[chat] " << cb.senderName << ": " << cb.message << "\n";
                        if (cb.message.rfind("Save rejected", 0) == 0) {
                            if (mapEditor.savePending) {
                                mapEditor.savePending = false;
                                mapEditor.lastSaveError = cb.message;
                            }
                            if (eventEditor.savePending) {
                                eventEditor.savePending = false;
                                eventEditor.lastSaveError = cb.message;
                            }
                            if (contentEditor.savePending) {
                                contentEditor.savePending = false;
                                contentEditor.lastSaveError = cb.message;
                            }
                        } else if (cb.message.rfind("Game rules saved to", 0) == 0 && contentEditor.savePending &&
                                   contentEditor.kind() == editor::ContentKind::GAME_RULES) {
                            rawGameDefinition = contentEditor.draft();
                            objectSprites.load(rawGameDefinition);
                            contentEditor.markSaved();
                        } else if (cb.message.rfind("Systems saved to", 0) == 0 && contentEditor.savePending &&
                                   contentEditor.kind() == editor::ContentKind::MODULES) {
                            rawGameDefinition["disabledModules"] = contentEditor.draft().value("disabled", nlohmann::json::array());
                            contentEditor.markSaved();
                        }
                    }

                    const bool isInteractionResponse =
                        std::holds_alternative<protocol::OpenUiWindowPacket>(pkt) ||
                        std::holds_alternative<protocol::PluginWindowPacket>(pkt) ||
                        std::holds_alternative<protocol::PluginWindowClosePacket>(pkt) ||
                        std::holds_alternative<protocol::TextInputPromptPacket>(pkt) ||
                        std::holds_alternative<protocol::ChatBroadcastPacket>(pkt) ||
                        std::holds_alternative<protocol::FloatingTextPacket>(pkt) ||
                        std::holds_alternative<protocol::MapStateSnapshotPacket>(pkt) ||
                        std::holds_alternative<protocol::GroundItemsUpdatedPacket>(pkt) ||
                        std::holds_alternative<protocol::CharacterSyncPacket>(pkt) ||
                        std::holds_alternative<protocol::ResourceNodeUpdatedPacket>(pkt) ||
                        std::holds_alternative<protocol::WorldObjectsUpdatedPacket>(pkt) ||
                        std::holds_alternative<protocol::TriggerAnimationPacket>(pkt) ||
                        std::holds_alternative<protocol::PlaySoundPacket>(pkt) ||
                        std::holds_alternative<protocol::PlayMusicPacket>(pkt) ||
                        std::holds_alternative<protocol::PlayAmbientPacket>(pkt);
                    if (isInteractionResponse) {
                        watchdog.onResponseReceived();
                    }

                    const int prevMapId = map.id;
                    applyContent(pkt);
                    const bool mapChanged = worldState.apply(pkt, nowMs);
                    if (!worldState.localCharacterId.empty()) {
                        screen = ClientScreen::IN_WORLD;
                    }

                    const auto prevOffIt = (prevMapId > 0 && prevMapId != worldState.activeMapId)
                        ? worldState.neighborOffsets.find(prevMapId)
                        : worldState.neighborOffsets.end();
                    const bool seamlessMove = (prevOffIt != worldState.neighborOffsets.end());
                    // Arriving on a new map (not stepping onto a seamless neighbour) plays the game's map transition once
                    // the new map is on screen (its data may arrive a little later).
                    if (mapChanged && !seamlessMove && prevMapId > 0) mapTransitionPending = true;

                    if (std::holds_alternative<protocol::CharacterSyncPacket>(pkt)) {
                        const auto& sync = std::get<protocol::CharacterSyncPacket>(pkt);
                        while (!unackedMoves.empty() && unackedMoves.front().seq <= sync.ackMoveSeq) {
                            unackedMoves.pop_front();
                        }
                        const float ts = static_cast<float>(std::max(1, map.tileSize));
                        float srvPx = sync.position.subPixel
                            ? sync.position.pixelX
                            : static_cast<float>(sync.position.tileX) * ts;
                        float srvPy = sync.position.subPixel
                            ? sync.position.pixelY
                            : static_cast<float>(sync.position.tileY) * ts;
                        int srvZ = sync.position.zLevel;
                        if (!charSyncedOnce || (mapChanged && !seamlessMove)) {
                            unackedMoves.clear();
                            predPx = srvPx;
                            predPy = srvPy;
                            predZ = srvZ;
                            localTileX = srvPx / ts;
                            localTileY = srvPy / ts;
                            camTileX = localTileX;
                            camTileY = localTileY;
                            worldState.cameraFx.resetForMap(game.ui.cameraMode, localTileX, localTileY);
                        } else {
                            if (mapChanged && seamlessMove) {
                                showActiveMap();
                                camTileX += static_cast<float>(prevOffIt->second.dx);
                                camTileY += static_cast<float>(prevOffIt->second.dy);
                                localTileX += static_cast<float>(prevOffIt->second.dx);
                                localTileY += static_cast<float>(prevOffIt->second.dy);
                            }
                            for (const auto& step : unackedMoves) {
                                predictSubTileStep(srvPx, srvPy, srvZ, step, map, &worldState.neighborOffsets, &mapCache);
                            }
                            predPx = srvPx;
                            predPy = srvPy;
                            predZ = srvZ;
                        }
                        charSyncedOnce = true;
                    }

                    if (showActiveMap()) {
                        if (seamlessMove) {
                            const float ts = static_cast<float>(std::max(1, map.tileSize));
                            camTileX += static_cast<float>(prevOffIt->second.dx);
                            camTileY += static_cast<float>(prevOffIt->second.dy);
                            localTileX += static_cast<float>(prevOffIt->second.dx);
                            localTileY += static_cast<float>(prevOffIt->second.dy);
                            predPx += static_cast<float>(prevOffIt->second.dx) * ts;
                            predPy += static_cast<float>(prevOffIt->second.dy) * ts;
                        } else {
                            unackedMoves.clear();
                            if (const auto* lp = worldState.localPlayer()) {
                                const float ts = static_cast<float>(std::max(1, map.tileSize));
                                localTileX = lp->visX;
                                localTileY = lp->visY;
                                camTileX = localTileX;
                                camTileY = localTileY;
                                predPx = localTileX * ts;
                                predPy = localTileY * ts;
                            }
                        }
                    }

                    if (!worldState.localBaseLayers.empty()) {
                        localBaseLayers = worldState.localBaseLayers;
                    }
                } catch (const std::exception& ex) {
                    std::cerr << "[error] packet failed: " << ex.what() << " (" << raw.substr(0, 40) << ")\n";
                } catch (...) {
                    std::cerr << "[error] packet failed (" << raw.substr(0, 40) << ")\n";
                }
            }
            if (reducedMotion) {
                worldState.pendingShake = 0.0f;
                worldState.pendingHitStopSec = 0.0f;
                worldState.pendingGlitchBurst = false;
                worldState.pendingFlashAlpha = 0.0f;
                shakeIntensity = 0.0f;
                hitStopRemainingSec = 0.0f;
                screenFlashAlpha = 0.0f;
                glitchBurstStartMs = 0;
            } else {
                if (worldState.pendingShake > 0.0f) {
                    if (screenShakeEnabled) {
                        shakeIntensity = std::max(shakeIntensity, worldState.pendingShake);
                    }
                    const Uint16 lo = static_cast<Uint16>(std::min(65535.0f, worldState.pendingShake * 8000.0f));
                    const Uint16 hi = static_cast<Uint16>(std::min(65535.0f, worldState.pendingShake * 6500.0f));
                    triggerRumble(lo, hi, 110);
                    worldState.pendingShake = 0.0f;
                }
                if (worldState.pendingHitStopSec > 0.0f) {
                    hitStopRemainingSec = std::max(hitStopRemainingSec, worldState.pendingHitStopSec);
                    triggerRumble(38000, 26000, 140);
                    worldState.pendingHitStopSec = 0.0f;
                }
                if (worldState.pendingGlitchBurst) {
                    glitchBurstStartMs = nowMs;
                    worldState.pendingGlitchBurst = false;
                }
                if (worldState.pendingFlashAlpha > 0.0f) {
                    if (worldState.pendingFlashAlpha >= screenFlashAlpha) {
                        screenFlashAlpha = worldState.pendingFlashAlpha;
                        screenFlashR = worldState.pendingFlashR;
                        screenFlashG = worldState.pendingFlashG;
                        screenFlashB = worldState.pendingFlashB;
                    }
                    worldState.pendingFlashAlpha = 0.0f;
                }
                screenFlashAlpha = std::max(0.0f, screenFlashAlpha - dt * 1.45f);
            }
            float visualDt = dt;
            if (hitStopRemainingSec > 0.0f) {
                hitStopRemainingSec = std::max(0.0f, hitStopRemainingSec - dt);
                visualDt = dt * 0.15f;
            }
            shakeIntensity = std::max(0.0f, shakeIntensity - dt * 18.0f);
            worldState.stepInterpolation(visualDt);
            if (map.width > 0 && map.height > 0) worldState.pruneBlockedProjectiles(map);
            if (screen == ClientScreen::IN_WORLD) {
                if (ws.isConnected()) {
                    emitWatchdogAlerts(watchdog.tick(nowMs), nowMs);
                }
                const float curLocalHpRatio = online
                    ? std::clamp(static_cast<float>(worldState.localHp) / static_cast<float>(std::max(1, worldState.localMaxHp)), 0.0f, 1.0f)
                    : 1.0f;
                if (curLocalHpRatio > localHpTrail) {
                    localHpTrail = curLocalHpRatio;
                } else {
                    localHpTrail = std::max(curLocalHpRatio, localHpTrail - 0.45f * dt);
                }

                if (selectedTargetId.empty()) {
                    lastTargetIdForTrail.clear();
                    targetHpTrail = 1.0f;
                } else {
                    float curTargetRatio = targetHpTrail;
                    bool targetFound = false;
                    if (auto nit = worldState.npcs.find(selectedTargetId); nit != worldState.npcs.end() && nit->second.alive) {
                        curTargetRatio = std::clamp(static_cast<float>(nit->second.hp) / static_cast<float>(std::max(1, nit->second.maxHp)), 0.0f, 1.0f);
                        targetFound = true;
                    } else if (auto pit = worldState.players.find(selectedTargetId); pit != worldState.players.end()) {
                        curTargetRatio = std::clamp(static_cast<float>(pit->second.hp) / static_cast<float>(std::max(1, pit->second.maxHp)), 0.0f, 1.0f);
                        targetFound = true;
                    }
                    if (targetFound) {
                        if (selectedTargetId != lastTargetIdForTrail || curTargetRatio > targetHpTrail) {
                            lastTargetIdForTrail = selectedTargetId;
                            targetHpTrail = curTargetRatio;
                        } else {
                            targetHpTrail = std::max(curTargetRatio, targetHpTrail - 0.45f * dt);
                        }
                    }
                }

                if (map.id > 0 && map.id != lastBannerMapId && !map.name.empty()) {
                    lastBannerMapId = map.id;
                    zoneBannerName = i18n::localizer().localizeContent(map.name);
                    zoneBannerStartMs = nowMs;
                    zoneBannerUntilMs = nowMs + 2800ULL;
                    clientLog.info("Entered map " + std::to_string(map.id) + " (" + map.name + ")");
                }
            }
            if (!worldState.pendingTileChanges.empty()) {
                for (const auto& tc : worldState.pendingTileChanges) {
                    map.applyTileChange(tc);
                }
                worldState.pendingTileChanges.clear();
                invalidateMinimapFor(map.id);
            }
            if (worldState.pendingMusicCue.has_value()) {
                const auto cue = *worldState.pendingMusicCue;
                worldState.pendingMusicCue.reset();
                const float fadeSec = std::max(0.05f, static_cast<float>(cue.fadeMs) / 1000.0f);
                if (cue.restoreDefault || cue.trackId.empty()) {
                    musicOverrideActive = false;
                    musicOverrideTrack.clear();
                } else {
                    musicOverrideActive = true;
                    musicOverrideTrack = cue.trackId;
                }
                syncRegionAudio(fadeSec);
            }
            if (worldState.pendingAmbientCue.has_value()) {
                const auto cue = *worldState.pendingAmbientCue;
                worldState.pendingAmbientCue.reset();
                const float fadeSec = std::max(0.05f, static_cast<float>(cue.fadeMs) / 1000.0f);
                if (cue.restoreDefault || cue.trackId.empty()) {
                    ambientOverrideActive = false;
                    ambientOverrideTrack.clear();
                } else {
                    ambientOverrideActive = true;
                    ambientOverrideTrack = cue.trackId;
                }
                syncRegionAudio(fadeSec);
            }
            if (audioEngine) {
                const int curTx = static_cast<int>(std::floor(localTileX));
                const int curTy = static_cast<int>(std::floor(localTileY));
                if (curTx != lastAudioRegionTileX || curTy != lastAudioRegionTileY) {
                    lastAudioRegionTileX = curTx;
                    lastAudioRegionTileY = curTy;
                    if (!map.regions.empty()) syncRegionAudio(1.2f);
                }
                for (const auto& cue : worldState.pendingSounds) {
                    if (cue.spatial) {
                        const float dx = static_cast<float>(cue.tileX) - localTileX;
                        const float dy = static_cast<float>(cue.tileY) - localTileY;
                        const float dist = std::hypot(dx, dy);
                        const float pan = std::clamp(dx / 10.0f, -0.85f, 0.85f);
                        const float distScale = std::clamp(1.0f / (1.0f + dist * 0.08f), 0.15f, 1.0f);
                        audioEngine->playSfxAt(cue.soundId, pan, distScale);
                    } else {
                        audioEngine->playSfx(cue.soundId);
                    }
                    if (soundCaptions) {
                        const std::string cap = captionForSoundId(cue.soundId);
                        if (!cap.empty()) {
                            const bool dup = !activeCaptions.empty() && activeCaptions.back().text == cap &&
                                             nowMs >= activeCaptions.back().createdMs &&
                                             (nowMs - activeCaptions.back().createdMs) < 400ULL;
                            if (!dup) {
                                activeCaptions.push_back(SoundCaptionEntry{cap, nowMs});
                                while (activeCaptions.size() > 3) activeCaptions.pop_front();
                            }
                        }
                    }
                }
            }
            worldState.pendingSounds.clear();
        } else if (online && !ws.isActive() && screen == ClientScreen::CHARACTER_SELECT) {
            // Lost while choosing: say so instead of leaving a form whose buttons can no longer do anything.
            stopCreating();
            screen = ClientScreen::AUTH_FAILED;
            statusBanner = tr("The connection to the server was lost. Please sign in again.");
            clientLog.warn("Connection lost on character select");
        } else if (online && !ws.isActive() && screen == ClientScreen::CONNECTING) {
            screen = ClientScreen::AUTH_FAILED;
            if (statusBanner.empty() || statusBanner == authenticatingBanner) {
                statusBanner = ws.lastError().empty() ? tr("Disconnected from server.") : ws.lastError();
            }
            clientLog.error("Connect/Auth failed: " + statusBanner);
        } else if (online && !ws.isActive() && screen == ClientScreen::IN_WORLD &&
                   sessionResumable && !resumeToken.empty() && reconnectAttempts < 5 && nowMs >= nextReconnectMs) {
            nextReconnectMs = nowMs + 2500;
            ++reconnectAttempts;
            if (ws.connect(connectHost, connectPort, connectTls)) {
                ws.sendText(protocol::encodeClientJson(protocol::ResumeSessionPacket{resumeToken}));
            }
        }

#ifdef __EMSCRIPTEN__
        nameTyping = false;  // the page's own text box takes the name (see __morganaEditName)
#else
        nameTyping = nameFocused;
#endif
        wantTextInput = (screen == ClientScreen::LOGIN && (loginFocus >= 0 || (localHostUi.loginTab == 1 && localHostUi.creatingWorld && localHostUi.nameFocused))) ||
            (screen == ClientScreen::CHARACTER_SELECT && creatingChar && nameTyping) ||
            (screen == ClientScreen::IN_WORLD && (chatOpen || worldState.activeTextInput.has_value() ||
             (worldState.activePluginWindow.has_value() && !worldState.activePluginWindow->inputs.empty())));
        if (wantTextInput && !textInputActive) {
            SDL_StartTextInput(window);
            textInputActive = true;
        } else if (!wantTextInput && textInputActive) {
            SDL_StopTextInput(window);
            textInputActive = false;
        }

        syncWindowTitle();
        if (screen != lastNotifiedScreen) {
            lastNotifiedScreen = screen;
            if (screen != ClientScreen::IN_WORLD) {
                touchState.resetAll();
                touchDx = 0.0f;
                touchDy = 0.0f;
            }
#ifdef __EMSCRIPTEN__
            if (screen == ClientScreen::IN_WORLD) publishGameUi();
            EM_ASM({ window.__morganaSetInWorld?.($0 !== 0); }, screen == ClientScreen::IN_WORLD ? 1 : 0);
            // The page's sign-in form is where you pick another world or try again, so a refused or lost sign-in goes back there.
            if (screen == ClientScreen::AUTH_FAILED && online) {
                EM_ASM({ window.__morganaOnSignInFailed?.(UTF8ToString($0)); }, statusBanner.c_str());
            }
#endif
        }
#ifdef __EMSCRIPTEN__
        {
            const bool anyUiOpen = (screen == ClientScreen::IN_WORLD) &&
                (characterOpen || inventoryOpen || questsOpen || worldMapOpen || socialOpen || marketOpen ||
                 skillsOpen || settingsOpen || (worldState.activeShopId > 0) || worldState.bankOpen ||
                 worldState.guildBankOpen || worldState.tradeSession.has_value() ||
                 worldState.activeDialogue.has_value() || !worldState.activeCraftingStation.empty() ||
                 worldState.activeTextInput.has_value() || worldState.activePluginWindow.has_value() || chatOpen ||
                 controllerMenuOpen || quickChatOpen);
            const int uiFlag = anyUiOpen ? 1 : 0;
            if (uiFlag != lastUiModalSync) {
                lastUiModalSync = uiFlag;
                EM_ASM({ window.__morganaSetUiModalOpen?.($0 !== 0); }, uiFlag);
            }
        }
        if (screen == ClientScreen::IN_WORLD && nowMs - lastSkillSyncMs >= 150) {
            lastSkillSyncMs = nowMs;
            int atkIcon = 0, atkCd = 0;
            std::ostringstream skSs;
            skSs << "[";
            if (game.actionCombat) {
                const auto* wset = activeWeaponSet();
                const auto bar = skillBarSlots();
                if (wset != nullptr) {
                    if (!wset->entries.empty()) {
                        const auto& pri = wset->entries[0];
                        if (auto sit = actionSkillCatalog.find(pri.skillId); sit != actionSkillCatalog.end()) {
                            atkIcon = sit->second.iconId;
                        }
                        if (auto cdIt = worldState.skillCooldownUntilMs.find(pri.skillId);
                            cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                            atkCd = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                        }
                    }
                }
                for (int slot = 0; slot < 5; ++slot) {
                    if (slot > 0) skSs << ",";
                    const auto& bs = bar[static_cast<std::size_t>(slot)];
                    const int sid = bs.skillId;
                    std::string lbl = slot == 4 ? game.ui.buttonLabel("dash", tr("Dash")) : (slot == 3 && !bs.gear ? game.ui.buttonLabel("ultimate", "ULT") : bs.token);
                    if (sid <= 0) {
                        if (slot < 4 && !game.ui.twinStickAim) skSs << "{\"l\":" << nlohmann::json(game.ui.buttonLabel("locked", "LOCK")).dump() << ",\"icon\":0,\"cd\":0,\"req\":0,\"locked\":1}";
                        else skSs << "{\"l\":\"\",\"icon\":0,\"cd\":0,\"req\":0}";
                        continue;
                    }
                    int iconId = 0;
                    int reqLv = 0;
                    if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                        if (auto b = world::skillButtonLabel(sit->second); !b.empty()) lbl = b;
                        iconId = sit->second.iconId;
                        if (!isActionSkillUnlocked(sid)) {
                            reqLv = sit->second.weaponProficiencyLevelReq > 0 ? sit->second.weaponProficiencyLevelReq : sit->second.levelReq;
                        }
                    }
                    int cdSec = 0;
                    if (auto cdIt = worldState.skillCooldownUntilMs.find(sid);
                        cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                        cdSec = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                    }
                    // "low": the skill costs more of a vital (stamina, mana) than you have right now.
                    int low = 0;
                    if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                        for (const auto& [vital, amount] : sit->second.costs) {
                            if (localVitalCur(vital) < amount) low = 1;
                        }
                    }
                    skSs << "{\"l\":" << nlohmann::json(lbl).dump() << ",\"icon\":" << iconId << ",\"cd\":" << cdSec << ",\"req\":" << reqLv << ",\"low\":" << low << "}";
                }
            }
            skSs << "]";
            const auto q0 = resolveQuickSlot(0, nowMs);
            const auto q1 = resolveQuickSlot(1, nowMs);
            std::ostringstream fullSs;
            // The game's HUD buttons marked `menu`: rows of the phone Menu, run by morgana_hud_button(i).
            nlohmann::json menuRows = nlohmann::json::array();
            if (!game.hud.empty()) {
                const auto st = customHudState();
                for (const int bi : ui::menuButtons(game.hud, st)) {
                    const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
                    menuRows.push_back({{"i", bi}, {"l", b.label}, {"on", ui::conditionHolds(b.enableWhen, st) ? 1 : 0}});
                }
            }
            nlohmann::json hiddenEntries = nlohmann::json::array();
            for (const char* id : {"items", "skills", "status", "quests", "crafting", "social", "market", "map", "chat", "zoom", "mute", "fullscreen", "touch", "unstuck"}) {
                if (!menuEntryShown(id)) hiddenEntries.push_back(id);
            }
            int unreadMail = 0;
            for (const auto& mm : worldState.mailInbox) {
                if (!mm.read) ++unreadMail;
            }
            fullSs << "{\"atk\":{\"l\":" << nlohmann::json(game.ui.buttonLabel("attack", "ATK")).dump() << ",\"icon\":" << atkIcon << ",\"cd\":" << atkCd << "},"
                   << "\"skills\":" << skSs.str() << ","
                   << "\"pot\":{\"icon\":" << (game.ui.hotbar ? q0.iconId : 0) << ",\"cnt\":" << std::max(0, q0.count) << ",\"cd\":" << q0.cdSec << "},"
                   << "\"pot2\":{\"icon\":" << (game.ui.hotbar ? q1.iconId : 0) << ",\"cnt\":" << std::max(0, q1.count) << ",\"cd\":" << q1.cdSec << "},"
                   << "\"tgt\":" << (selectedTargetId.empty() ? 0 : 1) << ","
                   << "\"modal\":" << ((prevModalOpen || inventoryOpen || characterOpen || questsOpen) ? 1 : 0) << ","
                   << "\"combat\":" << (fightingAllowed() ? 1 : 0) << ","
                   << "\"ctx\":\"" << touchContextAction() << "\","
                   << "\"unreadMail\":" << unreadMail << ","
                   << "\"wheel\":" << (commandWheelShown() ? 1 : 0) << ","
                   << "\"wheelBadge\":" << nlohmann::json(commandWheelBadge()).dump() << ","
                   << "\"zoom\":" << nlohmann::json(core::WorldZoom::label(zoomSetting)).dump() << ","
                   << "\"points\":" << worldState.unspentStatPoints << ","
                   << "\"hidden\":" << hiddenEntries.dump() << ","
                   << "\"menu\":" << menuRows.dump() << "}";
            const std::string skJson = fullSs.str();
            if (skJson != lastSkillSyncJson) {
                lastSkillSyncJson = skJson;
                EM_ASM({ window.__morganaSyncSkills?.(UTF8ToString($0)); }, skJson.c_str());
            }
        }
#endif


}
