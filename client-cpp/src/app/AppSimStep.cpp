#include "app/TickFrame.hpp"
#include "core/CameraYawFollow.hpp"

void AppContext::tickSimStep(TickFrame& tf) {
    auto& gateLayout = tf.gateLayout; (void)gateLayout;
    auto& forgeLayout = tf.forgeLayout; (void)forgeLayout;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& dt = tf.dt; (void)dt;
    auto& pw = tf.pw; (void)pw;
    auto& ph = tf.ph; (void)ph;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& anyTouchModalOpen = tf.anyTouchModalOpen; (void)anyTouchModalOpen;
    auto& touchCombatMap = tf.touchCombatMap; (void)touchCombatMap;
    auto& plugLayout = tf.plugLayout; (void)plugLayout;
    auto& isGateUi = tf.isGateUi; (void)isGateUi;
    auto& isForgeUi = tf.isForgeUi; (void)isForgeUi;
    auto& density = tf.density; (void)density;
    auto& dpiScaleX = tf.dpiScaleX; (void)dpiScaleX;
    auto& dpiScaleY = tf.dpiScaleY; (void)dpiScaleY;


        // Sync gamepadActive to Web shell so mobile touch controls auto-hide while playing on controller
        if (gamepadActive != prevGamepadActiveForWeb) {
            prevGamepadActiveForWeb = gamepadActive;
#ifdef __EMSCRIPTEN__
            EM_ASM({ if (window.__morganaSetGamepadActive) window.__morganaSetGamepadActive($0 !== 0); }, gamepadActive ? 1 : 0);
#endif
        }

        // Left-Stick menu navigation, D-Pad/stick hold-to-repeat, and Right-Stick Y plugin scrolling
        if (gamepad) {
            const bool anyNavOpen =
                (screen == ClientScreen::LOGIN) ||
                (screen == ClientScreen::CHARACTER_SELECT) ||
                (screen == ClientScreen::IN_WORLD && (
                    modalOpen || inventoryOpen || characterOpen || questsOpen ||
                    controllerMenuOpen || quickChatOpen || controlsOpen || settingsOpen ||
                    worldState.activeDialogue.has_value() || worldState.activePluginWindow.has_value() ||
                    worldState.activeTextInput.has_value()));
            if (anyNavOpen) {
                const bool dpL = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
                const bool dpR = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
                const bool dpU = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP);
                const bool dpD = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
                const float lx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0f;
                const float ly = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f;
                const int stX = (lx < -0.55f) ? -1 : ((lx > 0.55f) ? 1 : 0);
                const int stY = (ly < -0.55f) ? -1 : ((ly > 0.55f) ? 1 : 0);
                const int dpX = (dpL ? -1 : 0) + (dpR ? 1 : 0);
                const int dpY = (dpU ? -1 : 0) + (dpD ? 1 : 0);
                const int dirX = (dpX != 0) ? dpX : stX;
                const int dirY = (dpY != 0) ? dpY : stY;
                const bool fromStickOnly = (dpX == 0 && dpY == 0 && (dirX != 0 || dirY != 0));
                auto dispatchNav = [&](int dxN, int dyN) {
                    Uint8 navBtn = 0;
                    bool hasNav = true;
                    if (dyN < 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_UP;
                    else if (dyN > 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_DOWN;
                    else if (dxN < 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_LEFT;
                    else if (dxN > 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
                    else hasNav = false;
                    if (!hasNav) return;
                    gamepadActive = true;
                    gamepadDisconnectUntilMs = 0;
                    if (screen == ClientScreen::LOGIN) tickHandleLoginGamepad(tf, navBtn);
                    else if (screen == ClientScreen::CHARACTER_SELECT) tickHandleCharSelectGamepad(tf, navBtn);
                    else tickHandleWorldGamepad(tf, navBtn);
                };
                if (dirX != menuNavDirX || dirY != menuNavDirY) {
                    menuNavDirX = dirX;
                    menuNavDirY = dirY;
                    if (dirX != 0 || dirY != 0) {
                        if (fromStickOnly) dispatchNav(dirX, dirY);
                        menuNavNextRepeatMs = nowMs + 320ULL;
                    }
                } else if ((dirX != 0 || dirY != 0) && nowMs >= menuNavNextRepeatMs) {
                    dispatchNav(dirX, dirY);
                    menuNavNextRepeatMs = nowMs + 110ULL;
                }
                if (screen == ClientScreen::IN_WORLD && worldState.activePluginWindow.has_value()) {
                    const float ry = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f;
                    if (std::abs(ry) > gamepadMapping.stickDeadzone) {
                        const float delta = ry * 340.0f * dt;
                        if (isGateUi && gateLayout.scrollable) {
                            gateWordScroll = std::clamp(gateWordScroll + delta, 0.0f, gateLayout.maxScroll);
                        } else if (isForgeUi && forgeLayout.scrollable) {
                            forgeGearScroll = std::clamp(forgeGearScroll + delta, 0.0f, forgeLayout.maxScroll);
                        } else if (plugLayout.scrollable) {
                            pluginScroll = std::clamp(pluginScroll + delta, 0.0f, plugLayout.maxScroll);
                        }
                    }
                }
            } else {
                menuNavDirX = 0;
                menuNavDirY = 0;
            }
        }

        if (screen == ClientScreen::IN_WORLD) {
            const bool* keys = SDL_GetKeyboardState(nullptr);
            float dx = 0.0f, dy = 0.0f;
            if (!modalOpen && !chatOpen && !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value()) {
                const bool arrowsMove = !game.ui.twinStickAim;
                if (keys[SDL_SCANCODE_A] || (arrowsMove && keys[SDL_SCANCODE_LEFT])) dx -= 1.0f;
                if (keys[SDL_SCANCODE_D] || (arrowsMove && keys[SDL_SCANCODE_RIGHT])) dx += 1.0f;
                if (keys[SDL_SCANCODE_W] || (arrowsMove && keys[SDL_SCANCODE_UP])) dy -= 1.0f;
                if (keys[SDL_SCANCODE_S] || (arrowsMove && keys[SDL_SCANCODE_DOWN])) dy += 1.0f;
                if (cameraTilt != 0 && !game.cameraLock) {
                    if (keys[SDL_SCANCODE_LEFTBRACKET]) { cameraYawCustomized = true; cameraYawTargetRad -= 2.2f * dt; }
                    if (keys[SDL_SCANCODE_RIGHTBRACKET]) { cameraYawCustomized = true; cameraYawTargetRad += 2.2f * dt; }
                }
            }
            if (actionCamEnabled && (modalOpen || chatOpen || editorMode || worldState.activeTextInput.has_value() ||
                                     worldState.activePluginWindow.has_value() || cameraTilt == 0)) {
                actionCamEnabled = false;
#ifndef __EMSCRIPTEN__
                SDL_SetWindowRelativeMouseMode(window, false);
#endif
            }
            if (cameraTilt == 0) {
                cameraYawRad = 0.0f;
                cameraYawTargetRad = 0.0f;
                cameraTiltCurrent = 0.0f;
                cameraTiltDragging = false;
                lockOnCamEnabled = false;
            } else {
                if (lockOnCamEnabled && !rmbCamDragging && !mmbCamDragging && !touchCamActive && !actionCamEnabled) {
                    bool foundTarget = false;
                    float tx = 0.0f, ty = 0.0f;
                    if (!selectedTargetId.empty()) {
                        if (auto nit = worldState.npcs.find(selectedTargetId); nit != worldState.npcs.end() && nit->second.alive) {
                            tx = nit->second.visX;
                            ty = nit->second.visY;
                            foundTarget = true;
                        } else if (auto pit = worldState.players.find(selectedTargetId); pit != worldState.players.end()) {
                            tx = pit->second.visX;
                            ty = pit->second.visY;
                            foundTarget = true;
                        }
                    }
                    if (!foundTarget) {
                        lockOnCamEnabled = false;
                    } else {
                        const float vx = tx - localTileX;
                        const float vy = ty - localTileY;
                        if (std::hypot(vx, vy) > 0.35f) {
                            const float desiredYaw = std::atan2(vx, -vy);
                            const float diff = std::atan2(std::sin(desiredYaw - cameraYawTargetRad), std::cos(desiredYaw - cameraYawTargetRad));
                            cameraYawTargetRad += diff * std::clamp(dt * 4.5f, 0.0f, 1.0f);
                        }
                    }
                }
                const float presetTilt = (cameraTilt == 1) ? 0.6f : 1.0f;
                const float goalTilt = cameraTiltDragging ? cameraTiltDragTarget : presetTilt;
                if (cameraTiltCurrent <= 0.001f) {
                    cameraTiltCurrent = goalTilt;
                } else {
                    cameraTiltCurrent += (goalTilt - cameraTiltCurrent) * std::clamp(dt * (cameraTiltDragging ? 18.0f : 10.0f), 0.0f, 1.0f);
                }
                settleCameraYaw(dt);
                cameraYawRad += (cameraYawTargetRad - cameraYawRad) * std::clamp(dt * 14.0f, 0.0f, 1.0f);
                constexpr float kTwoPi = 6.28318530718f;
                if (std::abs(cameraYawRad) > kTwoPi && std::abs(cameraYawTargetRad) > kTwoPi) {
                    const float shift = std::trunc(cameraYawRad / kTwoPi) * kTwoPi;
                    cameraYawRad -= shift;
                    cameraYawTargetRad -= shift;
                }
            }

            bool hasAutoYawAimStick = false;
            float autoYawAimStickX = 0.0f, autoYawAimStickY = 0.0f;
            bool hasAutoYawAimWorld = false;
            float autoYawAimWorldDx = 0.0f, autoYawAimWorldDy = 0.0f;
            rightStickAimActive = false;
            twinStick.firing = false;
            const bool twinStickMode = game.ui.twinStickAim;
            const bool canFireNow = twinStickMode ? (nowMs >= twinStick.nextPrimaryFireMs) : (nowMs >= attackUntilMs);
            if (gamepad && !modalOpen && !chatOpen && !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value()) {
                const bool rtHeld = isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
                const float lx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0f;
                const float ly = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f;
                const auto stick = core::applyRadialDeadzone(lx, ly, gamepadMapping.stickDeadzone);
                if (stick.magnitude > 0.0f) {
                    dx += stick.x;
                    dy += stick.y;
                }
                const float rx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32767.0f;
                const float ry = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f;
                const auto rstick = core::applyRadialDeadzone(rx, ry, gamepadMapping.stickDeadzone);
                const bool atkHeld = isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::ATTACK), gamepadMapping.triggerThreshold) && !rtHeld;
                bool firedWithStick = false;
                if (cameraTilt != 0 && !twinStickMode) {
                    if (rstick.magnitude > 0.0f) {
                        cameraYawTargetRad += rstick.x * 2.4f * dt;
                    }
                } else if (rstick.magnitude > 0.0f && (twinStickMode || game.actionCombat)) {
                    const float ts = static_cast<float>(std::max(1, map.tileSize));
                    const auto aimDir = core::rotateStickByCameraYaw(rstick.x, rstick.y, cameraTilt != 0 ? cameraYawRad : 0.0f);
                    const float aimWx = (localTileX + 0.5f) * ts + aimDir.x * ts * 4.5f;
                    const float aimWy = (localTileY + 0.5f) * ts + aimDir.y * ts * 4.5f;
                    rightStickAimActive = true;
                    rightStickAimWx = aimWx;
                    rightStickAimWy = aimWy;
                    twinStick.recordAimDirection(aimDir.x, aimDir.y, aimWx, aimWy, nowMs);
                    hasAutoYawAimStick = true;
                    autoYawAimStickX = rstick.x;
                    autoYawAimStickY = rstick.y;
                    faceToward(localTileX + aimDir.x, localTileY + aimDir.y);
                    if (twinStickMode || atkHeld) twinStick.firing = true;
                    if ((twinStickMode || atkHeld) && canFireNow) {
                        triggerAttack(nowMs, &aimWx, &aimWy);
                        firedWithStick = true;
                    }
                }
                if (!firedWithStick && atkHeld && canFireNow) {
                    twinStick.firing = true;
                    triggerAttack(nowMs);
                }
            }
            if (!hasAutoYawAimStick && touchAimActive && std::hypot(touchAimDy, touchAimDx) > 0.12f &&
                !modalOpen && !chatOpen && !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value()) {
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                const auto aimDir = core::rotateStickByCameraYaw(touchAimDx, touchAimDy, cameraTilt != 0 ? cameraYawRad : 0.0f);
                const float aimWx = (localTileX + 0.5f) * ts + aimDir.x * ts * 4.5f;
                const float aimWy = (localTileY + 0.5f) * ts + aimDir.y * ts * 4.5f;
                rightStickAimActive = true;
                rightStickAimWx = aimWx;
                rightStickAimWy = aimWy;
                twinStick.recordAimDirection(aimDir.x, aimDir.y, aimWx, aimWy, nowMs);
                hasAutoYawAimStick = true;
                autoYawAimStickX = touchAimDx;
                autoYawAimStickY = touchAimDy;
                faceToward(localTileX + aimDir.x, localTileY + aimDir.y);
                if (twinStickMode) twinStick.firing = true;
                if (twinStickMode && canFireNow) {
                    triggerAttack(nowMs, &aimWx, &aimWy);
                }
            }
            if (twinStickMode && !hasAutoYawAimStick && !modalOpen && !chatOpen &&
                !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value()) {
                applyArrowAim(keys, nowMs, canFireNow, hasAutoYawAimStick, autoYawAimStickX, autoYawAimStickY);
            }
            worldState.actionPrediction.prune(nowMs);

            const bool ctrlAttackHeld = (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
            if (modalOpen || editorMode || chatOpen || worldState.activeTextInput.has_value() ||
                worldState.activePluginWindow.has_value()) {
                lmbAttackHeld = false;
            } else {
                float mouseWx = 0.0f, mouseWy = 0.0f;
                const bool haveMouseAim = twinStickMode && !touchControlsVisible && !gamepadActive && hasMousePos &&
                    screenToWorldPx(lastMouseX, lastMouseY, sw, sh, mouseWx, mouseWy);
                if (haveMouseAim && !hasAutoYawAimStick) {
                    const float ts = static_cast<float>(std::max(1, map.tileSize));
                    twinStick.recordAimDirection(mouseWx - (localTileX + 0.5f) * ts, mouseWy - (localTileY + 0.5f) * ts, mouseWx, mouseWy, nowMs);
                    faceMouseAim(mouseWx, mouseWy);
                }
                if ((lmbAttackHeld || ctrlAttackHeld)) {
                    if (twinStickMode) twinStick.firing = true;
                    if (canFireNow) {
                        if (lmbAttackHeld && hasMousePos && screenToWorldPx(lastMouseX, lastMouseY, sw, sh, mouseWx, mouseWy)) {
                            const float ts = static_cast<float>(std::max(1, map.tileSize));
                            hasAutoYawAimWorld = true;
                            autoYawAimWorldDx = mouseWx - (localTileX + 0.5f) * ts;
                            autoYawAimWorldDy = mouseWy - (localTileY + 0.5f) * ts;
                            if (twinStickMode) {
                                twinStick.recordAimDirection(autoYawAimWorldDx, autoYawAimWorldDy, mouseWx, mouseWy, nowMs);
                                faceToward(mouseWx / ts - 0.5f, mouseWy / ts - 0.5f);
                            }
                            triggerAttack(nowMs, &mouseWx, &mouseWy);
                        } else {
                            triggerAttack(nowMs);
                        }
                    } else if (lmbAttackHeld && haveMouseAim) {
                        const float ts = static_cast<float>(std::max(1, map.tileSize));
                        hasAutoYawAimWorld = true;
                        autoYawAimWorldDx = mouseWx - (localTileX + 0.5f) * ts;
                        autoYawAimWorldDy = mouseWy - (localTileY + 0.5f) * ts;
                        faceToward(mouseWx / ts - 0.5f, mouseWy / ts - 0.5f);
                    }
                }
            }

            if (std::hypot(touchDx, touchDy) > 0.15f) {
                dx += touchDx;
                dy += touchDy;
            }
            const bool freeCamActive = (worldState.cameraFx.mode == state::CameraMode::FREE) && !editorMode;
            if (freeCamActive && (dx != 0.0f || dy != 0.0f)) {
                const float len = std::max(0.001f, std::hypot(dx, dy));
                if (!worldState.cameraFx.panInitialized) {
                    worldState.cameraFx.panX = camTileX;
                    worldState.cameraFx.panY = camTileY;
                    worldState.cameraFx.panInitialized = true;
                }
                worldState.cameraFx.panBy((dx / len) * game.ui.freePanSpeedTilesPerSec * dt,
                                          (dy / len) * game.ui.freePanSpeedTilesPerSec * dt,
                                          static_cast<float>(map.width), static_cast<float>(map.height));
                dx = 0.0f;
                dy = 0.0f;
            }
            const bool manualMove = (dx != 0.0f || dy != 0.0f);
            if (manualMove || modalOpen || editorMode || chatOpen || worldState.activeTextInput.has_value() ||
                worldState.activePluginWindow.has_value() || (autoWalkActive && autoWalkMapId != worldState.activeMapId)) {
                cancelAutoWalk();
            }
            const float rawInputDx = dx, rawInputDy = dy;
            if (cameraTilt != 0 && !game.cameraLock && !lockOnCamEnabled && !rmbCamDragging && !mmbCamDragging &&
                !touchCamActive && !actionCamEnabled && !modalOpen && !chatOpen && !editorMode &&
                !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value() &&
                game.ui.cameraYawFollow != "none") {
                core::AutoYawInput yawIn;
                yawIn.mode = game.ui.cameraYawFollow;
                yawIn.cameraYawRad = cameraYawRad;
                yawIn.followSpeedRadPerSec = game.ui.cameraYawFollowSpeed;
                yawIn.dt = dt;
                yawIn.hasAimStick = hasAutoYawAimStick;
                yawIn.aimStickX = autoYawAimStickX;
                yawIn.aimStickY = autoYawAimStickY;
                yawIn.hasAimWorld = hasAutoYawAimWorld;
                yawIn.aimWorldDx = autoYawAimWorldDx;
                yawIn.aimWorldDy = autoYawAimWorldDy;
                yawIn.hasMoveInput = manualMove;
                yawIn.moveInputX = rawInputDx;
                yawIn.moveInputY = rawInputDy;
                cameraYawTargetRad += core::computeAutoYawDelta(yawIn);
            }
            bool usedAutoWalkWorldDir = false;
            if (!manualMove && autoWalkActive && online && !worldState.localCharacterId.empty()) {
                const float vx = autoWalkTileX - localTileX;
                const float vy = autoWalkTileY - localTileY;
                const float dist = std::hypot(vx, vy);
                const float stopDist = autoWalkInteract ? 1.05f : 0.30f;
                if (dist <= stopDist) {
                    const bool doInteract = autoWalkInteract;
                    const float tx = autoWalkTileX, ty = autoWalkTileY;
                    cancelAutoWalk();
                    if (doInteract) {
                        faceToward(tx, ty);
                        triggerInteract();
                    }
                } else {
                    if (dist < autoWalkLastDist - 0.08f) {
                        autoWalkLastDist = dist;
                        autoWalkProgressMs = nowMs;
                    } else if (nowMs > autoWalkProgressMs + 700ULL) {
                        cancelAutoWalk();
                    }
                    if (autoWalkActive) {
                        dx = vx / dist;
                        dy = vy / dist;
                        usedAutoWalkWorldDir = true;
                    }
                }
            }
            if (!usedAutoWalkWorldDir && cameraTilt != 0 && std::abs(cameraYawRad) > 0.0001f && (dx != 0.0f || dy != 0.0f)) {
                const float c = std::cos(cameraYawRad);
                const float s = std::sin(cameraYawRad);
                const float wx = dx * c - dy * s;
                const float wy = dx * s + dy * c;
                dx = wx;
                dy = wy;
            }
#ifndef __EMSCRIPTEN__
            if (touchControlsVisible && !anyTouchModalOpen && touchCombatMap && touchState.shouldRepeatAttack(nowMs)) {
                triggerAttack(nowMs);
            }
#endif

            localMoving = (dx != 0.0f || dy != 0.0f);
            if (localMoving && !worldState.localIsGhost) {
                const auto* lp = worldState.localPlayer();
                const int gtx = lp ? static_cast<int>(std::floor(lp->visX + 0.5f)) : -999999;
                const int gty = lp ? static_cast<int>(std::floor(lp->visY + 0.5f)) : -999999;
                const auto* grassCell = lp ? map.cellAt(gtx, gty) : nullptr;
                const bool onTallGrass = (grassCell && grassCell->isTallGrass);
                const bool onShallowWater = (grassCell && grassCell->isShallowWater);
                const bool enteredNewGrass = onTallGrass && (gtx != lastLocalGrassTileX || gty != lastLocalGrassTileY);
                const bool enteredNewWater = onShallowWater && (gtx != lastLocalWaterTileX || gty != lastLocalWaterTileY);
                if (onTallGrass) {
                    lastLocalGrassTileX = gtx;
                    lastLocalGrassTileY = gty;
                } else {
                    lastLocalGrassTileX = -999999;
                    lastLocalGrassTileY = -999999;
                }
                if (onShallowWater) {
                    lastLocalWaterTileX = gtx;
                    lastLocalWaterTileY = gty;
                } else {
                    lastLocalWaterTileX = -999999;
                    lastLocalWaterTileY = -999999;
                }
                if (enteredNewGrass || enteredNewWater) {
                    footstepTimerSec = 0.0f;
                    if (enteredNewGrass) spawnGrassRustleFx(lp->visX, lp->visY, *grassCell);
                    if (enteredNewWater) spawnWaterSplashFx(lp->visX, lp->visY, *grassCell);
                } else {
                    footstepTimerSec += dt;
                    if (footstepTimerSec >= 0.38f) {
                        footstepTimerSec = 0.0f;
                        if (onTallGrass || onShallowWater) {
                            if (onTallGrass) spawnGrassRustleFx(lp->visX, lp->visY, *grassCell);
                            if (onShallowWater) spawnWaterSplashFx(lp->visX, lp->visY, *grassCell);
                        } else {
                            if (audioEngine) {
                                std::string surf;
                                if (lp) {
                                    surf = surfaceTagAt(static_cast<int>(std::floor(lp->visX)), static_cast<int>(std::floor(lp->visY)));
                                }
                                audioEngine->playFootstep(surf);
                            }
                            if (!reducedMotion && worldState.particles.size() < 240 && lp) {
                                state::ParticleEntry dust;
                                dust.tileX = lp->visX + ((rng() % 5) - 2) * 0.04f;
                                dust.tileY = lp->visY + 0.14f;
                                dust.vx = ((rng() % 7) - 3) * 0.08f;
                                dust.vy = -0.25f;
                                dust.size = 2.6f;
                                dust.r = 215;
                                dust.g = 210;
                                dust.b = 195;
                                dust.durationSec = 0.32f;
                                worldState.particles.push_back(dust);
                            }
                        }
                    }
                }
            } else {
                footstepTimerSec = 0.24f;
            }
            if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
                if (localMoving) {
                    const int ix = (dx < -0.25f) ? -1 : (dx > 0.25f ? 1 : 0);
                    const int iy = (dy < -0.25f) ? -1 : (dy > 0.25f ? 1 : 0);
                    if (ix != 0 || iy != 0) {
                        using enum protocol::Direction;
                        faceStep(ix < 0 ? (iy < 0 ? UP_LEFT : iy > 0 ? DOWN_LEFT : LEFT)
                                 : ix > 0 ? (iy < 0 ? UP_RIGHT : iy > 0 ? DOWN_RIGHT : RIGHT) : (iy < 0 ? UP : DOWN), nowMs);

                        const int hz = std::max(1, game.tickRateHz);
                        const float stepSec = 1.0f / static_cast<float>(hz);
                        const float stepPx = 8.0f * (20.0f / static_cast<float>(hz));
                        moveAccumSec = std::min(moveAccumSec + dt, std::max(0.12f, stepSec * 3.0f));
                        const float dLen = std::max(0.001f, std::hypot(dx, dy));
                        while (moveAccumSec >= stepSec) {
                            moveAccumSec -= stepSec;
                            if (game.physics.mode == "SIDE_VIEW") {
                                protocol::MoveInputPacket pkt{
                                    localDir, protocol::MovementMode::SUB_TILE, static_cast<float>(ix), static_cast<float>(iy), ++moveSeq
                                };
                                ws.sendText(protocol::encodeClientJson(pkt));
                            } else {
                                const float dxPx = (dx / dLen) * stepPx;
                                const float dyPx = (dy / dLen) * stepPx;
                                protocol::MoveInputPacket pkt{
                                    localDir, protocol::MovementMode::SUB_TILE, dxPx, dyPx, ++moveSeq
                                };
                                ws.sendText(protocol::encodeClientJson(pkt));
                                predictSubTileStep(predPx, predPy, predZ, pkt, map, &worldState.neighborOffsets, &mapCache);
                                unackedMoves.push_back(pkt);
                                if (unackedMoves.size() > 64) unackedMoves.pop_front();
                            }
                        }
                    } else {
                        moveAccumSec = 0.0f;
                    }
                } else {
                    moveAccumSec = 0.0f;
                }
                sendIdleFacing(nowMs);
                if (game.physics.mode == "SIDE_VIEW") {
                    if (const auto pit = worldState.players.find(worldState.localCharacterId); pit != worldState.players.end()) {
                        const float tsSide = static_cast<float>(std::max(1, map.tileSize));
                        predPx = pit->second.targetX * tsSide;
                        predPy = pit->second.targetY * tsSide;
                    }
                }
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                const float targetX = predPx / ts;
                const float targetY = predPy / ts;
                const float dxVis = targetX - localTileX;
                const float dyVis = targetY - localTileY;
                const float dist = std::hypot(dxVis, dyVis);
                if (dist > 3.0f) {
                    localTileX = targetX;
                    localTileY = targetY;
                } else if (dist > 0.001f) {
                    const float speed = 5.0f + (dist > 0.30f ? (dist - 0.30f) * 8.0f : 0.0f);
                    const float step = std::min(dist, speed * dt);
                    localTileX += (dxVis / dist) * step;
                    localTileY += (dyVis / dist) * step;
                }
            } else if (localMoving) {
                if (std::abs(dx) > std::abs(dy)) {
                    localDir = (dx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
                } else {
                    localDir = (dy < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
                }
                const float len = std::hypot(dx, dy);
                const float speedTilesPerSec = 5.0f;
                const float nx = localTileX + (dx / len) * speedTilesPerSec * dt;
                const float ny = localTileY + (dy / len) * speedTilesPerSec * dt;
                auto canStandAt = [&](float px, float py, int& outZ) -> bool {
                    const int lx = static_cast<int>(std::floor(px + 0.20f));
                    const int rx = static_cast<int>(std::floor(px + 0.80f));
                    const int ty = static_cast<int>(std::floor(py + 0.15f));
                    const int by = static_cast<int>(std::floor(py + 0.88f));
                    const int pts[4][2] = {{lx, ty}, {rx, ty}, {lx, by}, {rx, by}};
                    for (int k = 0; k < 4; ++k) {
                        const auto* c = map.cellAt(pts[k][0], pts[k][1]);
                        if (!c || c->isBlockedAtZ(outZ)) return false;
                    }
                    const int cx = static_cast<int>(std::floor(px + 0.5f));
                    const int cy = static_cast<int>(std::floor(py + 0.5f));
                    if (const auto* cc = map.cellAt(cx, cy); cc && cc->isZGateway) outZ = cc->zGatewayTarget;
                    return true;
                };
                if (canStandAt(nx, localTileY, predZ)) {
                    localTileX = std::clamp(nx, 0.0f, static_cast<float>(std::max(1, map.width) - 1));
                }
                if (canStandAt(localTileX, ny, predZ)) {
                    localTileY = std::clamp(ny, 0.0f, static_cast<float>(std::max(1, map.height) - 1));
                }
            }

            float lookAheadX = 0.0f, lookAheadY = 0.0f;
            if (localMoving && cameraTilt != 0 && (dx != 0.0f || dy != 0.0f)) {
                // Tilted, the camera leads along the way you are walking (diagonals too) so more of what lies ahead
                // is on screen; forward (into the distance) leads furthest, as the far side is drawn smaller.
                const float len = std::hypot(dx, dy);
                const float rawLen = std::max(0.001f, std::hypot(rawInputDx, rawInputDy));
                const float camForward = -rawInputDy / rawLen;
                const float lead = (camForward > 0.1f) ? (1.0f + 0.4f * camForward) : 0.8f;
                lookAheadX = (dx / len) * lead;
                lookAheadY = (dy / len) * lead;
            } else if (localMoving) {
                switch (protocol::primaryCardinal(localDir)) {
                    case protocol::Direction::LEFT: lookAheadX = -0.35f; break;
                    case protocol::Direction::RIGHT: lookAheadX = 0.35f; break;
                    case protocol::Direction::UP: lookAheadY = -0.35f; break;
                    case protocol::Direction::DOWN: lookAheadY = 0.35f; break;
                    default: break;
                }
            }
            worldState.cameraFx.step(dt, static_cast<float>(map.width), static_cast<float>(map.height));
            float targetCamX = localTileX + lookAheadX;
            float targetCamY = localTileY + lookAheadY;
            // Scripted camera modes (point, entity, rail, free) take precedence over player follow / spectate.
            if (worldState.cameraFx.mode == state::CameraMode::FREE) {
                if (!worldState.cameraFx.panInitialized) {
                    worldState.cameraFx.panX = localTileX;
                    worldState.cameraFx.panY = localTileY;
                    worldState.cameraFx.panInitialized = true;
                }
                targetCamX = worldState.cameraFx.panX;
                targetCamY = worldState.cameraFx.panY;
            } else if (worldState.cameraFx.mode == state::CameraMode::POINT || worldState.cameraFx.mode == state::CameraMode::RAIL) {
                targetCamX = worldState.cameraFx.targetX;
                targetCamY = worldState.cameraFx.targetY;
            } else if (worldState.cameraFx.mode == state::CameraMode::ENTITY && !worldState.cameraFx.targetEntityId.empty()) {
                if (const auto nit = worldState.npcs.find(worldState.cameraFx.targetEntityId); nit != worldState.npcs.end() && nit->second.alive) {
                    targetCamX = nit->second.visX;
                    targetCamY = nit->second.visY;
                } else if (const auto pit = worldState.players.find(worldState.cameraFx.targetEntityId); pit != worldState.players.end()) {
                    targetCamX = pit->second.visX;
                    targetCamY = pit->second.visY;
                }
            } else if (!worldState.spectateTargetId.empty()) {
                // Spectating (fallen, /spectate): follow the watched player while they are here and standing.
                const auto watched = worldState.players.find(worldState.spectateTargetId);
                if (watched != worldState.players.end() && watched->second.hp > 0) {
                    targetCamX = watched->second.visX;
                    targetCamY = watched->second.visY;
                }
            }
            const float camDist = std::hypot(targetCamX - camTileX, targetCamY - camTileY);
            if (camDist > 4.0f) {
                camTileX = targetCamX;
                camTileY = targetCamY;
            } else if (camDist > 0.001f) {
                // Tilted, the camera eases more gently: a lean, not a jerk, when you turn.
                const float camAlpha = std::clamp(dt * (cameraTilt != 0 ? 5.0f : 10.0f), 0.0f, 1.0f);
                camTileX += (targetCamX - camTileX) * camAlpha;
                camTileY += (targetCamY - camTileY) * camAlpha;
            }

            if (online && ws.isConnected() && !worldState.localCharacterId.empty() && !worldState.localIsGhost && autoLootEnabled) {
                const int ptx = static_cast<int>(std::round(localTileX));
                const int pty = static_cast<int>(std::round(localTileY));
                std::ostringstream lootSig;
                for (const auto& gi : worldState.groundItems) {
                    if (std::max(std::abs(gi.tileX - ptx), std::abs(gi.tileY - pty)) <= 1) {
                        lootSig << gi.instanceId << ':' << gi.quantity << ',';
                    }
                }
                const std::string sig = lootSig.str();
                if (sig.empty()) {
                    lastAutoLootSig.clear();
                } else if (sig != lastAutoLootSig || (nowMs - lastAutoLootMs >= 3000ULL)) {
                    lastAutoLootSig = sig;
                    lastAutoLootMs = nowMs;
                    pickupStartMs = nowMs;
                    pickupUntilMs = nowMs + 340;
                    ws.sendText(protocol::encodeClientJson(protocol::PickupPacket{}));
                }
            } else {
                lastAutoLootSig.clear();
            }

            if (online && ws.isConnected() && !worldState.localCharacterId.empty() && !worldState.localIsGhost &&
                autoPotionThresholdPercent > 0 && worldState.localMaxHp > 0 &&
                (worldState.localHp * 100 <= worldState.localMaxHp * autoPotionThresholdPercent) &&
                (nowMs - lastAutoPotMs >= 2500ULL)) {
                lastAutoPotMs = nowMs;
                activateHotbarSlot(0, nowMs);
            }

            if (autoGathering) {
                bool keepGathering = online && ws.isConnected() && screen == ClientScreen::IN_WORLD &&
                    !worldState.localCharacterId.empty() && !worldState.localIsGhost && autoGatherEnabled;
                if (keepGathering) {
                    const int ptx = static_cast<int>(std::round(localTileX));
                    const int pty = static_cast<int>(std::round(localTileY));
                    if (std::max(std::abs(autoGatherNodeX - ptx), std::abs(autoGatherNodeY - pty)) > 1) {
                        keepGathering = false;
                    } else {
                        bool nodeActive = false;
                        for (const auto& [_, rn] : worldState.resources) {
                            if (!rn.depleted && (rn.mapId == 0 || rn.mapId == worldState.activeMapId) &&
                                rn.tileX == autoGatherNodeX && rn.tileY == autoGatherNodeY) {
                                nodeActive = true;
                                break;
                            }
                        }
                        if (!nodeActive) keepGathering = false;
                    }
                }
                if (!keepGathering) {
                    autoGathering = false;
                } else if (nowMs - lastAutoGatherMs >= 700ULL) {
                    lastAutoGatherMs = nowMs;
                    ws.sendText(protocol::encodeClientJson(protocol::InteractPacket{}));
                }
            }
        }

        dpiScaleX = (sw > 0) ? (static_cast<float>(pw) / static_cast<float>(sw)) : 1.0f;
        dpiScaleY = (sh > 0) ? (static_cast<float>(ph) / static_cast<float>(sh)) : 1.0f;
        SDL_SetRenderScale(renderer, dpiScaleX, dpiScaleY);
        applyUiSkin();
        if (screen == ClientScreen::IN_WORLD && !onCombatMap() && map.moral == "SAFE_ZONE" && !map.indoors) {
            SDL_SetRenderDrawColor(renderer, 58, 96, 46, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 16, 20, 28, 255);
        }
        SDL_RenderClear(renderer);
        if (screen != ClientScreen::IN_WORLD && mapRenderer && map.width > 0 && map.height > 0) {
            const float tSec = static_cast<float>(nowMs) * 0.001f;
            const float ampX = std::min(10.0f, static_cast<float>(map.width) * 0.22f);
            const float ampY = std::min(8.0f, static_cast<float>(map.height) * 0.22f);
            const float panX = static_cast<float>(map.width) * 0.5f + std::sin(tSec * 0.14f) * ampX;
            const float panY = static_cast<float>(map.height) * 0.5f + std::cos(tSec * 0.11f) * ampY;
            const float density = SDL_GetWindowDisplayScale(window);
            const float bgZoom = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
            mapRenderer->render(renderer, map, game.sprites, panX, panY, {}, sw, sh, bgZoom, nowMs, 0.82f, {});
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 8, 12, 22, 148);
            SDL_FRect veil{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
            SDL_RenderFillRect(renderer, &veil);
        }
        if (screen != ClientScreen::IN_WORLD) renderTacticalBackdrop(tf);
        if (!(screen == ClientScreen::CHARACTER_SELECT && creatingChar)) {
            // The creation form is gone (character made, cancelled, signed out): close its name box.
            nameFocused = false;
#ifdef __EMSCRIPTEN__
            if (nameBoxPublished) {
                nameBoxPublished = false;
                EM_ASM({ window.__morganaNameBoxState?.(0, 0, 0, 0, 0, ""); window.__morganaEndEditName?.(); });
            }
#endif
        }

}
