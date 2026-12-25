#include "app/TickFrame.hpp"

void AppContext::renderTwinStickReticle(TickFrame& tf) {
    if (!game.ui.twinStickAim || editorMode || !fightingAllowed() || tf.modalOpen || !mapRenderer) return;
    if (game.ui.sceneMode == "ui_only" || map.width <= 0 || map.height <= 0) return;

    const std::uint64_t nowMs = tf.nowMs;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float pwx = (localTileX + 0.5f) * ts;
    const float pwy = (localTileY + 0.5f) * ts;

    float aimWx = 0.0f;
    float aimWy = 0.0f;
    float fade = 1.0f;
    if (twinStick.hasAimWorld && twinStick.firing) {
        aimWx = twinStick.aimWorldX;
        aimWy = twinStick.aimWorldY;
    } else if (twinStick.hasAimWorld && twinStick.hasRecentAim(nowMs, 1800ULL)) {
        const std::uint64_t age = nowMs - twinStick.lastAimMs;
        fade = (age < 900ULL) ? 1.0f : std::clamp(1.0f - static_cast<float>(age - 900ULL) / 900.0f, 0.2f, 1.0f);
        aimWx = pwx + twinStick.lastAimDirX * ts * 4.5f;
        aimWy = pwy + twinStick.lastAimDirY * ts * 4.5f;
        if (!touchControlsVisible && hasMousePos) {
            aimWx = twinStick.aimWorldX;
            aimWy = twinStick.aimWorldY;
            fade = 0.92f;
        }
    } else if (localMoving) {
        const auto [fdx, fdy] = facingStep(localDir);
        const float flen = std::max(1.0f, std::hypot(static_cast<float>(fdx), static_cast<float>(fdy)));
        aimWx = pwx + (static_cast<float>(fdx) / flen) * ts * 3.8f;
        aimWy = pwy + (static_cast<float>(fdy) / flen) * ts * 3.8f;
        fade = 0.42f;
    } else {
        return;
    }

    float psx = 0.0f, psy = 0.0f, pk = 1.0f;
    float asx = 0.0f, asy = 0.0f, ak = 1.0f;
    if (!mapRenderer->worldToScreen(pwx, pwy, psx, psy, pk) ||
        !mapRenderer->worldToScreen(aimWx, aimWy, asx, asy, ak)) {
        return;
    }
    // Raise origin slightly to torso height so the laser sight leaves the weapon rather than the feet.
    psy -= 14.0f * pk;

    const float dx = asx - psx;
    const float dy = asy - psy;
    const float dist = std::hypot(dx, dy);
    if (dist < 10.0f) return;

    const Uint8 lr = twinStick.firing ? 255 : 56;
    const Uint8 lg = twinStick.firing ? 196 : 228;
    const Uint8 lb = twinStick.firing ? 72 : 255;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Segmented neon laser sightline from weapon toward aim point.
    const float startOff = std::min(dist * 0.25f, 18.0f * pk);
    const float endOff = std::max(startOff + 4.0f, dist - 14.0f);
    const float ux = dx / dist;
    const float uy = dy / dist;
    constexpr int kSegs = 6;
    const float span = endOff - startOff;
    for (int i = 0; i < kSegs; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(kSegs);
        const float t1 = t0 + 0.62f / static_cast<float>(kSegs);
        const float x0 = psx + ux * (startOff + span * t0);
        const float y0 = psy + uy * (startOff + span * t0);
        const float x1 = psx + ux * (startOff + span * std::min(1.0f, t1));
        const float y1 = psy + uy * (startOff + span * std::min(1.0f, t1));
        const Uint8 a = static_cast<Uint8>(fade * (twinStick.firing ? 185.0f : 120.0f) * (0.45f + 0.55f * t0));
        SDL_SetRenderDrawColor(renderer, lr, lg, lb, a);
        SDL_RenderLine(renderer, x0, y0, x1, y1);
    }

    // Crisp crosshair reticle at the aim point.
    const float pulse = twinStick.firing ? (1.0f + 0.14f * std::sin(static_cast<float>(nowMs) * 0.025f)) : 1.0f;
    const float r = (twinStick.firing ? 12.0f : 10.0f) * pulse;
    const float inner = 4.0f;
    const Uint8 ra = static_cast<Uint8>(std::clamp(fade * 240.0f, 40.0f, 245.0f));

    // Outer subtle dark halo for readability on bright tiles.
    SDL_SetRenderDrawColor(renderer, 6, 12, 22, static_cast<Uint8>(ra * 0.6f));
    const SDL_FRect dotBg{asx - 2.5f, asy - 2.5f, 5.0f, 5.0f};
    SDL_RenderFillRect(renderer, &dotBg);

    SDL_SetRenderDrawColor(renderer, lr, lg, lb, ra);
    // 4 cardinal crosshair ticks
    SDL_RenderLine(renderer, asx - r, asy, asx - inner, asy);
    SDL_RenderLine(renderer, asx + inner, asy, asx + r, asy);
    SDL_RenderLine(renderer, asx, asy - r, asx, asy - inner);
    SDL_RenderLine(renderer, asx, asy + inner, asx, asy + r);

    // 4 corner bracket ticks framing the reticle
    const float c = r * 0.92f;
    const float arm = 3.5f;
    SDL_RenderLine(renderer, asx - c, asy - c, asx - c + arm, asy - c);
    SDL_RenderLine(renderer, asx - c, asy - c, asx - c, asy - c + arm);
    SDL_RenderLine(renderer, asx + c, asy - c, asx + c - arm, asy - c);
    SDL_RenderLine(renderer, asx + c, asy - c, asx + c, asy - c + arm);
    SDL_RenderLine(renderer, asx - c, asy + c, asx - c + arm, asy + c);
    SDL_RenderLine(renderer, asx - c, asy + c, asx - c, asy + c - arm);
    SDL_RenderLine(renderer, asx + c, asy + c, asx + c - arm, asy + c);
    SDL_RenderLine(renderer, asx + c, asy + c, asx + c, asy + c - arm);

    // Center dot
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, ra);
    const SDL_FRect dot{asx - 1.5f, asy - 1.5f, 3.0f, 3.0f};
    SDL_RenderFillRect(renderer, &dot);
}

void AppContext::renderTwinStickStatusHud(TickFrame& tf) {
    auto vitalRatio = [](const VitalView& v) {
        return v.max > 0 ? std::clamp(static_cast<float>(v.cur) / static_cast<float>(v.max), 0.0f, 1.0f) : 0.0f;
    };
    const float x = tf.hudLeft;
    const float y = tf.hudTop;
    const float w = touchControlsVisible ? 216.0f : 244.0f;
    const float h = 58.0f;
    const SDL_FRect box{x, y, w, h};
    phoneStripHitRect = box;
    tf.unitFrameH = h;
    tf.mobileLeftBottomY = y + h + hudUnitFrameExtra;

    // Dark translucent tactical glass panel with crisp cyan edge accents (no RPG portrait frame).
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 7, 13, 24, 212);
    SDL_RenderFillRect(renderer, &box);
    SDL_SetRenderDrawColor(renderer, 56, 189, 248, 120);
    SDL_RenderRect(renderer, &box);
    // Bright cyan top-left & amber bottom-right corner accents
    SDL_SetRenderDrawColor(renderer, 56, 228, 255, 235);
    SDL_RenderLine(renderer, x, y, x + 22.0f, y);
    SDL_RenderLine(renderer, x, y, x, y + 14.0f);
    SDL_SetRenderDrawColor(renderer, 250, 204, 21, 215);
    SDL_RenderLine(renderer, x + w - 20.0f, y + h - 1.0f, x + w - 1.0f, y + h - 1.0f);
    SDL_RenderLine(renderer, x + w - 1.0f, y + h - 12.0f, x + w - 1.0f, y + h - 1.0f);

    // Header row: LV badge + callsign + unspent pts + currency chip
    const std::string lvTxt = trf("Lv {lvl}", {{"lvl", std::to_string(tf.lvl)}});
    const float lvW = measureUiText(lvTxt) + 10.0f;
    const SDL_FRect lvBg{x + 6.0f, y + 5.0f, lvW, 14.0f};
    SDL_SetRenderDrawColor(renderer, 18, 48, 72, 235);
    SDL_RenderFillRect(renderer, &lvBg);
    SDL_SetRenderDrawColor(renderer, 56, 228, 255, 210);
    SDL_RenderRect(renderer, &lvBg);
    SDL_SetRenderDrawColor(renderer, 232, 248, 255, 255);
    drawScaledDebugText(renderer, lvBg.x + 5.0f, lvBg.y + 2.0f, 0.90f, lvTxt);

    std::string rightTxt;
    if (online && currencyItemId > 0) {
        rightTxt = std::to_string(tf.curMoney);
    }
    const float rightW = rightTxt.empty() ? 0.0f : (measureUiText(rightTxt) + 8.0f);
    const std::string ptsTxt = worldState.unspentStatPoints > 0 ? ("+" + std::to_string(worldState.unspentStatPoints)) : "";
    const float ptsW = ptsTxt.empty() ? 0.0f : (measureUiText(ptsTxt) + 8.0f);
    const float nameX = lvBg.x + lvBg.w + 7.0f;
    const float nameMaxW = w - (nameX - x) - rightW - ptsW - 8.0f;
    std::string head = tf.heroName + (worldState.localIsGhost ? tr(" [GHOST]") : "");
    while (head.size() > 3 && measureUiText(head) > nameMaxW) i18n::utf8::popBack(head);
    SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : 224, worldState.localIsGhost ? 205 : 244, 255, 255);
    drawScaledDebugText(renderer, nameX, y + 6.0f, 0.95f, head);

    if (!ptsTxt.empty()) {
        SDL_SetRenderDrawColor(renderer, 74, 222, 128, 255);
        drawScaledDebugText(renderer, x + w - rightW - ptsW - 2.0f, y + 6.0f, 0.90f, ptsTxt);
    }
    if (!rightTxt.empty()) {
        SDL_SetRenderDrawColor(renderer, 250, 204, 21, 245);
        drawScaledDebugText(renderer, x + w - rightW - 2.0f, y + 6.0f, 0.90f, rightTxt);
    }

    // Primary Hull/HP bar (shifts emerald -> amber -> crimson as HP drops)
    const float innerX = x + 6.0f;
    const float innerW = w - 12.0f;
    if (!tf.vitalViews.empty()) {
        const auto& hp = tf.vitalViews[0];
        const float ratio = vitalRatio(hp);
        const Uint8 hr = ratio < 0.30f ? 239 : (ratio < 0.60f ? 245 : 52);
        const Uint8 hg = ratio < 0.30f ? 68 : (ratio < 0.60f ? 158 : 211);
        const Uint8 hb = ratio < 0.30f ? 68 : (ratio < 0.60f ? 11 : 153);
        const SDL_FRect hpR{innerX, y + 23.0f, innerW, 14.0f};
        render::ui::drawStyledBar(renderer, hpR, ratio, hp.trail, hr, hg, hb, 245);
        // Subtle 25% tactical segment dividers
        SDL_SetRenderDrawColor(renderer, 6, 12, 22, 130);
        for (int s = 1; s < 4; ++s) {
            const float sx = hpR.x + hpR.w * (static_cast<float>(s) * 0.25f);
            SDL_RenderLine(renderer, sx, hpR.y + 1.0f, sx, hpR.y + hpR.h - 1.0f);
        }
        SDL_SetRenderDrawColor(renderer, 248, 252, 255, 255);
        drawScaledDebugText(renderer, hpR.x + 5.0f, hpR.y + 2.0f, 0.92f,
                            hp.shortName + " " + std::to_string(hp.cur) + "/" + std::to_string(hp.max));
    }

    // Side-by-side compact secondary bars (EN + THR)
    const float subCount = static_cast<float>(std::min<std::size_t>(2, tf.vitalViews.size() > 1 ? tf.vitalViews.size() - 1 : 0));
    if (subCount > 0.5f) {
        const int n = static_cast<int>(subCount);
        const float gap = 5.0f;
        const float subW = (innerW - gap * static_cast<float>(n - 1)) / subCount;
        for (int i = 0; i < n; ++i) {
            const auto& v = tf.vitalViews[static_cast<std::size_t>(1 + i)];
            const SDL_FRect sr{innerX + static_cast<float>(i) * (subW + gap), y + 41.0f, subW, 11.0f};
            render::ui::drawStyledBar(renderer, sr, vitalRatio(v), v.trail, v.r, v.g, v.b, 238);
            SDL_SetRenderDrawColor(renderer, 245, 250, 255, 250);
            drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + 1.0f, 0.78f,
                                v.shortName + " " + std::to_string(v.cur));
        }
    }
}
