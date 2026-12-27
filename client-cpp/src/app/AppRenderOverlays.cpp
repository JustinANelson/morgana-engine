#include "app/TickFrame.hpp"

void AppContext::tickRenderOverlays(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& anyTouchModalOpen = tf.anyTouchModalOpen; (void)anyTouchModalOpen;
    auto& touchBarSlots = tf.touchBarSlots; (void)touchBarSlots;
    auto& touchCtx = tf.touchCtx; (void)touchCtx;
    auto& touchLayout = tf.touchLayout; (void)touchLayout;
    auto& touchMenuRows = tf.touchMenuRows; (void)touchMenuRows;
    auto& isTermSkin = tf.isTermSkin; (void)isTermSkin;
    auto& longPressTipReady = tf.longPressTipReady; (void)longPressTipReady;
    auto& tipAnchorX = tf.tipAnchorX; (void)tipAnchorX;
    auto& tipAnchorY = tf.tipAnchorY; (void)tipAnchorY;
    auto& hoverTip = tf.hoverTip; (void)hoverTip;
#ifndef __EMSCRIPTEN__
            if (touchControlsVisible && !anyTouchModalOpen) {
                const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
                const bool isTactical = (render::ui::skinMode() == render::ui::SkinMode::Tactical);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

                // Virtual analog joystick (appears where the left thumb touches)
                if (touchState.joyActive) {
                    if (isTactical) {
                        render::ui::drawDisc(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 13, 15, 20, 145);
                        render::ui::drawRing(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 2.0f, 148, 163, 184, 190);
                        render::ui::drawDisc(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 255, 94, 26, 200);
                        render::ui::drawRing(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 2.0f, 248, 250, 252, 235);
                    } else if (isTerm) {
                        render::ui::drawDisc(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 8, 22, 42, 125);
                        render::ui::drawRing(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 2.0f, 56, 232, 255, 170);
                        render::ui::drawDisc(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 56, 232, 255, 185);
                        render::ui::drawRing(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 2.0f, 224, 247, 255, 230);
                    } else {
                        render::ui::drawDisc(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 18, 26, 42, 115);
                        render::ui::drawRing(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 2.0f, 147, 164, 196, 140);
                        render::ui::drawDisc(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 90, 160, 255, 185);
                        render::ui::drawRing(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 2.0f, 232, 238, 252, 210);
                    }
                }

                const bool idleCombatButtons = (map.moral == "SAFE_ZONE") && !touchState.atkHeld && selectedTargetId.empty() &&
                    (nowMs > lastCombatInputMs + 4000ULL);
                const float combatOpacity = idleCombatButtons ? 0.38f : 1.0f;
                const float combatRadius = idleCombatButtons ? 0.88f : 1.0f;

                auto drawTouchCircleBtn = [&](const ui::TouchCircle& c, Uint8 fr, Uint8 fg, Uint8 fb, Uint8 rr, Uint8 rg, Uint8 rb,
                                              int iconId, const std::string& label, int cdSec, int reqLv, bool lowCost,
                                              int count, bool targetCrosshair, bool activeGlow,
                                              float opacityScale = 1.0f, float radiusScale = 1.0f,
                                              const std::string& costLabel = "", float cdFrac = 0.0f) {
                    if (!c.visible) return;
                    const float cr = c.r * radiusScale;
                    const float scale = (reqLv > 0) ? 0.55f : (lowCost ? 0.42f : 1.0f);
                    const Uint8 discA = static_cast<Uint8>(std::clamp(((reqLv > 0 || lowCost) ? 150.0f : 230.0f) * opacityScale, 0.0f, 255.0f));
                    const Uint8 ringA = static_cast<Uint8>(std::clamp((lowCost ? 140.0f : 240.0f) * opacityScale, 0.0f, 255.0f));
                    const Uint8 fgA = static_cast<Uint8>(std::clamp((lowCost ? 150.0f : 255.0f) * opacityScale, 0.0f, 255.0f));
                    render::ui::drawDisc(renderer, c.cx, c.cy, cr,
                        static_cast<Uint8>(fr * scale), static_cast<Uint8>(fg * scale), static_cast<Uint8>(fb * scale),
                        discA);
                    render::ui::drawRing(renderer, c.cx, c.cy, cr, activeGlow ? 2.5f : 2.0f,
                        lowCost ? 120 : rr, lowCost ? 130 : rg, lowCost ? 145 : rb, ringA);
                    if (activeGlow) {
                        render::ui::drawRing(renderer, c.cx, c.cy, cr + 3.0f, 1.5f, rr, rg, rb,
                            static_cast<Uint8>(std::clamp(165.0f * opacityScale, 0.0f, 255.0f)));
                    }
                    bool drewArt = false;
                    if (iconId > 0) {
                        if (SDL_Texture* tex = assets->getIcon(iconId)) {
                            const float isz = cr * 1.15f;
                            const Uint8 texA = static_cast<Uint8>(std::clamp(((reqLv > 0 || lowCost) ? 110.0f : 255.0f) * opacityScale, 0.0f, 255.0f));
                            if (texA < 255) SDL_SetTextureAlphaMod(tex, texA);
                            SDL_FRect dst{c.cx - isz * 0.5f, c.cy - isz * 0.5f - (label.empty() ? 0.0f : 3.0f), isz, isz};
                            SDL_RenderTexture(renderer, tex, nullptr, &dst);
                            if (texA < 255) SDL_SetTextureAlphaMod(tex, 255);
                            drewArt = true;
                        }
                    } else if (targetCrosshair) {
                        SDL_SetRenderDrawColor(renderer, 255, 226, 160, static_cast<Uint8>(245.0f * opacityScale));
                        const SDL_FRect box{c.cx - 6.0f, c.cy - 9.0f, 12.0f, 12.0f};
                        SDL_RenderRect(renderer, &box);
                        SDL_RenderLine(renderer, c.cx - 9.0f, c.cy - 3.0f, c.cx + 9.0f, c.cy - 3.0f);
                        SDL_RenderLine(renderer, c.cx, c.cy - 12.0f, c.cx, c.cy + 6.0f);
                        drewArt = true;
                    }
                    if (!label.empty()) {
                        const float lblScale = (cr >= 40.0f) ? 0.92f : 0.72f;
                        const float lw = measureUiText(label) * lblScale;
                        const float ly = drewArt ? (c.cy + cr * 0.34f) : (c.cy - 5.0f * lblScale);
                        SDL_SetRenderDrawColor(renderer, 244, 247, 255, fgA);
                        drawScaledDebugText(renderer, c.cx - lw * 0.5f, ly, lblScale, label);
                    }
                    if (!costLabel.empty() && reqLv <= 0 && cdSec <= 0) {
                        const float cw = measureUiText(costLabel) * 0.65f;
                        if (lowCost) SDL_SetRenderDrawColor(renderer, 255, 118, 118, fgA);
                        else SDL_SetRenderDrawColor(renderer, 130, 232, 255, fgA);
                        drawScaledDebugText(renderer, c.cx - cw * 0.5f, c.cy - cr * 0.78f, 0.65f, costLabel);
                    }
                    if (count > 0) {
                        const std::string cs = "x" + std::to_string(count);
                        const float cw = measureUiText(cs) * 0.75f;
                        SDL_SetRenderDrawColor(renderer, 255, 232, 158, fgA);
                        drawScaledDebugText(renderer, c.cx + cr * 0.55f - cw * 0.5f, c.cy + cr * 0.42f, 0.75f, cs);
                    }
                    if (cdSec > 0 || reqLv > 0) {
                        const float sweepH = (cdSec > 0 && cdFrac > 0.0f) ? (cr * 1.9f * std::clamp(cdFrac, 0.1f, 1.0f)) : (cr * 1.9f);
                        render::ui::drawDisc(renderer, c.cx, c.cy, cr - 2.0f, 8, 12, 20, static_cast<Uint8>(165.0f * opacityScale));
                        if (cdSec > 0 && cdFrac > 0.0f) {
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, static_cast<Uint8>(65.0f * opacityScale));
                            SDL_FRect sweepR{c.cx - cr * 0.55f, c.cy + cr * 0.95f - sweepH, cr * 1.1f, sweepH};
                            SDL_RenderFillRect(renderer, &sweepR);
                        }
                        const std::string ov = (cdSec > 0) ? (std::to_string(cdSec) + "s") : (trf("Lv{reqLv}", {{"reqLv", std::to_string(reqLv)}}));
                        const float ow = measureUiText(ov) * 0.88f;
                        SDL_SetRenderDrawColor(renderer, 255, 216, 122, fgA);
                        drawScaledDebugText(renderer, c.cx - ow * 0.5f, c.cy - 5.0f, 0.88f, ov);
                    }
                };

                // ATK button
                if (touchLayout.atk.visible) {
                    int atkIcon = 0, atkCd = 0;
                    if (const auto* wset = activeWeaponSet(); wset && !wset->entries.empty()) {
                        const int pid = wset->entries[0].skillId;
                        if (auto sit = actionSkillCatalog.find(pid); sit != actionSkillCatalog.end()) atkIcon = sit->second.iconId;
                        if (auto cdIt = worldState.skillCooldownUntilMs.find(pid); cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                            atkCd = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                        }
                    }
                    if (isTerm) drawTouchCircleBtn(touchLayout.atk, 72, 20, 32, 245, 158, 11, atkIcon, game.ui.buttonLabel("attack", "ATK"), atkCd, 0, false, -1, false, touchState.atkHeld, combatOpacity, combatRadius);
                    else drawTouchCircleBtn(touchLayout.atk, 168, 42, 48, 212, 166, 86, atkIcon, game.ui.buttonLabel("attack", "ATK"), atkCd, 0, false, -1, false, touchState.atkHeld, combatOpacity, combatRadius);
                }

                // Skill buttons 1..4 + Dash (5)
                for (int s = 0; s < 5; ++s) {
                    const auto& c = touchLayout.skills[static_cast<std::size_t>(s)];
                    if (!c.visible) continue;
                    const int sid = touchBarSlots[static_cast<std::size_t>(s)].skillId;
                    std::string lbl = (sid <= 0) ? game.ui.buttonLabel("locked", "LOCK") : ((s == 4) ? game.ui.buttonLabel("dash", tr("Dash")) : (s == 3 && !touchBarSlots[3].gear ? game.ui.buttonLabel("ultimate", "ULT") : touchBarSlots[static_cast<std::size_t>(s)].token));
                    int iconId = 0, reqLv = 0, cdSec = 0;
                    float cdFrac = 0.0f;
                    bool lowCost = (sid <= 0);
                    std::string costLabel;
                    if (auto sit = actionSkillCatalog.find(sid); sid > 0 && sit != actionSkillCatalog.end()) {
                        if (auto b = world::skillButtonLabel(sit->second); !b.empty()) lbl = b;
                        iconId = sit->second.iconId;
                        if (!isActionSkillUnlocked(sid)) {
                            reqLv = sit->second.weaponProficiencyLevelReq > 0 ? sit->second.weaponProficiencyLevelReq : sit->second.levelReq;
                        } else {
                            for (const auto& [vital, amount] : sit->second.costs) {
                                if (localVitalCur(vital) < amount) lowCost = true;
                                if (amount > 0 && costLabel.empty()) {
                                    std::string vTag = (vital == "mp") ? "MP" : (vital == "stamina" ? "SP" : vital);
                                    costLabel = std::to_string(amount) + vTag;
                                }
                            }
                        }
                    }
                    if (auto cdIt = worldState.skillCooldownUntilMs.find(sid); sid > 0 && cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                        const std::uint64_t remMs = cdIt->second - nowMs;
                        cdSec = static_cast<int>((remMs + 999) / 1000);
                        cdFrac = std::clamp(static_cast<float>(remMs) / 5000.0f, 0.08f, 1.0f);
                    }
                    if (s == 4) {
                        if (isTerm) drawTouchCircleBtn(c, 10, 48, 66, 103, 232, 249, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                        else drawTouchCircleBtn(c, 28, 94, 112, 136, 216, 232, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                    } else {
                        if (isTerm) drawTouchCircleBtn(c, 18, 28, 64, 56, 232, 249, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                        else drawTouchCircleBtn(c, 62, 38, 102, 201, 164, 100, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                    }
                }

                // Context button (TALK / SHOP / LOOT / USE / TGT)
                if (touchLayout.context.visible) {
                    Uint8 fr = 32, fg = 98, fb = 64, rr = 138, rg = 230, rb = 176;
                    std::string lbl = game.ui.buttonLabel("use", "USE");
                    bool cross = false, glow = false;
                    if (touchCtx == "tgt") {
                        lbl = game.ui.buttonLabel("target", "TGT"); cross = true; glow = !selectedTargetId.empty();
                        fr = 126; fg = 82; fb = 24;
                        rr = glow ? 255 : 240; rg = glow ? 106 : 192; rb = glow ? 90 : 96;
                    } else if (touchCtx == "talk") {
                        lbl = game.ui.buttonLabel("talk", "TALK"); fr = 14; fg = 92; fb = 114; rr = 103; rg = 232; rb = 249;
                    } else if (touchCtx == "open") {
                        lbl = game.ui.buttonLabel("open", "OPEN"); fr = 138; fg = 88; fb = 16; rr = 251; rg = 191; rb = 36;
                    } else if (touchCtx == "shop") {
                        lbl = game.ui.buttonLabel("shop", "SHOP"); fr = 122; fg = 88; fb = 18; rr = 250; rg = 204; rb = 21;
                    } else if (touchCtx == "loot") {
                        lbl = game.ui.buttonLabel("loot", "LOOT"); fr = 24; fg = 110; fb = 64; rr = 74; rg = 222; rb = 128;
                    }
                    const int icon = game.ui.buttonIcon(touchCtx == "tgt" ? "target" : touchCtx);
                    if (render::ui::skinMode() == render::ui::SkinMode::Cozy && !cross) {
                        // A cream card like the game's HUD buttons, over the same touch area.
                        const float side = touchLayout.context.r * 1.9f;
                        const SDL_FRect card{touchLayout.context.cx - side * 0.5f, touchLayout.context.cy - side * 0.5f, side, side};
                        drawPanel(renderer, card, 40, 40, 40, 240);
                        float labelY = card.y + (side - 12.0f) * 0.5f;
                        if (SDL_Texture* art = icon > 0 ? assets->getIcon(icon) : nullptr) {
                            const float size = side - 22.0f;
                            const SDL_FRect at{card.x + (side - size) * 0.5f, card.y + 5.0f, size, size};
                            SDL_RenderTexture(renderer, art, nullptr, &at);
                            labelY = at.y + size + 1.0f;
                        }
                        const float lw = measureUiText(lbl);
                        const float scale = lw > side - 8.0f ? std::max(0.7f, (side - 8.0f) / lw) : 1.0f;
                        SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                        drawScaledDebugText(renderer, card.x + (side - lw * scale) * 0.5f, labelY, scale, lbl);
                    } else {
                        drawTouchCircleBtn(touchLayout.context, fr, fg, fb, rr, rg, rb, icon, lbl, 0, 0, false, -1, cross, glow);
                    }
                }

                // Quick Potion / Slot 1 & Slot 2 buttons
                if (touchLayout.potion.visible) {
                    const auto q0 = resolveQuickSlot(0, nowMs);
                    if (q0.iconId > 0) {
                        if (isTerm) drawTouchCircleBtn(touchLayout.potion, 54, 16, 30, 251, 113, 133, q0.iconId, "", q0.cdSec, 0, false, q0.count, false, false);
                        else drawTouchCircleBtn(touchLayout.potion, 108, 30, 42, 226, 144, 136, q0.iconId, "", q0.cdSec, 0, false, q0.count, false, false);
                    }
                }
                if (touchLayout.potion2.visible) {
                    const auto q1 = resolveQuickSlot(1, nowMs);
                    if (q1.iconId > 0) {
                        if (isTerm) drawTouchCircleBtn(touchLayout.potion2, 16, 44, 62, 56, 189, 248, q1.iconId, "", q1.cdSec, 0, false, q1.count, false, false);
                        else drawTouchCircleBtn(touchLayout.potion2, 28, 62, 92, 110, 174, 224, q1.iconId, "", q1.cdSec, 0, false, q1.count, false, false);
                    }
                }
                if (touchLayout.cmdToggle.visible) {
                    drawTouchCircleBtn(touchLayout.cmdToggle, 24, 34, 62, 56, 189, 248, 0, game.ui.commandWheel.label, 0, 0, false, -1, false, touchState.cmdWheelOpen);
                    if (touchState.cmdWheelOpen) {
                        const auto& cmds = game.ui.commandWheel.commands;
                        for (std::size_t i = 0; i < cmds.size() && i < touchLayout.cmdSlices.size(); ++i) {
                            const auto& sc = touchLayout.cmdSlices[i];
                            if (!sc.visible) continue;
                            unsigned char r = 148, g = 163, b = 184, a = 255;
                            ui::parseColor(cmds[i].color, r, g, b, a);
                            drawTouchCircleBtn(sc, static_cast<Uint8>(r / 4), static_cast<Uint8>(g / 4), static_cast<Uint8>(b / 4), r, g, b, 0, cmds[i].shortLabel, 0, 0, false, -1, false, false);
                        }
                    }
                }

                // Top-right Menu button (clean bordered button, optional gold badge for unspent stat points)
                if (touchLayout.menuBtn.w > 0.0f) {
                    const std::string menuWord = game.ui.buttonLabel("menu", tr("Menu"));
                    const SDL_FRect mr{touchLayout.menuBtn.x, touchLayout.menuBtn.y, touchLayout.menuBtn.w, touchLayout.menuBtn.h};
                    render::ui::drawFantasyPanel(renderer, mr, isTerm ? 8 : 18, isTerm ? 18 : 24, isTerm ? 34 : 38, 225, false);
                    const float mw = measureUiText(menuWord);
                    SDL_SetRenderDrawColor(renderer, isTerm ? 230 : 246, isTerm ? 246 : 231, isTerm ? 255 : 193, 255);
                    drawScaledDebugText(renderer, mr.x + (mr.w - mw) * 0.5f, mr.y + (mr.h - 10.0f) * 0.5f, 1.0f, menuWord);
                    if (worldState.unspentStatPoints > 0) {
                        const std::string badge = std::to_string(worldState.unspentStatPoints);
                        render::ui::drawDisc(renderer, mr.x + mr.w - 4.0f, mr.y + 4.0f, 8.0f, 220, 160, 28, 255);
                        SDL_SetRenderDrawColor(renderer, 18, 20, 26, 255);
                        drawScaledDebugText(renderer, mr.x + mr.w - 7.0f, mr.y + 0.0f, 0.8f, badge);
                    }
                }

                // Slide-down Menu Drawer
                if (touchState.menuOpen) {
                    const auto drawer = ui::computeTouchMenuDrawer(touchLayout, static_cast<float>(sh), touchMenuRows);
                    const SDL_FRect dp{drawer.panel.x, drawer.panel.y, drawer.panel.w, drawer.panel.h};
                    render::ui::drawFantasyPanel(renderer, dp, 8, 18, 34, 240, false);
                    for (std::size_t ri = 0; ri < touchMenuRows.size(); ++ri) {
                        const auto& row = touchMenuRows[ri];
                        const auto& rr = drawer.rowRects[ri];
                        if (rr.y + rr.h > dp.y + dp.h - 2.0f) continue;
                        if (row.isHeader) {
                            SDL_SetRenderDrawColor(renderer, 103, 232, 249, 200);
                            drawScaledDebugText(renderer, rr.x + 6.0f, rr.y + 5.0f, 0.85f, row.label);
                        } else {
                            const SDL_FRect rRect{rr.x, rr.y, rr.w, rr.h};
                            if (row.isDanger) {
                                render::ui::drawFantasyPanel(renderer, rRect, 110, 26, 36, 232, false);
                            } else {
                                render::ui::drawFantasyPanel(renderer, rRect, 12, 26, 46, row.enabled ? 220 : 135, false);
                            }
                            SDL_SetRenderDrawColor(renderer, row.enabled ? 230 : 125, row.enabled ? 246 : 140, row.enabled ? 255 : 165, 255);
                            drawScaledDebugText(renderer, rr.x + 10.0f, rr.y + (rr.h - 10.0f) * 0.5f, 0.95f, row.label);
                        }
                    }
                }
            }
#endif
            // Ghost / Downed Recovery Card
            if (online && worldState.localIsGhost && !modalOpen) {
                const float gw = std::min(320.0f, static_cast<float>(sw) - 24.0f);
                const float gh = 86.0f;
                const float gx = (static_cast<float>(sw) - gw) * 0.5f;
                const float gy = static_cast<float>(sh) * 0.24f;
                const SDL_FRect gr{gx, gy, gw, gh};
                drawWindowPanel(renderer, gr, 238);
                SDL_SetRenderDrawColor(renderer, 255, 155, 140, 255);
                const std::string gTitle = game.ui.ghostTitle.empty() ? tr("FALLEN") : game.ui.ghostTitle;
                drawScaledDebugText(renderer, gx + (gw - measureUiText(gTitle)) * 0.5f, gy + 10.0f, 1.0f, gTitle);
                SDL_SetRenderDrawColor(renderer, 200, 224, 242, 255);
                const std::string gSub = game.ui.ghostText.empty()
                    ? tr("Wait for an ally to revive you, or open your bag.") : game.ui.ghostText;
                drawScaledDebugText(renderer, gx + (gw - measureUiText(gSub) * 0.9f) * 0.5f, gy + 28.0f, 0.9f, gSub);
                const auto* escBtn = findEscapeHudButton();
                std::string btnLbl = escBtn ? escBtn->label : tr("Open Bag");
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    btnLbl += std::string(" [") + gl.south + "]";
                }
                ghostReturnBtnRect = SDL_FRect{gx + (gw - 168.0f) * 0.5f, gy + 48.0f, 168.0f, 28.0f};
                render::ui::drawFantasyPanel(renderer, ghostReturnBtnRect, 14, 52, 80, 242, false);
                if (gamepadActive) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &ghostReturnBtnRect);
                }
                SDL_SetRenderDrawColor(renderer, 230, 248, 255, 255);
                drawScaledDebugText(renderer, ghostReturnBtnRect.x + (ghostReturnBtnRect.w - measureUiText(btnLbl)) * 0.5f, ghostReturnBtnRect.y + 9.0f, 1.0f, btnLbl);
            }
            if (hoverTip.active && (!touchControlsVisible || longPressTipReady)) {
                const float tipW = 248.0f;
                const float tipH = 48.0f + static_cast<float>(hoverTip.lines.size()) * 14.0f;
                float tipX = tipAnchorX + 16.0f;
                float tipY = tipAnchorY + 14.0f;
                if (tipX + tipW > static_cast<float>(sw) - 10.0f) tipX = tipAnchorX - tipW - 12.0f;
                if (tipY + tipH > static_cast<float>(sh) - 10.0f) tipY = tipAnchorY - tipH - 12.0f;
                tipX = std::clamp(tipX, 10.0f, std::max(10.0f, static_cast<float>(sw) - tipW - 10.0f));
                tipY = std::clamp(tipY, 10.0f, std::max(10.0f, static_cast<float>(sh) - tipH - 10.0f));
                drawPanel(renderer, SDL_FRect{tipX, tipY, tipW, tipH}, 12, 16, 26, 246);
                SDL_SetRenderDrawColor(renderer, 250, 218, 120, 255);
                drawScaledDebugText(renderer, tipX + 10.0f, tipY + 10.0f, 1.0f, hoverTip.title);
                if (!hoverTip.subtitle.empty()) {
                    SDL_SetRenderDrawColor(renderer, 155, 185, 225, 255);
                    drawScaledDebugText(renderer, tipX + 10.0f, tipY + 25.0f, 0.9f, hoverTip.subtitle);
                }
                float hty = tipY + 41.0f;
                for (const auto& hl : hoverTip.lines) {
                    SDL_SetRenderDrawColor(renderer, hl.r, hl.g, hl.b, 255);
                    drawScaledDebugText(renderer, tipX + 10.0f, hty, 0.9f, hl.text);
                    hty += 14.0f;
                }
            }
}
